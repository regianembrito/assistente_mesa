// =====================================================================
//  voz.h - comandos de voz OFFLINE (ESP-SR da Espressif, roda na placa)
//
//  Como funciona:
//   1) A placa fica ouvindo a palavra de ativação "Hi ESP" o tempo todo.
//   2) Ouviu? Toca um "pi-pi", o LED fica verde e aparece "Ouvindo...".
//   3) Você tem ~6 s para dizer um comando (em INGLÊS) da lista abaixo.
//   4) Entendeu? Executa e mostra "Entendi: ..." na tela.
//
//  O reconhecimento roda em tarefas próprias; aqui só ANOTAMOS o que foi
//  ouvido. Quem executa é o programa principal (função atenderVoz no .ino).
//
//  IMPORTANTE na IDE: Partition Scheme = "ESP SR 16M (3MB APP/6MB SPIFFS/3.9MB MODEL)"
//  (o arquivo partitions.csv desta pasta aumenta o espaço do programa para 6 MB)
// =====================================================================
#pragma once
#include <ESP_SR.h>
#include "som.h"     // usa o mesmo "i2s" do som (o microfone chega pelo mesmo chip)

// Os comandos que o assistente entende
enum ComandoVoz { VOZ_INICIAR, VOZ_PAUSAR, VOZ_PULAR,
                  VOZ_TAREFAS, VOZ_AGENDA, VOZ_INICIO, VOZ_POMODORO, VOZ_CLIMA };

const char *NOMES_VOZ[] = { "Iniciar Pomodoro", "Pausar Pomodoro", "Pular fase",
                            "Abrir Tarefas", "Abrir Agenda", "Início", "Abrir Pomodoro",
                            "Abrir o tempo" };

// Frases em inglês (o reconhecedor só entende inglês). Vários jeitos de dizer cada um.
static const sr_cmd_t FRASES_VOZ[] = {
  {VOZ_INICIAR,  "start timer"},
  {VOZ_INICIAR,  "start focus"},
  {VOZ_PAUSAR,   "pause timer"},
  {VOZ_PAUSAR,   "stop timer"},
  {VOZ_PULAR,    "skip"},
  {VOZ_PULAR,    "next phase"},
  {VOZ_TAREFAS,  "show tasks"},
  {VOZ_AGENDA,   "show calendar"},
  {VOZ_INICIO,   "go home"},
  {VOZ_POMODORO, "show timer"},
  {VOZ_CLIMA,    "show weather"},
};

// Anotações para o programa principal ("volatile": mudam em outra tarefa)
volatile bool vozOuvindo  = false;    // ouviu "Hi ESP" e está esperando o comando
volatile int  vozComando  = -1;       // comando ouvido e ainda não executado (-1 = nenhum)
volatile bool vozMudou    = false;    // algo mudou: redesenhar a tela
bool vozOk = false;

// O reconhecedor chama isto sempre que quer mais áudio: lemos do I2S
// (o canal esquerdo é o microfone; o reconhecedor ignora o direito)
esp_err_t encherAudioVoz(void *, void *saida, size_t tamanho, size_t *lidos, uint32_t) {
  i2s.setTimeout(1000);
  *lidos = i2s.readBytes((char *)saida, tamanho);
  return *lidos ? ESP_OK : ESP_FAIL;
}

void aoOuvirVoz(void *, sr_event_t evento, int id, int frase) {
  switch (evento) {
    case SR_EVENT_WAKEWORD:
      sr_set_mode(SR_MODE_COMMAND);       // agora escuta o comando
      vozOuvindo = true;
      Serial.println("Voz: ouvi \"Hi ESP\"");
      somOuvindo();
      break;
    case SR_EVENT_COMMAND:
      sr_set_mode(SR_MODE_WAKEWORD);      // volta a esperar o "Hi ESP"
      vozOuvindo = false;
      vozComando = id;
      break;
    case SR_EVENT_TIMEOUT:
      sr_set_mode(SR_MODE_WAKEWORD);
      vozOuvindo = false;
      Serial.println("Voz: nao entendi o comando");
      somNaoEntendi();
      break;
    default: break;
  }
  vozMudou = true;
}

void iniciarVoz() {
  if (!codecOk) { Serial.println("Voz: sem codec, voz desligada"); return; }
  // "MN" = canal esquerdo é o Microfone; o direito Não é usado
  vozOk = sr_start(encherAudioVoz, nullptr, SR_CHANNELS_STEREO, SR_MODE_WAKEWORD, "MN",
                   FRASES_VOZ, sizeof(FRASES_VOZ) / sizeof(sr_cmd_t), aoOuvirVoz, nullptr) == ESP_OK;
  Serial.println(vozOk ? "Voz: pronta (diga \"Hi ESP\")"
                       : "Voz: FALHOU (Partition Scheme e' o \"ESP SR 16M\"?)");
}

