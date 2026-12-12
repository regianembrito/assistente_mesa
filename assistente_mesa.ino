// =====================================================================
//  Assistente de Mesa - relógio + clima + Pomodoro + som
//  Placa: ESP32-S3 Display 2.8" (ES3C28P)
//  Bibliotecas: "GFX Library for Arduino", "U8g2" (fontes) e "ArduinoJson"
//  (os sons e o volume ficam na aba som.h)
//
//  IMPORTANTE (na IDE): Ferramentas > Partition Scheme >
//    "16M Flash (3MB APP/9.9MB FATFS)"  -> senão o programa não cabe
//
//  Três telas:
//   INICIO   -> hora, data e clima de Uberlândia
//               botões: [Tarefas], [Pomodoro] e [Noturno]
//   TAREFAS  -> lista de tarefas (adicione pelo celular; aba tarefas.h)
//               toque numa tarefa para marcar como feita
//   POMODORO -> cronômetro de foco (25 min) e pausa (5 min;
//               a cada 4 focos, pausa longa de 15 min)
//               botões: [Iniciar/Pausar], [Pular] e [Voltar]
//
//  O cronômetro continua contando mesmo se você voltar para o INICIO.
//
//  LED RGB:
//   vermelho fraco = focando      verde fraco = em pausa
//   amarelo        = pomodoro pausado
//   branco piscando = acabou o tempo! (toque na tela para silenciar)
//   fora do Pomodoro: verde = ok, azul piscando = vai chover,
//                     vermelho = sem Wi-Fi
// =====================================================================

#include <WiFi.h>
#include <Wire.h>
#include <time.h>
#include <esp_task_wdt.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Arduino_GFX_Library.h>
#include <U8g2lib.h>    // só para as fontes (estilo "Moderna": Free Universal)
#include "segredos.h"
#include "som.h"        // sons pelo alto-falante (aba som.h)
#include "tarefas.h"    // lista de tarefas + página para o celular (aba tarefas.h)
#include "agenda.h"     // compromissos da Agenda do Google (aba agenda.h)
#include "voz.h"        // comandos de voz "Hi ESP" (aba voz.h)
#include "descanso.h"   // descanso de tela com fotos (aba descanso.h)

// ---------- Tempos do Pomodoro (em minutos) ----------
// DICA: para testar rápido, troque para 1, 1 e 2 e grave de novo.
#define MINUTOS_FOCO         15
#define MINUTOS_PAUSA         5
#define MINUTOS_PAUSA_LONGA  10
#define FOCOS_ATE_PAUSA_LONGA 4

// ---------- Modo noturno automático ----------
// A tela fica fraquinha entre estes horários (hora cheia, de 0 a 23).
// O botão "Noturno" ainda funciona: ele vale até o próximo horário programado.
#define NOITE_COMECA  22
#define NOITE_TERMINA  7
#define BRILHO_DIA   255   // 0 a 255
#define BRILHO_NOITE  20

// ---------- Fontes (U8g2) ----------
// fub = Free Universal Bold (negrito), fur = Free Universal Regular
// O número é a altura em pixels. "_tf" tem acentos; "_tn" só números.
// Relógio e cronômetro: "Retrô digital" (7 segmentos, vem na U8g2)
// Textos: Jost, fonte gratuita inspirada na Futura (aba fontes_jost.h)
#include "fontes_jost.h"
#define FONTE_RELOGIO    u8g2_font_7Segments_26x42_mn
#define FONTE_CRONOMETRO u8g2_font_7Segments_26x42_mn
#define FONTE_TEMP       &JostTemp
#define FONTE_FASE       &JostFase
#define FONTE_DESTAQUE   &JostDestaque
#define FONTE_TEXTO      &JostTexto
#define FONTE_PEQUENA    &JostPequena

// Existem 2 "formatos" de fonte: U8g2 (relógio, ícones) e GFXfont (Jost).
// "Fonte" guarda qualquer um dos dois, e os ajudantes de desenho sabem usar ambos.
struct Fonte {
  const uint8_t *u8g2;   // fonte U8g2 (ou nullptr)
  const GFXfont *gfxf;   // fonte GFXfont (ou nullptr)
  Fonte(const uint8_t *f) : u8g2(f), gfxf(nullptr) {}
  Fonte(const GFXfont *f) : u8g2(nullptr), gfxf(f) {}
};

// ---------- Ícones (família "Open Iconic", já vem na biblioteca U8g2) ----------
// Cada ícone é uma "letra" de uma fonte especial. "4x" = 32x32 pixels.
// Catálogo: https://github.com/olikraus/u8g2/wiki/fntgrpiconic
#define ICONES_APP      u8g2_font_open_iconic_app_4x_t
#define ICONES_CHECK    u8g2_font_open_iconic_check_4x_t
#define ICONES_PLAY     u8g2_font_open_iconic_play_4x_t
#define ICONES_EMBED    u8g2_font_open_iconic_embedded_4x_t
#define ICONES_TEMPO    u8g2_font_open_iconic_weather_4x_t

#define IC_RELOGIO    0x45   // app: relógio
#define IC_TAREFAS    0x43   // check: caixinha marcada
#define IC_X          0x44   // check: X
#define IC_PAUSAR     0x44   // play: pausa
#define IC_INICIAR    0x45   // play: play
#define IC_PULAR      0x4A   // play: pular para o próximo
#define IC_CASA       0x44   // embedded: casinha (voltar ao início)
#define IC_ATUALIZAR  0x4F   // embedded: setinha girando
#define IC_NUVEM      0x40   // weather: nuvem
#define IC_SOL_NUVEM  0x41   // weather: sol com nuvem
#define IC_LUA        0x42   // weather: lua
#define IC_CHUVA      0x43   // weather: nuvem com chuva
#define IC_SOL        0x45   // weather: sol

// ---------- Pinos da tela ----------
#define TFT_CS   10
#define TFT_DC   46
#define TFT_SCK  12
#define TFT_MOSI 11
#define TFT_MISO 13
#define TFT_RST  -1
#define TFT_BL   45   // luz de fundo (brilho)

// ---------- Pinos do toque (chip FT6336, fala por I2C) ----------
#define TOQUE_SDA  16
#define TOQUE_SCL  15
#define TOQUE_RST  18
#define TOQUE_END  0x38

// ---------- LED RGB da placa ----------
#define LED_RGB 42

// Fuso horário de Brasília (UTC-3, sem horário de verão)
const char *FUSO = "<-03>3";

// ---------- Clima: coordenadas de Uberlândia-MG ----------
const char *URL_CLIMA =
  "http://api.open-meteo.com/v1/forecast"
  "?latitude=-18.92&longitude=-48.28"
  "&current=temperature_2m,weather_code,relative_humidity_2m,pressure_msl,"
  "wind_speed_10m,wind_direction_10m"
  "&daily=weather_code,temperature_2m_max,temperature_2m_min,"
  "precipitation_probability_max,sunrise,sunset"
  "&timezone=America%2FSao_Paulo&forecast_days=5";

const uint32_t CLIMA_INTERVALO = 15UL * 60 * 1000;   // 15 minutos
const uint32_t CLIMA_REPETIR   = 60UL * 1000;        // se falhar, tenta em 1 min

// ---------- Tela com "folha invisível" ----------
// Desenhamos tudo primeiro numa folha na memória (o "canvas") e depois
// mandamos a folha inteira para a tela de uma vez com gfx->flush().
// Resultado: nada pisca, e não precisamos apagar pedaços à mão.
Arduino_DataBus *bus = new Arduino_ESP32SPI(TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO);
// ROTACAO: 1 = deitada com o cabo USB de um lado; 3 = deitada virada ao contrário.
// Se a imagem aparecer de cabeça para baixo, troque 1 por 3 (o toque acompanha sozinho).
#define ROTACAO 1
Arduino_GFX *telaReal = new Arduino_ILI9341(bus, TFT_RST, ROTACAO, true /* IPS */);
// A "folha" (150 KB) fica na memória EXTRA (PSRAM, 8 MB). A memória rápida
// interna (~300 KB) é disputada por Wi-Fi, conexão segura (https) e voz.
class CanvasNaPSRAM : public Arduino_Canvas {
public:
  using Arduino_Canvas::Arduino_Canvas;
  bool begin(int32_t speed = GFX_NOT_DEFINED) override {
    if (!_framebuffer)
      _framebuffer = (uint16_t *)heap_caps_aligned_alloc(16, _width * _height * 2, MALLOC_CAP_SPIRAM);
    return Arduino_Canvas::begin(speed);
  }
};
Arduino_Canvas *gfx = new CanvasNaPSRAM(320, 240, telaReal);   // folha deitada

// ---------- Cores (RGB565) ----------
const uint16_t PRETO     = 0x0000;
const uint16_t BRANCO    = 0xFFFF;
const uint16_t AZUL_ESC  = 0x0010;
const uint16_t AZUL_CEU  = 0x5D1F;
const uint16_t VERDE     = 0x07E0;
const uint16_t VERDE_ESC = 0x0400;
const uint16_t VERMELHO  = 0xF800;
const uint16_t VERM_ESC  = 0x9000;
const uint16_t LARANJA   = 0xFD20;
const uint16_t LARANJA_E = 0xB2A0;
const uint16_t AMARELO   = 0xFFE0;
const uint16_t CIANO     = 0x07FF;
const uint16_t CINZA     = 0x8410;
const uint16_t CINZA_ESC = 0x39E7;

const char *DIAS[] = {"Domingo", "Segunda", "Terça", "Quarta",
                      "Quinta", "Sexta", "Sábado"};
const uint16_t ROXO      = 0xA81F;
const uint16_t CORAL     = 0xFB2C;   // vermelho suave (tomate do Pomodoro)

// Fundos bem escuros para os botões com ícone (o ícone fica colorido por cima)
const uint16_t FUNDO_AZUL    = 0x0867;
const uint16_t FUNDO_VERMELHO = 0x3800;
const uint16_t FUNDO_VERDE   = 0x01A0;
const uint16_t FUNDO_LARANJA = 0x3180;
const uint16_t FUNDO_CINZA   = 0x18E3;

// Paleta de azuis escolhida por ela (coolors.co):
//   13293D Prussian Blue | 006494 Sapphire | 247BA0 Celadon Blue | 1B98E0 Carolina | E8F1F2 Azure
const uint16_t AZ_PRUSSIA  = 0x1147;   // 13293D: fundo dos blocos
const uint16_t AZ_SAFIRA   = 0x0332;   // 006494
const uint16_t AZ_CELADON  = 0x23D4;   // 247BA0: contorno dos blocos
const uint16_t AZ_CAROLINA = 0x1CDC;   // 1B98E0: títulos dos blocos
const uint16_t AZ_CLARO    = 0xEF9E;   // E8F1F2: textos
const uint16_t CARTAO  = PRETO;         // blocos com fundo preto...
const uint16_t CONTORNO = AZ_CAROLINA;  // ...e só a borda (grossa) na cor da paleta
const uint16_t TITULO  = AZ_CAROLINA;
const uint16_t LINHA_FRACA = 0x2A4C;   // risquinhos dentro dos blocos

const int W = 320, H = 240;   // tela deitada (paisagem)

// ---------- Tipos do Pomodoro ----------
// (precisam vir ANTES da primeira função: a IDE do Arduino cria sozinha
//  os "anúncios" das funções logo antes dela, e eles usam estes tipos)
enum Fase   { FOCO, PAUSA, PAUSA_LONGA };
enum Estado { PARADO, RODANDO, PAUSADO };

// ---------- Botões: posição (x, y) e tamanho (largura, altura) ----------
struct Botao { int x, y, w, h; };
// Tela INICIO: 3 botões lado a lado embaixo
const Botao BT_TAREFAS    = {  4, 200, 100, 38 };
const Botao BT_POMODORO   = {110, 200, 100, 38 };
const Botao BT_NOTURNO    = {216, 200, 100, 38 };
const Botao CARTAO_AGENDA = {  0, 130, 320, 68 };  // área do cartão da agenda
const Botao BT_DESLIGAR   = {284,   2,  32, 26 };  // ícone ⏻ na barra do topo (segurar 2 s)
const Botao AREA_CLIMA    = {176,  30, 144, 98 };  // coluna do clima (tocar abre a tela do tempo)
const Botao BT_CLIMA_VOLTAR = {254, 180, 62, 56 }; // tela do tempo: voltar

// Tela POMODORO: [pular] [  iniciar/pausar  ] [voltar] embaixo
const Botao BT_PULAR       = {  4, 182,  84, 54 };
const Botao BT_PRINCIPAL   = { 94, 182, 132, 54 };
const Botao BT_POMO_VOLTAR = {232, 182,  84, 54 };

// Telas TAREFAS e AGENDA: lista à esquerda, 2 botões em pé na coluna da direita
const Botao BT_LIMPAR     = {258,  34,  58, 98 };  // "Limpar feitas" / "Atualizar"
const Botao BT_VOLTAR     = {258, 138,  58, 98 };
#define LARGURA_LISTA 252                          // a lista ocupa de x=0 até aqui

// Linhas da lista de tarefas
#define LISTA_TOPO    32
#define LISTA_LINHA   26

// O dedo (x, y) está dentro do botão?
bool dentro(const Botao &b, int x, int y) {
  return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;
}

// ---------- Estado geral ----------
enum Tela { INICIO, POMODORO, TAREFAS, AGENDA, CLIMA };
Tela tela = INICIO;
bool precisaDesenhar = true;    // true = desenhar a tela de novo na próxima volta
const char *motivoDesenho = "inicio";   // diagnóstico: por que a tela foi redesenhada

uint32_t momentoDoToque = 0;    // cronômetro de lentidão (0 = nenhum toque pendente)

bool modoNoturno = false;
int  horarioEraNoite = -1;      // -1 = ainda não sabemos (sem hora da internet)
bool estavaTocando = false;
int  diaDosCiclos = -1;

// ---------- Estado do Pomodoro ----------
Fase     fase = FOCO;
Estado   estado = PARADO;
uint32_t fimEm = 0;              // millis() em que a fase termina (quando RODANDO)
uint32_t restanteGuardado = MINUTOS_FOCO * 60000UL;   // quando PARADO ou PAUSADO
int      ciclosHoje = 0;         // focos completos hoje
int      focosSeguidos = 0;      // para saber quando é a pausa longa
bool     alerta = false;         // acabou o tempo e ninguém tocou ainda
uint32_t alertaDesde = 0;
uint32_t ultimoSomAlerta = 0;
bool     acabouFoco = false;     // qual melodia tocar no alerta

// ---------- Dados do clima ----------
struct DiaPrevisao {     // previsão de um dia
  int   codigo;           // código do tempo (padrão WMO)
  float maxima, minima;
  int   chanceChuva;      // em %
  int   diaSemana;        // 0 = domingo ... 6 = sábado
};
struct Clima {
  bool  ok = false;
  float temperatura;
  int   codigo;           // código do tempo (padrão WMO)
  float maxima, minima;
  int   chanceChuva;      // em %
  int   umidade;          // em %
  float pressao;          // em hPa (ao nível do mar)
  float vento;            // em km/h
  int   ventoDe;          // de onde vem o vento, em graus (0 = norte, 90 = leste)
  char  nascer[6], por[6];   // nascer e pôr do sol, "05:41"
  DiaPrevisao dias[4];    // amanhã e os 3 dias seguintes
} clima;
// "volatile" = pode mudar a qualquer momento por outra tarefa (a do clima)
volatile bool climaNovo = false;

// =====================================================================
//  AJUDANTES DE DESENHO
// =====================================================================

// Tradutor de acentos para as fontes Jost: elas usam o código antigo "Latin-1"
// (1 byte por letra), mas o texto no código vem em UTF-8 ("ç" = 2 bytes).
void paraLatin1(const char *in, char *out, size_t tam) {
  size_t n = 0;
  while (*in && n + 1 < tam) {
    uint8_t c = *in++;
    if (c < 0x80) out[n++] = c;
    else if ((c & 0xE0) == 0xC0 && *in) {            // letra acentuada (2 bytes)
      uint16_t cod = ((c & 0x1F) << 6) | (*in++ & 0x3F);
      out[n++] = cod <= 0xFF ? (char)cod : '?';
    } else {                                         // emoji etc.: não existe na fonte
      while ((*in & 0xC0) == 0x80) in++;
      out[n++] = '?';
    }
  }
  out[n] = 0;
}

// Prepara a fonte e devolve o texto pronto para ela (traduzido, se for Jost)
const char *prepararFonte(const char *txt, const Fonte &fonte, char *buf, size_t tam) {
  if (fonte.gfxf) {
    gfx->setFont(fonte.gfxf);
    paraLatin1(txt, buf, tam);
    return buf;
  }
  gfx->setFont(fonte.u8g2);
  return txt;
}

// Escreve um texto. "yBase" é a linha onde as letras "pisam" (como no caderno).
void escrever(const char *txt, int x, int yBase, const Fonte &fonte, uint16_t cor) {
  char buf[TAM_TEXTO + 40];
  const char *t = prepararFonte(txt, fonte, buf, sizeof(buf));
  gfx->setTextColor(cor);
  gfx->setCursor(x, yBase);
  gfx->print(t);
}

// Mede a largura de um texto numa fonte (em pixels)
int larguraDe(const char *txt, const Fonte &fonte, int16_t *deslocamento = nullptr) {
  char buf[TAM_TEXTO + 40];
  const char *t = prepararFonte(txt, fonte, buf, sizeof(buf));
  int16_t x1, y1;
  uint16_t w, h;
  gfx->getTextBounds(t, 0, 0, &x1, &y1, &w, &h);
  if (deslocamento) *deslocamento = x1;
  return w;
}

// Escreve centralizado na horizontal
void centro(const char *txt, int yBase, const Fonte &fonte, uint16_t cor) {
  int16_t x1;
  int w = larguraDe(txt, fonte, &x1);
  escrever(txt, (W - w) / 2 - x1, yBase, fonte, cor);
}

// Escreve centralizado em volta de um ponto "cx" (para colunas, não a tela toda)
void centroEm(const char *txt, int cx, int yBase, const Fonte &fonte, uint16_t cor) {
  int16_t x1;
  int w = larguraDe(txt, fonte, &x1);
  escrever(txt, cx - w / 2 - x1, yBase, fonte, cor);
}

// Bloco: cartão azul-escuro com contorno azul (o estilo de todas as telas)
// Contorno de 2 pixels (duas linhas, uma dentro da outra)
void contornoGrosso(int x, int y, int w, int h, uint16_t cor) {
  gfx->drawRoundRect(x, y, w, h, 8, cor);
  gfx->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 7, cor);
}

void desenharBloco(int x, int y, int w, int h) {
  gfx->fillRoundRect(x, y, w, h, 8, CARTAO);
  contornoGrosso(x, y, w, h, CONTORNO);
}

// Botão com ÍCONE, no mesmo estilo dos blocos. "cor" é a cor do ícone.
// Fundo CARTAO = botão normal (contorno azul); outro fundo = botão "aceso"
// (aí o contorno fica na cor do ícone, para chamar atenção).
void desenharBotaoIcone(const Botao &b, const uint8_t *fonteIcone, char icone,
                        uint16_t fundo, uint16_t cor) {
  gfx->fillRoundRect(b.x, b.y, b.w, b.h, 8, fundo);
  contornoGrosso(b.x, b.y, b.w, b.h, fundo == CARTAO ? CONTORNO : cor);
  char txt[2] = { icone, 0 };
  int16_t x1, y1;
  uint16_t tw, th;
  gfx->setFont(fonteIcone);
  gfx->getTextBounds(txt, 0, 0, &x1, &y1, &tw, &th);
  escrever(txt, b.x + (b.w - tw) / 2 - x1, b.y + (b.h - th) / 2 - y1, fonteIcone, cor);
}

// Desenha um ícone solto com o canto de cima à esquerda em (x, yTopo)
void desenharIcone(const uint8_t *fonteIcone, char icone, int x, int yTopo, uint16_t cor) {
  char txt[2] = { icone, 0 };
  int16_t x1, y1;
  uint16_t tw, th;
  gfx->setFont(fonteIcone);
  gfx->getTextBounds(txt, 0, 0, &x1, &y1, &tw, &th);
  escrever(txt, x - x1, yTopo - y1, fonteIcone, cor);
}

// Barra do topo (um bloco fininho): título à esquerda e um texto à direita
void desenharBarraTopo(const char *titulo, const char *direita, uint16_t corDireita) {
  desenharBloco(4, 2, W - 8, 26);
  escrever(titulo, 12, 21, FONTE_TEXTO, AZ_CLARO);
  int w = larguraDe(direita, FONTE_TEXTO);
  escrever(direita, W - 12 - w, 21, FONTE_TEXTO, corDireita);
}

// Liga/desliga o modo noturno: muda o brilho (e o botão, no próximo desenho)
void definirModoNoturno(bool ligar) {
  modoNoturno = ligar;
  analogWrite(TFT_BL, ligar ? BRILHO_NOITE : BRILHO_DIA);
  precisaDesenhar = true;
  Serial.println(ligar ? "Modo noturno: ligado" : "Modo noturno: desligado");
}

void ledCor(uint8_t r, uint8_t g, uint8_t b) {
  rgbLedWrite(LED_RGB, r, g, b);   // valores baixos = LED fraquinho
}

// =====================================================================
//  ENVIAR SÓ O QUE MUDOU
//  Reenviar a tela inteira (150 KB) faz os números grandes "tremerem" por
//  um instante. Então guardamos uma cópia do que já está na tela e, a cada
//  desenho, mandamos só o retângulo que tem diferença (ou nada, se for igual).
// =====================================================================
uint16_t *quadroNaTela = nullptr;     // cópia do que a tela está mostrando (PSRAM)
uint16_t *pedacoEnvio  = nullptr;     // retângulo a enviar, "emendado" (PSRAM)

void enviarMudancas() {
  uint16_t *folha = gfx->getFramebuffer();
  if (!quadroNaTela) {                // primeira vez: cria as cópias e manda tudo
    quadroNaTela = (uint16_t *)heap_caps_malloc(W * H * 2, MALLOC_CAP_SPIRAM);
    pedacoEnvio  = (uint16_t *)heap_caps_malloc(W * H * 2, MALLOC_CAP_SPIRAM);
    gfx->flush();
    if (quadroNaTela) memcpy(quadroNaTela, folha, W * H * 2);
    return;
  }
  // Procura o retângulo (x0..x1, y0..y1) que contém todas as diferenças
  int x0 = W, x1 = -1, y0 = -1, y1 = -1;
  for (int y = 0; y < H; y++) {
    uint16_t *a = folha + y * W, *b = quadroNaTela + y * W;
    if (memcmp(a, b, W * 2) == 0) continue;
    if (y0 < 0) y0 = y;
    y1 = y;
    int e = 0;     while (a[e] == b[e]) e++;          // primeira diferença da linha
    int d = W - 1; while (a[d] == b[d]) d--;          // última diferença da linha
    if (e < x0) x0 = e;
    if (d > x1) x1 = d;
  }
  if (y0 < 0) return;                 // nada mudou: não manda nada
  int w = x1 - x0 + 1, h = y1 - y0 + 1;
  for (int y = 0; y < h; y++) {
    memcpy(pedacoEnvio + y * w, folha + (y0 + y) * W + x0, w * 2);
    memcpy(quadroNaTela + (y0 + y) * W + x0, folha + (y0 + y) * W + x0, w * 2);
  }
  telaReal->draw16bitRGBBitmap(x0, y0, pedacoEnvio, w, h);
}

// =====================================================================
//  DESLIGAR (sono profundo)
//  A placa não consegue cortar a energia do USB, então ela "dorme":
//  tela, luz, LED, Wi-Fi e microfone param. Para ligar: botão RST da placa.
// =====================================================================
bool     segurandoDesligar = false;   // o dedo está segurando o ⏻?
uint32_t desligarDesde = 0;
#define DESLIGAR_SEGURAR 2000         // segurar 2 s (evita desligar sem querer)

// Símbolo ⏻: um círculo aberto em cima, com um tracinho no meio
void desenharIconeDesligar(int cx, int cy, uint16_t cor) {
  gfx->drawArc(cx, cy, 8, 6, 300, 360, cor);   // arco da direita
  gfx->drawArc(cx, cy, 8, 6, 0, 240, cor);     // arco de baixo e da esquerda
  gfx->fillRect(cx - 1, cy - 10, 3, 9, cor);   // tracinho
}

// Janela "Desligando..." com a barrinha enchendo enquanto segura
void desenharAvisoDesligar() {
  uint32_t passou = millis() - desligarDesde;
  if (passou > DESLIGAR_SEGURAR) passou = DESLIGAR_SEGURAR;
  gfx->fillRoundRect(50, 70, 220, 100, 8, CARTAO);
  contornoGrosso(50, 70, 220, 100, CORAL);
  centro("Desligando...", 106, FONTE_DESTAQUE, AZ_CLARO);
  centro("solte para cancelar", 128, FONTE_PEQUENA, CINZA);
  gfx->drawRoundRect(70, 142, 180, 12, 4, CORAL);
  int larg = 176 * passou / DESLIGAR_SEGURAR;
  if (larg > 0) gfx->fillRoundRect(72, 144, larg, 8, 3, CORAL);
}

void desligarPlaca() {
  Serial.println("Desligando: entrando em sono profundo (aperte RST para ligar)");
  gfx->fillScreen(PRETO);
  centro("Até logo!", 112, FONTE_DESTAQUE, AZ_CLARO);
  centro("Para ligar: botão RST da placa", 140, FONTE_PEQUENA, CINZA);
  enviarMudancas();
  delay(1500);
  gfx->fillScreen(PRETO);
  enviarMudancas();
  ledCor(0, 0, 0);                         // LED apagado
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  // Luz de fundo: desliga o "dimmer" e prende o pino em 0 durante o sono
  ledcDetach(TFT_BL);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, LOW);
  gpio_hold_en((gpio_num_t)TFT_BL);
  gpio_deep_sleep_hold_en();
  Serial.flush();
  delay(100);
  esp_deep_sleep_start();                  // sem "despertador": só o RST acorda
}

// =====================================================================
//  ÍCONE DE TOMATE (Pomodoro = "tomate" em italiano)
//  Desenhado com formas simples: bola vermelha, brilho e folhinhas verdes.
// =====================================================================
void desenharTomate(int cx, int cy, int r) {
  const uint16_t TOMATE = 0xE8E4, TOMATE_ESC = 0xA802, FOLHA = 0x3666, FOLHA_ESC = 0x2423;
  gfx->fillEllipse(cx, cy + 1, r + 2, r, TOMATE_ESC);          // sombra embaixo
  gfx->fillEllipse(cx, cy, r + 2, r, TOMATE);                  // o tomate (um pouco largo)
  gfx->fillEllipse(cx - r / 2, cy - r / 3, r / 4, r / 6, 0xFBEF);   // brilho
  // Folhinhas: 5 pontas saindo do topo
  int ty = cy - r + 2;
  for (int i = 0; i < 5; i++) {
    float a = (-90 + (i - 2) * 38) * PI / 180.0f;
    int px = cx + cosf(a) * r * 0.75f, py = ty + sinf(a) * r * 0.45f + r * 0.25f;
    gfx->fillTriangle(cx - 3, ty + 1, cx + 3, ty + 1, px, py + (i == 2 ? -2 : 3), FOLHA);
  }
  gfx->fillCircle(cx, ty + 1, 3, FOLHA);
  gfx->drawFastVLine(cx, ty - 5, 5, FOLHA_ESC);                // cabinho
  gfx->drawFastVLine(cx + 1, ty - 5, 5, FOLHA_ESC);
}

// Botão do Pomodoro com o tomate no meio
void desenharBotaoTomate(const Botao &b, uint16_t fundo, uint16_t contorno, bool comTomate) {
  gfx->fillRoundRect(b.x, b.y, b.w, b.h, 8, fundo);
  contornoGrosso(b.x, b.y, b.w, b.h, contorno);
  if (comTomate) desenharTomate(b.x + b.w / 2, b.y + b.h / 2 + 3, 11);
}

// =====================================================================
//  TELA DO TEMPO (abre ao tocar no clima da tela inicial)
//  Estilo "blocos": cada informação num cartão com contorno dourado.
// =====================================================================
#define ICONES_TEMPO_P u8g2_font_open_iconic_weather_2x_t   // ícones pequenos (16 px)

const char *DIAS_CURTOS[] = {"Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"};


// "Rosa dos ventos": círculo com N em cima e uma seta mostrando PARA ONDE o vento vai
void desenharBussola(int cx, int cy, int r, int ventoDe) {
  gfx->drawCircle(cx, cy, r, AZ_CELADON);
  centroEm("N", cx, cy - r + 10, FONTE_PEQUENA, AZ_CAROLINA);
  float a = (ventoDe + 180) * PI / 180.0f;            // o vento vai para o lado oposto
  float dx = sinf(a), dy = -cosf(a);
  int px = cx + dx * (r - 4), py = cy + dy * (r - 4);     // ponta da seta
  int tx = cx - dx * (r - 6), ty = cy - dy * (r - 6);     // rabo da seta
  int lx = -dy * 6, ly = dx * 6;                          // meia-largura da seta
  gfx->fillTriangle(px, py, cx + lx, cy + ly, cx - lx, cy - ly, CORAL);
  gfx->fillTriangle(tx, ty, cx + lx, cy + ly, cx - lx, cy - ly, AZ_SAFIRA);
}

const char *pontoCardeal(int graus) {
  const char *nomes[] = {"N", "NE", "L", "SE", "S", "SO", "O", "NO"};
  return nomes[((graus + 22) / 45) % 8];
}

// Fase da lua (0 = nova, 0,5 = cheia), calculada pela data: uma lua nova
// conhecida (06/01/2000 18:14 UTC) + ciclos de 29,53 dias.
float faseDaLua() {
  double dias = (time(nullptr) - 947182440.0) / 86400.0;
  double f = fmod(dias, 29.530588853) / 29.530588853;
  return f < 0 ? f + 1 : f;
}

const char *nomeDaFaseLua(float f) {
  if (f < 0.03 || f > 0.97) return "Nova";
  if (f < 0.22) return "Crescente";
  if (f < 0.28) return "Quarto crescente";
  if (f < 0.47) return "Gibosa crescente";
  if (f < 0.53) return "Cheia";
  if (f < 0.72) return "Gibosa minguante";
  if (f < 0.78) return "Quarto minguante";
  return "Minguante";
}

// Desenha a lua com a parte iluminada certa, como vista do hemisfério SUL
// (aqui a lua crescente fica iluminada do lado esquerdo)
void desenharLua(int cx, int cy, int r, float f) {
  const uint16_t CLARA = 0xE71C, ESCURA = 0x2945;
  for (int dy = -r; dy <= r; dy++) {
    int w = sqrtf(r * r - dy * dy);
    gfx->drawFastHLine(cx - w, cy + dy, 2 * w + 1, ESCURA);
    int ini, fim;                          // trecho iluminado da linha (em x)
    if (f < 0.5f) { ini = -w; fim = -w * cosf(2 * PI * f); }            // crescendo
    else          { ini = -w * cosf(2 * PI * (f - 0.5f)); fim = w; }    // minguando
    if (fim > ini) gfx->drawFastHLine(cx + ini, cy + dy, fim - ini + 1, CLARA);
  }
}

void desenharTelaClima(bool temHora, struct tm &agora) {
  char buf[48];
  gfx->fillScreen(PRETO);
  Clima c = clima;
  if (!c.ok) {
    centro("Buscando o tempo...", 120, FONTE_TEXTO, CINZA);
    desenharBotaoIcone(BT_CLIMA_VOLTAR, ICONES_EMBED, IC_CASA, CARTAO, AZ_CAROLINA);
    return;
  }
  bool noite = temHora && (agora.tm_hour >= 18 || agora.tm_hour < 6);

  // ----- Bloco "Agora" -----
  desenharBloco(4, 4, 154, 104);
  escrever("Agora", 12, 20, FONTE_PEQUENA, TITULO);
  uint16_t cor;
  const char *descricao = descreverTempo(c.codigo, cor);
  desenharIcone(ICONES_TEMPO, iconeDoTempo(c.codigo, noite), 12, 27, cor);
  sprintf(buf, "%.0f°", c.temperatura);
  escrever(buf, 54, 57, FONTE_TEMP, AZ_CLARO);
  char desc[TAM_TEXTO + 4];
  cortarParaCaber(descricao, desc, 138, FONTE_TEXTO);
  escrever(desc, 12, 82, FONTE_TEXTO, cor);
  sprintf(buf, "Máx %.0f°  Mín %.0f°", c.maxima, c.minima);
  escrever(buf, 12, 100, FONTE_PEQUENA, AZ_CLARO);

  // ----- Bloco "Detalhes" (umidade, pressão, chuva, vento) -----
  desenharBloco(162, 4, 154, 104);
  sprintf(buf, "Umidade  %d%%", c.umidade);
  escrever(buf, 170, 22, FONTE_PEQUENA, AZ_CLARO);
  sprintf(buf, "Pressão  %.0f hPa", c.pressao);
  escrever(buf, 170, 40, FONTE_PEQUENA, AZ_CLARO);
  sprintf(buf, "Chuva hoje  %d%%", c.chanceChuva);
  escrever(buf, 170, 58, FONTE_PEQUENA, c.chanceChuva >= 50 ? AZ_CAROLINA : AZ_CLARO);
  escrever("Vento", 170, 78, FONTE_PEQUENA, TITULO);
  sprintf(buf, "%.0f km/h", c.vento);
  escrever(buf, 170, 95, FONTE_TEXTO, AZ_CLARO);
  desenharBussola(290, 81, 19, c.ventoDe);

  // ----- Previsão: 4 blocos, um por dia -----
  for (int i = 0; i < 4; i++) {
    const DiaPrevisao &d = c.dias[i];
    int x = 4 + i * 79, cx = x + 37;
    desenharBloco(x, 112, 75, 64);
    centroEm(i == 0 ? "Amanhã" : DIAS_CURTOS[d.diaSemana], cx, 127, FONTE_PEQUENA, TITULO);
    uint16_t corDia;
    descreverTempo(d.codigo, corDia);
    desenharIcone(ICONES_TEMPO_P, iconeDoTempo(d.codigo, false), cx - 8, 133, corDia);
    sprintf(buf, "%.0f-%.0f°", d.minima, d.maxima);
    centroEm(buf, cx, 168, FONTE_PEQUENA, AZ_CLARO);
  }

  // ----- Bloco do sol -----
  desenharBloco(4, 180, 118, 56);
  escrever("Sol", 12, 195, FONTE_PEQUENA, TITULO);
  sprintf(buf, "Nasce  %s", c.nascer);
  escrever(buf, 12, 213, FONTE_PEQUENA, AZ_CLARO);
  sprintf(buf, "Põe     %s", c.por);
  escrever(buf, 12, 230, FONTE_PEQUENA, AZ_CLARO);

  // ----- Bloco da lua -----
  desenharBloco(126, 180, 124, 56);
  float f = faseDaLua();
  desenharLua(149, 208, 17, f);
  int luz = (1 - cosf(2 * PI * f)) * 50 + 0.5f;          // % iluminada
  sprintf(buf, "Lua %d%%", luz);
  escrever(buf, 172, 195, FONTE_PEQUENA, TITULO);
  // Nome da fase em até 2 linhas ("Gibosa" / "crescente")
  strlcpy(buf, nomeDaFaseLua(f), sizeof(buf));
  char *espaco = strchr(buf, ' ');
  if (espaco) { *espaco = 0; escrever(espaco + 1, 172, 230, FONTE_PEQUENA, AZ_CLARO); }
  escrever(buf, 172, 213, FONTE_PEQUENA, AZ_CLARO);

  desenharBotaoIcone(BT_CLIMA_VOLTAR, ICONES_EMBED, IC_CASA, CARTAO, AZ_CAROLINA);
}

// =====================================================================
//  TOQUE
// =====================================================================
// Resposta: 1 = tem dedo, 0 = sem dedo, -1 = a leitura falhou (não dá para saber)
int lerToque(int &x, int &y) {
  Wire.beginTransmission(TOQUE_END);
  Wire.write(0x02);                         // registrador: "quantos dedos?"
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((uint8_t)TOQUE_END, (uint8_t)5) != 5) return -1;

  uint8_t dedos = Wire.read() & 0x0F;
  uint8_t xAlto = Wire.read(), xBaixo = Wire.read();
  uint8_t yAlto = Wire.read(), yBaixo = Wire.read();
  if (dedos == 0) return 0;
  if (dedos > 2) return -1;                 // valor estranho: trata como falha

  // O chip de toque sempre fala "em pé" (x 0..239, y 0..319).
  // Giramos o ponto do mesmo jeito que a imagem foi girada:
  int px = ((xAlto & 0x0F) << 8) | xBaixo;
  int py = ((yAlto & 0x0F) << 8) | yBaixo;
#if ROTACAO == 1
  x = py;        y = 239 - px;
#elif ROTACAO == 3
  x = 319 - py;  y = px;
#else
  x = px;        y = py;
#endif
  return 1;
}

// =====================================================================
//  POMODORO - a lógica (sem desenho)
// =====================================================================
uint32_t duracaoDaFase(Fase f) {
  if (f == FOCO)  return MINUTOS_FOCO  * 60000UL;
  if (f == PAUSA) return MINUTOS_PAUSA * 60000UL;
  return MINUTOS_PAUSA_LONGA * 60000UL;
}

// Quantos milissegundos faltam na fase atual
uint32_t restante() {
  if (estado != RODANDO) return restanteGuardado;
  int32_t falta = (int32_t)(fimEm - millis());
  return falta > 0 ? falta : 0;
}

void iniciarOuPausar() {
  if (estado == RODANDO) {
    restanteGuardado = restante();          // congela o tempo que falta
    estado = PAUSADO;
  } else {
    fimEm = millis() + restanteGuardado;    // marca a hora de terminar
    estado = RODANDO;
  }
}

// Vai para a próxima fase. "completou" = o tempo acabou (e não foi "Pular")
void proximaFase(bool completou) {
  if (fase == FOCO) {
    if (completou) { ciclosHoje++; focosSeguidos++; }
    bool longa = completou && (focosSeguidos % FOCOS_ATE_PAUSA_LONGA == 0);
    fase = longa ? PAUSA_LONGA : PAUSA;
  } else {
    fase = FOCO;
  }
  estado = PARADO;                          // espera você tocar em Iniciar
  restanteGuardado = duracaoDaFase(fase);
}

void atualizarPomodoro() {
  if (estado == RODANDO && restante() == 0) {
    Serial.println(fase == FOCO ? "Foco terminou!" : "Pausa terminou!");
    acabouFoco = (fase == FOCO);
    proximaFase(true);
    alerta = true;
    alertaDesde = millis();
    ultimoSomAlerta = 0;            // toca já
    precisaDesenhar = true;
  }

  // Enquanto ninguém tocar na tela, repete a melodia a cada 15 segundos
  if (alerta && (ultimoSomAlerta == 0 || millis() - ultimoSomAlerta > 15000)) {
    if (acabouFoco) somFimDoFoco(); else somFimDaPausa();
    ultimoSomAlerta = millis();
  }

  // O alerta desliga sozinho depois de 1 minuto
  if (alerta && millis() - alertaDesde > 60000) {
    alerta = false;
    precisaDesenhar = true;
  }
}

const char *nomeDaFase(Fase f) {
  if (f == FOCO)  return "FOCO";
  if (f == PAUSA) return "PAUSA";
  return "PAUSA LONGA";
}

uint16_t corDaFase(Fase f) {
  if (f == FOCO)  return VERMELHO;
  if (f == PAUSA) return VERDE;
  return CIANO;
}

// Segundos que faltam (arredondando para cima, para começar em 25:00)
uint32_t segundosRestantes() {
  return (restante() + 999) / 1000;
}

void formatarRestante(char *buf) {
  uint32_t seg = segundosRestantes();
  sprintf(buf, "%02lu:%02lu", (unsigned long)(seg / 60), (unsigned long)(seg % 60));
}

// =====================================================================
//  CLIMA
// =====================================================================
const char *descreverTempo(int c, uint16_t &cor) {
  if (c == 0)              { cor = AMARELO;  return "Céu limpo"; }
  if (c <= 2)              { cor = AMARELO;  return "Poucas nuvens"; }
  if (c == 3)              { cor = CINZA;    return "Nublado"; }
  if (c == 45 || c == 48)  { cor = CINZA;    return "Neblina"; }
  if (c >= 51 && c <= 57)  { cor = AZUL_CEU; return "Garoa"; }
  if (c >= 61 && c <= 67)  { cor = AZUL_CEU; return "Chuva"; }
  if (c >= 80 && c <= 82)  { cor = AZUL_CEU; return "Pancadas de chuva"; }
  if (c >= 95)             { cor = LARANJA;  return "Tempestade"; }
  cor = BRANCO;            return "---";
}

bool buscarClima() {
  HTTPClient http;
  // HTTP 1.0 faz o servidor mandar a resposta "inteira", e não em pedaços
  // (no modo em pedaços, o ArduinoJson não consegue ler direto da conexão)
  http.useHTTP10(true);
  http.begin(URL_CLIMA);
  http.setTimeout(8000);
  int resposta = http.GET();          // 200 = "OK, aqui estão os dados"
  if (resposta != 200) {
    Serial.printf("Clima: erro HTTP %d\n", resposta);
    http.end();
    return false;
  }

  JsonDocument doc;
  DeserializationError erro = deserializeJson(doc, http.getStream());
  http.end();
  if (erro) {
    Serial.printf("Clima: JSON invalido (%s)\n", erro.c_str());
    return false;
  }

  // Monta tudo numa variável nova e só no fim troca de uma vez,
  // para a tela nunca desenhar um clima "pela metade"
  Clima novo;
  novo.temperatura = doc["current"]["temperature_2m"];
  novo.codigo      = doc["current"]["weather_code"];
  novo.maxima      = doc["daily"]["temperature_2m_max"][0];
  novo.minima      = doc["daily"]["temperature_2m_min"][0];
  novo.chanceChuva = doc["daily"]["precipitation_probability_max"][0];
  novo.umidade     = doc["current"]["relative_humidity_2m"];
  novo.pressao     = doc["current"]["pressure_msl"];
  novo.vento       = doc["current"]["wind_speed_10m"];
  novo.ventoDe     = doc["current"]["wind_direction_10m"];
  // nascer/pôr vêm como "2026-12-11T05:41": pegamos só a hora (a partir da posição 11)
  const char *n = doc["daily"]["sunrise"][0] | "----------- --:--";
  const char *p = doc["daily"]["sunset"][0]  | "----------- --:--";
  strlcpy(novo.nascer, strlen(n) >= 16 ? n + 11 : "--:--", sizeof(novo.nascer));
  strlcpy(novo.por,    strlen(p) >= 16 ? p + 11 : "--:--", sizeof(novo.por));
  for (int i = 0; i < 4; i++) {          // dias 1 a 4 (o dia 0 é hoje)
    DiaPrevisao &d = novo.dias[i];
    d.codigo      = doc["daily"]["weather_code"][i + 1];
    d.maxima      = doc["daily"]["temperature_2m_max"][i + 1];
    d.minima      = doc["daily"]["temperature_2m_min"][i + 1];
    d.chanceChuva = doc["daily"]["precipitation_probability_max"][i + 1];
    // Dia da semana a partir da data "2026-12-12"
    const char *data = doc["daily"]["time"][i + 1] | "2000-01-01";
    struct tm t = {};
    t.tm_year = atoi(data) - 1900;
    t.tm_mon  = atoi(data + 5) - 1;
    t.tm_mday = atoi(data + 8);
    t.tm_hour = 12;
    mktime(&t);                          // calcula o dia da semana (tm_wday)
    d.diaSemana = t.tm_wday;
  }
  novo.ok = true;
  clima = novo;

  Serial.printf("Clima: %.1f C, codigo %d, max %.0f, min %.0f, chuva %d%%\n",
                novo.temperatura, novo.codigo, novo.maxima, novo.minima, novo.chanceChuva);
  return true;
}

// ---------------------------------------------------------------------
// Tarefa separada (núcleo 0) só para o clima: buscar na internet pode
// demorar alguns segundos, e assim a tela e os botões não travam.
// ---------------------------------------------------------------------
void tarefaClima(void *) {
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      vTaskDelay(pdMS_TO_TICKS(5000));          // sem Wi-Fi: tenta de novo em 5 s
      continue;
    }
    bool deuCerto = buscarClima();
    climaNovo = true;                           // avisa a tela
    vTaskDelay(pdMS_TO_TICKS(deuCerto ? CLIMA_INTERVALO : CLIMA_REPETIR));
  }
}

// =====================================================================
//  TELA INICIO (desenha tudo do zero na folha invisível)
// =====================================================================
void desenharTelaInicio(bool wifiOk, bool temHora, struct tm &agora) {
  char buf[40];
  gfx->fillScreen(PRETO);

  bool wifi = wifiOk;
  desenharBarraTopo("Uberlândia", "", BRANCO);
  const char *txtWifi = wifi ? "WiFi" : "----";
  escrever(txtWifi, BT_DESLIGAR.x - 6 - larguraDe(txtWifi, FONTE_TEXTO), 21, FONTE_TEXTO,
           wifi ? VERDE : VERMELHO);
  desenharIconeDesligar(BT_DESLIGAR.x + BT_DESLIGAR.w / 2 - 2, 15, CORAL);

  // A parte de cima é dividida em 2 colunas:
  //   esquerda (x 0..172): relógio e data  |  direita (x 180..320): clima
  const int COL_RELOGIO = 89;      // meio da coluna do relógio
  const int COL_CLIMA   = 186;     // onde começa a coluna do clima
  desenharBloco(4, 32, 170, 96);    // bloco do relógio
  desenharBloco(178, 32, 138, 96);  // bloco do clima

  // ----- Relógio e data (coluna da esquerda) -----
  if (!temHora) {
    centroEm("--:--", COL_RELOGIO, 84, FONTE_RELOGIO, CINZA);
    centroEm("buscando hora...", COL_RELOGIO, 112, FONTE_PEQUENA, CINZA);
  } else {
    sprintf(buf, "%02d:%02d", agora.tm_hour, agora.tm_min);
    centroEm(buf, COL_RELOGIO, 84, FONTE_RELOGIO, AZ_CLARO);
    sprintf(buf, "%s, %02d/%02d", DIAS[agora.tm_wday], agora.tm_mday, agora.tm_mon + 1);
    centroEm(buf, COL_RELOGIO, 112, FONTE_TEXTO, TITULO);
  }


  // ----- Clima (coluna da direita) -----
  Clima c = clima;   // copia, para não mudar no meio do desenho
  if (!c.ok) {
    escrever("buscando", COL_CLIMA, 72, FONTE_TEXTO, CINZA);
    escrever("clima...", COL_CLIMA, 94, FONTE_TEXTO, CINZA);
  } else {
    uint16_t cor;
    const char *descricao = descreverTempo(c.codigo, cor);

    // Ícone do tempo (sol, nuvem, chuva...) na cor da descrição
    bool noite = temHora && (agora.tm_hour >= 18 || agora.tm_hour < 6);
    desenharIcone(ICONES_TEMPO, iconeDoTempo(c.codigo, noite), COL_CLIMA, 36, cor);

    // Temperatura ao lado do ícone
    sprintf(buf, "%.0f°", c.temperatura);
    escrever(buf, COL_CLIMA + 42, 67, FONTE_TEMP, AZ_CLARO);

    char desc[TAM_TEXTO + 4];
    cortarParaCaber(descricao, desc, W - COL_CLIMA - 8, FONTE_TEXTO);
    escrever(desc, COL_CLIMA, 90, FONTE_TEXTO, cor);

    sprintf(buf, "Máx %.0f°  Mín %.0f°", c.maxima, c.minima);
    escrever(buf, COL_CLIMA, 106, FONTE_PEQUENA, AZ_CLARO);

    sprintf(buf, "Chuva: %d%%", c.chanceChuva);
    escrever(buf, COL_CLIMA, 121, FONTE_PEQUENA, c.chanceChuva >= 50 ? AZ_CAROLINA : CINZA);
  }


  // ----- Cartão da agenda (tocar abre a tela Agenda) -----
  desenharCartaoAgenda();

  // ----- Botões -----
  desenharBotaoIcone(BT_TAREFAS, ICONES_CHECK, IC_TAREFAS, CARTAO, AZ_CAROLINA);
  int pendentes = tarefasPendentes();
  if (pendentes > 0) {                 // bolinha com o número de tarefas pendentes
    int bx = BT_TAREFAS.x + BT_TAREFAS.w - 8, by = BT_TAREFAS.y + 8;
    gfx->fillCircle(bx, by, 9, LARANJA);
    sprintf(buf, "%d", pendentes);
    int16_t x1;
    int w = larguraDe(buf, FONTE_PEQUENA, &x1);
    escrever(buf, bx - w / 2 - x1, by + 5, FONTE_PEQUENA, PRETO);
  }

  if (alerta) {
    // Pisca o relógio laranja quando o tempo acabou
    bool aceso = (millis() / 400) % 2;
    desenharBotaoTomate(BT_POMODORO, FUNDO_LARANJA, LARANJA, aceso);
  } else if (estado == RODANDO || estado == PAUSADO) {
    // Contando: mostra o tempo que falta (número diz mais que o ícone aqui)
    bool foco = (fase == FOCO);
    uint16_t cor = estado == PAUSADO ? CINZA : (foco ? CORAL : VERDE);
    gfx->fillRoundRect(BT_POMODORO.x, BT_POMODORO.y, BT_POMODORO.w, BT_POMODORO.h, 12,
                       foco ? FUNDO_VERMELHO : FUNDO_VERDE);
    gfx->drawRoundRect(BT_POMODORO.x, BT_POMODORO.y, BT_POMODORO.w, BT_POMODORO.h, 12, cor);
    formatarRestante(buf);
    int16_t x1;
    int w = larguraDe(buf, FONTE_DESTAQUE, &x1);
    escrever(buf, BT_POMODORO.x + (BT_POMODORO.w - w) / 2 - x1, BT_POMODORO.y + 27,
             FONTE_DESTAQUE, cor);
  } else {
    desenharBotaoTomate(BT_POMODORO, CARTAO, CONTORNO, true);
  }

  // Noturno: lua amarela; quando ligado, o botão fica "aceso" (fundo laranja)
  if (modoNoturno) desenharBotaoIcone(BT_NOTURNO, ICONES_TEMPO, IC_LUA, AZ_SAFIRA, AMARELO);
  else             desenharBotaoIcone(BT_NOTURNO, ICONES_TEMPO, IC_LUA, CARTAO, AMARELO);
}

// Qual ícone combina com o código do tempo (padrão WMO)?
char iconeDoTempo(int codigo, bool noite) {
  if (codigo == 0)                     return noite ? IC_LUA : IC_SOL;   // céu limpo
  if (codigo <= 2)                     return noite ? IC_LUA : IC_SOL_NUVEM;
  if (codigo == 3 || codigo == 45 || codigo == 48) return IC_NUVEM;      // nublado/neblina
  if (codigo >= 71 && codigo <= 77)    return IC_NUVEM;                  // neve (raro aqui!)
  if (codigo == 85 || codigo == 86)    return IC_NUVEM;
  return IC_CHUVA;                                                       // garoa, chuva, temporal
}

// =====================================================================
//  TELA TAREFAS
// =====================================================================

// Corta o texto com "..." se não couber na largura (sem partir acentos)
void cortarParaCaber(const char *origem, char *saida, int larguraMax, const Fonte &fonte) {
  strlcpy(saida, origem, TAM_TEXTO);
  if (larguraDe(saida, fonte) <= larguraMax) return;
  size_t n = strlen(saida);
  while (n > 0) {
    n--;
    while (n > 0 && ((uint8_t)saida[n] & 0xC0) == 0x80) n--;   // início da letra
    strcpy(saida + n, "...");
    if (larguraDe(saida, fonte) <= larguraMax) return;
  }
}

// Caixinha de marcar: vazia, ou verde com um "v" desenhado
void desenharCaixa(int x, int y, bool marcada) {
  if (marcada) {
    gfx->fillRoundRect(x, y, 18, 18, 4, AZ_SAFIRA);
    for (int d = 0; d < 2; d++) {                  // 2 linhas = traço mais grosso
      gfx->drawLine(x + 4, y + 9 + d, x + 7, y + 13 + d, BRANCO);
      gfx->drawLine(x + 7, y + 13 + d, x + 14, y + 4 + d, BRANCO);
    }
  } else {
    gfx->drawRoundRect(x, y, 18, 18, 4, AZ_CELADON);
  }
}

void desenharTelaTarefas(bool temHora, struct tm &agora) {
  char buf[TAM_TEXTO + 4];
  gfx->fillScreen(PRETO);

  // Na barra de cima, à direita, fica o endereço para abrir no celular
  String ip = WiFi.localIP().toString();
  desenharBarraTopo("Tarefas", ip.c_str(), AZ_CAROLINA);
  desenharBloco(4, 30, LARGURA_LISTA - 2, 208);   // bloco da lista

  const int meioLista = LARGURA_LISTA / 2 + 2;
  if (qtdTarefas == 0) {
    centroEm("Nenhuma tarefa :)", meioLista, 80, FONTE_DESTAQUE, CINZA);
    centroEm("Adicione pelo celular:", meioLista, 126, FONTE_TEXTO, AZ_CLARO);
    String endereco = "http://" + ip;
    centroEm(endereco.c_str(), meioLista, 152, FONTE_TEXTO, AZ_CAROLINA);
    centroEm("(na mesma rede Wi-Fi)", meioLista, 176, FONTE_PEQUENA, CINZA);
  } else {
    for (int i = 0; i < qtdTarefas; i++) {
      int y = LISTA_TOPO + i * LISTA_LINHA;
      desenharCaixa(12, y + 4, tarefas[i].feita);
      cortarParaCaber(tarefas[i].texto, buf, LARGURA_LISTA - 48, FONTE_TEXTO);
      uint16_t cor = tarefas[i].feita ? CINZA : AZ_CLARO;
      escrever(buf, 38, y + 19, FONTE_TEXTO, cor);
      if (tarefas[i].feita)                        // risca a tarefa feita
        gfx->drawFastHLine(38, y + 13, larguraDe(buf, FONTE_TEXTO), CINZA);
      if (i < qtdTarefas - 1)
        gfx->drawFastHLine(10, y + LISTA_LINHA - 1, LARGURA_LISTA - 14, LINHA_FRACA);
    }
  }

  desenharBotaoIcone(BT_LIMPAR, ICONES_CHECK, IC_X, CARTAO, AZ_CLARO);       // limpar feitas
  desenharBotaoIcone(BT_VOLTAR, ICONES_EMBED, IC_CASA, CARTAO, AZ_CAROLINA);  // voltar ao início
}

// =====================================================================
//  TELA POMODORO (desenha tudo do zero na folha invisível)
// =====================================================================
void desenharTelaPomodoro(bool temHora, struct tm &agora) {
  char buf[40];
  gfx->fillScreen(PRETO);

  if (temHora) sprintf(buf, "%02d:%02d", agora.tm_hour, agora.tm_min);
  else         strcpy(buf, "--:--");
  desenharBarraTopo("Pomodoro", buf, AZ_CLARO);
  desenharBloco(4, 32, W - 8, 146);   // bloco do cronômetro

  // Nome da fase (pisca quando o tempo acaba)
  bool apagado = alerta && ((millis() / 400) % 2);
  if (!apagado) centro(nomeDaFase(fase), 58, FONTE_FASE, corDaFase(fase));

  // Cronômetro grande (cinza quando pausado)
  formatarRestante(buf);
  centro(buf, 120, FONTE_CRONOMETRO, estado == PAUSADO ? CINZA : AZ_CLARO);

  // Barra de progresso (larga, aproveitando a tela deitada)
  uint32_t total = duracaoDaFase(fase);
  uint32_t feito = total - restante();
  int larg = (uint64_t)276 * feito / total;
  gfx->drawRoundRect(20, 132, 280, 12, 4, AZ_CELADON);
  if (larg > 0) gfx->fillRoundRect(22, 134, larg, 8, 3, corDaFase(fase));

  sprintf(buf, "Ciclos hoje: %d", ciclosHoje);
  centro(buf, 166, FONTE_TEXTO, TITULO);

  // Botões: [pular] [iniciar/pausar] [voltar]
  if (estado == RODANDO) desenharBotaoIcone(BT_PRINCIPAL, ICONES_PLAY, IC_PAUSAR,  CARTAO, LARANJA);
  else                   desenharBotaoIcone(BT_PRINCIPAL, ICONES_PLAY, IC_INICIAR, CARTAO,   VERDE);
  desenharBotaoIcone(BT_PULAR,       ICONES_PLAY,  IC_PULAR, CARTAO, AZ_CLARO);
  desenharBotaoIcone(BT_POMO_VOLTAR, ICONES_EMBED, IC_CASA,  CARTAO,  AZ_CAROLINA);
}

// =====================================================================
//  AGENDA: cartão na tela inicial, tela completa e aviso
// =====================================================================

// Uma linha de compromisso: hora (ou "dia todo") + título
void desenharLinhaEvento(const Evento &e, int yBase, time_t agora, int larguraTitulo) {
  char hora[12], titulo[TAM_TEXTO + 4];
  bool passou = e.fim <= agora;
  bool acontecendo = !e.diaInteiro && e.inicio <= agora && agora < e.fim;

  if (e.diaInteiro) escrever("dia todo", 12, yBase - 1, FONTE_PEQUENA, AZ_CAROLINA);
  else {
    formatarHora(e.inicio, hora);
    escrever(hora, 12, yBase, FONTE_TEXTO, passou ? CINZA : (acontecendo ? VERDE : AZ_CAROLINA));
  }
  cortarParaCaber(e.titulo, titulo, larguraTitulo, FONTE_TEXTO);
  escrever(titulo, 76, yBase, FONTE_TEXTO, passou ? CINZA : AZ_CLARO);
}

void desenharCartaoAgenda() {
  desenharBloco(4, 132, W - 8, 64);
  escrever("Agenda", 12, 147, FONTE_PEQUENA, TITULO);

  if (!agendaConfigurada()) {
    centro("Agenda ainda não configurada", 166, FONTE_PEQUENA, CINZA);
    centro("(veja NOTAS.md)", 184, FONTE_PEQUENA, CINZA);
    return;
  }
  if (!agendaOk) {
    centro("buscando agenda...", 172, FONTE_TEXTO, CINZA);
    return;
  }

  // Mostra até 2 compromissos de HOJE que ainda não acabaram
  Evento lista[MAX_EVENTOS];
  int n = copiarEventos(lista);
  time_t agora = time(nullptr);
  int mostrados = 0, deAmanha = -1;
  for (int i = 0; i < n && mostrados < 2; i++) {
    int dia = diaRelativo(lista[i].inicio);
    if (lista[i].fim <= agora) continue;
    if (dia <= 0) {                                 // hoje (ou começou antes e continua)
      desenharLinhaEvento(lista[i], 167 + mostrados * 22, agora, W - 90);
      mostrados++;
    } else if (dia == 1 && deAmanha < 0) {
      deAmanha = i;
    }
  }

  if (mostrados == 0) {
    centro("Nada mais na agenda hoje", 168, FONTE_TEXTO, CINZA);
    if (deAmanha >= 0) {
      char hora[12], linha[TAM_TEXTO + 30], cortada[TAM_TEXTO + 4];
      formatarHora(lista[deAmanha].inicio, hora);
      snprintf(linha, sizeof(linha), "Amanhã %s: %s",
               lista[deAmanha].diaInteiro ? "" : hora, lista[deAmanha].titulo);
      cortarParaCaber(linha, cortada, W - 24, FONTE_PEQUENA);
      centro(cortada, 187, FONTE_PEQUENA, CINZA);
    }
  }
}

void desenharTelaAgenda(bool temHora, struct tm &agora) {
  char buf[40];
  gfx->fillScreen(PRETO);
  if (temHora) sprintf(buf, "%02d:%02d", agora.tm_hour, agora.tm_min);
  else         strcpy(buf, "--:--");
  desenharBarraTopo("Agenda", buf, AZ_CLARO);
  desenharBloco(4, 30, LARGURA_LISTA - 2, 208);   // bloco da lista

  const int meioLista = LARGURA_LISTA / 2 + 2;
  if (!agendaConfigurada()) {
    centroEm("Agenda não configurada", meioLista, 90, FONTE_DESTAQUE, CINZA);
    centroEm("Cole o endereço do script", meioLista, 130, FONTE_TEXTO, AZ_CLARO);
    centroEm("em segredos.h (AGENDA_URL)", meioLista, 154, FONTE_TEXTO, AZ_CLARO);
  } else if (!agendaOk) {
    centroEm("buscando agenda...", meioLista, 120, FONTE_TEXTO, CINZA);
  } else {
    Evento lista[MAX_EVENTOS];
    int n = copiarEventos(lista);
    time_t hoje = time(nullptr);
    int y = 30, diaAtual = -99;
    if (n == 0) centroEm("Agenda livre hoje e amanhã!", meioLista, 120, FONTE_TEXTO, VERDE);

    for (int i = 0; i < n && y < 186; i++) {
      int dia = diaRelativo(lista[i].inicio);
      if (dia < 0) dia = 0;                          // começou antes de hoje: conta como hoje
      if (dia != diaAtual) {                         // título "Hoje" / "Amanhã"
        diaAtual = dia;
        escrever(dia == 0 ? "Hoje" : "Amanhã", 12, y + 16, FONTE_PEQUENA, TITULO);
        gfx->drawFastHLine(12, y + 21, LARGURA_LISTA - 18, LINHA_FRACA);
        y += 24;
      }
      desenharLinhaEvento(lista[i], y + 18, hoje, LARGURA_LISTA - 84);
      y += 26;
    }

    if (agendaAtualizadaEm > 0) {
      char hora[12];
      formatarHora(agendaAtualizadaEm, hora);
      snprintf(buf, sizeof(buf), "Atualizada às %s", hora);
      centroEm(buf, meioLista, 230, FONTE_PEQUENA, CINZA);
    }
  }

  desenharBotaoIcone(BT_LIMPAR, ICONES_EMBED, IC_ATUALIZAR, CARTAO, AZ_CAROLINA);  // atualizar
  desenharBotaoIcone(BT_VOLTAR, ICONES_EMBED, IC_CASA,      CARTAO,  AZ_CAROLINA);
}

// Janela por cima de qualquer tela: "Em 10 min: Dentista"
void desenharAvisoAgenda() {
  char buf[TAM_TEXTO + 20], titulo[TAM_TEXTO + 4], hora[12];
  gfx->fillRoundRect(30, 36, 260, 176, 10, CARTAO);
  gfx->drawRoundRect(30, 36, 260, 176, 10, AZ_CAROLINA);
  gfx->drawRoundRect(31, 37, 258, 174, 9, AZ_CAROLINA);

  long falta = (long)(avisoEvento.inicio - time(nullptr));
  if (falta > 60)      snprintf(buf, sizeof(buf), "Em %ld min", (falta + 59) / 60);
  else if (falta > 0)  strcpy(buf, "Em instantes!");
  else                 strcpy(buf, "Começou!");
  centro(buf, 76, FONTE_FASE, AMARELO);

  cortarParaCaber(avisoEvento.titulo, titulo, 236, FONTE_DESTAQUE);
  centro(titulo, 114, FONTE_DESTAQUE, AZ_CLARO);

  formatarHora(avisoEvento.inicio, hora);
  snprintf(buf, sizeof(buf), "às %s", hora);
  centro(buf, 146, FONTE_TEXTO, AZ_CLARO);

  centro("toque para fechar", 192, FONTE_PEQUENA, CINZA);
}

// =====================================================================
//  LED
// =====================================================================
void atualizarLed(bool wifiOk) {
  if (vozOuvindo) {                              // ouviu "Hi ESP": verde forte
    ledCor(0, 30, 0);
  } else if (avisoAtivo) {                              // compromisso chegando: pisca roxo
    bool aceso = (millis() / 300) % 2;
    if (aceso) ledCor(20, 0, 25); else ledCor(0, 0, 0);
  } else if (alerta) {                           // acabou o tempo: pisca branco
    bool aceso = (millis() / 250) % 2;
    if (aceso) ledCor(30, 30, 30); else ledCor(0, 0, 0);
  } else if (estado == RODANDO) {
    if (fase == FOCO) ledCor(20, 0, 0); else ledCor(0, 20, 0);
  } else if (estado == PAUSADO) {
    ledCor(20, 12, 0);                           // amarelo
  } else if (!wifiOk) {
    ledCor(20, 0, 0);
  } else if (clima.ok && clima.chanceChuva >= 50) {
    bool aceso = (millis() / 1000) % 2;
    if (aceso) ledCor(0, 0, 25); else ledCor(0, 0, 0);
  } else {
    ledCor(0, 20, 0);
  }
}

// =====================================================================
//  TOQUE: decide o que fazer conforme a tela e o botão
// =====================================================================
// ---------------------------------------------------------------------
// "Vigia do toque": tarefa separada (núcleo 0) que olha o chip a cada 8 ms,
// MESMO enquanto o programa principal está desenhando a tela (~60 ms).
// Toques rapidinhos (30-40 ms) não se perdem mais: ela anota o toque e o
// programa principal atende logo depois.
// ---------------------------------------------------------------------
volatile bool     toquePendente = false;
volatile int      toqueX = 0, toqueY = 0;
volatile uint32_t toqueEm = 0;
volatile bool     dedoNaTela = false;   // o dedo está encostado AGORA?

void tarefaToque(void *) {
  bool estava = false;
  uint32_t ultimoDedoEm = 0;
  for (;;) {
    int x, y;
    int leitura = lerToque(x, y);
    if (leitura >= 0) {                 // leitura falhou? ignora (evita toque "fantasma")
      // O dedo só conta como SOLTO depois de 80 ms sem ele: uma tremidinha
      // não vira dois toques (o 2º apertaria outro botão!)
      bool tocando;
      if (leitura == 1) { ultimoDedoEm = millis(); tocando = true; }
      else              tocando = estava && (millis() - ultimoDedoEm < 80);

      if (tocando && !estava) {         // o dedo acabou de encostar: anota
        toqueX = x;
        toqueY = y;
        toqueEm = millis();
        toquePendente = true;
      }
      estava = tocando;
      dedoNaTela = tocando;
    }
    vTaskDelay(pdMS_TO_TICKS(8));
  }
}

void verificarToque() {
  if (!toquePendente) return;          // o vigia não anotou nenhum toque novo
  int x = toqueX, y = toqueY;
  toquePendente = false;

  {
    Serial.printf("Toque em x=%d, y=%d\n", x, y);
    momentoDoToque = toqueEm;           // cronômetro: conta desde o dedo encostar
    precisaDesenhar = true;

    if (descansoAtivo) {               // primeiro toque só "acorda" a tela
      descansoAtivo = false;
    }
    else if (avisoAtivo) {                  // primeiro toque fecha o aviso da agenda
      avisoAtivo = false;
    }
    else if (alerta) {                 // primeiro toque só silencia o alerta
      alerta = false;
    }
    else if (tela == INICIO) {
      if (dentro(BT_DESLIGAR, x, y)) {
        somClique();
        segurandoDesligar = true;          // o loop confere se continua segurando
        desligarDesde = millis();
      } else if (dentro(AREA_CLIMA, x, y)) {
        somClique();
        tela = CLIMA;
      } else if (dentro(CARTAO_AGENDA, x, y)) {
        somClique();
        tela = AGENDA;
      } else if (dentro(BT_TAREFAS, x, y)) {
        somClique();
        tela = TAREFAS;
      } else if (dentro(BT_POMODORO, x, y)) {
        somClique();
        tela = POMODORO;
      } else if (dentro(BT_NOTURNO, x, y)) {
        somClique();
        definirModoNoturno(!modoNoturno);
      }
    }
    else if (tela == AGENDA) {
      if (dentro(BT_LIMPAR, x, y)) {        // "Atualizar"
        somClique();
        atualizarAgendaAgora();
      } else if (dentro(BT_VOLTAR, x, y)) {
        somClique();
        tela = INICIO;
      }
    }
    else if (tela == CLIMA) {
      if (dentro(BT_CLIMA_VOLTAR, x, y)) {
        somClique();
        tela = INICIO;
      }
    }
    else if (tela == TAREFAS) {
      int linha = (y - LISTA_TOPO) / LISTA_LINHA;   // em qual linha o dedo caiu
      if (x < LARGURA_LISTA && y >= LISTA_TOPO && linha < qtdTarefas) {
        somClique();
        alternarTarefa(linha);
      } else if (dentro(BT_LIMPAR, x, y)) {
        somClique();
        limparFeitas();
      } else if (dentro(BT_VOLTAR, x, y)) {
        somClique();
        tela = INICIO;
      }
    }
    else {  // tela POMODORO
      if (dentro(BT_PRINCIPAL, x, y)) {
        somClique();
        iniciarOuPausar();
      } else if (dentro(BT_PULAR, x, y)) {
        somClique();
        proximaFase(false);
      } else if (dentro(BT_POMO_VOLTAR, x, y)) {
        somClique();
        tela = INICIO;
      }
    }
  }
}

// =====================================================================
void conectarWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_NOME, WIFI_SENHA);
  ledCor(0, 0, 20);   // azul

  // Espera até 20 s, desenhando uma animação de pontinhos
  uint32_t inicio = millis();
  int passo = 0;
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 20000) {
    gfx->fillScreen(PRETO);
    desenharBarraTopo("Uberlândia", "----", VERMELHO);
    centro("Conectando no Wi-Fi", 100, FONTE_DESTAQUE, AMARELO);
    centro(WIFI_NOME, 130, FONTE_TEXTO, BRANCO);
    for (int i = 0; i <= passo % 7; i++) gfx->fillCircle(W / 2 - 60 + i * 20, 165, 4, AMARELO);
    gfx->flush();
    passo++;
    delay(500);
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi conectado! IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Nao conectou. Confira nome/senha em segredos.h (rede 2,4 GHz).");
    gfx->fillScreen(PRETO);
    centro("Sem Wi-Fi :(", 95, FONTE_FASE, VERMELHO);
    centro("Confira segredos.h", 135, FONTE_TEXTO, BRANCO);
    centro("(rede 2,4 GHz)", 160, FONTE_TEXTO, CINZA);
    gfx->flush();
    delay(4000);
    // O ESP32 continua tentando reconectar sozinho em segundo plano
  }
  configTzTime(FUSO, "pool.ntp.org", "a.st1.ntp.br");

  // Começa a tarefa do clima, que roda sozinha no núcleo 0
  xTaskCreatePinnedToCoreWithCaps(tarefaClima, "clima", 8192, nullptr, 1, nullptr, 0, MALLOC_CAP_SPIRAM);  // pilha na PSRAM
}

void setup() {
  gpio_deep_sleep_hold_dis();              // se estava "desligada", solta o pino da luz
  gpio_hold_dis((gpio_num_t)TFT_BL);
  Serial.begin(115200);
  // IMPORTANTE: nunca esperar pelo computador. Sem isto, quando o Monitor Serial
  // é fechado, cada mensagem fica esperando alguém ler e a placa TRAVA por
  // segundos (era a causa dos botões "lentos do nada"). Com 0, se ninguém
  // estiver lendo, a mensagem é simplesmente descartada.
  Serial.setTxTimeoutMs(0);
  // Pedidos de memória a partir de 512 bytes vão para a PSRAM (8 MB), poupando a
  // memória interna (rápida, ~300 KB) para o que só funciona nela: Wi-Fi, https e voz.
  heap_caps_malloc_extmem_enable(512);

  // "Cão de guarda": se o núcleo 0 ficar ocupado demais, ele reinicia a placa.
  // A conexão segura (https) da agenda/fotos às vezes passa dos 5 s padrão
  // (a conta é pesada e a pilha dela fica na memória extra, mais lenta).
  // Então: tolera 15 s e, se passar, só AVISA no Monitor Serial (não reinicia).
  esp_task_wdt_config_t caoDeGuarda = {
    .timeout_ms = 15000,
    .idle_core_mask = (1 << 0),   // vigia o núcleo 0, como antes
    .trigger_panic = false,
  };
  esp_task_wdt_reconfigure(&caoDeGuarda);
  // Espera até 3 s o Monitor Serial abrir (para não perder as primeiras mensagens)
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) delay(10);

  analogWrite(TFT_BL, BRILHO_DIA);
  // 40 MHz = velocidade do "fio" até a tela. Testamos 80 MHz e as letras
  // ficaram distorcidas: esta tela não aguenta, então fica em 40 MHz.
  if (!gfx->begin(40000000)) Serial.println("gfx->begin() falhou! (sem memoria para a folha?)");
  gfx->setUTF8Print(true);   // entende os acentos escritos no código
  gfx->fillScreen(PRETO);
  gfx->flush();

  // Toque: tira o chip do "reset" e liga o I2C
  pinMode(TOQUE_RST, OUTPUT);
  digitalWrite(TOQUE_RST, LOW);
  delay(10);
  digitalWrite(TOQUE_RST, HIGH);
  delay(300);
  Wire.begin(TOQUE_SDA, TOQUE_SCL);   // o codec de áudio usa os mesmos fios I2C
  Wire.setClock(400000);              // I2C 4x mais rápido (os dois chips aguentam)

  // Chip de toque: "fique sempre acordado". Por padrão ele entra em modo de
  // economia quando ninguém toca, e aí demora mais para perceber o dedo.
  Wire.beginTransmission(TOQUE_END);
  Wire.write(0x86);                   // registrador G_CTRL
  Wire.write(0x00);                   // 0 = sempre no modo ativo
  Wire.endTransmission();

  iniciarSom();               // (configura o chip de som pelos mesmos fios I2C)
  somLigar();

  // Liga o "vigia do toque" (núcleo 0, prioridade 4: só o som passa na frente).
  // Vem depois do som para os dois não usarem os fios I2C ao mesmo tempo.
  xTaskCreatePinnedToCore(tarefaToque, "toque", 4096, nullptr, 4, nullptr, 0);
  iniciarTarefas();           // carrega as tarefas guardadas na memória

  conectarWifi();
  iniciarServidor();          // liga a página de tarefas
  iniciarAgenda();            // começa a buscar a agenda (se configurada)
  iniciarDescanso();          // prepara a primeira foto do descanso de tela
  iniciarVoz();               // começa a ouvir o "Hi ESP"
  mostrarMemoria("depois da voz");
}

// Quanto sobra de memória rápida (interna) e extra (PSRAM)
void mostrarMemoria(const char *quando) {
  Serial.printf("MEMORIA %s: interna livre %u KB (maior pedaco %u KB) | PSRAM livre %u KB | folha na %s\n",
                quando,
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024),
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                esp_ptr_external_ram(gfx->getFramebuffer()) ? "PSRAM" : "INTERNA");
}

// =====================================================================
//  VOZ: executa o comando que o reconhecedor anotou (aba voz.h)
// =====================================================================
uint32_t vozMensagemAte = 0;      // até quando mostrar "Entendi: ..."
int      vozUltimo = -1;

void atenderVoz() {
  if (vozMudou) { vozMudou = false; precisaDesenhar = true; motivoDesenho = "voz"; }
  if (vozMensagemAte && millis() > vozMensagemAte) { vozMensagemAte = 0; precisaDesenhar = true; motivoDesenho = "voz (fim da faixa)"; }

  int cmd = vozComando;
  if (cmd < 0) return;
  vozComando = -1;
  Serial.printf("Voz: comando '%s'\n", NOMES_VOZ[cmd]);

  descansoAtivo = false;          // um comando de voz também acorda a tela...
  ultimaAtividade = millis();
  avisoAtivo = false;             // ...e fecha avisos e alertas
  alerta = false;

  switch (cmd) {
    case VOZ_INICIAR:
      tela = POMODORO;
      if (estado != RODANDO) iniciarOuPausar();
      break;
    case VOZ_PAUSAR:
      tela = POMODORO;
      if (estado == RODANDO) iniciarOuPausar();
      break;
    case VOZ_PULAR:
      tela = POMODORO;
      proximaFase(false);
      break;
    case VOZ_TAREFAS:  tela = TAREFAS;  break;
    case VOZ_AGENDA:   tela = AGENDA;   break;
    case VOZ_INICIO:   tela = INICIO;   break;
    case VOZ_POMODORO: tela = POMODORO; break;
    case VOZ_CLIMA:    tela = CLIMA;    break;
  }
  somClique();
  vozUltimo = cmd;
  vozMensagemAte = millis() + 2500;
  precisaDesenhar = true;
}

// Faixa verde em cima da tela: "Ouvindo..." ou "Entendi: ..."
void desenharFaixaVoz() {
  char buf[48];
  if (vozOuvindo) {
    strcpy(buf, "Ouvindo... diga o comando");
  } else if (vozMensagemAte && vozUltimo >= 0) {
    snprintf(buf, sizeof(buf), "Entendi: %s", NOMES_VOZ[vozUltimo]);
  } else {
    return;
  }
  gfx->fillRoundRect(6, 4, W - 12, 34, 10, FUNDO_VERDE);
  gfx->drawRoundRect(6, 4, W - 12, 34, 10, VERDE);
  // microfone desenhado: cápsula + haste + base
  gfx->fillRoundRect(18, 10, 10, 15, 5, VERDE);
  gfx->drawArc(23, 20, 8, 7, 0, 180, VERDE);     // "U" em volta da cápsula
  gfx->drawFastVLine(23, 28, 5, VERDE);
  gfx->drawFastHLine(19, 33, 9, VERDE);
  escrever(buf, 38, 28, FONTE_TEXTO, BRANCO);
}

// =====================================================================
//  DESCANSO DE TELA (as fotos são baixadas pela aba descanso.h)
// =====================================================================
uint32_t fotoMostradaEm = 0;

void atualizarDescanso() {
  if (vozOuvindo) ultimaAtividade = millis();  // falar com a placa conta como "mexer nela"
  uint32_t semToque = millis() - max((uint32_t)toqueEm, ultimaAtividade);
  if (!descansoAtivo) {
    // Liga só se: 5 min sem toque, Pomodoro parado, nada piscando ou ouvindo,
    // fora do modo noturno, e já existe uma foto pronta
    if (semToque > DESCANSO_ESPERA && estado != RODANDO && !alerta && !avisoAtivo &&
        !modoNoturno && !vozOuvindo && fotoNovaPronta) {
      descansoAtivo = true;
      trocarFoto();
      fotoMostradaEm = millis();
      precisaDesenhar = true;
      Serial.println("Descanso: ligado");
    }
    return;
  }
  // Ligado: sai se algo importante acontecer
  if (alerta || avisoAtivo || vozOuvindo || modoNoturno || estado == RODANDO) {
    descansoAtivo = false;
    precisaDesenhar = true;
    return;
  }
  // Hora de trocar a foto? (só se a próxima já chegou)
  if (millis() - fotoMostradaEm > DESCANSO_TROCA && fotoNovaPronta) {
    trocarFoto();
    fotoMostradaEm = millis();
    precisaDesenhar = true;
  }
}

// Texto com "sombra" escura atrás, para ler bem em cima de qualquer foto
void escreverComSombra(const char *txt, int x, int y, const Fonte &f, uint16_t cor) {
  escrever(txt, x + 2, y + 2, f, PRETO);
  escrever(txt, x, y, f, cor);
}

void desenharDescanso(bool temHora, struct tm &agora) {
  gfx->draw16bitRGBBitmap(0, 0, fotoAtual, FOTO_L, FOTO_A);
  if (!temHora) return;
  char buf[32];
  sprintf(buf, "%02d:%02d", agora.tm_hour, agora.tm_min);
  escreverComSombra(buf, 14, 196, FONTE_RELOGIO, BRANCO);
  sprintf(buf, "%s, %02d/%02d", DIAS[agora.tm_wday], agora.tm_mday, agora.tm_mon + 1);
  escreverComSombra(buf, 16, 226, FONTE_TEXTO, BRANCO);
}

void loop() {
  uint32_t inicioDaVolta = millis();

  bool wifiOk = (WiFi.status() == WL_CONNECTED);

  // ----- Wi-Fi teimoso: se caiu (ou não conectou ao ligar), tenta de novo a cada 15 s -----
  static uint32_t ultimaTentativaWifi = 0;
  static bool wifiEstavaOk = false;
  if (!wifiOk && millis() - ultimaTentativaWifi > 15000) {
    ultimaTentativaWifi = millis();
    Serial.println("WiFi: sem conexao, tentando de novo...");
    WiFi.disconnect();
    WiFi.begin(WIFI_NOME, WIFI_SENHA);
  }
  if (wifiOk && !wifiEstavaOk) {            // acabou de (re)conectar
    Serial.print("WiFi conectado! IP: ");
    Serial.println(WiFi.localIP());
    MDNS.end();                             // se anuncia de novo como assistente.local
    if (MDNS.begin("assistente")) MDNS.addService("http", "tcp", 80);
  }
  wifiEstavaOk = wifiOk;

  struct tm agora;
  // Lemos a hora direto. (O getLocalTime(&agora, 0) do ESP32 às vezes desiste
  // sem nem ler, se o relógio interno avança 1 ms no meio: o relógio "piscava"!)
  time_t agoraSeg = time(nullptr);
  localtime_r(&agoraSeg, &agora);
  bool temHora = agora.tm_year > (2016 - 1900);   // antes do NTP, o ano é 1970

  // Zera os ciclos quando vira o dia
  if (temHora && agora.tm_mday != diaDosCiclos) {
    if (diaDosCiclos != -1) { ciclosHoje = 0; focosSeguidos = 0; }
    diaDosCiclos = agora.tm_mday;
  }

  // Modo noturno automático: só age quando o horário MUDA de dia para noite
  // (ou de noite para dia). Assim, se você apertar o botão, ele respeita.
  if (temHora) {
    int h = agora.tm_hour;
    // A noite "vira" a meia-noite (ex.: 22h até 7h), por isso o "ou"
    int ehNoite = (h >= NOITE_COMECA || h < NOITE_TERMINA) ? 1 : 0;
    if (ehNoite != horarioEraNoite) {
      definirModoNoturno(ehNoite);
      horarioEraNoite = ehNoite;
    }
  }

  uint32_t tInicio = millis();
  atualizarPomodoro();        // o cronômetro anda em qualquer tela
  verificarToque();
  atenderVoz();               // executa comando de voz, se houver
  atualizarDescanso();        // liga/desliga o descanso de tela e troca as fotos
  uint32_t tToque = millis();
  atenderServidor();          // responde a página de tarefas no celular
  uint32_t tServidor = millis();

  // ----- Algo mudou? Então precisa redesenhar -----
  // Cada redesenho ocupa a placa por uns 40 ms, e nesse tempo ela não lê o toque.
  // Por isso só redesenhamos quando algo VISÍVEL muda: o relógio muda 1x por minuto;
  // o cronômetro do Pomodoro muda 1x por segundo (só quando está contando).
  static int ultMinuto = -1, ultSegRestante = -1;
  static bool ultWifi = false, ultPisca = false;
  int minuto = temHora ? agora.tm_min : (millis() / 60000) % 60;
  int segRest = segundosRestantes();
  bool pisca = alerta && ((millis() / 400) % 2);
  if (minuto != ultMinuto)       { ultMinuto = minuto;       precisaDesenhar = true; motivoDesenho = "minuto"; }
  if (segRest != ultSegRestante) { ultSegRestante = segRest; precisaDesenhar = true; motivoDesenho = "pomodoro"; }
  if (wifiOk != ultWifi)         { ultWifi = wifiOk;         precisaDesenhar = true; motivoDesenho = "wifi"; }
  if (pisca != ultPisca)         { ultPisca = pisca;         precisaDesenhar = true; motivoDesenho = "pisca"; }
  if (climaNovo)                 { climaNovo = false;        precisaDesenhar = true; motivoDesenho = "clima"; }
  if (tarefasMudaram)            { tarefasMudaram = false;   precisaDesenhar = true; motivoDesenho = "tarefas"; }
  if (agendaNova)                { agendaNova = false;       precisaDesenhar = true; motivoDesenho = "agenda"; }

  // Compromisso chegando? Toca o som e abre o aviso
  bool avisoEstava = avisoAtivo;
  if (verificarAvisosAgenda()) somAgenda();
  if (avisoAtivo != avisoEstava) precisaDesenhar = true;
  uint32_t tAvisos = millis();

  // Segurando o ⏻: atualiza a barrinha; soltou antes de 2 s = cancela
  if (segurandoDesligar) {
    static uint32_t ultimaBarra = 0;
    if (!dedoNaTela && millis() - desligarDesde > 150) {   // (150 ms de folga p/ o vigia)
      segurandoDesligar = false;
      precisaDesenhar = true;
      Serial.println("Desligar: cancelado (soltou antes)");
    } else if (millis() - desligarDesde >= DESLIGAR_SEGURAR) {
      desligarPlaca();
    } else if (millis() - ultimaBarra > 80) {
      ultimaBarra = millis();
      precisaDesenhar = true;
    }
  }

  if (precisaDesenhar) {
    uint32_t t0 = millis();
    if (descansoAtivo)         desenharDescanso(temHora, agora);
    else if (tela == INICIO)   desenharTelaInicio(wifiOk, temHora, agora);
    else if (tela == POMODORO) desenharTelaPomodoro(temHora, agora);
    else if (tela == AGENDA)   desenharTelaAgenda(temHora, agora);
    else if (tela == CLIMA)    desenharTelaClima(temHora, agora);
    else                       desenharTelaTarefas(temHora, agora);
    if (avisoAtivo) desenharAvisoAgenda();   // janela por cima de qualquer tela
    if (segurandoDesligar) desenharAvisoDesligar();
    desenharFaixaVoz();                      // "Ouvindo..." / "Entendi: ..." (se houver)
    uint32_t t1 = millis();
    enviarMudancas();         // manda para a tela só o pedaço que mudou
    uint32_t t2 = millis();
    precisaDesenhar = false;
    if (!momentoDoToque && strcmp(motivoDesenho, "minuto") != 0)
      Serial.printf("Desenho: motivo = %s\n", motivoDesenho);
    motivoDesenho = "outro";

    // Cronômetro: quanto tempo do toque até a tela mudar, e onde foi gasto
    if (momentoDoToque) {
      Serial.printf("CRONOMETRO: toque->tela %lu ms (desenhar %lu ms, enviar p/ tela %lu ms)\n",
                    (unsigned long)(t2 - momentoDoToque), (unsigned long)(t1 - t0),
                    (unsigned long)(t2 - t1));
      momentoDoToque = 0;
    }
  }

  atualizarLed(wifiOk);

  // Detetive de lentidão: avisa no Monitor Serial se uma volta demorou
  uint32_t duracao = millis() - inicioDaVolta;
  if (duracao > 60)
    Serial.printf("Volta lenta: %lu ms (hora %lu, toque %lu, servidor %lu, avisos %lu)\n",
                  (unsigned long)duracao, (unsigned long)(tInicio - inicioDaVolta),
                  (unsigned long)(tToque - tInicio), (unsigned long)(tServidor - tToque),
                  (unsigned long)(tAvisos - tServidor));

  delay(10);
}
