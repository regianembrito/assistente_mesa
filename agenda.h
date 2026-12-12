// =====================================================================
//  agenda.h - compromissos da Agenda do Google
//
//  Como funciona:
//   placa --(internet)--> script no Google (agenda_google.gs)
//         <-- lista dos compromissos de hoje e amanhã, em JSON
//
//  A busca roda numa tarefa separada (núcleo 0), a cada 5 minutos,
//  para não travar a tela. O endereço e a chave ficam no segredos.h.
// =====================================================================
#pragma once
#include <WiFiClientSecure.h>   // conexão https (com cadeado)
#include <HTTPClient.h>
#include <ArduinoJson.h>

#define MAX_EVENTOS       8
#define AGENDA_INTERVALO  (5UL * 60 * 1000)   // busca a cada 5 minutos
#define AGENDA_REPETIR    (60UL * 1000)       // se falhar, tenta em 1 minuto
#define AVISO_MINUTOS     10                  // avisa X minutos antes

struct Evento {
  char   titulo[TAM_TEXTO];
  time_t inicio, fim;       // em segundos desde 1970 (igual ao relógio da placa)
  bool   diaInteiro;
};

// Dados compartilhados entre a tarefa da agenda e a tela.
// A "trava" (mutex) garante que ninguém leia a lista enquanto ela é trocada.
Evento eventos[MAX_EVENTOS];
int    qtdEventos = 0;
bool   agendaOk = false;          // já recebeu a agenda alguma vez?
time_t agendaAtualizadaEm = 0;
volatile bool agendaNova = false; // avisa a tela para redesenhar
SemaphoreHandle_t travaAgenda = nullptr;
TaskHandle_t tarefaAgendaId = nullptr;

bool agendaConfigurada() {
  return strlen(AGENDA_URL) > 10;
}

// Copia a lista para "destino" com segurança; devolve quantos eventos
int copiarEventos(Evento *destino) {
  if (!travaAgenda) return 0;               // agenda ainda não iniciada
  xSemaphoreTake(travaAgenda, portMAX_DELAY);
  int n = qtdEventos;
  memcpy(destino, eventos, sizeof(Evento) * n);
  xSemaphoreGive(travaAgenda);
  return n;
}

// Só uma conexão segura (https) por vez: cada uma gasta ~40 KB da memória interna,
// que é disputada com a voz. Agenda e descanso de tela se revezam por esta "trava".
SemaphoreHandle_t travaHttps = xSemaphoreCreateMutex();

bool buscarAgenda() {
  WiFiClientSecure conexao;
  conexao.setInsecure();   // não confere o certificado do site (mais simples;
                           // a chave secreta continua protegendo a agenda)
  HTTPClient http;
  // O Google responde "vá para outro endereço" (redirecionamento): seguimos
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  String url = String(AGENDA_URL) + "?chave=" + AGENDA_CHAVE;
  if (!http.begin(conexao, url)) return false;
  http.setTimeout(15000);

  int resposta = http.GET();
  if (resposta != 200) {
    Serial.printf("Agenda: erro HTTP %d\n", resposta);
    http.end();
    return false;
  }
  String corpo = http.getString();
  http.end();

  JsonDocument doc;
  if (deserializeJson(doc, corpo)) {
    Serial.println("Agenda: resposta nao e JSON (o script foi publicado como 'Qualquer pessoa'?)");
    return false;
  }
  if (doc["erro"]) {
    Serial.printf("Agenda: o script respondeu '%s' (confira a CHAVE)\n", doc["erro"].as<const char *>());
    return false;
  }

  // Monta a lista nova e troca de uma vez, com a trava fechada
  Evento novos[MAX_EVENTOS];
  int n = 0;
  for (JsonObject ev : doc["eventos"].as<JsonArray>()) {
    if (n >= MAX_EVENTOS) break;
    copiarTexto(novos[n].titulo, ev["titulo"] | "", TAM_TEXTO);
    novos[n].inicio     = ev["inicio"].as<int64_t>();
    novos[n].fim        = ev["fim"].as<int64_t>();
    novos[n].diaInteiro = ev["diaInteiro"] | false;
    n++;
  }
  xSemaphoreTake(travaAgenda, portMAX_DELAY);
  memcpy(eventos, novos, sizeof(Evento) * n);
  qtdEventos = n;
  agendaOk = true;
  agendaAtualizadaEm = time(nullptr);
  xSemaphoreGive(travaAgenda);

  Serial.printf("Agenda: %d compromisso(s) recebido(s)\n", n);
  return true;
}

void tarefaAgenda(void *) {
  for (;;) {
    uint32_t espera = 5000;
    if (agendaConfigurada() && WiFi.status() == WL_CONNECTED) {
      uint32_t t0 = millis();
      xSemaphoreTake(travaHttps, portMAX_DELAY);
      bool deuCerto = buscarAgenda();
      xSemaphoreGive(travaHttps);
      Serial.printf("Agenda: busca levou %lu ms (memoria interna livre %u KB, maior pedaco %u KB)\n", (unsigned long)(millis() - t0),
                    (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024), (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
      agendaNova = true;
      espera = deuCerto ? AGENDA_INTERVALO : AGENDA_REPETIR;
    }
    // Dorme até a próxima busca... ou até alguém pedir "Atualizar agora"
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(espera));
  }
}

// Pede uma busca imediata (botão "Atualizar")
void atualizarAgendaAgora() {
  if (tarefaAgendaId) xTaskNotifyGive(tarefaAgendaId);
}

void iniciarAgenda() {
  travaAgenda = xSemaphoreCreateMutex();
  if (!agendaConfigurada()) {
    Serial.println("Agenda: AGENDA_URL vazio em segredos.h (agenda desligada)");
  }
  // https precisa de mais memória de pilha: 12 KB
  // A pilha fica na PSRAM: a memória interna é disputada pela voz e pelo https
  xTaskCreatePinnedToCoreWithCaps(tarefaAgenda, "agenda", 12288, nullptr, 1, &tarefaAgendaId, 0, MALLOC_CAP_SPIRAM);
}

// ---------------------------------------------------------------------
//  Ajudantes de data
// ---------------------------------------------------------------------

// 0 = hoje, 1 = amanhã, -1 = antes de hoje, 2+ = depois
int diaRelativo(time_t t) {
  time_t agora = time(nullptr);
  struct tm meiaNoite;
  localtime_r(&agora, &meiaNoite);
  meiaNoite.tm_hour = meiaNoite.tm_min = meiaNoite.tm_sec = 0;
  time_t inicioDeHoje = mktime(&meiaNoite);
  if (t < inicioDeHoje) return -1;
  return (t - inicioDeHoje) / 86400;
}

// "14:05"
void formatarHora(time_t t, char *buf) {
  struct tm h;
  localtime_r(&t, &h);
  sprintf(buf, "%02d:%02d", h.tm_hour, h.tm_min);
}

// ---------------------------------------------------------------------
//  Aviso X minutos antes
// ---------------------------------------------------------------------
bool   avisoAtivo = false;
Evento avisoEvento;
uint32_t avisoDesde = 0;
uint32_t jaAvisados[16];          // "identidades" dos eventos já avisados
int      proxAvisado = 0;

uint32_t identidade(const Evento &e) {
  uint32_t h = (uint32_t)e.inicio;
  for (const char *p = e.titulo; *p; p++) h = h * 31 + (uint8_t)*p;
  return h;
}

// Devolve true quando começou um aviso novo (para tocar o som)
bool verificarAvisosAgenda() {
  time_t agora = time(nullptr);
  if (agora < 1700000000) return false;     // relógio ainda não acertado

  // O aviso some sozinho depois de 2 minutos
  if (avisoAtivo && millis() - avisoDesde > 120000) avisoAtivo = false;

  Evento lista[MAX_EVENTOS];
  int n = copiarEventos(lista);
  for (int i = 0; i < n; i++) {
    if (lista[i].diaInteiro) continue;
    long falta = (long)(lista[i].inicio - agora);
    if (falta <= 0 || falta > AVISO_MINUTOS * 60) continue;

    uint32_t id = identidade(lista[i]);
    bool repetido = false;
    for (uint32_t a : jaAvisados) if (a == id) repetido = true;
    if (repetido) continue;

    jaAvisados[proxAvisado] = id;
    proxAvisado = (proxAvisado + 1) % 16;
    avisoEvento = lista[i];
    avisoAtivo = true;
    avisoDesde = millis();
    Serial.printf("Agenda: aviso de '%s'\n", lista[i].titulo);
    return true;
  }
  return false;
}
