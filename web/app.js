"use strict";

const $ = (id) => document.getElementById(id);
let mode = "text";        // "text" or "clock"
let align = "center";
let settingsLoaded = false;

async function api(method, path, body) {
  const opts = { method, headers: {} };
  if (body !== undefined) {
    opts.headers["Content-Type"] = "application/json";
    opts.body = JSON.stringify(body);
  }
  const res = await fetch(path, opts);
  const text = await res.text();
  let data = null;
  try { data = text ? JSON.parse(text) : null; } catch (e) { data = text; }
  if (!res.ok) throw new Error((data && data.error) || res.status + " " + res.statusText);
  return data;
}

function flapRow(text, className) {
  const row = document.createElement("div");
  row.className = "flaps" + (className ? " " + className : "");
  for (const ch of Array.from(text)) {
    const f = document.createElement("div");
    f.className = "flap";
    f.textContent = ch === " " ? " " : ch;
    row.appendChild(f);
  }
  return row;
}

function setMsg(el, text, ok) {
  el.textContent = text || "";
  el.className = "msg" + (text ? (ok ? " ok" : " bad") : "");
}

function contentText(c) {
  return c.kind === "clock" ? "clock “" + c.text + "”" : (c.text ? "“" + c.text + "”" : "blank");
}

// ---- Status ----

let lastStatus = null;

function renderStatus(s) {
  lastStatus = s;
  $("name").textContent = s.name ? "· " + s.name : "";
  document.title = "SplitFlap" + (s.name ? " " + s.name : "");

  const conn = $("conn");
  conn.textContent = s.time.local ? s.time.local.slice(11, 16) + " · " + (s.wifi.ssid || "WiFi") : "time unknown";
  conn.className = "pill ok";

  const d = s.display;
  const now = $("now");
  now.replaceChildren(flapRow(d.line));
  let info = d.temporary
    ? "Temporary: " + contentText(d.temporary) + ", " + d.temporary.secondsLeft + " s left, then " + contentText(d.permanent)
    : "Showing " + contentText(d.permanent);
  if (d.pages.length > 1) info += " · page " + (d.page + 1) + " of " + d.pages.length;
  $("nowInfo").textContent = info;

  renderModules(s.modules, d.width);
  renderTest(s.test);
  renderUpdate(s.update);
  syncOrderPanel(s.orderWizard);
  if (s.logCount !== logCount) loadLog().catch(() => {});

  const sys = [
    ["Network name", s.hostname + ".local"],
    ["WiFi", s.wifi.ssid ? s.wifi.ssid + " (" + s.wifi.rssi + " dBm), " + s.wifi.ip : "–"],
    ["Time", (s.time.local || "not known yet") + " · " + s.time.timezone],
    ["Firmware", s.firmware.build + " · " + s.firmware.git + " · " + s.firmware.time],
    ["Running for", formatUptime(s.uptime)],
    ["Free memory", s.freeHeap + " bytes"],
  ];
  $("system").replaceChildren(...sys.flatMap(([k, v]) => {
    const dt = document.createElement("dt");
    dt.textContent = k;
    const dd = document.createElement("dd");
    dd.textContent = v;
    return [dt, dd];
  }));
}

// ---- Modules ----

const COLUMNS = 15;           // of the module table
let flapLabels = [];          // the labels of flaps 0-44, from /api/flaps
const openTools = new Set();  // chip IDs whose tools row is open
const toolsRows = new Map();  // chip ID -> its tools row (kept, so its inputs keep their values)

function el(tag, className, text) {
  const e = document.createElement(tag);
  if (className) e.className = className;
  if (text !== undefined) e.textContent = text;
  return e;
}

function button(text, onclick, className) {
  const b = el("button", className, text);
  b.type = "button";
  b.onclick = onclick;
  return b;
}

function cell(tr, content, className) {
  const td = document.createElement("td");
  if (content instanceof Node) td.appendChild(content); else td.textContent = content;
  if (className) td.className = className;
  tr.appendChild(td);
  return td;
}

function flapName(f) {
  const l = flapLabels[f];
  return l === undefined ? String(f) : (l === " " ? "blank" : l);
}

function fillFlapSelect(sel) {
  const v = sel.value;
  sel.replaceChildren(...flapLabels.map((l, i) => {
    const o = el("option", "", i + " · " + flapName(i));
    o.value = i;
    return o;
  }));
  sel.value = v !== "" && Number(v) < flapLabels.length ? v : (sel.dataset.default || "0");
}

async function loadFlaps() {
  flapLabels = (await api("GET", "/api/flaps")).flaps;
  for (const sel of document.querySelectorAll("select.flapSelect")) fillFlapSelect(sel);
}

function ago(s) {
  if (s < 2) return "now";
  if (s < 120) return s + " s ago";
  return formatUptime(s) + " ago";
}

// Settings sent to a module (zeroOffset, rpm, drive) until the module reports
// them, so its row shows the new value meanwhile instead of the old one.
const sent = new Map();  // chip ID + " " + field -> { value, at }
const SENT_MS = 8000;    // a module that hasn't reported the value by then didn't take it
const SETTING_NAMES = { zeroOffset: "zero offset", rpm: "speed", drive: "drive" };

// The value to show: the one sent (pending) or the one the module reports.
function setting(m, field) {
  const key = m.chipId + " " + field;
  const s = sent.get(key);
  if (s && m[field] === s.value) sent.delete(key);
  else if (s && Date.now() - s.at > SENT_MS) {
    sent.delete(key);
    setMsg($("modulesMsg"), m.chipId + " didn't take the change: its " + SETTING_NAMES[field] + " is still " + m[field] + ".", false);
  }
  const p = sent.get(key);
  return p ? { value: p.value, pending: true } : { value: m[field], pending: false };
}

// Shows a setting's value in an input or select, in italics while it's pending.
function showSetting(input, m, field) {
  const v = setting(m, field);
  input.value = v.value ?? "";
  input.classList.toggle("pending", v.pending);
  input.title = v.pending ? "Sent, waiting for the module to confirm" : "";
}

// Sends a change of settings to one module; reports on msgEl.
async function moduleChange(m, change, msgEl, text) {
  const now = Date.now();
  for (const [field, value] of Object.entries(change)) sent.set(m.chipId + " " + field, { value, at: now });
  try {
    await api("PATCH", "/api/modules/" + m.chipId, change);
    setMsg(msgEl, text, true);
  } catch (e) {
    for (const field of Object.keys(change)) sent.delete(m.chipId + " " + field);
    setMsg(msgEl, e.message, false);
  }
  // The master reads the module 0.2 s after the change
  setTimeout(poll, 500);
}

function moduleRow(m, width, twice) {
  const tr = document.createElement("tr");
  const classes = [];
  if (m.missing) classes.push("missing");
  if (m.testFlap !== null) classes.push("testing");
  tr.className = classes.join(" ");
  const notes = [];
  if (m.position === null) notes.push("no position");
  else if (m.position >= width) notes.push("outside the width");
  if (twice) notes.push("position twice");
  if (m.sameFirmware === false) notes.push("other firmware " + m.build);
  const master = m.role === "master";
  const off = m.missing || m.zeroOffset === null;  // can't change its settings now

  cell(tr, m.position === null ? "–" : m.position);
  cell(tr, m.chipId);
  cell(tr, master ? "master" : m.address);
  // While it downloads its new firmware, a module doesn't answer
  const upd = lastStatus && lastStatus.update;
  const updating = m.updating || (upd && upd.running && upd.modules.some((u) => u.chipId === m.chipId && u.result === "running"));
  const state = cell(tr, updating ? "updating its firmware" + (notes.length ? " · " + notes.join(", ") : "")
    : (m.missing ? "doesn't answer" : m.state) + (notes.length ? " · " + notes.join(", ") : ""));
  if (!updating && (m.missing || m.state === "stalled" || twice || m.sameFirmware === false)) state.className = "warn";
  let flap = m.flap === null ? "–" : m.flap + " “" + m.flapLabel + "”";
  if (m.testFlap !== null) flap += " · test";
  cell(tr, flap);
  cell(tr, m.magnet ? "yes" : "–", m.magnet ? "ok" : "");

  const zero = el("input", "num");
  zero.type = "number";
  zero.min = 0;
  zero.max = 4095;
  showSetting(zero, m, "zeroOffset");
  zero.disabled = off;
  zero.onchange = async () => {
    zero.blur();
    await moduleChange(m, { zeroOffset: Number(zero.value) }, $("modulesMsg"),
      "Zero offset of " + m.chipId + ": " + zero.value + " steps.");
  };
  cell(tr, zero);

  const drive = el("select", "small");
  for (const v of ["wave", "full"]) {
    const o = el("option", "", v);
    o.value = v;
    drive.appendChild(o);
  }
  if (m.drive === null) drive.appendChild(el("option", "", "–"));
  showSetting(drive, m, "drive");
  if (m.drive === null) drive.value = "–";
  drive.disabled = off;
  drive.onchange = async () => {
    drive.blur();
    await moduleChange(m, { drive: drive.value }, $("modulesMsg"), "Drive of " + m.chipId + ": " + drive.value + ".");
  };
  cell(tr, drive);

  const rpm = el("input", "num small");
  rpm.type = "number";
  rpm.min = 1;
  rpm.max = 30;
  showSetting(rpm, m, "rpm");
  rpm.disabled = off;
  rpm.onchange = async () => {
    rpm.blur();
    await moduleChange(m, { rpm: Number(rpm.value) }, $("modulesMsg"), "Speed of " + m.chipId + ": " + rpm.value + " rpm.");
  };
  cell(tr, rpm);

  cell(tr, m.stalls, m.stalls ? "warn" : "");
  cell(tr, master ? "–" : m.badFrames, !master && m.badFrames ? "warn" : "");
  cell(tr, master ? "–" : m.missedPolls, !master && m.missedPolls ? "warn" : "");
  cell(tr, master ? "–" : ago(m.lastSeenSeconds), m.missing ? "warn" : "");
  let running = formatUptime(m.uptimeMinutes * 60);
  if (m.restarts) running += " · " + m.restarts + (m.restarts === 1 ? " restart" : " restarts");
  cell(tr, running, m.restarts ? "warn" : "");

  const actions = el("div", "rowactions");
  const ident = button("Identify", async () => {
    try {
      await api("POST", "/api/modules/" + m.chipId + "/identify");
      setMsg($("modulesMsg"), m.chipId + " shows “?” for 10 seconds (“!” if it showed “?”).", true);
    } catch (e) {
      setMsg($("modulesMsg"), e.message, false);
    }
    poll();
  });
  ident.disabled = m.missing;
  const open = openTools.has(m.chipId);
  const tools = button(open ? "Close" : "Tools", () => {
    if (openTools.has(m.chipId)) openTools.delete(m.chipId); else openTools.add(m.chipId);
    if (lastStatus) renderModules(lastStatus.modules, lastStatus.display.width, true);
  });
  actions.append(ident, tools);
  cell(tr, actions);
  return tr;
}

// The tools for one module, in a row under it. Made once per module and kept.
function makeTools(chip) {
  const tr = el("tr", "tools");
  const td = el("td");
  td.colSpan = COLUMNS;
  tr.appendChild(td);
  let current = null;  // the module, as last polled
  const msg = el("p", "msg");
  const say = (text, ok) => setMsg(msg, text, ok);

  // Test flap
  const flapSel = el("select", "flapSelect");
  flapSel.dataset.default = "1";
  fillFlapSelect(flapSel);
  flapSel.onchange = () => flapSel.blur();  // a focused field holds back the table's updates
  const testFlap = () => Number(flapSel.value);
  const show = button("Show", async () => {
    try {
      await api("POST", "/api/modules/" + chip + "/test", { flap: testFlap() });
      say("Shows “" + flapName(testFlap()) + "” for 10 minutes, or until End test.", true);
    } catch (e) {
      say(e.message, false);
    }
    poll();
  });

  // Zero offset in steps
  const zeroNow = el("b", "", "–");
  const facts = el("span", "muted");  // steps per turn, firmware
  const halfFlap = () => Math.round(((current && current.stepsPerRev) || 2048) / 45 / 2);
  // Starts from the offset sent last (see setting()), so quick clicks add up.
  async function changeZero(delta) {
    if (!current || current.zeroOffset === null) return;
    const steps = Math.max(0, Math.min(4095, setting(current, "zeroOffset").value + delta));
    const key = chip + " zeroOffset";
    sent.set(key, { value: steps, at: Date.now() });
    zeroNow.textContent = steps;
    zeroNow.className = "pending";
    try {
      await api("PATCH", "/api/modules/" + chip, { zeroOffset: steps });
      await api("POST", "/api/modules/" + chip + "/test", { flap: testFlap(), blankSeconds: 6 });
      say("Zero offset " + steps + " steps: the blank flap for 6 seconds, then “" + flapName(testFlap()) + "”.", true);
    } catch (e) {
      if (sent.get(key) && sent.get(key).value === steps) sent.delete(key);
      say(e.message, false);
    }
    setTimeout(poll, 500);
  }
  const zeroButtons = [
    button("−½ flap", () => changeZero(-halfFlap())),
    button("−1", () => changeZero(-1)),
    zeroNow,
    button("+1", () => changeZero(1)),
    button("+½ flap", () => changeZero(halfFlap())),
  ];

  // Jog
  const jogSteps = el("input", "num");
  jogSteps.type = "number";
  jogSteps.min = 1;
  jogSteps.max = 2000;
  jogSteps.value = 20;
  const action = (label, path, body, done) => button(label, async () => {
    try {
      await api("POST", "/api/modules/" + chip + path, body ? body() : undefined);
      say(done(), true);
    } catch (e) {
      say(e.message, false);
    }
    poll();
  });
  const jog = action("Jog", "/jog", () => ({ steps: Number(jogSteps.value) }), () => "Turned " + jogSteps.value + " steps.");
  const zeroHere = action("Zero here", "/zero-here", null, () => "The flap shown now is the blank one; zero offset saved.");
  const calibrate = action("Calibrate", "/calibrate", null, () => "Looks for its magnet.");
  const restart = button("Restart module", async () => {
    if (!confirm("Restart module " + chip + "?")) return;
    try {
      await api("POST", "/api/modules/" + chip + "/reboot");
      say("Restarting.", true);
    } catch (e) {
      say(e.message, false);
    }
  });

  const line = (label, ...items) => {
    const d = el("div", "toolline");
    d.append(el("span", "label", label), ...items);
    return d;
  };
  td.append(
    line("Test flap", flapSel, show),
    line("Zero offset", ...zeroButtons,
      el("span", "muted", "after each change: the blank flap, then the test flap")),
    line("Jog", jogSteps, el("span", "", "steps"), jog, zeroHere,
      el("span", "muted", "from scratch: zero offset 0, show flap 0, jog until the blank flap is fully shown, then Zero here")),
    line("", calibrate, restart, facts),
    msg,
  );

  return {
    tr,
    update(m) {
      current = m;
      const zero = setting(m, "zeroOffset");
      zeroNow.textContent = zero.value ?? "–";
      zeroNow.className = zero.pending ? "pending" : "";
      facts.textContent = m.stepsPerRev === null ? "settings not read yet"
        : m.stepsPerRev + " steps per turn · firmware " + m.build + (m.sameFirmware ? " (same as the master)" : " (other than the master)");
      for (const b of td.querySelectorAll("button")) b.disabled = m.missing;
      for (const b of zeroButtons) if (b.tagName === "BUTTON") b.disabled = m.missing || m.zeroOffset === null;
    },
  };
}

function toolsRow(m) {
  let t = toolsRows.get(m.chipId);
  if (!t) {
    t = makeTools(m.chipId);
    toolsRows.set(m.chipId, t);
  }
  t.update(m);
  return t.tr;
}

function gapRow(position) {
  const tr = document.createElement("tr");
  cell(tr, position);
  const td = cell(tr, "no module", "gap warn");
  td.colSpan = COLUMNS - 1;
  return tr;
}

// Every place of the row, then the modules without one (or outside the width).
function renderModules(modules, width, force) {
  const tbody = $("modules");
  const focused = document.activeElement;
  if (!force && tbody.contains(focused) && focused.tagName !== "BUTTON") return;  // don't disturb an edit
  const rows = [];
  const add = (m, twice) => {
    rows.push(moduleRow(m, width, twice));
    if (openTools.has(m.chipId)) rows.push(toolsRow(m));
  };
  for (let p = 0; p < width; p++) {
    const here = modules.filter((m) => m.position === p);
    const twice = here.filter((m) => !m.missing).length > 1;
    if (!here.length) rows.push(gapRow(p));
    for (const m of here) add(m, twice);
  }
  for (const m of modules) {
    if (m.position === null || m.position >= width) add(m, false);
  }
  tbody.replaceChildren(...rows);
}

// ---- Tests ----

function renderTest(t) {
  $("testBanner").hidden = !t;
  if (!t) return;
  const parts = [];
  if (t.row === "flaps") parts.push("every flap one by one, now " + t.flap + " “" + t.flapLabel + "”");
  if (t.row === "same") parts.push("every module shows “" + t.flapLabel + "”");
  if (t.row === "positions") parts.push("every module shows the last digit of its position");
  for (const m of t.modules) {
    parts.push(m.chipId + " shows " + (m.blankNow ? "the blank flap, then " : "") + "“" + m.flapLabel + "”");
  }
  $("testText").textContent = "Test: " + parts.join(" · ") + " · " + formatSeconds(t.secondsLeft) + " left";
}

// ---- Firmware update of the modules ----

const UPDATE_TEXT = {
  waiting: "waiting",
  running: "updating…",
  updated: "updated",
  "old firmware": "too old to update itself: flash it once over USB",
  "no wifi": "couldn't join the master's update WiFi",
  failed: "failed",
  "no answer": "doesn't answer",
  stopped: "stopped",
};
let updateClosed = false;  // the banner of a finished update was closed

function renderUpdate(u) {
  if (u && u.running) updateClosed = false;
  $("updateBanner").hidden = !u || updateClosed;
  if (!u) return;
  const done = u.modules.filter((m) => !["waiting", "running"].includes(m.result)).length;
  const head = u.running
    ? "Updating the modules to build " + u.build + ": " + done + " of " + u.modules.length + " done · "
    : "Update to build " + u.build + " finished · ";
  $("updateText").textContent = head + u.modules.map((m) => m.chipId + " " + UPDATE_TEXT[m.result]).join(" · ");
  $("updateStop").hidden = !u.running;
  $("updateClose").hidden = u.running;
}

$("updateModules").onclick = async () => {
  const other = lastStatus ? lastStatus.modules.filter((m) => m.sameFirmware === false && !m.missing).length : 0;
  if (!other) {
    setMsg($("modulesMsg"), "Every module that answers runs the master's firmware already.", true);
    return;
  }
  if (!confirm("Give the master's firmware to " + other + (other === 1 ? " module" : " modules") +
      " over WiFi? One after the other, about half a minute each; meanwhile that module's flap stays where it is.")) return;
  try {
    await api("POST", "/api/modules/update");
    setMsg($("modulesMsg"), "", true);
  } catch (e) {
    setMsg($("modulesMsg"), e.message, false);
  }
  poll();
};

$("updateStop").onclick = async () => {
  try {
    await api("POST", "/api/modules/update/stop");
  } catch (e) {
    setMsg($("modulesMsg"), e.message, false);
  }
  poll();
};

$("updateClose").onclick = () => {
  updateClosed = true;
  $("updateBanner").hidden = true;
};

$("testStop").onclick = async () => {
  try {
    await api("POST", "/api/test/stop");
    setMsg($("modulesMsg"), "Test ended.", true);
  } catch (e) {
    setMsg($("modulesMsg"), e.message, false);
  }
  poll();
};

for (const b of document.querySelectorAll("[data-test]")) {
  b.onclick = async () => {
    const pattern = b.dataset.test;
    const body = { pattern };
    if (pattern === "flaps") body.seconds = Number($("stepSeconds").value) || 2;
    if (pattern === "same") body.flap = Number($("sameFlap").value);
    try {
      await api("POST", "/api/test", body);
      setMsg($("modulesMsg"), "Test started.", true);
    } catch (e) {
      setMsg($("modulesMsg"), e.message, false);
    }
    poll();
  };
}

// ---- Log ----

let logCount = -1;  // the master's count of log lines, when last loaded

async function loadLog() {
  const r = await api("GET", "/api/log");
  logCount = r.count;
  $("log").replaceChildren(...r.events.reverse().map((e) => {
    const tr = document.createElement("tr");
    const t = cell(tr, e.time ? e.time.slice(11) : formatSeconds(e.uptime) + " after start", "muted");
    if (e.time) t.title = e.time;
    cell(tr, e.text, /stalled|rejected|restarted|doesn't answer|two modules|two placed|refused/.test(e.text) ? "warn" : "");
    return tr;
  }));
  if (!r.events.length) {
    const tr = document.createElement("tr");
    cell(tr, "No messages yet.", "muted");
    $("log").replaceChildren(tr);
  }
}

$("logClear").onclick = async () => {
  try {
    await api("POST", "/api/log/clear");
    await loadLog();
  } catch (e) {
    setMsg($("modulesMsg"), e.message, false);
  }
};

$("scan").onclick = async () => {
  setMsg($("modulesMsg"), "Looking for modules…", true);
  try {
    const r = await api("POST", "/api/modules/scan");
    let text = r.found + (r.found === 1 ? " module" : " modules") + " on the bus.";
    if (r.moved) text += " Moved modules away from shared addresses.";
    const ok = !r.unresolved.length;
    if (!ok) text += " Still mixed replies at " + r.unresolved.join(", ") + ": check the cables.";
    setMsg($("modulesMsg"), text, ok);
    poll();
  } catch (e) {
    setMsg($("modulesMsg"), e.message, false);
  }
};

$("calibrateAll").onclick = async () => {
  try {
    await api("POST", "/api/calibrate");
    setMsg($("modulesMsg"), "All modules look for their magnet.", true);
  } catch (e) {
    setMsg($("modulesMsg"), e.message, false);
  }
};

async function setAllRpm() {
  const rpm = Number($("allRpm").value);
  if (!(rpm >= 1 && rpm <= 30)) {
    setMsg($("modulesMsg"), "The speed must be 1–30 rpm.", false);
    return;
  }
  try {
    const r = await api("PATCH", "/api/modules", { rpm });
    const now = Date.now();
    for (const chip of r.changed) sent.set(chip + " rpm", { value: rpm, at: now });
    let text = "Speed " + rpm + " rpm on " + r.changed.length + (r.changed.length === 1 ? " module." : " modules.");
    if (r.failed.length) text += " Didn't take it: " + r.failed.join(", ") + ".";
    setMsg($("modulesMsg"), text, !r.failed.length);
  } catch (e) {
    setMsg($("modulesMsg"), e.message, false);
  }
  // The master reads the modules from 0.2 s after the change, one by one
  poll();
  setTimeout(poll, 800);
}
$("setAllRpm").onclick = setAllRpm;
$("allRpm").onkeydown = (e) => {
  if (e.key === "Enter") setAllRpm();
};

// ---- Order wizard ----

function showOrder(o) {
  $("orderPanel").hidden = !o.active;
  $("orderLetters").replaceChildren(...o.letters.map((l) => {
    const li = document.createElement("li");
    li.appendChild(flapRow(l.letter));
    const t = document.createElement("span");
    t.textContent = l.role + " " + l.chipId;
    if (!l.shown) {
      t.textContent += " – can't show it (calibrate it, or type -)";
      t.className = "bad";
    }
    li.appendChild(t);
    return li;
  }));
}

let orderLoading = false;
function syncOrderPanel(active) {
  const shown = !$("orderPanel").hidden;
  if (active === shown || orderLoading) return;
  if (!active) {
    $("orderPanel").hidden = true;
    return;
  }
  orderLoading = true;  // opened elsewhere (console, other browser)
  api("GET", "/api/order").then(showOrder).catch(() => {}).finally(() => { orderLoading = false; });
}

$("orderStart").onclick = async () => {
  setMsg($("modulesMsg"), "Looking for modules…", true);
  try {
    showOrder(await api("POST", "/api/order/start"));
    setMsg($("modulesMsg"), "", true);
    setMsg($("orderMsg"), "", true);
    $("order").value = "";
    $("order").focus();
  } catch (e) {
    setMsg($("modulesMsg"), e.message, false);
  }
};

$("orderForm").onsubmit = async (ev) => {
  ev.preventDefault();
  setMsg($("orderMsg"), "Saving…", true);
  try {
    await api("POST", "/api/order", { order: $("order").value });
    $("orderPanel").hidden = true;
    setMsg($("modulesMsg"), "Order saved.", true);
    loadSettings().catch(() => {});  // the width follows the order
    poll();
  } catch (e) {
    const o = await api("GET", "/api/order").catch(() => null);
    if (o && !o.active) {  // saved in part: the wizard is closed
      $("orderPanel").hidden = true;
      setMsg($("modulesMsg"), e.message, false);
    } else {
      setMsg($("orderMsg"), e.message, false);
    }
    poll();
  }
};

$("orderCancel").onclick = async () => {
  await api("POST", "/api/order/cancel").catch(() => {});
  $("orderPanel").hidden = true;
  setMsg($("modulesMsg"), "Order not changed.", true);
};

function formatUptime(s) {
  const d = Math.floor(s / 86400), h = Math.floor(s / 3600) % 24, m = Math.floor(s / 60) % 60;
  return (d ? d + " d " : "") + (d || h ? h + " h " : "") + m + " min";
}

function formatSeconds(s) {
  return s < 120 ? s + " s" : formatUptime(s);
}

async function poll() {
  try {
    renderStatus(await api("GET", "/api/status"));
  } catch (e) {
    // While a module downloads the firmware, the master answers "busy: ...".
    const busy = String(e.message).startsWith("busy");
    $("conn").textContent = busy ? "a module downloads the firmware" : "no connection";
    $("conn").className = busy ? "pill" : "pill bad";
  }
}

// ---- Show text / clock ----

function request() {
  const r = { align, seconds: Number($("seconds").value) || 0 };
  if (mode === "clock") r.format = $("format").value; else r.text = $("text").value;
  return r;
}

let previewTimer = null;
function schedulePreview() {
  clearTimeout(previewTimer);
  previewTimer = setTimeout(preview, 250);
}

async function preview() {
  const r = request();
  if (mode === "text" && !r.text) {
    $("preview").replaceChildren();
    return;
  }
  try {
    const p = await api("POST", "/api/preview" + (mode === "clock" ? "?kind=clock" : ""), r);
    $("preview").replaceChildren(...p.pages.map((t) => flapRow(t)));
  } catch (e) {
    $("preview").textContent = e.message;
  }
}

$("showForm").onsubmit = async (ev) => {
  ev.preventDefault();
  try {
    await api("POST", mode === "clock" ? "/api/clock" : "/api/display", request());
    setMsg($("showMsg"), "Shown.", true);
    poll();
  } catch (e) {
    setMsg($("showMsg"), e.message, false);
  }
};

$("clear").onclick = async () => {
  try {
    await api("POST", "/api/clear");
    setMsg($("showMsg"), "Cleared.", true);
    poll();
  } catch (e) {
    setMsg($("showMsg"), e.message, false);
  }
};

for (const b of document.querySelectorAll("#align button")) {
  b.onclick = () => {
    align = b.dataset.v;
    for (const o of document.querySelectorAll("#align button")) o.classList.toggle("on", o === b);
    schedulePreview();
  };
}

for (const t of document.querySelectorAll(".tab")) {
  t.onclick = () => {
    mode = t.dataset.tab;
    for (const o of document.querySelectorAll(".tab")) o.classList.toggle("active", o === t);
    for (const p of document.querySelectorAll("[data-panel]")) p.hidden = p.dataset.panel !== mode;
    schedulePreview();
  };
}

for (const id of ["text", "format"]) $(id).addEventListener("input", schedulePreview);
$("text").addEventListener("keydown", (ev) => {
  if (ev.key === "Enter" && !ev.shiftKey) {
    ev.preventDefault();
    $("showForm").requestSubmit();
  }
});

// ---- Settings ----

async function loadSettings() {
  const s = await api("GET", "/api/settings");
  const f = $("settingsForm");
  for (const k of ["name", "width", "flapSet", "pageSeconds", "timezone", "ntpServer"]) f.elements[k].value = s[k];
  settingsLoaded = true;
}

$("settingsForm").onsubmit = async (ev) => {
  ev.preventDefault();
  const f = ev.target;
  const body = {
    name: f.elements.name.value,
    width: Number(f.elements.width.value),
    flapSet: f.elements.flapSet.value,
    pageSeconds: Number(f.elements.pageSeconds.value),
    timezone: f.elements.timezone.value,
    ntpServer: f.elements.ntpServer.value,
  };
  try {
    await api("PATCH", "/api/settings", body);
    setMsg($("settingsMsg"), "Saved.", true);
    loadFlaps().catch(() => {});  // the flap set may have changed
    poll();
    schedulePreview();
  } catch (e) {
    setMsg($("settingsMsg"), e.message, false);
  }
};

// ---- System ----

$("reboot").onclick = async () => {
  if (!confirm("Restart the display?")) return;
  await api("POST", "/api/reboot").catch(() => {});
  setMsg($("systemMsg"), "Restarting… this page reconnects by itself.", true);
};

$("wifiReset").onclick = async () => {
  if (!confirm("Forget the WiFi? The display then opens its setup network, and you have to set up the WiFi again.")) return;
  await api("POST", "/api/wifi/reset").catch(() => {});
  setMsg($("systemMsg"), "WiFi forgotten, restarting into the setup network.", true);
};

$("consoleForm").onsubmit = async (ev) => {
  ev.preventDefault();
  const cmd = $("command").value.trim();
  if (!cmd) return;
  try {
    const res = await fetch("/api/console", { method: "POST", headers: { "Content-Type": "text/plain" }, body: cmd });
    $("consoleOut").textContent = "> " + cmd + "\n" + (await res.text()) + "\n" + $("consoleOut").textContent;
  } catch (e) {
    $("consoleOut").textContent = "> " + cmd + "\n" + e.message + "\n" + $("consoleOut").textContent;
  }
  $("command").value = "";
};

// ---- Start ----

poll();
loadSettings().catch(() => {});
loadFlaps().catch(() => {});
setInterval(() => {
  if (document.hidden) return;
  poll();
  if (!settingsLoaded) loadSettings().catch(() => {});
  if (!flapLabels.length) loadFlaps().catch(() => {});
}, 2000);
