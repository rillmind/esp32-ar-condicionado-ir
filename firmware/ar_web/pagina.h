#pragma once
// Pagina servida em "/". Tudo embutido: o celular na rede do ESP fica sem internet.

const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="pt-BR">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Ar-condicionado</title>
<style>
:root {
  --bg: #f3f5f8; --card: #ffffff; --text: #17202a; --muted: #5f6b7a;
  --line: #d9dee5; --accent: #1769e0; --on: #12805c; --off: #8a94a3; --error: #c0392b;
}
@media (prefers-color-scheme: dark) {
  :root {
    --bg: #11151b; --card: #1b212a; --text: #e8edf3; --muted: #9aa6b5;
    --line: #2c3541; --accent: #5b9bff; --on: #2fbf8a; --off: #5d6876; --error: #ff7b6b;
  }
}
* { box-sizing: border-box; }
body {
  margin: 0; background: var(--bg); color: var(--text);
  font: 16px/1.4 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
}
main { max-width: 440px; margin: 0 auto; padding: 20px 16px 40px; }
h1 { font-size: 1.25rem; margin: 0 0 16px; }
.card {
  background: var(--card); border: 1px solid var(--line); border-radius: 16px;
  padding: 20px; margin-bottom: 16px;
}
.power {
  display: block; width: 100%; padding: 18px; border: 0; border-radius: 12px;
  font-size: 1.2rem; font-weight: 600; color: #fff; background: var(--off); cursor: pointer;
}
.power.on { background: var(--on); }
.temp { display: flex; align-items: center; justify-content: space-between; margin-top: 20px; }
.temp button {
  width: 64px; height: 64px; border-radius: 50%; border: 1px solid var(--line);
  background: var(--bg); color: var(--text); font-size: 2rem; cursor: pointer;
}
.value { font-size: 3.2rem; font-weight: 600; font-variant-numeric: tabular-nums; }
.value small { font-size: 1.4rem; color: var(--muted); }
.status { margin-top: 14px; color: var(--muted); font-size: .9rem; text-align: center; min-height: 1.3em; }
.status.error { color: var(--error); }
details summary { cursor: pointer; font-weight: 600; }
label { display: block; margin: 14px 0 4px; font-size: .9rem; color: var(--muted); }
select, input {
  width: 100%; padding: 10px; border-radius: 8px; border: 1px solid var(--line);
  background: var(--bg); color: var(--text); font-size: 1rem;
}
.save {
  margin-top: 12px; padding: 10px 16px; border: 0; border-radius: 8px;
  background: var(--accent); color: #fff; font-size: 1rem; cursor: pointer;
}
.info { font-size: .85rem; color: var(--muted); margin-top: 8px; word-break: break-word; }
button:disabled { opacity: .6; }
h2 { font-size: 1rem; margin: 0 0 8px; }
.save.found { background: var(--on); margin-left: 8px; }
.scanNow { margin-top: 10px; font-weight: 600; min-height: 1.4em; }
.chips { display: flex; gap: 6px; flex-wrap: wrap; }
.chip {
  flex: 1 1 auto; padding: 9px 8px; border-radius: 8px; border: 1px solid var(--line);
  background: var(--bg); color: var(--text); font-size: .95rem; cursor: pointer;
}
.chip.sel { background: var(--accent); border-color: var(--accent); color: #fff; }
</style>
</head>
<body>
<main>
  <h1>Ar-condicionado</h1>

  <section class="card">
    <button id="power" class="power">…</button>
    <div class="temp">
      <button id="down" aria-label="Diminuir temperatura">−</button>
      <div class="value"><span id="temp">--</span><small> °C</small></div>
      <button id="up" aria-label="Aumentar temperatura">+</button>
    </div>
    <label>Modo</label>
    <div class="chips" id="modes"></div>
    <label>Ventilador</label>
    <div class="chips" id="fans"></div>
    <label>Aletas</label>
    <div class="chips" id="swings"></div>
    <label>Desligar automaticamente</label>
    <div class="chips" id="timers"></div>
    <div id="timerInfo" class="info"></div>
    <div id="status" class="status"></div>
  </section>

  <section class="card">
    <h2>Descobrir o protocolo</h2>
    <div class="info">Deixe o ar <b>desligado</b> e o LED apontado para o painel dele, a menos de 1 m.
      O ESP tenta "ligar" com um protocolo a cada 5 s. Quando o ar apitar ou ligar,
      toque em <b>Funcionou!</b> na hora.</div>
    <button id="scan" class="save">Procurar protocolo</button><button id="found" class="save found" hidden>Funcionou!</button>
    <div id="scanNow" class="scanNow"></div>
  </section>

  <section class="card">
    <details>
      <summary>Configurações</summary>

      <label for="protocol">Protocolo do ar</label>
      <select id="protocol"></select>
      <div class="info">Se o ar não responder, troque o protocolo e tente ligar de novo.</div>

      <label for="pin">Pino do LED IR</label>
      <select id="pin"></select>
      <div id="pinInfo" class="info"></div>
      <button id="saveConfig" class="save">Salvar</button>

      <label>Auto-teste do LED (precisa do receptor IR no GPIO 14)</label>
      <button id="selfTest" class="save">Testar LED</button>
      <div id="selfTestInfo" class="info"></div>

      <label for="ssid">Wi-Fi de casa (opcional)</label>
      <input id="ssid" placeholder="Nome da rede" autocomplete="off">
      <input id="password" type="password" placeholder="Senha" style="margin-top:8px">
      <button id="saveWifi" class="save">Conectar</button>
      <div id="wifiInfo" class="info"></div>
    </details>
  </section>
</main>

<script>
const PINS = [4, 5, 13, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33];
let state = null;
let editing = false;
const $ = (id) => document.getElementById(id);
for (const id of ["protocol", "pin"]) {
  document.getElementById(id).addEventListener("change", () => { editing = true; });
}

function showStatus(text, isError) {
  $("status").textContent = text;
  $("status").className = "status" + (isError ? " error" : "");
}

async function api(path, data) {
  const options = data ? { method: "POST", body: new URLSearchParams(data) } : {};
  const response = await fetch(path, options);
  const body = await response.json();
  if (!response.ok) throw new Error(body.error || "erro " + response.status);
  return body;
}

// [valor, texto] de cada opcao; o valor e o que a API espera
const MODES = [[1, "Frio"], [0, "Auto"], [3, "Seco"], [4, "Ventilar"], [2, "Quente"]];
const FANS = [[0, "Auto"], [2, "Baixo"], [3, "Médio"], [4, "Alto"]];
const SWINGS = [[0, "Paradas"], [1, "Movendo"]];
const TIMERS = [[30, "30 min"], [60, "1 h"], [120, "2 h"], [240, "4 h"], [0, "Cancelar"]];

function formatLeft(seconds) {
  const h = Math.floor(seconds / 3600), m = Math.floor(seconds % 3600 / 60), sec = seconds % 60;
  return (h ? h + " h " : "") + (h || m ? m + " min " : "") + (h ? "" : sec + " s");
}

function chips(id, options, key) {
  $(id).innerHTML = options.map(([value, text]) =>
    '<button class="chip" data-value="' + value + '">' + text + "</button>").join("");
  for (const button of $(id).children) {
    button.onclick = () => {
      const value = Number(button.dataset.value);
      send({ [key]: value }, (state.power ? "" : "Guardado (envia ao ligar): ") + button.textContent);
    };
  }
}

function markChips(id, value) {
  for (const button of $(id).children)
    button.classList.toggle("sel", Number(button.dataset.value) === value);
}

function render(s) {
  state = s;
  markChips("modes", s.mode);
  markChips("fans", s.fan);
  markChips("swings", s.swing ? 1 : 0);
  $("timerInfo").textContent = s.offTimerLeft
    ? "Desliga em " + formatLeft(s.offTimerLeft) : "Sem timer";
  $("power").textContent = s.power ? "Ligado — toque para desligar" : "Desligado — toque para ligar";
  $("power").classList.toggle("on", s.power);
  $("temp").textContent = s.temperature;
  $("down").disabled = s.temperature <= s.minTemp;
  $("up").disabled = s.temperature >= s.maxTemp;
  if (!editing) {  // nao sobrescreve o que a pessoa esta escolhendo
    $("protocol").value = s.protocol;
    $("pin").value = s.irPinSetting;
  }
  $("pinInfo").textContent = "Usando GPIO " + s.irPin +
    (s.irPinSetting < 0 ? " (detectado" + (s.detectedPins ? ": " + s.detectedPins : ": nenhum, padrão") + ")" : "");
  $("wifiInfo").textContent = s.wifiConnected
    ? "Conectado em " + s.wifiSsid + ": http://" + s.stationIp + " ou http://arcondicionado.local"
    : s.wifiSsid ? "Tentando conectar em " + s.wifiSsid + "…" : "Rede do ESP: " + s.apSsid + " (http://192.168.4.1)";
  if (!$("ssid").value) $("ssid").value = s.wifiSsid;
  $("scan").textContent = s.scanning ? "Parar" : "Procurar protocolo";
  $("found").hidden = !s.scanning;
  $("scanNow").textContent = s.scanning
    ? (s.scanPos ? "Testando " + s.scanPos + " de " + s.scanTotal + ": " + s.scanName : "Começando…")
    : "Protocolo atual: " + s.protocolName;
}

async function send(data, message) {
  for (const id of ["power", "up", "down"]) $(id).disabled = true;
  try {
    render(await api("/api/ar", data));
    showStatus(message + " · enviado: " + state.lastCommand, false);
  } catch (error) {
    showStatus("Falhou: " + error.message, true);
  } finally {
    $("power").disabled = false;
    if (state) render(state);
  }
}

$("power").onclick = () =>
  send({ power: state.power ? 0 : 1 }, state.power ? "Desligando" : "Ligando");

function changeTemp(delta) {
  const temperature = state.temperature + delta;
  if (temperature < state.minTemp || temperature > state.maxTemp) return;
  send({ temperature }, state.power ? "Temperatura " + temperature + " °C" : "Guardado " + temperature + " °C (envia ao ligar)");
}
$("down").onclick = () => changeTemp(-1);
$("up").onclick = () => changeTemp(1);

async function scan(acao, message) {
  try {
    render(await api("/api/procurar", { acao }));
    showStatus(message, false);
  } catch (error) { showStatus("Falhou: " + error.message, true); }
}
$("scan").onclick = () => state.scanning ? scan("parar", "Busca parada") : scan("iniciar", "Procurando…");
$("found").onclick = () => scan("funcionou", "Protocolo salvo. Teste Ligar/Desligar para confirmar.");

$("selfTest").onclick = async () => {
  $("selfTestInfo").textContent = "Testando…";
  try { $("selfTestInfo").textContent = (await api("/api/autoteste", {})).result; }
  catch (error) { $("selfTestInfo").textContent = "Falhou: " + error.message; }
};

$("saveConfig").onclick = async () => {
  try {
    editing = false;
    render(await api("/api/config", { protocol: $("protocol").value, irPin: $("pin").value }));
    showStatus("Configuração salva", false);
  } catch (error) { showStatus("Falhou: " + error.message, true); }
};

$("saveWifi").onclick = async () => {
  try {
    render(await api("/api/wifi", { ssid: $("ssid").value.trim(), password: $("password").value }));
    $("password").value = "";
    showStatus("Conectando ao Wi-Fi…", false);
  } catch (error) { showStatus("Falhou: " + error.message, true); }
};

async function start() {
  chips("modes", MODES, "mode");
  chips("fans", FANS, "fan");
  chips("swings", SWINGS, "swing");
  $("timers").innerHTML = TIMERS.map(([minutes, text]) =>
    '<button class="chip" data-value="' + minutes + '">' + text + "</button>").join("");
  for (const button of $("timers").children) {
    button.onclick = async () => {
      try {
        render(await api("/api/timer", { minutos: button.dataset.value }));
        showStatus(button.dataset.value === "0" ? "Timer cancelado" : "Timer: " + button.textContent, false);
      } catch (error) { showStatus("Falhou: " + error.message, true); }
    };
  }
  $("pin").innerHTML = '<option value="-1">Automático</option>' +
    PINS.map((p) => '<option value="' + p + '">GPIO ' + p + "</option>").join("");
  try {
    const protocols = await api("/api/protocolos");
    $("protocol").innerHTML = protocols
      .map((p) => '<option value="' + p.id + '">' + p.name + "</option>").join("");
    render(await api("/api/estado"));
  } catch (error) {
    showStatus("Sem conexão com o ESP32", true);
  }
}
start();
setInterval(() => api("/api/estado").then(render).catch(() => {}), 1000);
</script>
</body>
</html>
)HTML";
