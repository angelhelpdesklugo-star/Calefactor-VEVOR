// Interfaz móvil en español para el calefactor VEVOR (web_server de ESPHome).
// Usa /events para recibir estados y la API REST local para enviar órdenes.

const E = {
  power: "switch/Encendido", mode: "select/Modo", level: "number/Nivel",
  temp: "number/Temperatura objetivo", run: "text_sensor/Estado de marcha",
  room: "sensor/Temperatura ambiente", body: "sensor/Temperatura del cuerpo",
  volt: "sensor/Voltaje", errCode: "sensor/Código de error",
  errText: "text_sensor/Descripción del error", ble: "binary_sensor/BLE conectado",
  fresh: "binary_sensor/Telemetría al día", proto: "text_sensor/Protocolo detectado",
  frame: "text_sensor/Última trama recibida", wifi: "sensor/Señal WiFi",
  ip: "text_sensor/Dirección IP",
};

const RUN = {
  "Apagado": ["Apagado", ""],
  "En espera": ["En espera", "Encendido, sin quemar combustible."],
  "Autotest": ["Comprobando", "El calefactor se revisa antes de arrancar."],
  "Ignición": ["Arrancando", "Encendiendo la llama. Tarda unos minutos."],
  "Calentando": ["Calentando", ""],
  "Enfriando": ["Apagándose", "Se está enfriando. No le cortes la corriente."],
  "Standby": ["En reposo", "Arrancará de nuevo cuando haga falta."],
  "Ventilación": ["Ventilando", "Solo mueve aire."],
  "Sin conexión": ["Sin conexión", "No se llega al calefactor por Bluetooth."],
};

const state = {};
let online = false;

const css = `
:root{color-scheme:light dark;--bg:#f2f3f5;--card:#fff;--fg:#15171a;--mut:#50565e;--line:#c9ced6;--ac:#0b5cad;--bad:#a61b1b;--ok:#146c2e}
@media(prefers-color-scheme:dark){:root{--bg:#101214;--card:#1b1e22;--fg:#f2f4f7;--mut:#b6bdc7;--line:#3a4048;--ac:#6cb4ff;--bad:#ff8a80;--ok:#74d68a}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:18px/1.4 system-ui,sans-serif}
main{max-width:480px;margin:auto;padding:12px}
h1{font-size:1.2rem;margin:4px 0 8px}h2{font-size:1rem;margin:0 0 8px;color:var(--mut)}
.card{background:var(--card);border-radius:14px;padding:14px;margin-bottom:12px}
#status{font-size:2rem;font-weight:700}
.mut{color:var(--mut)}
.alert{border:2px solid var(--bad);color:var(--bad);font-weight:600}
.row{display:flex;gap:10px}.row>*{flex:1}
button{min-height:56px;border:2px solid var(--line);border-radius:12px;background:var(--card);color:var(--fg);font:600 1.1rem system-ui,sans-serif;touch-action:manipulation}
button:focus-visible{outline:4px solid var(--ac);outline-offset:2px}
button[aria-pressed=true]{border-color:var(--ac);background:var(--ac);color:var(--card)}
button:disabled{opacity:.4}
.big{min-height:72px;font-size:1.3rem}
.step{display:flex;align-items:center;gap:10px}
.step button{width:80px;font-size:2rem}
.step output{flex:1;text-align:center;font-size:2rem;font-weight:700}
.grid{display:grid;grid-template-columns:1fr 1fr 1fr;gap:8px;text-align:center}
.grid b{display:block;font-size:1.4rem}
ul{list-style:none;margin:0;padding:0}li{padding:8px 0;border-top:1px solid var(--line)}
li time{color:var(--mut);margin-right:8px}
summary{min-height:44px;cursor:pointer}
pre{white-space:pre-wrap;word-break:break-all;font-size:.8rem}
#toast{position:sticky;bottom:8px;background:var(--fg);color:var(--bg);border-radius:12px;padding:12px;text-align:center}
[hidden]{display:none!important}
`;

const html = `
<main>
  <h1 id="title">Calefactor</h1>
  <section class="card" aria-live="polite">
    <div id="status">Conectando…</div>
    <div id="detail" class="mut"></div>
    <div id="link" class="mut"></div>
  </section>
  <section id="error" class="card alert" role="alert" hidden></section>
  <section class="card grid">
    <div><b id="room">—</b>Ambiente</div>
    <div><b id="body">—</b>Carcasa</div>
    <div><b id="volt">—</b>Batería</div>
  </section>
  <section class="card row">
    <button class="big" id="on">Encender</button>
    <button class="big" id="off">Apagar</button>
  </section>
  <section class="card">
    <h2>Modo</h2>
    <div class="row">
      <button id="mLevel">Potencia</button>
      <button id="mTemp">Termostato</button>
    </div>
  </section>
  <section class="card" id="levelBox">
    <h2>Potencia (1 a 10)</h2>
    <div class="step">
      <button id="lDown" aria-label="Bajar potencia">−</button><output id="level">—</output><button id="lUp" aria-label="Subir potencia">+</button>
    </div>
  </section>
  <section class="card" id="tempBox">
    <h2>Temperatura deseada</h2>
    <div class="step">
      <button id="tDown" aria-label="Bajar temperatura">−</button><output id="temp">—</output><button id="tUp" aria-label="Subir temperatura">+</button>
    </div>
  </section>
  <section class="card">
    <h2>Actividad reciente</h2>
    <ul id="log"></ul>
  </section>
  <details class="card"><summary>Datos técnicos</summary><pre id="tech"></pre></details>
  <div id="toast" role="status" hidden></div>
</main>`;

document.title = "Calefactor";
const meta = document.createElement("meta");
meta.name = "viewport";
meta.content = "width=device-width,initial-scale=1";
document.head.append(meta);
const style = document.createElement("style");
style.textContent = css;
document.head.append(style);
document.documentElement.lang = "es";
document.body.innerHTML = html;
const $ = (id) => document.getElementById(id);

// --- Actividad en lenguaje normal (se guarda en este móvil) ------------------
const KEY = "vevor-actividad";
let log = [];
try { log = JSON.parse(localStorage.getItem(KEY)) || []; } catch (e) {}

function drawLog() {
  $("log").replaceChildren(...log.map(([when, text]) => {
    const li = document.createElement("li");
    const t = document.createElement("time");
    t.textContent = when;
    li.append(t, text);
    return li;
  }));
}

function note(text) {
  if (log[0] && log[0][1] === text) return;
  const when = new Date().toLocaleTimeString("es-ES", { hour: "2-digit", minute: "2-digit" });
  log = [[when, text], ...log].slice(0, 20);
  try { localStorage.setItem(KEY, JSON.stringify(log)); } catch (e) {}
  drawLog();
}

let toastTimer;
function toast(text) {
  $("toast").textContent = text;
  $("toast").hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => ($("toast").hidden = true), 3000);
}

// --- Órdenes ------------------------------------------------------------------
async function send(id, action, params, message) {
  const [domain, name] = id.split("/");
  const query = params ? "?" + new URLSearchParams(params) : "";
  try {
    const res = await fetch(`/${domain}/${encodeURIComponent(name)}/${action}${query}`, { method: "POST" });
    if (!res.ok) throw new Error(res.status);
    toast("Orden enviada");
    note(message);
  } catch (e) {
    toast("No se pudo enviar la orden");
    note("No se pudo enviar: " + message.toLowerCase());
  }
}

$("on").onclick = () => confirm("¿Encender el calefactor?") && send(E.power, "turn_on", null, "Has pedido encender");
$("off").onclick = () => confirm("¿Apagar el calefactor?") && send(E.power, "turn_off", null, "Has pedido apagar");
$("mLevel").onclick = () => send(E.mode, "set", { option: "Nivel" }, "Has elegido modo potencia");
$("mTemp").onclick = () => send(E.mode, "set", { option: "Termostato" }, "Has elegido modo termostato");

// Los botones −/+ esperan a que dejes de pulsar antes de enviar el valor.
const pending = {}, timers = {};
function step(key, delta, min, max, label, unit) {
  const current = pending[key] ?? Number(state[E[key]]?.value);
  if (!Number.isFinite(current)) return toast("Todavía no hay datos");
  pending[key] = Math.min(max, Math.max(min, Math.round(current) + delta));
  render();
  clearTimeout(timers[key]);
  timers[key] = setTimeout(async () => {
    const value = pending[key];
    await send(E[key], "set", { value }, `${label}: ${value}${unit}`);
    setTimeout(() => { delete pending[key]; render(); }, 2000);
  }, 700);
}
$("lDown").onclick = () => step("level", -1, 1, 10, "Potencia pedida", "");
$("lUp").onclick = () => step("level", 1, 1, 10, "Potencia pedida", "");
$("tDown").onclick = () => step("temp", -1, 8, 36, "Temperatura pedida", " °C");
$("tUp").onclick = () => step("temp", 1, 8, 36, "Temperatura pedida", " °C");

// --- Pintado ------------------------------------------------------------------
const val = (key) => state[E[key]]?.value;

function num(key, decimals, unit) {
  const v = Number(val(key));
  return val(key) === undefined || !Number.isFinite(v) ? "—" : v.toFixed(decimals).replace(".", ",") + unit;
}

function render() {
  const linked = online && val("ble") === true;
  const live = linked && val("fresh") === true;
  const run = !online ? ["Sin conexión", "El móvil no llega al equipo. Revisa el WiFi."]
    : !linked ? RUN["Sin conexión"]
    : RUN[val("run")] || ["Esperando datos", ""];
  $("status").textContent = run[0];
  $("detail").textContent = run[1];
  $("link").textContent = linked && !live ? "Los datos pueden estar anticuados." : "";

  const code = Number(val("errCode"));
  $("error").hidden = !(linked && code > 0);
  $("error").textContent = `Avería ${code}: ${val("errText") || ""}. Revisa el calefactor antes de volver a encenderlo.`;

  $("room").textContent = linked ? num("room", 1, "°") : "—";
  // Apagado, el calefactor envía 0 en carcasa y voltaje: no es una medida real.
  $("body").textContent = linked && Number(val("body")) !== 0 ? num("body", 0, "°") : "—";
  $("volt").textContent = linked && Number(val("volt")) !== 0 ? num("volt", 1, " V") : "—";

  for (const id of ["on", "off", "mLevel", "mTemp", "lDown", "lUp", "tDown", "tUp"]) $(id).disabled = !linked;
  const power = state[E.power]?.value;
  $("on").setAttribute("aria-pressed", linked && power === true);
  $("off").setAttribute("aria-pressed", linked && power === false);
  const thermo = val("mode") === "Termostato";
  $("mTemp").setAttribute("aria-pressed", linked && thermo);
  $("mLevel").setAttribute("aria-pressed", linked && val("mode") === "Nivel");
  $("levelBox").hidden = thermo;
  $("tempBox").hidden = !thermo;
  const level = pending.level ?? val("level"), temp = pending.temp ?? val("temp");
  $("level").textContent = linked && level !== undefined && Number.isFinite(Number(level)) ? Math.round(level) : "—";
  $("temp").textContent = linked && temp !== undefined && Number.isFinite(Number(temp)) ? Math.round(temp) + " °C" : "—";

  $("tech").textContent = ["proto", "ip", "wifi", "frame"]
    .map((k) => `${E[k].split("/")[1]}: ${state[E[k]]?.state ?? "—"}`).join("\n");
}

// --- Avisos al cambiar el estado ---------------------------------------------
function changed(key, value) {
  if (key === E.ble) note(value ? "Conectado al calefactor" : "Se perdió la conexión con el calefactor");
  if (key === E.run && RUN[value] && value !== "Sin conexión") note("Estado: " + RUN[value][0].toLowerCase());
  if (key === E.errText && value !== "Sin errores") note("Avería: " + value);
}

const events = new EventSource("/events");
events.onopen = () => { online = true; render(); };
events.onerror = () => { online = false; render(); };
events.addEventListener("ping", (e) => {
  try {
    const title = JSON.parse(e.data).title;
    if (title) document.title = $("title").textContent = title;
  } catch (err) {}
});
events.addEventListener("state", (e) => {
  const data = JSON.parse(e.data);
  const before = state[data.id]?.value;
  state[data.id] = { ...state[data.id], ...data };
  online = true;
  if (data.value !== undefined && data.value !== before) changed(data.id, data.value);
  render();
});

drawLog();
render();
