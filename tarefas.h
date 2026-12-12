// =====================================================================
//  tarefas.h - lista de tarefas
//
//  - As tarefas ficam guardadas na memória permanente da placa
//    (não somem quando desliga).
//  - A placa cria uma página na sua rede Wi-Fi: abra no navegador do
//    celular o endereço que aparece na tela de Tarefas
//    (ex.: http://192.168.12.16) para adicionar e apagar tarefas.
//  - Na tela de toque, tocar numa tarefa marca/desmarca como feita.
//
//  Obs.: a página só funciona dentro da sua rede de casa e não tem senha.
// =====================================================================
#pragma once
#include <Preferences.h>   // memória permanente (não apaga ao desligar)
#include <WebServer.h>     // servidor de páginas web
#include <ESPmDNS.h>       // nome "assistente.local" na rede
#include <ArduinoJson.h>

#define MAX_TAREFAS 8      // cabem 8 linhas na tela
#define TAM_TEXTO   64     // em bytes (letras com acento ocupam 2)
#define MAX_LETRAS  40     // limite na página do celular

struct Tarefa {
  char texto[TAM_TEXTO];
  bool feita;
};

Tarefa tarefas[MAX_TAREFAS];
int  qtdTarefas = 0;
volatile bool tarefasMudaram = true;   // avisa a tela para redesenhar

Preferences memoria;
WebServer servidor(80);    // porta 80 = a porta padrão das páginas web

// ---------------------------------------------------------------------
// Copia um texto cortando no tamanho máximo SEM partir uma letra acentuada
// ao meio (em UTF-8, "ç" ocupa 2 bytes; cortar no meio estraga a letra).
// ---------------------------------------------------------------------
void copiarTexto(char *destino, const char *origem, size_t tamanho) {
  strlcpy(destino, origem, tamanho);
  size_t n = strlen(destino);
  if (n == 0) return;
  size_t i = n - 1;
  while (i > 0 && ((uint8_t)destino[i] & 0xC0) == 0x80) i--;   // início da última letra
  uint8_t primeiro = destino[i];
  size_t bytesDaLetra = primeiro < 0x80 ? 1 : (primeiro & 0xE0) == 0xC0 ? 2 :
                        (primeiro & 0xF0) == 0xE0 ? 3 : 4;
  if (n - i < bytesDaLetra) destino[i] = '\0';                 // letra incompleta: tira
}

// ---------- Guardar e carregar (formato JSON dentro da memória) ----------
void salvarTarefas() {
  JsonDocument doc;
  JsonArray lista = doc.to<JsonArray>();
  for (int i = 0; i < qtdTarefas; i++) {
    JsonObject t = lista.add<JsonObject>();
    t["t"] = tarefas[i].texto;
    t["f"] = tarefas[i].feita;
  }
  String texto;
  serializeJson(doc, texto);
  memoria.putString("lista", texto);
  tarefasMudaram = true;
}

void carregarTarefas() {
  String texto = memoria.getString("lista", "[]");
  JsonDocument doc;
  if (deserializeJson(doc, texto)) return;      // dados estranhos: começa vazio
  qtdTarefas = 0;
  for (JsonObject t : doc.as<JsonArray>()) {
    if (qtdTarefas >= MAX_TAREFAS) break;
    copiarTexto(tarefas[qtdTarefas].texto, t["t"] | "", TAM_TEXTO);
    tarefas[qtdTarefas].feita = t["f"] | false;
    qtdTarefas++;
  }
  Serial.printf("Tarefas: %d carregadas da memoria\n", qtdTarefas);
}

// ---------- Mexer na lista ----------
bool adicionarTarefa(String texto) {
  texto.trim();
  if (texto.length() == 0 || qtdTarefas >= MAX_TAREFAS) return false;
  copiarTexto(tarefas[qtdTarefas].texto, texto.c_str(), TAM_TEXTO);
  tarefas[qtdTarefas].feita = false;
  qtdTarefas++;
  salvarTarefas();
  return true;
}

void alternarTarefa(int i) {
  if (i < 0 || i >= qtdTarefas) return;
  tarefas[i].feita = !tarefas[i].feita;
  salvarTarefas();
}

void apagarTarefa(int i) {
  if (i < 0 || i >= qtdTarefas) return;
  for (int k = i; k < qtdTarefas - 1; k++) tarefas[k] = tarefas[k + 1];  // puxa as de baixo
  qtdTarefas--;
  salvarTarefas();
}

void limparFeitas() {
  int novo = 0;
  for (int i = 0; i < qtdTarefas; i++)
    if (!tarefas[i].feita) tarefas[novo++] = tarefas[i];
  qtdTarefas = novo;
  salvarTarefas();
}

int tarefasPendentes() {
  int n = 0;
  for (int i = 0; i < qtdTarefas; i++) if (!tarefas[i].feita) n++;
  return n;
}

// =====================================================================
//  PÁGINA WEB (para o celular)
// =====================================================================

// Troca caracteres especiais para o texto não "quebrar" a página
String escaparHtml(const char *s) {
  String r;
  for (; *s; s++) {
    if (*s == '&') r += "&amp;";
    else if (*s == '<') r += "&lt;";
    else if (*s == '>') r += "&gt;";
    else if (*s == '"') r += "&quot;";
    else r += *s;
  }
  return r;
}

// Um botão que manda um pedido para a placa (ex.: marcar a tarefa 2)
String botaoForm(const char *acao, int i, const char *classe, const char *rotulo) {
  String h = "<form method='post' action='";
  h += acao;
  h += "'><input type='hidden' name='i' value='";
  h += i;
  h += "'><button class='";
  h += classe;
  h += "'>";
  h += rotulo;
  h += "</button></form>";
  return h;
}

void paginaPrincipal() {
  String h;
  h.reserve(4000);
  h += F("<!DOCTYPE html><html lang='pt-BR'><head><meta charset='utf-8'>"
         "<meta name='viewport' content='width=device-width,initial-scale=1'>"
         "<title>Tarefas</title><style>"
         "body{font-family:system-ui,sans-serif;background:#10141c;color:#eee;margin:0;padding:16px;max-width:520px;margin:auto}"
         "h1{font-size:1.5em;margin:8px 0 16px}"
         ".nova{display:flex;gap:8px;margin-bottom:16px}"
         ".nova input{flex:1;font-size:1.1em;padding:12px;border-radius:10px;border:1px solid #445;background:#1c2230;color:#eee}"
         "button{font-size:1.1em;border:0;border-radius:10px;padding:12px 16px;cursor:pointer}"
         ".add{background:#2e7d32;color:#fff}"
         "ul{list-style:none;padding:0;margin:0}"
         "li{display:flex;align-items:center;gap:10px;background:#1c2230;border-radius:12px;padding:8px;margin-bottom:8px}"
         "li span{flex:1;font-size:1.1em;word-break:break-word}"
         "li.feita span{text-decoration:line-through;color:#778}"
         "form{margin:0}"
         ".check{background:#2a3242;color:#9c9;width:48px;height:48px;padding:0;font-size:1.4em}"
         "li.feita .check{background:#2e7d32;color:#fff}"
         ".apagar{background:transparent;color:#c66;width:44px;height:48px;padding:0;font-size:1.3em}"
         ".limpar{background:#3a3f4b;color:#ddd;width:100%;margin-top:8px}"
         ".vazio,.dica{color:#889;text-align:center}"
         "</style></head><body><h1>📝 Tarefas</h1>");

  if (qtdTarefas < MAX_TAREFAS) {
    h += F("<form class='nova' method='post' action='/adicionar'>"
           "<input name='texto' maxlength='" ); h += MAX_LETRAS;
    h += F("' placeholder='Nova tarefa' required autocomplete='off'>"
           "<button class='add'>Adicionar</button></form>");
  } else {
    h += F("<p class='dica'>Lista cheia (máximo 8). Conclua ou apague alguma tarefa.</p>");
  }

  if (qtdTarefas == 0) {
    h += F("<p class='vazio'>Nenhuma tarefa ainda 🙂</p>");
  } else {
    h += F("<ul>");
    for (int i = 0; i < qtdTarefas; i++) {
      h += tarefas[i].feita ? F("<li class='feita'>") : F("<li>");
      h += botaoForm("/alternar", i, "check", tarefas[i].feita ? "✔" : "○");
      h += "<span>";
      h += escaparHtml(tarefas[i].texto);
      h += "</span>";
      h += botaoForm("/apagar", i, "apagar", "✕");
      h += F("</li>");
    }
    h += F("</ul>");
    if (qtdTarefas - tarefasPendentes() > 0)
      h += F("<form method='post' action='/limpar'><button class='limpar'>Limpar as feitas</button></form>");
  }
  h += F("<p class='dica'>A lista também aparece na tela do assistente.</p></body></html>");

  servidor.send(200, "text/html; charset=utf-8", h);
}

// Depois de cada ação, manda o navegador de volta para a página da lista
void voltarParaLista() {
  servidor.sendHeader("Location", "/");
  servidor.send(303);
}

void iniciarTarefas() {
  memoria.begin("assistente", false);   // "gaveta" chamada assistente na memória
  carregarTarefas();
}

void iniciarServidor() {
  servidor.on("/", HTTP_GET, paginaPrincipal);
  servidor.on("/adicionar", HTTP_POST, []() {
    adicionarTarefa(servidor.arg("texto"));
    voltarParaLista();
  });
  servidor.on("/alternar", HTTP_POST, []() {
    alternarTarefa(servidor.arg("i").toInt());
    voltarParaLista();
  });
  servidor.on("/apagar", HTTP_POST, []() {
    apagarTarefa(servidor.arg("i").toInt());
    voltarParaLista();
  });
  servidor.on("/limpar", HTTP_POST, []() {
    limparFeitas();
    voltarParaLista();
  });
  servidor.onNotFound(voltarParaLista);
  servidor.begin();

  // Nome amigável na rede: http://assistente.local (funciona no iPhone e no PC;
  // em alguns Android só o número funciona)
  if (MDNS.begin("assistente")) MDNS.addService("http", "tcp", 80);
  Serial.print("Pagina de tarefas: http://");
  Serial.println(WiFi.localIP());
}

// Chame no loop(): atende quem abriu a página
void atenderServidor() {
  servidor.handleClient();
}
