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

  const rows = s.modules.map((m) => {
    const tr = document.createElement("tr");
    const cells = [m.position, m.role, m.chipId, m.state,
      m.flap === null ? "–" : m.flap + " “" + m.flapLabel + "”",
      m.stepsPerRev, m.zeroOffset, m.stalls];
    for (const c of cells) {
      const td = document.createElement("td");
      td.textContent = c;
      tr.appendChild(td);
    }
    const td = document.createElement("td");
    const b = document.createElement("button");
    b.textContent = "Calibrate";
    b.onclick = () => api("POST", "/api/modules/" + m.position + "/calibrate").catch((e) => alert(e.message));
    td.appendChild(b);
    tr.appendChild(td);
    return tr;
  });
  $("modules").replaceChildren(...rows);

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
