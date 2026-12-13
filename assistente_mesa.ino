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
#define USAR_DESCANSO false  // true = liga o descanso de tela com fotos de novo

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
#define FONTE_RELOGIO    &JostRelogio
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
  "&current=temperature_2m,apparent_temperature,weather_code,relative_humidity_2m,pressure_msl,"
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
const uint16_t AZUL_LUA  = 0x19CB;
const uint16_t VERDE     = 0x07E0;
const uint16_t VERDE_ESC = 0x0400;
const uint16_t VERDE_TUR = 0x2CF1;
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
const char *MESES_CURTOS[] = {"Jan", "Fev", "Mar", "Abr", "Mai", "Jun",
                              "Jul", "Ago", "Set", "Out", "Nov", "Dez"};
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
// ---------- Tema das telas (conceito "Assistente ESP32": azul-ardósia escuro) ----------
const uint16_t TEMA_FUNDO   = 0x08A4;  // #0E1420 fundo da tela
const uint16_t TEMA_PAINEL  = 0x10E5;  // #161E2C barras de cima e de baixo
const uint16_t TEMA_CARTAO  = 0x1926;  // #1C2536 fundo dos blocos
const uint16_t TEMA_BORDA   = 0x29C9;  // #2E3A4F contorno dos blocos
const uint16_t TEMA_TEXTO   = 0xF7BF;  // #F1F5F9 texto principal
const uint16_t TEMA_TEXTO2  = 0x9517;  // #94A3B8 texto secundário (cinza-azulado)
const uint16_t TEMA_AZUL    = 0x3C1E;  // #3B82F6 destaque (botão principal)
const uint16_t TEMA_VERDE   = 0x262B;  // #22C55E
const uint16_t TEMA_VERDE_F = 0x11E5;  // #143D2B fundo do selo "livre"
const uint16_t TEMA_CORAL   = 0xF349;  // #F26B4F foco do Pomodoro, desligar
const uint16_t TEMA_AMARELO = 0xFE62;  // #FACC15 sol
const uint16_t CARTAO   = TEMA_CARTAO;
const uint16_t CONTORNO = TEMA_BORDA;

const int W = 320, H = 240;   // tela deitada (paisagem)

// ---------- Tipos do Pomodoro ----------
// (precisam vir ANTES da primeira função: a IDE do Arduino cria sozinha
//  os "anúncios" das funções logo antes dela, e eles usam estes tipos)
enum Fase   { FOCO, PAUSA, PAUSA_LONGA };
enum Estado { PARADO, RODANDO, PAUSADO };

// ---------- Botões: posição (x, y) e tamanho (largura, altura) ----------
struct Botao { int x, y, w, h; };
// Tela INICIO (Dashboard)
const Botao BT_NOTURNO    = {232,   0,  30, 24 };  // lua na barra de cima (modo noturno)
const Botao BT_DESLIGAR   = {286,   0,  34, 24 };  // ⏻ na barra de cima (segurar 2 s)
const Botao AREA_CLIMA    = {166,  30, 148, 78 };  // bloco do clima  -> tela Clima
const Botao CARTAO_AGENDA = {166, 112, 148, 80 };  // bloco da agenda -> tela Agenda
#define ABA_Y 196                                  // barra de abas embaixo
const Botao ABA_AGENDA    = {  0, ABA_Y, 80, 44 };
const Botao ABA_TAREFAS   = { 80, ABA_Y, 80, 44 };
const Botao ABA_CLIMA     = {160, ABA_Y, 80, 44 };
const Botao ABA_POMODORO  = {240, ABA_Y, 80, 44 };

// Barra de botões embaixo das outras telas
#define BARRA_Y 200
const Botao BT_HOME       = {246, 206,  68, 28 };  // todas: voltar ao início
const Botao BT_ADICIONAR  = {  6, 206, 104, 28 };  // Tarefas
const Botao BT_LIMPAR     = {116, 206,  80, 28 };  // Tarefas: limpar feitas
const Botao BT_ATUALIZAR  = {  6, 206, 110, 28 };  // Agenda
const Botao BT_PLAY       = {  6, 206,  62, 28 };  // Pomodoro
const Botao BT_PAUSA      = { 72, 206,  70, 28 };
const Botao BT_REINICIAR  = {146, 206,  94, 28 };

// Lista de tarefas: começa abaixo do cabeçalho e termina antes da barra de baixo
#define LISTA_TOPO 42
#define LISTA_FIM  198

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
bool popupEndereco = false;     // Tarefas > "Adicionar": mostra o endereço para o celular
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
  float sensacao;         // sensação térmica
  time_t atualizadoEm;    // quando buscamos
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

// Bloco: cartão com cantos redondos e contorno fino (o estilo de todas as telas)
// Contorno de 2 pixels (duas linhas, uma dentro da outra)
void contornoGrosso(int x, int y, int w, int h, uint16_t cor) {
  gfx->drawRoundRect(x, y, w, h, 8, cor);
  gfx->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 7, cor);
}

void desenharBloco(int x, int y, int w, int h) {
  gfx->fillRoundRect(x, y, w, h, 6, TEMA_CARTAO);
  gfx->drawRoundRect(x, y, w, h, 6, TEMA_BORDA);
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
  gfx->fillRect(0, 0, W, 28, TEMA_PAINEL);
  gfx->drawFastHLine(0, 28, W, TEMA_BORDA);
  escrever(titulo, 10, 20, FONTE_TEXTO, TEMA_TEXTO);
  int w = larguraDe(direita, FONTE_PEQUENA);
  escrever(direita, W - 10 - w, 19, FONTE_PEQUENA, corDireita);
}

// Barra de baixo (onde ficam os botões das telas internas)
void desenharBarraBaixo() {
  gfx->fillRect(0, BARRA_Y, W, H - BARRA_Y, TEMA_PAINEL);
  gfx->drawFastHLine(0, BARRA_Y, W, TEMA_BORDA);
}

// Símbolos pequenos (12 px) desenhados com linhas, para os botões com texto
enum Simbolo { SIM_NADA, SIM_PLAY, SIM_PAUSA, SIM_REINICIAR, SIM_CASA, SIM_X, SIM_MAIS };

void desenharSimbolo(int s, int cx, int cy, uint16_t c) {
  switch (s) {
    case SIM_PLAY:
      gfx->fillTriangle(cx - 4, cy - 6, cx - 4, cy + 6, cx + 6, cy, c);
      break;
    case SIM_PAUSA:
      gfx->fillRect(cx - 5, cy - 6, 3, 12, c);
      gfx->fillRect(cx + 2, cy - 6, 3, 12, c);
      break;
    case SIM_MAIS:
      gfx->fillRect(cx - 6, cy - 1, 13, 2, c);
      gfx->fillRect(cx - 1, cy - 6, 2, 13, c);
      break;
    case SIM_X:
      for (int d = 0; d < 2; d++) {
        gfx->drawLine(cx - 5 + d, cy - 5, cx + 4 + d, cy + 5, c);
        gfx->drawLine(cx + 4 + d, cy - 5, cx - 5 + d, cy + 5, c);
      }
      break;
    case SIM_CASA:                                   // telhado + paredes + porta
      gfx->drawLine(cx - 7, cy - 1, cx, cy - 7, c);
      gfx->drawLine(cx, cy - 7, cx + 7, cy - 1, c);
      gfx->drawLine(cx - 7, cy, cx, cy - 6, c);
      gfx->drawLine(cx, cy - 6, cx + 7, cy, c);
      gfx->drawRect(cx - 5, cy - 1, 11, 8, c);
      gfx->fillRect(cx - 1, cy + 3, 3, 4, c);
      break;
    case SIM_REINICIAR:                              // círculo quase fechado com seta
      gfx->drawArc(cx, cy, 6, 5, 300, 360, c);
      gfx->drawArc(cx, cy, 6, 5, 0, 230, c);
      gfx->fillTriangle(cx - 1, cy - 6, cx + 4, cy - 10, cx + 4, cy - 2, c);
      break;
  }
}

// Botão com símbolo + texto. "destaque" = botão principal (azul cheio)
void desenharBotaoTexto(const Botao &b, int simbolo, const char *rotulo, bool destaque) {
  gfx->fillRoundRect(b.x, b.y, b.w, b.h, 6, destaque ? TEMA_AZUL : TEMA_CARTAO);
  gfx->drawRoundRect(b.x, b.y, b.w, b.h, 6, destaque ? TEMA_AZUL : TEMA_BORDA);
  Fonte f(FONTE_TEXTO);
  int espSimbolo = simbolo ? 18 : 0;
  int total = espSimbolo + larguraDe(rotulo, f);
  if (total > b.w - 10) {                          // não coube: letra menor
    f = Fonte(FONTE_PEQUENA);
    total = espSimbolo + larguraDe(rotulo, f);
  }
  int x0 = b.x + (b.w - total) / 2;
  if (simbolo) desenharSimbolo(simbolo, x0 + 6, b.y + b.h / 2, TEMA_TEXTO);
  escrever(rotulo, x0 + espSimbolo, b.y + b.h / 2 + 5, f, TEMA_TEXTO);
}

// Ícones da barra de cima e das abas
void desenharIconeWifi(int cx, int cy, bool ok) {
  uint16_t c = TEMA_TEXTO2;                        // cinza como os outros ícones da barra
  gfx->drawArc(cx, cy + 6, 11, 9, 225, 315, c);
  gfx->drawArc(cx, cy + 6, 7, 5, 225, 315, c);
  gfx->fillCircle(cx, cy + 5, 2, c);
  if (!ok) {                                       // sem Wi-Fi: um "x" vermelho
    gfx->drawLine(cx + 5, cy - 6, cx + 11, cy, TEMA_CORAL);
    gfx->drawLine(cx + 11, cy - 6, cx + 5, cy, TEMA_CORAL);
  }
}

void desenharIconeLua(int cx, int cy, bool ligado, uint16_t fundo) {
  gfx->fillCircle(cx, cy, 7, ligado ? TEMA_AMARELO : TEMA_TEXTO2);
  gfx->fillCircle(cx + 4, cy - 3, 6, fundo);      // "morde" a bolinha = lua crescente
}

void desenharIconeCalendario(int cx, int cy, uint16_t c) {
  gfx->drawRoundRect(cx - 9, cy - 7, 18, 16, 2, c);
  gfx->fillRect(cx - 9, cy - 7, 18, 4, c);
  gfx->fillRect(cx - 5, cy - 10, 2, 5, c);
  gfx->fillRect(cx + 3, cy - 10, 2, 5, c);
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 2; j++) gfx->fillRect(cx - 6 + i * 5, cy - 1 + j * 4, 2, 2, c);
}

void desenharIconeCheck(int cx, int cy, uint16_t c) {
  gfx->drawRoundRect(cx - 8, cy - 8, 17, 17, 3, c);
  for (int d = 0; d < 2; d++) {
    gfx->drawLine(cx - 4, cy + d, cx - 1, cy + 3 + d, c);
    gfx->drawLine(cx - 1, cy + 3 + d, cx + 5, cy - 4 + d, c);
  }
}

void desenharSolzinho(int cx, int cy, uint16_t c) {
  gfx->fillCircle(cx, cy, 4, c);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    gfx->drawLine(cx + cosf(a) * 6, cy + sinf(a) * 6, cx + cosf(a) * 8, cy + sinf(a) * 8, c);
  }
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


// =====================================================================
//  TELA DO TEMPO (abre ao tocar no clima da tela inicial)
//  Estilo "blocos": cada informação num cartão com contorno dourado.
// =====================================================================
#define ICONES_TEMPO_P u8g2_font_open_iconic_weather_2x_t   // ícones pequenos (16 px)

const char *DIAS_CURTOS[] = {"Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"};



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
  char buf[48], txt[TAM_TEXTO + 4];
  gfx->fillScreen(TEMA_FUNDO);
  Clima c = clima;
  buf[0] = 0;
  if (c.ok && c.atualizadoEm > 0) {
    char hora[12];
    formatarHora(c.atualizadoEm, hora);
    snprintf(buf, sizeof(buf), "Atualizado: %s", hora);
  }
  desenharBarraTopo("Clima - Previsão", buf, TEMA_TEXTO2);
  desenharBarraBaixo();
  desenharBotaoTexto(BT_HOME, SIM_CASA, "Home", false);
  if (!c.ok) {
    centro("Buscando o tempo...", 120, FONTE_TEXTO, TEMA_TEXTO2);
    return;
  }
  bool noite = temHora && (agora.tm_hour >= 18 || agora.tm_hour < 6);

  // ----- Bloco principal: o tempo agora -----
  desenharBloco(6, 34, 150, 80);
  uint16_t cor;
  const char *descricao = descreverTempo(c.codigo, cor);
  desenharIcone(ICONES_TEMPO, iconeDoTempo(c.codigo, noite), 14, 42, cor);
  sprintf(buf, "%.0f°C", c.temperatura);
  escrever(buf, 54, 68, FONTE_TEMP, TEMA_TEXTO);
  cortarParaCaber(descricao, txt, 134, FONTE_TEXTO);
  escrever(txt, 14, 92, FONTE_TEXTO, TEMA_TEXTO);
  snprintf(buf, sizeof(buf), "Sensação %.0f° · %.0f°/%.0f°", c.sensacao, c.maxima, c.minima);
  cortarParaCaber(buf, txt, 136, FONTE_PEQUENA);
  escrever(txt, 14, 108, FONTE_PEQUENA, TEMA_TEXTO2);

  // ----- Bloco dos detalhes: umidade, pressão, chuva, vento -----
  desenharBloco(162, 34, 152, 80);
  const char *rotulos[4] = {"Umidade", "Pressão", "Chuva hoje", "Vento"};
  char valores[4][20];
  snprintf(valores[0], 20, "%d%%", c.umidade);
  snprintf(valores[1], 20, "%.0f hPa", c.pressao);
  snprintf(valores[2], 20, "%d%%", c.chanceChuva);
  snprintf(valores[3], 20, "%.0f km/h %s", c.vento, pontoCardeal(c.ventoDe));
  for (int i = 0; i < 4; i++) {
    int yb = 53 + i * 18;
    escrever(rotulos[i], 170, yb, FONTE_PEQUENA, TEMA_TEXTO2);
    uint16_t corValor = (i == 2 && c.chanceChuva >= 50) ? TEMA_AZUL : TEMA_TEXTO;
    escrever(valores[i], 306 - larguraDe(valores[i], FONTE_PEQUENA), yb, FONTE_PEQUENA, corValor);
  }

  // ----- Previsão: um bloco por dia -----
  for (int i = 0; i < 4; i++) {
    const DiaPrevisao &d = c.dias[i];
    int x = 6 + i * 78, cx = x + 37;
    desenharBloco(x, 120, 74, 74);
    centroEm(i == 0 ? "Amanhã" : DIAS_CURTOS[d.diaSemana], cx, 138, FONTE_PEQUENA, TEMA_TEXTO);
    uint16_t corDia;
    descreverTempo(d.codigo, corDia);
    desenharIcone(ICONES_TEMPO_P, iconeDoTempo(d.codigo, false), cx - 8, 146, corDia);
    sprintf(buf, "%.0f°-%.0f°", d.minima, d.maxima);
    centroEm(buf, cx, 176, FONTE_PEQUENA, TEMA_TEXTO2);
    if (d.chanceChuva >= 30) {                       // vale a pena mostrar a chuva
      sprintf(buf, "%d%%", d.chanceChuva);
      centroEm(buf, cx, 190, FONTE_PEQUENA, TEMA_AZUL);
    }
  }

  // ----- Barra de baixo: sol e lua -----
  desenharSolzinho(14, 220, TEMA_AMARELO);
  snprintf(buf, sizeof(buf), "%s/%s", c.nascer, c.por);
  escrever(buf, 26, 225, FONTE_PEQUENA, TEMA_TEXTO2);
  float f = faseDaLua();
  desenharLua(114, 220, 7, f);
  int luz = (1 - cosf(2 * PI * f)) * 50 + 0.5f;    // % iluminada
  snprintf(buf, sizeof(buf), "%s %d%%", nomeDaFaseLua(f), luz);
  cortarParaCaber(buf, txt, BT_HOME.x - 128, FONTE_PEQUENA);
  escrever(txt, 126, 225, FONTE_PEQUENA, TEMA_TEXTO2);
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
  if (f == FOCO)  return TEMA_CORAL;
  if (f == PAUSA) return TEMA_VERDE;
  return TEMA_AZUL;
}

// "Reiniciar": volta o relógio da fase atual para o começo (parado)
void reiniciarFase() {
  estado = PARADO;
  restanteGuardado = duracaoDaFase(fase);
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
  novo.sensacao    = doc["current"]["apparent_temperature"];
  novo.atualizadoEm = time(nullptr);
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
  char buf[48];
  gfx->fillScreen(TEMA_FUNDO);
  bool noite = temHora && (agora.tm_hour >= 18 || agora.tm_hour < 6);

  // ----- Barra de cima: cidade e hora | lua (modo noturno), Wi-Fi, desligar -----
  gfx->fillRect(0, 0, W, 24, TEMA_PAINEL);
  gfx->drawFastHLine(0, 24, W, TEMA_BORDA);
  if (temHora) snprintf(buf, sizeof(buf), "Uberlândia · %02d:%02d", agora.tm_hour, agora.tm_min);
  else         strcpy(buf, "Uberlândia");
  escrever(buf, 10, 17, FONTE_PEQUENA, TEMA_TEXTO2);
  desenharIconeLua(BT_NOTURNO.x + 15, 12, modoNoturno, TEMA_PAINEL);
  desenharIconeWifi(272, 11, wifiOk);
  desenharIconeDesligar(BT_DESLIGAR.x + 17, 13, TEMA_TEXTO2);   // cinza: cor só no "Desligando..."

  // ----- Relógio grande e data (lado esquerdo) -----
  const int CX = 83;
  if (!temHora) {
    centroEm("--:--", CX, 116, FONTE_RELOGIO, TEMA_TEXTO2);
    centroEm("buscando hora...", CX, 144, FONTE_PEQUENA, TEMA_TEXTO2);
  } else {
    sprintf(buf, "%02d:%02d", agora.tm_hour, agora.tm_min);
    centroEm(buf, CX, 116, FONTE_RELOGIO, TEMA_TEXTO);
    snprintf(buf, sizeof(buf), "%s, %d %s", DIAS[agora.tm_wday], agora.tm_mday,
             MESES_CURTOS[agora.tm_mon]);
    centroEm(buf, CX, 144, FONTE_TEXTO, TEMA_TEXTO2);
  }

  // ----- Bloco do clima (tocar abre a tela Clima) -----
  Clima c = clima;   // copia, para não mudar no meio do desenho
  const Botao &bc = AREA_CLIMA;
  desenharBloco(bc.x, bc.y, bc.w, bc.h);
  int x0 = bc.x + 8;
  if (!c.ok) {
    escrever("buscando clima...", x0, bc.y + 44, FONTE_PEQUENA, TEMA_TEXTO2);
  } else {
    uint16_t cor;
    const char *descricao = descreverTempo(c.codigo, cor);
    desenharIcone(ICONES_TEMPO, iconeDoTempo(c.codigo, noite), x0, bc.y + 6, cor);
    sprintf(buf, "%.0f°C", c.temperatura);
    escrever(buf, x0 + 40, bc.y + 32, FONTE_TEMP, TEMA_TEXTO);
    char desc[TAM_TEXTO + 4];
    cortarParaCaber(descricao, desc, bc.w - 16, FONTE_PEQUENA);
    escrever(desc, x0, bc.y + 55, FONTE_PEQUENA, TEMA_TEXTO);
    sprintf(buf, "Máx %.0f° Mín %.0f° · %d%%", c.maxima, c.minima, c.chanceChuva);
    cortarParaCaber(buf, desc, bc.w - 16, FONTE_PEQUENA);
    escrever(desc, x0, bc.y + 71, FONTE_PEQUENA, c.chanceChuva >= 50 ? TEMA_AZUL : TEMA_TEXTO2);
  }

  // ----- Bloco da agenda (tocar abre a tela Agenda) -----
  desenharCartaoAgenda();

  // ----- Abas embaixo: Agenda | Tarefas | Clima | Pomodoro -----
  gfx->fillRect(0, ABA_Y, W, H - ABA_Y, TEMA_PAINEL);
  gfx->drawFastHLine(0, ABA_Y, W, TEMA_BORDA);
  const int IY = ABA_Y + 17, LY = ABA_Y + 39;   // meio do ícone / linha do nome

  desenharIconeCalendario(40, IY, TEMA_TEXTO2);
  centroEm("Agenda", 40, LY, FONTE_PEQUENA, TEMA_TEXTO2);

  desenharIconeCheck(120, IY, TEMA_TEXTO2);
  centroEm("Tarefas", 120, LY, FONTE_PEQUENA, TEMA_TEXTO2);
  int pendentes = tarefasPendentes();
  if (pendentes > 0) {                 // bolinha com o número de tarefas pendentes
    int bx = 120 + 12, by = IY - 9;
    gfx->fillCircle(bx, by, 8, VERDE_TUR);
    sprintf(buf, "%d", pendentes);
    int16_t x1;
    int w = larguraDe(buf, FONTE_PEQUENA, &x1);
    escrever(buf, bx - w / 2 - x1, by + 5, FONTE_PEQUENA, PRETO);
  }

  if (c.ok) {
    uint16_t cor;
    descreverTempo(c.codigo, cor);
    desenharIcone(ICONES_TEMPO_P, iconeDoTempo(c.codigo, noite), 192, IY - 8, cor);
  } else {
    desenharIcone(ICONES_TEMPO_P, IC_SOL_NUVEM, 192, IY - 8, TEMA_TEXTO2);
  }
  centroEm("Clima", 200, LY, FONTE_PEQUENA, TEMA_TEXTO2);

  // Pomodoro: tomate; contando = mostra o tempo que falta e uma risca colorida em cima
  desenharTomate(280, IY + 1, 7);
  if (alerta) {
    bool aceso = (millis() / 400) % 2;
    gfx->fillRect(250, ABA_Y + 1, 60, 2, aceso ? TEMA_CORAL : TEMA_PAINEL);
    centroEm("Acabou!", 280, LY, FONTE_PEQUENA, aceso ? TEMA_CORAL : TEMA_TEXTO2);
  } else if (estado == RODANDO || estado == PAUSADO) {
    uint16_t cor = estado == PAUSADO ? TEMA_TEXTO2 : corDaFase(fase);
    gfx->fillRect(250, ABA_Y + 1, 60, 2, cor);
    formatarRestante(buf);
    centroEm(buf, 280, LY, FONTE_PEQUENA, cor);
  } else {
    centroEm("Pomodoro", 280, LY, FONTE_PEQUENA, TEMA_TEXTO2);
  }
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

// Caixinha de marcar: vazia, ou cheia com um "v" desenhado
void desenharCaixa(int x, int y, bool marcada) {   // caixinha de 14x14
  if (marcada) {
    gfx->fillRoundRect(x, y, 14, 14, 3, TEMA_BORDA);
    for (int d = 0; d < 2; d++) {                  // 2 linhas = traço mais grosso
      gfx->drawLine(x + 3, y + 7 + d, x + 5, y + 10 + d, TEMA_TEXTO);
      gfx->drawLine(x + 5, y + 10 + d, x + 11, y + 3 + d, TEMA_TEXTO);
    }
  } else {
    gfx->drawRoundRect(x, y, 14, 14, 3, TEMA_TEXTO2);
  }
}

// Altura de cada linha da lista (encolhe quando há muitas tarefas)
int passoDaLista() {
  if (qtdTarefas == 0) return 32;
  int p = (LISTA_FIM - LISTA_TOPO) / qtdTarefas;
  return p > 32 ? 32 : p;
}

void desenharTelaTarefas(bool temHora, struct tm &agora) {
  char buf[TAM_TEXTO + 4];
  gfx->fillScreen(TEMA_FUNDO);
  String ip = WiFi.localIP().toString();

  // Cabeçalho: título, endereço da página e o selo "N pendentes"
  gfx->fillRect(0, 0, W, 36, TEMA_PAINEL);
  gfx->drawFastHLine(0, 36, W, TEMA_BORDA);
  escrever("Tarefas", 10, 17, FONTE_TEXTO, TEMA_TEXTO);
  String enderecos = "assistente.local · " + ip;     // nome fácil (mDNS) e o IP
  escrever(enderecos.c_str(), 10, 31, FONTE_PEQUENA, TEMA_TEXTO2);
  int pendentes = tarefasPendentes();
  if (qtdTarefas > 0) {
    if (pendentes > 0) snprintf(buf, sizeof(buf), "%d pendente%s", pendentes, pendentes > 1 ? "s" : "");
    else               strcpy(buf, "tudo feito!");
    int w = larguraDe(buf, FONTE_PEQUENA);
    gfx->fillRoundRect(W - 22 - w, 8, w + 14, 20, 10, TEMA_CARTAO);
    gfx->drawRoundRect(W - 22 - w, 8, w + 14, 20, 10, TEMA_BORDA);
    escrever(buf, W - 15 - w, 22, FONTE_PEQUENA, pendentes > 0 ? TEMA_TEXTO : TEMA_VERDE);
  }

  if (qtdTarefas == 0) {
    centro("Nenhuma tarefa :)", 100, FONTE_DESTAQUE, TEMA_TEXTO2);
    centro("Toque em Adicionar para ver", 134, FONTE_PEQUENA, TEMA_TEXTO2);
    centro("como incluir pelo celular", 152, FONTE_PEQUENA, TEMA_TEXTO2);
  } else {
    int passo = passoDaLista();
    bool grande = passo >= 24;                     // muitas tarefas = letra menor
    Fonte f = grande ? Fonte(FONTE_TEXTO) : Fonte(FONTE_PEQUENA);
    for (int i = 0; i < qtdTarefas; i++) {
      int y = LISTA_TOPO + i * passo, h = passo - 4;
      desenharBloco(8, y, W - 16, h);
      desenharCaixa(16, y + (h - 14) / 2, tarefas[i].feita);
      cortarParaCaber(tarefas[i].texto, buf, W - 60, f);
      int yb = y + h / 2 + (grande ? 6 : 5);
      escrever(buf, 38, yb, f, tarefas[i].feita ? TEMA_TEXTO2 : TEMA_TEXTO);
      if (tarefas[i].feita)                        // risca a tarefa feita
        gfx->drawFastHLine(38, yb - (grande ? 5 : 4), larguraDe(buf, f), TEMA_TEXTO2);
    }
  }

  desenharBarraBaixo();
  desenharBotaoTexto(BT_ADICIONAR, SIM_MAIS, "Adicionar", true);
  desenharBotaoTexto(BT_LIMPAR, SIM_X, "Limpar", false);
  desenharBotaoTexto(BT_HOME, SIM_CASA, "Home", false);

  if (popupEndereco) {                             // janelinha do "Adicionar"
    String outro = "ou http://" + ip;
    gfx->fillRoundRect(24, 46, 272, 136, 8, TEMA_CARTAO);
    contornoGrosso(24, 46, 272, 136, TEMA_AZUL);
    centro("Adicione pelo celular:", 76, FONTE_TEXTO, TEMA_TEXTO);
    centro("http://assistente.local", 106, FONTE_DESTAQUE, TEMA_AZUL);   // o "alias"
    centro(outro.c_str(), 128, FONTE_PEQUENA, TEMA_TEXTO2);           // se o nome não abrir
    centro("(na mesma rede Wi-Fi)", 146, FONTE_PEQUENA, TEMA_TEXTO2);
    centro("toque para fechar", 172, FONTE_PEQUENA, TEMA_TEXTO2);
  }
}

// =====================================================================
//  TELA POMODORO (desenha tudo do zero na folha invisível)
// =====================================================================
void desenharTelaPomodoro(bool temHora, struct tm &agora) {
  char buf[48];
  gfx->fillScreen(TEMA_FUNDO);

  // Em qual foco do "pacote" de 4 estamos (depois do 4º vem a pausa longa)
  int ciclo = (fase == FOCO) ? focosSeguidos % FOCOS_ATE_PAUSA_LONGA + 1
                             : (focosSeguidos + FOCOS_ATE_PAUSA_LONGA - 1) % FOCOS_ATE_PAUSA_LONGA + 1;
  snprintf(buf, sizeof(buf), "Ciclo %d/%d", ciclo, FOCOS_ATE_PAUSA_LONGA);
  desenharBarraTopo("Pomodoro", buf, TEMA_TEXTO2);

  // Anel: a parte colorida é o tempo que ainda falta (começa no topo)
  const int CX = W / 2, CY = 110, R = 62, ESP = 8;
  uint16_t cor = (estado == PAUSADO) ? TEMA_TEXTO2 : corDaFase(fase);
  gfx->fillArc(CX, CY, R, R - ESP, 0, 360, TEMA_BORDA);
  float ang = 360.0f * restante() / duracaoDaFase(fase);
  if (ang > 0.5f) {
    if (ang <= 90) {
      gfx->fillArc(CX, CY, R, R - ESP, 270, 270 + ang, cor);
    } else {                                       // passa do "zero grau": 2 pedaços
      gfx->fillArc(CX, CY, R, R - ESP, 270, 360, cor);
      gfx->fillArc(CX, CY, R, R - ESP, 0, ang - 90, cor);
    }
  }
  formatarRestante(buf);
  centroEm(buf, CX, CY + 10, FONTE_TEMP, estado == PAUSADO ? TEMA_TEXTO2 : TEMA_TEXTO);
  bool apagado = alerta && ((millis() / 400) % 2);     // pisca quando o tempo acaba
  if (!apagado) centroEm(nomeDaFase(fase), CX, CY + 32, FONTE_PEQUENA, cor);

  // Linha de informações
  snprintf(buf, sizeof(buf), "Ciclos hoje: %d", ciclosHoje);
  escrever(buf, 10, 192, FONTE_PEQUENA, TEMA_TEXTO2);
  const char *proxima;
  int minutos;
  if (fase == FOCO) {
    bool longa = (focosSeguidos + 1) % FOCOS_ATE_PAUSA_LONGA == 0;
    proxima = longa ? "Pausa longa" : "Pausa";
    minutos = longa ? MINUTOS_PAUSA_LONGA : MINUTOS_PAUSA;
  } else {
    proxima = "Foco";
    minutos = MINUTOS_FOCO;
  }
  snprintf(buf, sizeof(buf), "Próximo: %s (%d min)", proxima, minutos);
  escrever(buf, W - 10 - larguraDe(buf, FONTE_PEQUENA), 192, FONTE_PEQUENA, TEMA_TEXTO2);

  // Botões: o que dá para fazer agora fica em azul
  desenharBarraBaixo();
  desenharBotaoTexto(BT_PLAY,      SIM_PLAY,      "Play",      estado != RODANDO);
  desenharBotaoTexto(BT_PAUSA,     SIM_PAUSA,     "Pausa",     estado == RODANDO);
  desenharBotaoTexto(BT_REINICIAR, SIM_REINICIAR, "Reiniciar", false);
  desenharBotaoTexto(BT_HOME,      SIM_CASA,      "Home",      false);
}

// =====================================================================
//  AGENDA: cartão na tela inicial, tela completa e aviso
// =====================================================================


void desenharCartaoAgenda() {
  const Botao &b = CARTAO_AGENDA;
  desenharBloco(b.x, b.y, b.w, b.h);
  int x0 = b.x + 8;
  escrever("Agenda", x0, b.y + 20, FONTE_TEXTO, TEMA_TEXTO);

  if (!agendaConfigurada()) {
    escrever("não configurada", x0, b.y + 44, FONTE_PEQUENA, TEMA_TEXTO2);
    return;
  }
  if (!agendaOk) {
    escrever("buscando...", x0, b.y + 44, FONTE_PEQUENA, TEMA_TEXTO2);
    return;
  }

  // Até 2 compromissos de HOJE que ainda não acabaram
  Evento lista[MAX_EVENTOS];
  int n = copiarEventos(lista);
  time_t agora = time(nullptr);
  int mostrados = 0, deAmanha = -1;
  char hora[12], titulo[TAM_TEXTO + 4];
  for (int i = 0; i < n && mostrados < 2; i++) {
    if (lista[i].fim <= agora) continue;
    int dia = diaRelativo(lista[i].inicio);
    if (dia <= 0) {
      int yb = b.y + 44 + mostrados * 20;
      bool acontecendo = !lista[i].diaInteiro && lista[i].inicio <= agora;
      if (lista[i].diaInteiro) strcpy(hora, "Dia");
      else                     formatarHora(lista[i].inicio, hora);
      escrever(hora, x0, yb, FONTE_PEQUENA, acontecendo ? TEMA_VERDE : TEMA_AZUL);
      cortarParaCaber(lista[i].titulo, titulo, b.w - 56, FONTE_PEQUENA);
      escrever(titulo, x0 + 40, yb, FONTE_PEQUENA, TEMA_TEXTO);
      mostrados++;
    } else if (dia == 1 && deAmanha < 0) {
      deAmanha = i;
    }
  }

  if (mostrados == 0) {
    // Selo verde "livre" (com um "v" desenhado, se couber)
    const char *txt = deAmanha < 0 ? "Livre hoje e amanhã" : "Livre hoje";
    gfx->fillRoundRect(x0 - 2, b.y + 30, b.w - 12, 22, 5, TEMA_VERDE_F);
    escrever(txt, x0 + 4, b.y + 45, FONTE_PEQUENA, TEMA_VERDE);
    int tx = x0 + 4 + larguraDe(txt, FONTE_PEQUENA) + 6;
    if (tx + 9 < b.x + b.w - 8) {
      gfx->drawLine(tx, b.y + 40, tx + 3, b.y + 43, TEMA_VERDE);
      gfx->drawLine(tx + 3, b.y + 43, tx + 9, b.y + 36, TEMA_VERDE);
    }
    if (deAmanha >= 0) {                            // o primeiro de amanhã, em cinza
      char linha[TAM_TEXTO + 30];
      if (lista[deAmanha].diaInteiro) hora[0] = 0;
      else                            formatarHora(lista[deAmanha].inicio, hora);
      snprintf(linha, sizeof(linha), "Amanhã %s %s", hora, lista[deAmanha].titulo);
      cortarParaCaber(linha, titulo, b.w - 16, FONTE_PEQUENA);
      escrever(titulo, x0, b.y + 70, FONTE_PEQUENA, TEMA_TEXTO2);
    }
  }
}

void desenharTelaAgenda(bool temHora, struct tm &agora) {
  char buf[48];
  gfx->fillScreen(TEMA_FUNDO);
  buf[0] = 0;
  if (agendaAtualizadaEm > 0) {
    char hora[12];
    formatarHora(agendaAtualizadaEm, hora);
    snprintf(buf, sizeof(buf), "Atualizada: %s", hora);
  }
  desenharBarraTopo("Agenda", buf, TEMA_TEXTO2);
  desenharBarraBaixo();
  desenharBotaoTexto(BT_ATUALIZAR, SIM_REINICIAR, "Atualizar", false);
  desenharBotaoTexto(BT_HOME, SIM_CASA, "Home", false);

  if (!agendaConfigurada()) {
    centro("Agenda não configurada", 90, FONTE_DESTAQUE, TEMA_TEXTO2);
    centro("Cole o endereço do script", 130, FONTE_TEXTO, TEMA_TEXTO);
    centro("em segredos.h (AGENDA_URL)", 154, FONTE_TEXTO, TEMA_TEXTO);
    return;
  }
  if (!agendaOk) {
    centro("buscando agenda...", 116, FONTE_TEXTO, TEMA_TEXTO2);
    return;
  }

  Evento lista[MAX_EVENTOS];
  int n = copiarEventos(lista);
  time_t hoje = time(nullptr);
  if (n == 0) {
    gfx->fillRoundRect(30, 92, 260, 38, 8, TEMA_VERDE_F);
    centro("Agenda livre hoje e amanhã!", 117, FONTE_TEXTO, TEMA_VERDE);
    return;
  }

  // Lista: título "Hoje"/"Amanhã" e um bloco por compromisso
  int y = 34, diaAtual = -99;
  char hora[12], titulo[TAM_TEXTO + 4];
  for (int i = 0; i < n && y < 172; i++) {
    int dia = diaRelativo(lista[i].inicio);
    if (dia < 0) dia = 0;                          // começou antes de hoje: conta como hoje
    if (dia != diaAtual) {
      diaAtual = dia;
      escrever(dia == 0 ? "Hoje" : "Amanhã", 10, y + 13, FONTE_PEQUENA, TEMA_TEXTO2);
      y += 18;
      if (y >= 172) break;
    }
    const Evento &e = lista[i];
    bool passou = e.fim <= hoje;
    bool acontecendo = !e.diaInteiro && e.inicio <= hoje && hoje < e.fim;
    desenharBloco(8, y, W - 16, 24);
    uint16_t corHora = passou ? TEMA_TEXTO2 : (acontecendo ? TEMA_VERDE : TEMA_AZUL);
    if (e.diaInteiro) escrever("dia todo", 16, y + 16, FONTE_PEQUENA, corHora);
    else {
      formatarHora(e.inicio, hora);
      escrever(hora, 16, y + 17, FONTE_TEXTO, corHora);
    }
    cortarParaCaber(e.titulo, titulo, W - 96, FONTE_TEXTO);
    escrever(titulo, 80, y + 17, FONTE_TEXTO, passou ? TEMA_TEXTO2 : TEMA_TEXTO);
    y += 27;
  }
}

// Janela por cima de qualquer tela: "Em 10 min: Dentista"
void desenharAvisoAgenda() {
  char buf[TAM_TEXTO + 20], titulo[TAM_TEXTO + 4], hora[12];
  gfx->fillRoundRect(30, 36, 260, 176, 10, TEMA_CARTAO);
  gfx->drawRoundRect(30, 36, 260, 176, 10, TEMA_AZUL);
  gfx->drawRoundRect(31, 37, 258, 174, 9, TEMA_AZUL);

  long falta = (long)(avisoEvento.inicio - time(nullptr));
  if (falta > 60)      snprintf(buf, sizeof(buf), "Em %ld min", (falta + 59) / 60);
  else if (falta > 0)  strcpy(buf, "Em instantes!");
  else                 strcpy(buf, "Começou!");
  centro(buf, 76, FONTE_FASE, TEMA_AMARELO);

  cortarParaCaber(avisoEvento.titulo, titulo, 236, FONTE_DESTAQUE);
  centro(titulo, 114, FONTE_DESTAQUE, TEMA_TEXTO);

  formatarHora(avisoEvento.inicio, hora);
  snprintf(buf, sizeof(buf), "às %s", hora);
  centro(buf, 146, FONTE_TEXTO, TEMA_TEXTO);

  centro("toque para fechar", 192, FONTE_PEQUENA, TEMA_TEXTO2);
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
    else if (popupEndereco) {          // toque fecha a janelinha do endereço
      popupEndereco = false;
    }
    else if (tela == INICIO) {
      if (dentro(BT_DESLIGAR, x, y)) {
        somClique();
        segurandoDesligar = true;          // o loop confere se continua segurando
        desligarDesde = millis();
      } else if (dentro(BT_NOTURNO, x, y)) {
        somClique();
        definirModoNoturno(!modoNoturno);
      } else if (dentro(AREA_CLIMA, x, y) || dentro(ABA_CLIMA, x, y)) {
        somClique();
        tela = CLIMA;
      } else if (dentro(CARTAO_AGENDA, x, y) || dentro(ABA_AGENDA, x, y)) {
        somClique();
        tela = AGENDA;
      } else if (dentro(ABA_TAREFAS, x, y)) {
        somClique();
        tela = TAREFAS;
      } else if (dentro(ABA_POMODORO, x, y)) {
        somClique();
        tela = POMODORO;
      }
    }
    else if (tela == AGENDA) {
      if (dentro(BT_ATUALIZAR, x, y)) {
        somClique();
        atualizarAgendaAgora();
      } else if (dentro(BT_HOME, x, y)) {
        somClique();
        tela = INICIO;
      }
    }
    else if (tela == CLIMA) {
      if (dentro(BT_HOME, x, y)) {
        somClique();
        tela = INICIO;
      }
    }
    else if (tela == TAREFAS) {
      int passo = passoDaLista();
      int linha = (y - LISTA_TOPO) / passo;        // em qual linha o dedo caiu
      if (y >= LISTA_TOPO && y < BARRA_Y && linha < qtdTarefas) {
        somClique();
        alternarTarefa(linha);
      } else if (dentro(BT_ADICIONAR, x, y)) {
        somClique();
        popupEndereco = true;
      } else if (dentro(BT_LIMPAR, x, y)) {
        somClique();
        limparFeitas();
      } else if (dentro(BT_HOME, x, y)) {
        somClique();
        tela = INICIO;
      }
    }
    else {  // tela POMODORO
      if (dentro(BT_PLAY, x, y)) {
        somClique();
        if (estado != RODANDO) iniciarOuPausar();
      } else if (dentro(BT_PAUSA, x, y)) {
        somClique();
        if (estado == RODANDO) iniciarOuPausar();
      } else if (dentro(BT_REINICIAR, x, y)) {
        somClique();
        reiniciarFase();
      } else if (dentro(BT_HOME, x, y)) {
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
  if (USAR_DESCANSO) iniciarDescanso();   // prepara a primeira foto do descanso de tela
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
  if (USAR_DESCANSO) atualizarDescanso();   // liga/desliga o descanso de tela e troca as fotos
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
