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

function renderStatus(s) {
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
  syncOrderPanel(s.orderWizard);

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

function cell(tr, content, className) {
  const td = document.createElement("td");
  if (content instanceof Node) td.appendChild(content); else td.textContent = content;
  if (className) td.className = className;
  tr.appendChild(td);
  return td;
}

function moduleRow(m, width, twice) {
  const tr = document.createElement("tr");
  if (m.missing) tr.className = "missing";
  const notes = [];
  if (m.position === null) notes.push("no position");
  else if (m.position >= width) notes.push("outside the width");
  if (twice) notes.push("position twice");

  cell(tr, m.position === null ? "–" : m.position);
  cell(tr, m.role);
  cell(tr, m.chipId);
  cell(tr, m.address || "–");
  const state = cell(tr, (m.missing ? "doesn't answer" : m.state) + (notes.length ? " · " + notes.join(", ") : ""));
  if (m.missing || m.state === "stalled" || twice) state.className = "warn";
  cell(tr, m.flap === null ? "–" : m.flap + " “" + m.flapLabel + "”");
  cell(tr, m.stepsPerRev ?? "–");

  const zero = document.createElement("input");
  zero.type = "number";
  zero.min = 0;
  zero.max = 4095;
  zero.value = m.zeroOffset ?? "";
  zero.className = "zero";
  zero.disabled = m.missing || m.zeroOffset === null;
  zero.onchange = async () => {
    try {
      await api("PATCH", "/api/modules/" + m.chipId, { zeroOffset: Number(zero.value) });
      setMsg($("modulesMsg"), "Zero offset of " + m.chipId + ": " + zero.value + " steps.", true);
    } catch (e) {
      setMsg($("modulesMsg"), e.message, false);
    }
    zero.blur();
    poll();
  };
  cell(tr, zero);
  cell(tr, m.stalls);
  if (m.sameFirmware === null) cell(tr, "–");
  else cell(tr, m.sameFirmware ? "same" : m.build + " (other)", m.sameFirmware ? "" : "warn");

  const b = document.createElement("button");
  b.textContent = "Calibrate";
  b.disabled = m.missing;
  b.onclick = () => api("POST", "/api/modules/" + m.chipId + "/calibrate")
    .then(() => setMsg($("modulesMsg"), m.chipId + " looks for its magnet.", true))
    .catch((e) => setMsg($("modulesMsg"), e.message, false));
  cell(tr, b);
  return tr;
}

function gapRow(position) {
  const tr = document.createElement("tr");
  cell(tr, position);
  const td = cell(tr, "no module", "gap warn");
  td.colSpan = 10;
  return tr;
}

// Every place of the row, then the modules without one (or outside the width).
function renderModules(modules, width) {
  const tbody = $("modules");
  if (tbody.contains(document.activeElement)) return;  // don't disturb an edit
  const rows = [];
  for (let p = 0; p < width; p++) {
    const here = modules.filter((m) => m.position === p);
    const twice = here.filter((m) => !m.missing).length > 1;
    if (!here.length) rows.push(gapRow(p));
    for (const m of here) rows.push(moduleRow(m, width, twice));
  }
  for (const m of modules) {
    if (m.position === null || m.position >= width) rows.push(moduleRow(m, width, false));
  }
  tbody.replaceChildren(...rows);
}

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

async function poll() {
  try {
    renderStatus(await api("GET", "/api/status"));
  } catch (e) {
    $("conn").textContent = "no connection";
    $("conn").className = "pill bad";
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
setInterval(() => {
  if (document.hidden) return;
  poll();
  if (!settingsLoaded) loadSettings().catch(() => {});
}, 2000);
