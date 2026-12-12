// =====================================================================
//  descanso.h - DESCANSO DE TELA com fotos aleatórias da internet
//
//  Depois de 5 minutos sem ninguém tocar, a tela mostra fotos bonitas
//  (paisagens, natureza...) que trocam a cada 30 segundos, com o relógio
//  por cima, como a tela de bloqueio do Windows. Um toque volta ao normal.
//
//  As fotos vêm do site gratuito Picsum (picsum.photos, fotos do Unsplash),
//  já no tamanho exato da tela (320 x 240), passando pelo conversor wsrv.nl
//  (veja baixarFoto). Só PAISAGENS, de uma lista escolhida a dedo (FOTOS_PAISAGEM).
//
//  Aqui fica só a parte de BAIXAR e DECODIFICAR a foto, numa tarefa
//  separada (demora uns segundos e não pode travar a tela).
//  Quem desenha e decide quando ligar é o programa principal (.ino).
// =====================================================================
#pragma once
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "esp_jpeg_dec.h"     // decodificador de JPEG da Espressif (já vem com a placa).
                              // Obs.: o outro, "jpeg_decoder.h", usa uma versão antiga gravada
                              // no chip que deixava pontinhos pretos em algumas fotos.

#define DESCANSO_ESPERA  (5UL * 60 * 1000)   // liga depois de 5 min sem toque (nem voz)
#define DESCANSO_TROCA   (5UL * 60 * 1000)   // troca de foto a cada 5 min
#define FOTO_L 320
#define FOTO_A 240
#define FOTO_MAX_BYTES (120 * 1024)          // um JPEG 320x240 tem uns 15 a 40 KB
// Fotos mais "vivas": o conversor wsrv.nl aumenta a saturação (sat, 1 = original)
// e o contraste (con, 0 = original, até 100). Para fotos ao natural, deixe "".
#define FOTO_AJUSTE "&con=10"

// Fotos de PAISAGENS escolhidas a dedo no Picsum (praias, montanhas, lagos,
// florestas, cachoeiras...). São os números ("id") das fotos no site.
// Para ver uma: https://picsum.photos/id/NUMERO/640/480
const uint16_t FOTOS_PAISAGEM[] = {
  10, 11, 12, 13, 14, 15, 16, 17, 28, 29, 37, 46, 49, 54, 62, 66,
  71, 74, 77, 81, 83, 85, 93, 108, 110, 116, 124, 125, 128, 132, 136, 141,
  147, 154, 155, 162, 165, 168, 174, 176, 177, 179, 184, 191, 196, 198, 199, 206,
  213, 215, 216, 218, 231, 235, 243, 244, 247, 251, 255, 256, 260, 261, 270, 271,
  277, 278, 287, 289, 293, 294, 295, 296, 313, 314, 316, 317, 323, 324, 327, 335,
  337, 350, 353, 362, 368, 372, 374, 377, 381, 384, 385, 386, 393, 404, 406, 412,
  413, 416, 423, 424, 426, 432, 434, 440, 443, 447, 450, 456, 458, 461, 465, 466,
  469, 471, 472, 474, 475, 476, 477, 479, 480, 481, 482, 483, 484, 485, 492, 498,
  499, 501, 502, 506, 507, 509, 510, 511, 512, 516, 518, 519, 521, 523, 525, 537,
  538, 542, 543, 544, 547, 549, 553, 557, 558, 559, 560, 563, 564, 565, 566, 568,
  569, 572, 573, 574, 575, 583, 584, 586, 588, 594, 599, 600, 603, 606, 607, 609,
  610, 614, 626, 630, 634, 638, 640, 641, 643, 645, 648, 651, 653, 657, 658, 664,
  666, 667, 675, 676, 678, 684, 685, 688, 689, 695, 699, 700, 701, 702, 704, 705,
  715, 716, 717, 724, 729, 730, 731, 732, 733, 756, 765, 767, 769, 772, 773, 774,
  779, 780, 784, 787, 788, 791, 794, 805, 806, 807, 808, 809, 813, 814, 827, 829,
  830, 845, 846, 848, 849, 851, 852, 853, 865, 866, 867, 869, 870, 871, 872, 873,
  875, 876, 877, 883, 894, 896, 900, 901, 902, 903, 905, 906, 907, 908, 909, 910,
  912, 913, 915, 916, 918, 919, 921, 923, 924, 927, 929, 930, 931, 932, 933, 937,
  938, 941, 944, 950, 955, 960, 961, 970, 973, 980, 981, 982, 984, 986, 987, 988,
  989, 990, 991, 994, 997, 1002, 1011, 1015, 1016, 1018, 1022, 1036, 1037, 1039, 1040, 1043,
  1044, 1045, 1049, 1050, 1051, 1052, 1053, 1055, 1056, 1057, 1061,
};
const int QTD_FOTOS = sizeof(FOTOS_PAISAGEM) / sizeof(FOTOS_PAISAGEM[0]);

// Sorteia como um baralho: embaralha a lista e vai tirando uma por vez;
// só repete alguma foto depois de mostrar todas.
uint16_t sortearFoto() {
  static uint16_t baralho[QTD_FOTOS];
  static int proxima = QTD_FOTOS;
  if (proxima >= QTD_FOTOS) {
    for (int i = 0; i < QTD_FOTOS; i++) baralho[i] = FOTOS_PAISAGEM[i];
    for (int i = QTD_FOTOS - 1; i > 0; i--) {
      int j = esp_random() % (i + 1);
      uint16_t t = baralho[i]; baralho[i] = baralho[j]; baralho[j] = t;
    }
    proxima = 0;
  }
  return baralho[proxima++];
}

// Duas "folhas" de foto na memória extra (PSRAM): uma está na tela,
// a outra recebe a próxima foto enquanto isso.
uint16_t *fotoAtual = nullptr;
uint16_t *fotoProxima = nullptr;
uint8_t  *jpegBaixado = nullptr;              // o arquivo JPEG como veio da internet
volatile bool fotoNovaPronta = false;         // a "fotoProxima" já está pronta para mostrar
bool descansoAtivo = false;                   // o descanso de tela está na tela agora
uint32_t ultimaAtividade = 0;                 // último comando de voz (o toque tem o "toqueEm")
TaskHandle_t tarefaFotoId = nullptr;

// Baixa uma foto aleatória e decodifica para "fotoProxima"
bool baixarFoto() {
  WiFiClientSecure conexao;
  conexao.setInsecure();
  HTTPClient http;
  // O Picsum responde "a foto está em outro endereço" (redirecionamento): seguimos
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  char url[128];
  // O Picsum manda JPEG "progressivo", que o decodificador da placa não abre.
  // Por isso pedimos a foto através do wsrv.nl (conversor gratuito de imagens),
  // que devolve o JPEG "comum".
  uint16_t id = sortearFoto();
  snprintf(url, sizeof(url), "https://wsrv.nl/?url=picsum.photos/id/%u/%d/%d.jpg&output=jpg&q=85" FOTO_AJUSTE,
           id, FOTO_L, FOTO_A);
  if (!http.begin(conexao, url)) return false;
  http.setTimeout(15000);

  // Uma conexão segura por vez (a agenda também usa): poupa memória
  xSemaphoreTake(travaHttps, portMAX_DELAY);
  int resposta = http.GET();
  size_t lidos = 0;
  if (resposta == 200) {
    int total = http.getSize();               // -1 = o site não disse o tamanho
    WiFiClient *fluxo = http.getStreamPtr();
    uint32_t ultimoDado = millis();
    while (lidos < FOTO_MAX_BYTES && (total < 0 || (int)lidos < total)) {
      size_t chegou = fluxo->available();
      if (chegou) {
        lidos += fluxo->readBytes(jpegBaixado + lidos, min(chegou, FOTO_MAX_BYTES - lidos));
        ultimoDado = millis();
      } else if (!http.connected() || millis() - ultimoDado > 5000) {
        break;
      } else {
        vTaskDelay(pdMS_TO_TICKS(5));
      }
    }
  } else {
    Serial.printf("Descanso: erro HTTP %d ao baixar foto\n", resposta);
  }
  http.end();
  xSemaphoreGive(travaHttps);
  if (lidos < 1000) return false;

  // Decodifica o JPEG direto para o formato da tela (RGB565: 2 bytes por ponto)
  jpeg_dec_config_t cfg = DEFAULT_JPEG_DEC_CONFIG();
  cfg.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
  jpeg_dec_handle_t dec = nullptr;
  if (jpeg_dec_open(&cfg, &dec) != JPEG_ERR_OK) return false;
  jpeg_dec_io_t io = {};
  io.inbuf = jpegBaixado;
  io.inbuf_len = lidos;
  jpeg_dec_header_info_t info = {};
  jpeg_error_t err = jpeg_dec_parse_header(dec, &io, &info);
  if (err == JPEG_ERR_OK && info.width == FOTO_L && info.height == FOTO_A) {
    io.outbuf = (uint8_t *)fotoProxima;
    err = jpeg_dec_process(dec, &io);
  }
  jpeg_dec_close(dec);
  if (err != JPEG_ERR_OK || info.width != FOTO_L || info.height != FOTO_A) {
    Serial.printf("Descanso: nao consegui abrir a foto %u (erro %d, %dx%d, %u bytes)\n",
                  id, (int)err, info.width, info.height, (unsigned)lidos);
    return false;
  }
  Serial.printf("Descanso: foto %u pronta (%u KB)\n", id, (unsigned)(lidos / 1024));
  return true;
}

// A tarefa dorme até alguém pedir uma foto; aí baixa (tentando até 3 vezes)
void tarefaFoto(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    for (int tentativa = 0; tentativa < 3 && !fotoNovaPronta; tentativa++) {
      if (WiFi.status() == WL_CONNECTED && baixarFoto()) fotoNovaPronta = true;
      else vTaskDelay(pdMS_TO_TICKS(10000));
    }
  }
}

// Pede para a tarefa preparar a próxima foto (se ainda não tem uma pronta)
void pedirFoto() {
  if (tarefaFotoId && !fotoNovaPronta) xTaskNotifyGive(tarefaFotoId);
}

// A foto que estava sendo preparada passa a ser a "atual" (da tela)
void trocarFoto() {
  uint16_t *t = fotoAtual;
  fotoAtual = fotoProxima;
  fotoProxima = t;
  fotoNovaPronta = false;
  pedirFoto();                                // já começa a buscar a seguinte
}

void iniciarDescanso() {
  // (o decodificador exige que a folha comece num endereço múltiplo de 16)
  fotoAtual   = (uint16_t *)heap_caps_aligned_alloc(16, FOTO_L * FOTO_A * 2, MALLOC_CAP_SPIRAM);
  fotoProxima = (uint16_t *)heap_caps_aligned_alloc(16, FOTO_L * FOTO_A * 2, MALLOC_CAP_SPIRAM);
  jpegBaixado = (uint8_t *)heap_caps_malloc(FOTO_MAX_BYTES, MALLOC_CAP_SPIRAM);
  if (!fotoAtual || !fotoProxima || !jpegBaixado) {
    Serial.println("Descanso: sem memoria para as fotos (desligado)");
    return;
  }
  // https precisa de pilha grande; ela fica na PSRAM para poupar a memória interna
  xTaskCreatePinnedToCoreWithCaps(tarefaFoto, "foto", 12288, nullptr, 1, &tarefaFotoId, 0,
                                  MALLOC_CAP_SPIRAM);
  pedirFoto();                                // deixa a primeira foto já pronta
}
