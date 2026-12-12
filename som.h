// =====================================================================
//  som.h - sons do assistente (alto-falante da placa)
//
//  Como o som sai:
//   ESP32 --(I2S: números digitais do som)--> chip codec ES8311
//         --(sinal analógico)--> amplificador --> alto-falante
//
//  O ESP32 "calcula" a onda do som (uma senoide) e manda 16.000 números
//  por segundo para o codec, que transforma em tensão para o alto-falante.
// =====================================================================
#pragma once
#include <Wire.h>
#include <ESP_I2S.h>

// ---------- Pinos de áudio da placa ----------
#define AUDIO_EN    1   // liga o amplificador: LOW = ligado, HIGH = desligado
#define I2S_MCLK    4   // relógio principal do codec
#define I2S_BCLK    5   // relógio dos bits
#define I2S_DOUT    8   // dados do som: ESP32 -> codec  (o manual chama de "DI": entrada DO CODEC)
#define I2S_LRCK    7   // indica canal esquerdo/direito
#define I2S_DIN     6   // dados do microfone: codec -> ESP32 (o manual chama de "DO")

#define CODEC_END   0x18     // endereço I2C do chip ES8311
// Amostras por segundo. O reconhecimento de voz (voz.h) EXIGE 16000.
// (Efeito colateral: o clique sai ~90 ms depois do toque; a tela continua imediata.)
#define TAXA_AUDIO  16000

// Volume de 0 a 100. Comece baixo: o alto-falante é pequeno!
int volumeSom = 60;
bool somLigado = true;
bool codecOk = false;

I2SClass i2s;

QueueHandle_t filaSom = nullptr;      // fila de pedidos de som

// "anúncios": estas funções estão mais abaixo no arquivo
void tocarNota(float freq, int ms);
void tarefaSom(void *);

// Escreve um valor num "registrador" (uma configuração) do codec
static bool codecEscrever(uint8_t reg, uint8_t valor) {
  Wire.beginTransmission(CODEC_END);
  Wire.write(reg);
  Wire.write(valor);
  return Wire.endTransmission() == 0;
}

// Mostra no Monitor Serial todos os chips encontrados no I2C
void procurarChipsI2C() {
  Serial.print("Chips I2C encontrados:");
  for (uint8_t end = 1; end < 127; end++) {
    Wire.beginTransmission(end);
    if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", end);
  }
  Serial.println();
}

// Configura o codec ES8311 para tocar som (sequência do fabricante)
bool iniciarCodec() {
  // Reset: o chip precisa de um tempinho entre um passo e outro
  if (!codecEscrever(0x00, 0x1F)) return false;
  delay(20);
  codecEscrever(0x00, 0x00);
  delay(20);

  const uint8_t config[][2] = {
    {0x00, 0x80},                              // liga (modo escravo)
    {0x01, 0x3F},                              // liga os relógios internos (MCLK pelo pino)
    {0x02, 0x00}, {0x03, 0x10}, {0x04, 0x10},  // divisores: MCLK = 256 x taxa
    {0x05, 0x00}, {0x06, 0x03}, {0x07, 0x00}, {0x08, 0xFF},
    {0x09, 0x0C}, {0x0A, 0x0C},                // formato I2S, 16 bits
    {0x0B, 0x00}, {0x0C, 0x00},
    {0x10, 0x1F}, {0x11, 0x7F},
    {0x00, 0x80},
    {0x0D, 0x01}, {0x0E, 0x02},                // liga a parte analógica
    {0x12, 0x00}, {0x13, 0x10},                // liga o conversor de saída (DAC)
    {0x14, 0x1A},                              // entrada do microfone (MIC1) + pré-amplificador
    {0x15, 0x40},                              // microfone: subida suave
    {0x16, 0x07},                              // ganho do microfone: +42 dB (máximo)
    {0x17, 0xEF},                              // volume do microfone: +24 dB (o melhor no teste de
                                               // 10/12: 4 de 4 comandos; +12 quase não ouvia, +28 estoura)
    {0x1B, 0x0A}, {0x1C, 0x6A},                // filtro do "chiado grave"
    {0x37, 0x08},
    {0x31, 0x00},                              // saída sem "mudo"
    {0x32, 0xBF},                              // volume do DAC (0xBF = 0 dB)
  };
  for (auto &linha : config) {
    if (!codecEscrever(linha[0], linha[1])) return false;
  }
  return true;
}

void iniciarSom() {
  pinMode(AUDIO_EN, OUTPUT);
  digitalWrite(AUDIO_EN, HIGH);   // amplificador desligado até precisar

  procurarChipsI2C();

  i2s.setPins(I2S_BCLK, I2S_LRCK, I2S_DOUT, I2S_DIN, I2S_MCLK);
  if (!i2s.begin(I2S_MODE_STD, TAXA_AUDIO, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("Som: falha ao iniciar o I2S");
    return;
  }

  codecOk = iniciarCodec();
  Serial.println(codecOk ? "Som: codec ES8311 pronto" : "Som: codec nao respondeu em 0x18");

  // Liga o amplificador e deixa ligado: ele demora para "acordar",
  // e sons curtos (como o clique) acabariam antes de ele ficar pronto.
  tocarNota(0, 50);                   // manda silêncio primeiro (evita estalo)
  digitalWrite(AUDIO_EN, LOW);
  delay(150);

  // Cria a fila (até 4 pedidos esperando) e a tarefa que toca, no núcleo 0
  filaSom = xQueueCreate(4, sizeof(int));
  // Prioridade 5 (as de clima e agenda são 1): quando o som é pedido, ele
  // "fura a fila" no núcleo 0 e toca na hora, mesmo com a agenda trabalhando.
  xTaskCreatePinnedToCore(tarefaSom, "som", 4096, nullptr, 5, nullptr, 0);
}

// ---------------------------------------------------------------------
// Toca uma nota: frequência em Hz (0 = silêncio) por "ms" milissegundos.
// O som entra e sai suavemente (5 ms) para não dar "estalo".
// ---------------------------------------------------------------------
void tocarNota(float freq, int ms) {
  const int BLOCO = 256;
  int16_t buf[BLOCO * 2];                       // x2 = esquerdo e direito
  int total = TAXA_AUDIO * ms / 1000;
  int rampa = TAXA_AUDIO * 5 / 1000;
  float amplitude = 12000.0f * volumeSom / 100.0f;
  float fase = 0, passo = 2.0f * PI * freq / TAXA_AUDIO;

  for (int feito = 0; feito < total; feito += BLOCO) {
    int n = min(BLOCO, total - feito);
    for (int i = 0; i < n; i++) {
      int k = feito + i;
      float env = 1.0f;
      if (k < rampa) env = (float)k / rampa;
      else if (k > total - rampa) env = (float)(total - k) / rampa;
      int16_t v = (freq > 0) ? (int16_t)(amplitude * env * sinf(fase)) : 0;
      fase += passo;
      if (fase > 2 * PI) fase -= 2 * PI;
      buf[2 * i] = v;
      buf[2 * i + 1] = v;
    }
    i2s.write((uint8_t *)buf, n * 4);
  }
}

// Notas musicais (Hz)
#define DO5  523
#define MI5  659
#define SOL5 784
#define LA5  880
#define DO6 1047

// Toca uma sequência de notas: {frequência, duração}, ...
void tocarMelodia(const int notas[][2], int qtd) {
  for (int i = 0; i < qtd; i++) tocarNota(notas[i][0], notas[i][1]);
  tocarNota(0, 30);                   // termina com silêncio (o I2S repete o último pedaço)
}

// ---------------------------------------------------------------------
//  TOCAR SEM TRAVAR O RESTO
//  O ESP32-S3 tem 2 núcleos (processadores). Uma "tarefa" separada, no
//  núcleo 0, fica só esperando pedidos numa "fila" e tocando os sons.
//  Assim, o programa principal (núcleo 1) pede o som e segue na hora,
//  sem esperar a música acabar.
// ---------------------------------------------------------------------
enum Som { SOM_LIGAR, SOM_CLIQUE, SOM_FIM_FOCO, SOM_FIM_PAUSA, SOM_AGENDA,
           SOM_OUVINDO, SOM_NAO_ENTENDI };
volatile uint32_t somPedidoEm = 0;   // quando o último som foi pedido (para medir atraso)

void tarefaSom(void *) {
  Som pedido;
  for (;;) {
    // Dorme até chegar um pedido na fila
    if (xQueueReceive(filaSom, &pedido, portMAX_DELAY) != pdTRUE) continue;
    if (!somLigado || !codecOk) continue;

    // Cronômetro: o som demorou para sair depois do pedido?
    uint32_t atraso = millis() - somPedidoEm;
    if (atraso > 30) Serial.printf("Som: saiu %lu ms depois do pedido\n", (unsigned long)atraso);

    if (pedido == SOM_LIGAR) {
      const int m[][2] = {{DO5, 90}, {SOL5, 140}};
      tocarMelodia(m, 2);
    } else if (pedido == SOM_CLIQUE) {
      const int m[][2] = {{1800, 25}};
      tocarMelodia(m, 1);
    } else if (pedido == SOM_FIM_FOCO) {        // melodia subindo: hora da pausa!
      const int m[][2] = {{DO5, 150}, {MI5, 150}, {SOL5, 150}, {DO6, 350}};
      tocarMelodia(m, 4);
    } else if (pedido == SOM_FIM_PAUSA) {       // dois toques firmes: volta ao foco
      const int m[][2] = {{LA5, 120}, {0, 80}, {LA5, 120}, {0, 80}, {DO6, 300}};
      tocarMelodia(m, 5);
    } else if (pedido == SOM_AGENDA) {          // "dim-dom, dim-dom": compromisso chegando
      const int m[][2] = {{MI5, 150}, {DO5, 250}, {0, 150}, {MI5, 150}, {DO5, 350}};
      tocarMelodia(m, 5);
    } else if (pedido == SOM_OUVINDO) {         // "pi-pi" subindo: ouvi o "Hi ESP", pode falar
      const int m[][2] = {{SOL5, 70}, {DO6, 90}};
      tocarMelodia(m, 2);
    } else if (pedido == SOM_NAO_ENTENDI) {     // "pu-pu" descendo: não entendi o comando
      const int m[][2] = {{MI5, 90}, {DO5, 140}};
      tocarMelodia(m, 2);
    }
  }
}

// Põe um pedido na fila e volta na hora (se a fila estiver cheia, ignora)
void pedirSom(Som s) {
  somPedidoEm = millis();
  if (filaSom) xQueueSend(filaSom, &s, 0);
}

// ---------- Os sons do assistente (não travam o programa) ----------
void somLigar()      { pedirSom(SOM_LIGAR); }
void somClique()     { pedirSom(SOM_CLIQUE); }
void somFimDoFoco()  { pedirSom(SOM_FIM_FOCO); }
void somFimDaPausa() { pedirSom(SOM_FIM_PAUSA); }
void somAgenda()     { pedirSom(SOM_AGENDA); }
void somOuvindo()    { pedirSom(SOM_OUVINDO); }
void somNaoEntendi() { pedirSom(SOM_NAO_ENTENDI); }
