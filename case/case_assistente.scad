// =====================================================================
//  CASE DO ASSISTENTE DE MESA  (placa ES3C28P, tela 2,8")
//  OpenSCAD — tudo em milímetros. Mude os números lá em cima e aperte F6.
//
//  Peças (escolha em "PECA" e exporte cada uma como .STL):
//    "frente"  - moldura com a janela da tela (imprime com a frente para baixo)
//    "tampa"   - tampa de trás: segura a placa e a bateria, grade do som
//    "suporte" - pezinho que deixa o case inclinado na mesa
//    "tudo"    - só para ver tudo montado (não é para imprimir)
//
//  Medidas tiradas do modelo 3D oficial (lcdwiki.com, ES3C28P_3D.step).
//  Eixos: X = comprimento (USB-C à direita), Y = altura (0 = embaixo),
//         Z = profundidade (0 = frente do case, cresce para trás).
// =====================================================================

PECA = "tudo";

// ---------- Folgas e paredes ----------
FOLGA   = 0.4;    // folga entre a placa e o case (impressão FDM)
PAREDE  = 2.0;    // espessura das paredes
FRENTE  = 2.0;    // espessura da frente
TAMPA   = 2.0;    // espessura da tampa
RAIO    = 3.0;    // arredondado dos cantos

// ---------- Placa (vista de frente, deitada) ----------
PLACA_X = 86;     // comprimento
PLACA_Y = 50;     // altura
PLACA_E = 1.6;    // espessura da placa
TELA_ALT = 4.3;   // da placa até o vidro da tela
PECAS_ATRAS = 4.7;   // peça mais alta atrás da placa (conector)

// Área da tela que acende (a janela da frente)
JANELA = [11.14, 3.2, 69.19, 46.8];   // x0, y0, x1, y1
JANELA_MARGEM = 0.3;

// ---------- Profundidades (Z) ----------
Z_PLACA_FRENTE = FRENTE + TELA_ALT;            // 6.3
Z_PLACA_TRAS   = Z_PLACA_FRENTE + PLACA_E;     // 7.9

// ---------- Alto-falante e bateria (lado a lado, encostados na tampa) ----------
// Atrás da placa há conectores de até 3,4 mm onde eles ficam: deixo 4,2 mm livres.
Z_COMP  = Z_PLACA_TRAS + 4.2;                  // onde começam falante e bateria
FAL     = [28.6, 41, 10.3];    // alto-falante medido: 28,2 x 40,4 x 9,95 mm (+ folga)
FAL_POS = [1.2, 4.5];          // à esquerda (canto de baixo-esquerda)
BAT     = [50.5, 35, 10.5];    // bateria 103450: 34 x 50 x 10 mm (+ folga)
BAT_POS = [31.0, 7.5];         // à direita
Z_TAMPA = Z_COMP + BAT[2] + 0.5;               // onde a tampa encosta por dentro

// ---------- Furos e encaixes ----------
USB_CENTRO = [25, 9];          // USB-C: Y e Z do centro (na parede direita)
USB_TAM    = [13, 7.5];        // largura x altura do furo
SD_FURO    = [28, 42];         // cartão microSD: X de/até (parede de baixo)
BOTOES     = [[82.7, 13.45], [82.7, 36.55]];   // BOOT e RST (furinhos na tampa)
CHAVE_X    = 72;              // chave liga/desliga: posição na parede de baixo
CHAVE_FURO = [6, 2.6];         // furo para o "pino" da chave (tipo SS12D00)
APOIOS     = [[5, 2.4], [82, 3], [5, 47.6], [66, 46]];  // pontos livres atrás da placa
PARAFUSOS_X = [20, 66];        // parafusos M2 nas paredes de cima e de baixo

$fn = 40;

// Caixa por dentro (espaço da placa + folga)
DENTRO = [PLACA_X + 2 * FOLGA, PLACA_Y + 2 * FOLGA];
FORA   = [DENTRO[0] + 2 * PAREDE, DENTRO[1] + 2 * PAREDE];
ORIGEM = [-PAREDE - FOLGA, -PAREDE - FOLGA];    // canto de fora, em relação à placa

module caixa_arredondada(tam, alt, r) {
  hull() for (x = [r, tam[0] - r], y = [r, tam[1] - r])
    translate([x, y, 0]) cylinder(r = r, h = alt);
}

// ---------------------------------------------------------------------
//  FRENTE: moldura + paredes (a placa entra por trás)
// ---------------------------------------------------------------------
module frente() {
  difference() {
    translate([ORIGEM[0], ORIGEM[1], 0]) caixa_arredondada(FORA, Z_TAMPA, RAIO);
    // espaço de dentro
    translate([-FOLGA, -FOLGA, FRENTE]) cube([DENTRO[0], DENTRO[1], Z_TAMPA]);
    // janela da tela, com chanfro de 45° para fora (fica mais bonito)
    m = JANELA_MARGEM;
    hull() {
      translate([JANELA[0] - m, JANELA[1] - m, FRENTE - 0.01])
        cube([JANELA[2] - JANELA[0] + 2 * m, JANELA[3] - JANELA[1] + 2 * m, 0.02]);
      translate([JANELA[0] - m - FRENTE, JANELA[1] - m - FRENTE, -0.01])
        cube([JANELA[2] - JANELA[0] + 2 * m + 2 * FRENTE, JANELA[3] - JANELA[1] + 2 * m + 2 * FRENTE, 0.02]);
    }
    // furo do USB-C (parede direita)
    translate([PLACA_X - 1, USB_CENTRO[0], USB_CENTRO[1]])
      rotate([0, 90, 0]) hull() for (d = [-1, 1])
        translate([0, d * (USB_TAM[0] / 2 - USB_TAM[1] / 2), 0]) cylinder(d = USB_TAM[1], h = PAREDE + FOLGA + 2);
    // fenda do cartão microSD (parede de baixo)
    translate([SD_FURO[0], -PAREDE - FOLGA - 1, Z_PLACA_TRAS - 0.2])
      cube([SD_FURO[1] - SD_FURO[0], PAREDE + 2, 3.8]);
    // furo da chave liga/desliga (parede de baixo, perto da tampa)
    translate([CHAVE_X - CHAVE_FURO[0] / 2, -PAREDE - FOLGA - 1, Z_TAMPA - 6 - CHAVE_FURO[1] / 2])
      cube([CHAVE_FURO[0], PAREDE + 2, CHAVE_FURO[1]]);
    // furos dos parafusos M2 (paredes de cima e de baixo)
    for (x = PARAFUSOS_X, lado = [0, 1])
      translate([x, lado ? PLACA_Y + FOLGA - 1 : -PAREDE - FOLGA - 1, Z_TAMPA - 1.75])
        rotate([-90, 0, 0]) cylinder(d = 2.4, h = PAREDE + 2);
  }
}

// ---------------------------------------------------------------------
//  TAMPA: fecha atrás, aperta a placa contra a frente,
//         segura o alto-falante (esquerda) e a bateria (direita)
// ---------------------------------------------------------------------
module tampa() {
  ABA = 3.5;   // aba que entra no case
  difference() {
    union() {
      // placa da tampa (do lado de fora)
      translate([ORIGEM[0], ORIGEM[1], Z_TAMPA]) caixa_arredondada(FORA, TAMPA, RAIO);
      // aba que entra no case (moldura de 1,4 mm)
      translate([-FOLGA + 0.15, -FOLGA + 0.15, Z_TAMPA - ABA])
        difference() {
          cube([DENTRO[0] - 0.3, DENTRO[1] - 0.3, ABA]);
          translate([1.4, 1.4, -1]) cube([DENTRO[0] - 3.1, DENTRO[1] - 3.1, ABA + 2]);
        }
      // pinos que apertam a placa contra a frente (em pontos sem peças)
      for (p = APOIOS)
        translate([p[0] - 2, p[1] - 2, Z_PLACA_TRAS + 0.2]) cube([4, 4, Z_TAMPA - Z_PLACA_TRAS]);
      // cerquinha do alto-falante (em cima, embaixo e a parede do meio)
      translate([FAL_POS[0], FAL_POS[1], Z_TAMPA - 6]) {
        translate([0, -1.2, 0]) cube([FAL[0], 1.2, 6]);
        translate([0, FAL[1], 0]) cube([FAL[0], 1.2, 6]);
      }
      translate([FAL_POS[0] + FAL[0], FAL_POS[1] - 1.2, Z_TAMPA - 6]) cube([1.2, FAL[1] + 2.4, 6]);
      // cerquinha da bateria (sem a parede da direita, por causa dos botões)
      translate([BAT_POS[0], BAT_POS[1], Z_TAMPA - 6])
        difference() {
          union() {
            translate([0, -1.2, 0]) cube([BAT[0], 1.2, 6]);
            translate([0, BAT[1], 0]) cube([BAT[0], 1.2, 6]);
            translate([BAT[0], BAT[1] / 2 - 5, 0]) cube([1.2, 10, 6]);   // batente
          }
          translate([BAT[0] - 24, -2, -1]) cube([14, 4, 8]);   // saída do fio (conector BAT)
        }
    }
    // furinhos dos botões
    for (b = BOTOES) translate([b[0], b[1], 0]) cylinder(d = 2.2, h = 100);
    // furos-guia dos parafusos na aba
    for (x = PARAFUSOS_X, lado = [0, 1])
      translate([x, lado ? PLACA_Y - 4 : -2, Z_TAMPA - 1.75])
        rotate([-90, 0, 0]) cylinder(d = 1.6, h = 7);
    // grade do alto-falante: furinhos dentro de uma oval do tamanho do cone
    cx = FAL_POS[0] + FAL[0] / 2;  cy = FAL_POS[1] + FAL[1] / 2;
    for (x = [-12 : 3.2 : 12], y = [-17.6 : 3.2 : 17.6])
      if (pow(x / 11.5, 2) + pow(y / 16.5, 2) <= 1)
        translate([cx + x, cy + y, Z_TAMPA - 1]) cylinder(d = 2, h = TAMPA + 2, $fn = 12);
  }
}

// ---------------------------------------------------------------------
//  SUPORTE: berço que deixa o case inclinado 20° para trás
// ---------------------------------------------------------------------
INCLINACAO = 20;                  // graus para trás
ESPESSURA_CASE = Z_TAMPA + TAMPA;

// O case montado, "em pé" e inclinado, com a borda de baixo-frente na origem
module case_inclinado(folga = 0) {
  mirror([0, 1, 0]) rotate([90 + INCLINACAO, 0, 0])
    translate([-folga, -folga, -folga])
      cube([FORA[0] + 2 * folga, FORA[1] + 2 * folga, ESPESSURA_CASE + 2 * folga]);
}

module suporte() {
  LARG = 40;          // estreito: não tapa o USB, a chave nem a grade do som
  BASE = 4;
  FRENTE_Y = 3;       // onde a borda de baixo-frente do case encosta
  sobe = ESPESSURA_CASE * sin(INCLINACAO);   // quanto a frente fica levantada
  translate([FORA[0] / 2 - LARG / 2, 0, 0])
    difference() {
      hull() {
        cube([LARG, 46, BASE]);                         // base
        cube([LARG, 1, BASE + sobe + 3]);               // beiradinha da frente
        translate([0, 30, 0]) cube([LARG, 16, 34]);     // encosto de trás
      }
      translate([-FORA[0] / 2 + LARG / 2, FRENTE_Y, BASE + sobe]) case_inclinado(0.3);
    }
}

// ---------------------------------------------------------------------
module placa_fantasma() {   // só para visualizar
  color("darkgreen") translate([0, 0, Z_PLACA_FRENTE]) cube([PLACA_X, PLACA_Y, PLACA_E]);
  color("black") translate([JANELA[0], JANELA[1], FRENTE]) cube([JANELA[2] - JANELA[0], JANELA[3] - JANELA[1], TELA_ALT]);
  color("silver") translate([BAT_POS[0] + 0.25, BAT_POS[1] + 0.5, Z_COMP + 0.5]) cube([50, 34, 10]);
  color("dimgray") translate([FAL_POS[0] + 0.2, FAL_POS[1] + 0.3, Z_TAMPA - 9.95]) cube([28.2, 40.4, 9.95]);
}

if (PECA == "frente")  frente();
if (PECA == "tampa")   tampa();
if (PECA == "suporte") suporte();
if (PECA == "montado") {     // o case no suporte, como fica na mesa
  color("#3B82F6") suporte();
  translate([0, 3, 4 + ESPESSURA_CASE * sin(INCLINACAO)])
    mirror([0, 1, 0]) rotate([90 + INCLINACAO, 0, 0]) translate([-ORIGEM[0], -ORIGEM[1], 0]) {
      color("#2E3A4F") frente();
      color("#46566F") tampa();
      placa_fantasma();
    }
}
if (PECA == "tudo") {
  color("#2E3A4F") frente();
  color("#46566F") tampa();
  placa_fantasma();
  translate([0, 0, -80]) color("#3B82F6") suporte();   // (o suporte aparece separado)
}
