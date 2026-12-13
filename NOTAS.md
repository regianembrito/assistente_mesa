# Assistente de Mesa — anotações do projeto

Placa: **ESP32-S3 Display 2.8" (ES3C28P)** — tela 240x320 com toque, Wi-Fi, som.
Última atualização: 07/12/2026

## O que já funciona
- 🕐 Relógio pela internet (NTP, fuso de Brasília) com data em português
- 🌧️ Clima de Uberlândia (Open-Meteo, grátis), atualiza a cada 15 min
- 🍅 Pomodoro: foco 25 min, pausa 5 min, pausa longa 15 min a cada 4 focos
- 🔊 Sons: melodia ao ligar, clique nos botões, alarmes do Pomodoro
- 🌙 Modo noturno: botão + automático das 22h às 7h
- 💡 LED RGB: vermelho = foco, verde = pausa, amarelo = pausado,
  branco piscando = acabou o tempo, azul piscando = vai chover
- ✨ Fonte "Moderna" (Free Universal) com acentos; tela sem piscar
- 📝 Lista de tarefas (até 8): adicione pelo celular em `http://<IP da placa>`
  (o endereço aparece na tela de Tarefas); toque na tela para marcar como feita.
  Fica guardada mesmo se a placa desligar.
- 📅 Agenda do Google: compromissos de hoje no cartão da tela inicial (toque nele
  para ver hoje + amanhã). Aviso 10 min antes: janela na tela, som e LED roxo.
  A placa busca a cada 5 min (ou toque em "Atualizar").
- 🎨 Botões com ícones (família Open Iconic, já vem na U8g2) e ícone do tempo ao
  lado da temperatura. Para trocar um ícone: linhas `#define IC_...` no .ino
  (catálogo: https://github.com/olikraus/u8g2/wiki/fntgrpiconic).
- 🔁 Se o Wi-Fi cair, a placa tenta reconectar sozinha a cada 15 s.
- 🔤 Fontes: relógio e cronômetro em "Retrô digital" (7 segmentos, da U8g2);
  textos em **Jost** (gratuita, licença OFL, inspirada na Futura), na aba
  `fontes_jost.h`. Para mudar tamanho/peso, rode o conversor (precisa de Python + Pillow):
  `python ttf_para_gfx.py Jost.ttf fontes_jost.h JostTemp:32:500 JostFase:22:550 JostDestaque:19:550 JostTexto:16:450 JostPequena:13:450 JostRelogio:52:500`
  (NOME:TAMANHO_EM_PIXELS:PESO — peso vai de 100 fino a 900 grosso).
  A Jost.ttf vem de https://github.com/google/fonts/tree/main/ofl/jost
- 🎙️ Comandos de voz SEM internet (ESP-SR, roda na placa): diga **"Hi ESP"**
  (pi-pi + LED verde + faixa "Ouvindo..."), depois um comando em inglês:
  "start timer"/"start focus", "pause timer"/"stop timer", "skip"/"next phase",
  "show tasks", "show calendar", "show timer", "go home". Não entendeu = "pu-pu".
  Lista de frases: `FRASES_VOZ` em `voz.h`. Volume do microfone: registro `0x17`
  em `som.h` = `0xEF` (+24 dB), o melhor no teste (4 de 4 comandos; 0xD7 quase não
  ouvia, 0xF7 estoura). Fale "rái í-és-pí", tudo junto, com voz normal.
- 🖼️ Descanso de tela: depois de 5 min sem toque (nem voz), mostra fotos aleatórias
  da internet trocando a cada 5 min, com relógio e data. Um toque volta.
  Não liga com o Pomodoro contando nem no modo noturno. Tempos em `descanso.h`
  (`DESCANSO_ESPERA`, `DESCANSO_TROCA`). Fotos: só paisagens (praias, montanhas, lagos, florestas...) — 331 fotos
  escolhidas a dedo no picsum.photos, lista `FOTOS_PAISAGEM` em `descanso.h`
  (sorteio sem repetir até passar por todas; prévia em `previa_paisagens.jpg`).
  Para tirar uma foto, apague o número dela da lista. Passam pelo
  conversor wsrv.nl (o Picsum manda JPEG "progressivo", que a placa não abre).
  Cores: `FOTO_AJUSTE` em `descanso.h` = `"&con=10"` (cores originais + contraste +10;
  antes era saturação 1,2×). Decodificador: `esp_jpeg_dec.h` (o antigo, da ROM do chip,
  deixava pontinhos pretos — trocado em 10/12, falta confirmar que sumiram). Antes:
  contraste +10; ela aprovou — 1.5/20 ficou forte demais; "" = foto original).
- 🌤️ Tela do tempo: toque no clima da tela inicial (ou diga "Hi ESP" + "show weather").
  Blocos com a paleta azul dela (coolors: 13293D, 006494, 247BA0, 1B98E0, E8F1F2 —
  constantes `AZ_...` no .ino): agora, umidade/pressão/chuva/vento (bússola),
  próximos 4 dias, nascer/pôr do sol e fase da lua (calculada na placa, hemisfério sul).
- 🔷 Visual do "conceito" (12/12): fundo azul-ardósia, blocos com contorno fino, barras
  em cima e embaixo. Cores `TEMA_...` no .ino (FUNDO, PAINEL, CARTAO, BORDA, TEXTO, TEXTO2,
  AZUL, VERDE, CORAL, AMARELO). Dashboard com abas (Agenda, Tarefas, Clima, Pomodoro);
  bloco e aba do clima/agenda abrem a mesma tela; lua no topo = modo noturno.
  Botões com texto: `desenharBotaoTexto` + símbolos desenhados (`desenharSimbolo`).
  Relógio grande em Jost 52 (`JostRelogio`, gerado com o ttf_para_gfx.py).
  Pomodoro: Play / Pausa / Reiniciar / Home (pular fase só pela voz: "skip").
- ⏻ Desligar: na tela inicial, segurar o ⏻ (topo, ao lado do WiFi) por 2 s → "sono profundo"
  (tela, luz, LED, Wi-Fi e voz param; o pino da luz fica preso em 0). Para ligar: botão RST.
- 🍅 Botão do Pomodoro com um tomate desenhado (`desenharTomate`).
- ↔️ Tela deitada (320x240), cabo USB à direita. Se um dia ficar de cabeça para
  baixo, troque `#define ROTACAO 1` por `3` (o toque acompanha sozinho).

## Arquivos
| Arquivo | O que tem |
|---|---|
| `assistente_mesa.ino` | programa principal (telas, Pomodoro, clima, toque) |
| `som.h` | sons e volume (`volumeSom`) |
| `segredos.h` | nome e senha do Wi-Fi — **não compartilhar** |
| `tarefas.h` | lista de tarefas, memória e a página para o celular |
| `agenda.h` | busca a agenda, tela da agenda e aviso 10 min antes |
| `voz.h` | comandos de voz ("Hi ESP" + frases em inglês) |
| `descanso.h` | descanso de tela: baixa e abre as fotos |
| `partitions.csv` | mapa da memória (programa com 6 MB, espaço para os modelos de voz) |
| `agenda_google.gs` | o script colado no Google Apps Script (tem a chave — não compartilhar) |

### Se mudar o script no Google
Depois de editar, é preciso publicar de novo: **Implantar › Gerenciar implantações ›
✏️ editar › Versão: "Nova versão" › Implantar**. Assim o link continua o mesmo.
| `../teste_som/` | teste dos pinos de áudio (usado para descobrir o pino certo) |
| `../previa_fontes/` | prévia dos 3 estilos de fonte |

## Ajustes rápidos (no começo do .ino)
- Tempos do Pomodoro: `MINUTOS_FOCO`, `MINUTOS_PAUSA`, `MINUTOS_PAUSA_LONGA`
- Horário noturno: `NOITE_COMECA`, `NOITE_TERMINA`, `BRILHO_NOITE`
- Fontes: linhas `#define FONTE_...`
- Volume: `volumeSom` em `som.h` (0 a 100)

## Bibliotecas usadas
GFX Library for Arduino, U8g2 (fontes), ArduinoJson.
Placa na IDE: **ESP32S3 Dev Module**, USB CDC On Boot: Enabled, PSRAM: OPI, Flash: 16MB,
**Partition Scheme: "Assistente de Mesa (6MB APP + voz)"** ← obrigatório.
Essa opção foi criada para este projeto no arquivo
`%LOCALAPPDATA%\Arduino15\packages\esp32\hardware\esp32\3.3.12\boards.local.txt`
(programa até 6 MB + grava os modelos de voz; o mapa vem do `partitions.csv` da pasta).
⚠️ Se atualizar o pacote "esp32" na IDE, essa opção some — peça para recriar.

## Coisas que aprendemos (pegadinhas)
- **Relógio "piscando" (causa real):** `getLocalTime(&agora, 0)` do core ESP32, com espera 0,
  às vezes devolve "sem hora" sem nem ler (se o millis() avança 1 ms no meio). Aí o relógio
  sumia por uma volta e voltava. Agora o loop lê com `time()` + `localtime_r()` direto.
  Além disso, `enviarMudancas()` manda para a tela só o retângulo que mudou.
- **Cão de guarda (watchdog):** o pacote da placa REINICIA a placa se o núcleo 0
  ficar 5 s ocupado. A conexão https às vezes demora mais que isso; no `setup`
  ele foi ajustado para 15 s e só avisar ("task_wdt" no Monitor Serial).
- **IDE aberta sobrescreve arquivos:** feche/reabra a Arduino IDE quando o Claude
  for mexer no projeto, senão ela salva a versão antiga por cima.
- O clima precisa de `http.useHTTP10(true)`, senão o JSON chega "picotado".
- Os pinos de áudio no manual são nomeados do ponto de vista do chip de som:
  o som sai do ESP32 pelo **IO8**; o IO6 é do microfone. Amplificador liga com LOW no IO1.
- Som e clima rodam em tarefas paralelas (núcleo 0) para os botões não ficarem lentos.
- Tipos (`enum`) precisam vir antes da primeira função no .ino (mania da IDE do Arduino).
- Botões lentos? Meça antes de mexer: o Monitor Serial mostra "CRONOMETRO: toque->tela"
  a cada toque. Cada redesenho leva ~60 ms, então só redesenhamos quando algo muda.
  O chip de toque fica "sempre acordado" (registrador 0x86 = 0) e o som roda a 48 kHz
  (menos atraso no clique).
- A tela NÃO aguenta 80 MHz (as letras distorcem): fica em 40 MHz.
- ⚠️ O VILÃO PRINCIPAL dos botões "lentos do nada": depois que o Monitor Serial é
  fechado, cada `Serial.print` ficava esperando alguém ler e a placa travava por
  segundos. Solução: `Serial.setTxTimeoutMs(0);` logo após `Serial.begin` no setup.
  Nunca tire essa linha!
- Outro vilão dos botões "lentos": um toque rápido dura só 30-40 ms, e desenhar
  a tela deixa o programa ~60 ms sem olhar o toque. Solução: o "vigia do toque"
  (`tarefaToque`), uma tarefa separada que lê o chip a cada 8 ms e anota o toque.

## Ideias para os próximos passos
1. 💡 Botão para controlar o projeto do relé pelo Wi-Fi
2. 🔋 Bateria LiPo 3,7 V 2000 mAh (modelo 103450, conector MX 1.25) + indicador de carga
   — **conferir a polaridade antes de ligar!**
3. 🎙️ Voz: mais comandos (ex.: modo noturno, atualizar agenda) ou resposta falada
4. 🐍 Experimentar MicroPython (com Thonny) num projeto paralelo

## Git (código no GitHub)
- `segredos.h` e `agenda_google.gs` têm SENHAS e estão no `.gitignore` (não sobem).
- No git ficam as versões sem senha: `segredos_exemplo.h.txt` e `agenda_google_exemplo.gs`.
- Antes do primeiro push, confira com `git status` que esses dois arquivos NÃO aparecem.

## Case 3D (v1, 13/12)
- Projeto em `case/case_assistente.scad` (OpenSCAD, grátis). Medidas tiradas do modelo
  oficial `ES3C28P_3D.step` (lcdwiki.com). Arquivos para imprimir em `case/stl/`.
- 3 peças: **frente** (moldura + paredes), **tampa** (aperta a placa, segura a bateria
  103450, grade do som, furinhos para BOOT/RST) e **suporte** (inclina 20°).
- Furos: USB-C (parede direita), microSD (embaixo), chave liga/desliga tipo SS12D00
  (parede esquerda). Fecha com 4 parafusos M2 x 6 nas paredes de cima e de baixo.
- Placa: 86 x 50 mm; tela que acende 58 x 43,6 mm; peças atrás até 4,7 mm.
- Bateria: conector 1,25 mm 2P, carregador TP4054 (~290 mA), tensão lida no **IO9**.
  ⚠️ Conferir a polaridade do conector da bateria com multímetro antes de ligar!
- Alto-falante medido: 40,4 x 28,2 x 9,95 mm. Fica à ESQUERDA (atrás da placa) com a
  grade na tampa; a bateria fica à DIREITA. Os dois começam 4,2 mm atrás da placa (há
  conectores de 3,4 mm ali). Case com ~25 mm de espessura.
- Chave liga/desliga na parede de BAIXO (X=72). BOOT/RST: furinhos na tampa (clipe).

## Descanso de tela (desligado em 13/12)
- `#define USAR_DESCANSO false` no .ino. O código das fotos (descanso.h) continua lá:
  é só trocar para `true` para voltar.
