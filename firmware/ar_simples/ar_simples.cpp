/* Controle do ar-condicionado pelo celular (versao para apresentacao)
 *
 * Como usar:
 *   1. Ligar o ESP32.
 *   2. No celular, entrar na rede Wi-Fi "ArCondicionado" (senha "arcondicionado").
 *   3. Abrir http://192.168.4.1 no navegador.
 *
 * Como funciona:
 *   O ESP32 cria uma rede Wi-Fi e mostra uma pagina com botoes. Cada botao abre
 *   um endereco (/ligar, /mais, /modo?v=1...). O ESP32 atualiza as variaveis e
 *   manda o comando pelo LED infravermelho, igual a um controle remoto.
 *   Cada fabricante usa um "protocolo" (a lingua do controle). Se o ar nao
 *   responder, a busca por grupos descobre qual e.
 */
#include <Arduino.h>
#include <IRac.h>
#include <IRremoteESP8266.h>
#include <IRutils.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <vector>

// [A] Pinos
const uint8_t PINO_LED_IR = 4;     // LED infravermelho (direto com resistor, ou pelo transistor)
const uint8_t PINO_LED_AVISO = 18; // LED comum: pisca quando a busca acha o protocolo

// [C] Variaveis
const char *NOME_REDE = "ArCondicionado";
const char *SENHA_REDE = "arcondicionado"; // minimo de 8 caracteres
const int TEMP_MIN = 16;
const int TEMP_MAX = 30;

bool ligado = false;  // o ESP32 nao sabe o estado real do ar: comeca desligado
int temperatura = 24; // graus C
int modo = 1;         // 0 auto, 1 frio, 3 seco, 4 ventilar (valores da biblioteca)
int ventilador = 0;   // 0 auto, 2 baixo, 3 medio, 4 alto
bool aletas = false;  // aletas movendo ou paradas
int protocolo = decode_type_t::COOLIX; // o Carrier testado usa COOLIX
unsigned long desligarEm = 0;          // sleep timer: hora (millis) de desligar; 0 = sem timer
std::vector<int> conhecidos;           // protocolos que ja funcionaram (salvos no ESP32)

// Busca por grupos: manda metade dos candidatos e pergunta se o ar apitou.
// Apitou: o certo esta nessa metade. Nao apitou: esta na outra. Repete ate sobrar um.
enum EstadoBusca { PARADA, ENVIANDO, PERGUNTANDO };
EstadoBusca busca = PARADA;
std::vector<int> protocolos; // todos os protocolos de ar que a biblioteca sabe montar
int inicio = 0, fim = 0;     // candidatos: protocolos[inicio] ate protocolos[fim - 1]
int meio = 0;                // o grupo testado vai de inicio ate meio - 1
int proximo = 0;             // proximo protocolo do grupo a ser enviado
String avisoBusca;           // resultado da ultima busca, mostrado na pagina
unsigned long ultimoEnvio = 0;
const unsigned long INTERVALO_BUSCA = 1000; // 1 s entre protocolos (ms)

IRac ar(PINO_LED_IR);   // monta o comando de qualquer protocolo suportado
WebServer servidor(80); // servidor web na porta 80
Preferences memoria;    // guarda o protocolo mesmo desligando o ESP32

String nome(int p) { return typeToString((decode_type_t)p); }

// ---- Protocolos conhecidos: ficam salvos como texto, ex.: "15,20,46" ----
bool conhece(int p) {
  for (int c : conhecidos) {
    if (c == p) return true;
  }
  return false;
}

void salvarConhecidos() {
  String texto;
  for (int c : conhecidos) {
    texto += String(c) + ",";
  }
  memoria.putString("conhecidos", texto);
}

void carregarConhecidos() {
  // Primeira vez: a lista comeca so com o COOLIX (testado no Carrier) e ele vira o atual
  if (!memoria.isKey("conhecidos")) {
    protocolo = decode_type_t::COOLIX;
    memoria.putInt("protocolo", protocolo);
    memoria.putString("conhecidos", String(protocolo) + ",");
  }
  String texto = memoria.getString("conhecidos");
  int inicioNumero = 0;
  for (int i = 0; i < (int)texto.length(); i++) {
    if (texto[i] == ',') { // cada virgula fecha um numero
      int p = texto.substring(inicioNumero, i).toInt();
      if (IRac::isProtocolSupported((decode_type_t)p) && !conhece(p)) conhecidos.push_back(p);
      inicioNumero = i + 1;
    }
  }
}

// Usa um protocolo e guarda que ele funciona
void usarProtocolo(int p) {
  protocolo = p;
  memoria.putInt("protocolo", protocolo);
  if (!conhece(p)) { // [E] so adiciona se ainda nao estiver na lista
    conhecidos.push_back(p);
    salvarConhecidos();
  }
}

// [F] Atuador: monta o comando e manda pelo LED IR
void enviarComando(int qualProtocolo, bool ligar, bool mudouAletas = false) {
  stdAc::state_t comando;
  IRac::initState(&comando);
  comando.protocol = (decode_type_t)qualProtocolo;
  comando.power = ligar;
  comando.mode = (stdAc::opmode_t)modo;
  comando.degrees = temperatura;
  comando.fanspeed = (stdAc::fanspeed_t)ventilador;
  comando.swingv = aletas ? stdAc::swingv_t::kAuto : stdAc::swingv_t::kOff;
  // [E] No COOLIX as aletas sao um botao de alternar: so manda quando o botao foi tocado
  if (qualProtocolo == decode_type_t::COOLIX) {
    comando.swingv = mudouAletas ? stdAc::swingv_t::kAuto : stdAc::swingv_t::kOff;
  }
  ar.sendAc(comando, nullptr);
  Serial.printf("Enviado: %s, %d C, %s\n", ligar ? "ligar" : "desligar", temperatura,
                nome(qualProtocolo).c_str());
}

// Manda o estado atual, mas so com o ar ligado (mandar com ele desligado o ligaria)
void atualizarAr(bool mudouAletas = false) {
  if (ligado) { // [E]
    enviarComando(protocolo, true, mudouAletas);
  }
}

// Botao da pagina: um link que fica verde quando e a opcao atual
String botao(String endereco, String texto, bool atual = false) {
  return "<a href='" + endereco + "'" + (atual ? " class='atual'" : "") + ">" + texto + "</a>";
}

void mostrarPagina() {
  String p = "<!doctype html><html><head><meta charset='utf-8'>"
             "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  if (busca == ENVIANDO) {
    p += "<meta http-equiv='refresh' content='1'>"; // atualiza sozinha enquanto envia
  }
  p += "<title>Ar-condicionado</title><style>"
       "body{font-family:sans-serif;text-align:center;margin:30px 10px}"
       "a{display:inline-block;margin:5px;padding:12px 16px;border-radius:10px;"
       "background:#1769e0;color:#fff;font-size:18px;text-decoration:none}"
       "a.atual{background:#12805c}</style></head><body><h1>Ar-condicionado</h1>";

  p += "<p style='font-size:22px'>Estado: <b>" + String(ligado ? "Ligado" : "Desligado") + "</b></p>";
  p += "<p style='font-size:48px;margin:10px'>" + String(temperatura) + " &deg;C</p>";
  p += botao("/ligar", "Ligar", ligado) + botao("/desligar", "Desligar", !ligado) + "<br>";
  p += botao("/menos", "&minus;") + botao("/mais", "+");

  p += "<h3>Modo</h3>" + botao("/modo?v=1", "Frio", modo == 1) + botao("/modo?v=4", "Ventilar", modo == 4) +
       botao("/modo?v=3", "Seco", modo == 3) + botao("/modo?v=0", "Auto", modo == 0);
  p += "<h3>Ventilador</h3>" + botao("/ventilador?v=0", "Auto", ventilador == 0) +
       botao("/ventilador?v=2", "Baixo", ventilador == 2) +
       botao("/ventilador?v=3", "M&eacute;dio", ventilador == 3) +
       botao("/ventilador?v=4", "Alto", ventilador == 4);
  p += "<h3>Aletas</h3>" + botao("/aletas?v=0", "Paradas", !aletas) + botao("/aletas?v=1", "Movendo", aletas);

  p += "<h3>Desligar em</h3>" + botao("/timer?min=30", "30 min") + botao("/timer?min=60", "1 h") +
       botao("/timer?min=120", "2 h") + botao("/timer?min=0", "Cancelar");
  if (desligarEm) {
    p += "<p>Desliga em " + String((desligarEm - millis()) / 60000 + 1) + " min</p>";
  }

  p += "<h3>Protocolo: " + nome(protocolo) + "</h3><p>J&aacute; funcionaram:</p>";
  for (int c : conhecidos) {
    p += botao("/usar?p=" + String(c), nome(c), c == protocolo);
  }
  if (conhece(protocolo)) {
    p += "<br>" + botao("/esquecer", "Esquecer " + nome(protocolo));
  }
  if (busca == PARADA) {
    p += "<p>" + avisoBusca + " Deixe o ar desligado e o LED perto dele.</p>" +
         botao("/procurar", "Procurar protocolo");
  } else if (busca == ENVIANDO) {
    p += "<p>Enviando grupo: " + String(proximo - inicio) + " de " + String(meio - inicio) +
         " protocolos. Preste aten&ccedil;&atilde;o no ar...</p>" +
         botao("/apitouagora", "Apitou! Parar aqui", true) + botao("/parar", "Cancelar");
  } else {
    p += "<p>Restam " + String(fim - inicio) + " candidatos. O ar apitou?</p>" +
         botao("/apitou?v=1", "Apitou", true) + botao("/apitou?v=0", "N&atilde;o apitou") +
         botao("/parar", "Cancelar");
  }
  p += "</body></html>";
  servidor.send(200, "text/html", p);
}

// Depois de cada botao, volta para a pagina principal
void voltar() {
  servidor.sendHeader("Location", "/");
  servidor.send(303);
}

// Le o numero que veio no endereco (ex.: /modo?v=3) e confere se e um dos permitidos
bool lerValor(const char *campo, std::vector<int> permitidos, int &valor) {
  int lido = servidor.arg(campo).toInt();
  for (int p : permitidos) {
    if (lido == p) { // [E]
      valor = lido;
      return true;
    }
  }
  return false;
}

// Comeca um grupo com a primeira metade dos candidatos
void testarMetade() {
  meio = inicio + (fim - inicio + 1) / 2;
  proximo = inicio;
  ultimoEnvio = 0;
  busca = ENVIANDO;
}

// Sobrou um protocolo e o ar apitou com ele: usa, guarda na lista e pisca o LED de aviso
void achou() {
  usarProtocolo(protocolos[inicio]);
  busca = PARADA;
  ligado = true;
  avisoBusca = "Achou: " + nome(protocolo) + ".";
  for (int i = 0; i < 5; i++) { // [F] pisca o LED de aviso 5 vezes
    digitalWrite(PINO_LED_AVISO, HIGH);
    delay(200);
    digitalWrite(PINO_LED_AVISO, LOW);
    delay(200);
  }
  Serial.printf("Protocolo encontrado: %s\n", nome(protocolo).c_str());
}

// O ar apitou no meio do grupo: o certo esta entre os que ja foram enviados
void apitouAgora() {
  if (busca == ENVIANDO && proximo > inicio) { // [E] precisa ter enviado algum
    fim = proximo; // candidatos: do inicio do grupo ate o ultimo enviado
    if (fim - inicio == 1) {
      achou(); // so um foi enviado: foi ele
    } else {
      testarMetade(); // continua dividindo so esse pedaco
    }
  }
  voltar();
}

// O ar apitou (ou nao) depois do grupo: fica com a metade certa
void responder() {
  if (busca != PERGUNTANDO) {
    return voltar();
  }
  bool apitou = servidor.arg("v") == "1";
  if (apitou) {
    fim = meio; // [E] o certo esta no grupo que acabou de ser enviado
  } else {
    inicio = meio; // esta na outra metade
  }
  // So conta como achado se o ar apitou com um protocolo sozinho no grupo.
  // Se sobrou um por eliminacao, ele ainda e testado sozinho na proxima rodada.
  if (apitou && fim - inicio == 1) {
    achou();
  } else if (fim - inicio < 1) {
    busca = PARADA; // o ultimo candidato tambem nao apitou
    avisoBusca = "Nenhum protocolo fez o ar apitar.";
  } else {
    testarMetade();
  }
  voltar();
}

// [D] Leitura: cada endereco aberto pela pagina chama uma destas funcoes
void configurarRotas() {
  servidor.on("/", mostrarPagina);
  servidor.on("/ligar", [] { ligado = true; enviarComando(protocolo, true); voltar(); });
  servidor.on("/desligar", [] { ligado = false; enviarComando(protocolo, false); voltar(); });
  servidor.on("/mais", [] {
    if (temperatura < TEMP_MAX) { temperatura++; atualizarAr(); } // [E] limite
    voltar();
  });
  servidor.on("/menos", [] {
    if (temperatura > TEMP_MIN) { temperatura--; atualizarAr(); }
    voltar();
  });
  servidor.on("/modo", [] {
    if (lerValor("v", {0, 1, 3, 4}, modo)) atualizarAr();
    voltar();
  });
  servidor.on("/ventilador", [] {
    if (lerValor("v", {0, 2, 3, 4}, ventilador)) atualizarAr();
    voltar();
  });
  servidor.on("/aletas", [] {
    int v = 0;
    if (lerValor("v", {0, 1}, v) && aletas != (v == 1)) { // so se mudou
      aletas = v == 1;
      atualizarAr(true);
    }
    voltar();
  });
  servidor.on("/timer", [] {
    int minutos = 0;
    if (lerValor("min", {0, 30, 60, 120}, minutos)) {
      desligarEm = minutos ? millis() + minutos * 60000UL : 0;
    }
    voltar();
  });
  servidor.on("/procurar", [] {
    inicio = 0;
    fim = protocolos.size();
    testarMetade();
    voltar();
  });
  servidor.on("/apitou", responder);
  servidor.on("/apitouagora", apitouAgora);
  servidor.on("/usar", [] {
    int p = servidor.arg("p").toInt();
    if (conhece(p)) usarProtocolo(p); // [E] so aceita um da lista
    voltar();
  });
  servidor.on("/esquecer", [] { // tira o protocolo atual da lista
    for (int i = 0; i < (int)conhecidos.size(); i++) {
      if (conhecidos[i] == protocolo) conhecidos.erase(conhecidos.begin() + i);
    }
    salvarConhecidos();
    voltar();
  });
  servidor.on("/parar", [] { busca = PARADA; voltar(); });
}

// Enviando um grupo: a cada 1 s manda "ligar" com o proximo protocolo
void continuarBusca() {
  if (busca != ENVIANDO || millis() - ultimoEnvio < INTERVALO_BUSCA) { // [E]
    return;
  }
  if (proximo >= meio) {
    busca = PERGUNTANDO; // terminou o grupo: espera a resposta na pagina
    return;
  }
  ultimoEnvio = millis();
  enviarComando(protocolos[proximo], true);
  proximo++;
}

// Sleep timer: chegou a hora, desliga o ar
void verificarTimer() {
  if (desligarEm && (long)(millis() - desligarEm) >= 0) { // [E]
    desligarEm = 0;
    ligado = false;
    enviarComando(protocolo, false);
  }
}

// [B] Inicializacao
void setup() {
  Serial.begin(115200);
  pinMode(PINO_LED_AVISO, OUTPUT);

  memoria.begin("ar", false);
  protocolo = memoria.getInt("protocolo", decode_type_t::COOLIX);
  carregarConhecidos();

  for (int p = 1; p <= kLastDecodeType; p++) { // lista os protocolos de ar suportados
    if (IRac::isProtocolSupported((decode_type_t)p)) {
      protocolos.push_back(p);
    }
  }

  WiFi.softAP(NOME_REDE, SENHA_REDE); // o ESP32 cria a propria rede Wi-Fi
  Serial.print("Rede criada. Abra http://");
  Serial.println(WiFi.softAPIP()); // 192.168.4.1
  Serial.println("Protocolo atual: " + nome(protocolo));
  Serial.print("Protocolos conhecidos:");
  for (int c : conhecidos) Serial.print(" " + nome(c));
  Serial.println();

  configurarRotas();
  servidor.begin();
}

void loop() {
  servidor.handleClient(); // atende quem abrir a pagina
  continuarBusca();        // durante a busca, envia o proximo protocolo do grupo
  verificarTimer();        // desliga quando o sleep timer acabar
}
