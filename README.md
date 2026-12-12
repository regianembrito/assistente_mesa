<h1 align="center">🖥️ Assistente de Mesa</h1>

<p align="center">
  Um pequeno assistente de mesa com <b>ESP32-S3</b> e tela de toque de 2,8"<br>
  relógio · clima · Pomodoro · tarefas · agenda · comandos de voz offline · fotos
</p>

<p align="center">
  <img alt="ESP32-S3" src="https://img.shields.io/badge/ESP32--S3-Arduino-1B98E0?logo=espressif&logoColor=white">
  <img alt="Tela" src="https://img.shields.io/badge/tela-320x240%20toque-247BA0">
  <img alt="Voz" src="https://img.shields.io/badge/voz-offline%20(ESP--SR)-006494">
  <img alt="Idioma" src="https://img.shields.io/badge/c%C3%B3digo-comentado%20em%20portugu%C3%AAs-13293D">
</p>

---

## ✨ O que ele faz

| | Recurso | Detalhes |
|---|---|---|
| 🕐 | **Relógio** | Hora pela internet (NTP), data em português |
| 🌤️ | **Clima** | Temperatura, máx/mín e chance de chuva na tela inicial. Toque no clima para abrir a **tela do tempo**: umidade, pressão, vento com bússola, previsão de 4 dias, nascer/pôr do sol e fase da lua |
| 🍅 | **Pomodoro** | 25 min de foco, 5 de pausa, pausa longa a cada 4 ciclos, com sons e LED colorido |
| 📝 | **Tarefas** | Até 8 tarefas, adicionadas pelo celular numa página da própria placa. Toque para marcar como feita |
| 📅 | **Agenda do Google** | Compromissos de hoje e amanhã, com aviso na tela, som e LED 10 minutos antes |
| 🎙️ | **Voz sem internet** | Diga **"Hi ESP"** e um comando em inglês. O reconhecimento roda na própria placa |
| 🖼️ | **Descanso de tela** | Depois de 5 min parado, mostra fotos de paisagens trocando a cada 5 min, com relógio |
| 🌙 | **Modo noturno** | Brilho baixo, por botão ou automático à noite |
| ⏻ | **Desligar** | Segure o ⏻ por 2 s: a placa entra em sono profundo. O botão RST liga de novo |

### 🗣️ Comandos de voz

Primeiro diga **"Hi ESP"** (a placa apita e mostra *"Ouvindo..."*), depois:

| Diga | O que acontece |
|---|---|
| `start timer` / `start focus` | Inicia o Pomodoro |
| `pause timer` / `stop timer` | Pausa o Pomodoro |
| `skip` / `next phase` | Pula para a próxima fase |
| `show tasks` | Abre as tarefas |
| `show calendar` | Abre a agenda |
| `show timer` | Abre o Pomodoro |
| `show weather` | Abre a tela do tempo |
| `go home` | Volta para o início |

### 🎨 Visual

Todas as telas usam **blocos** de fundo preto com borda azul, a partir desta paleta:

![#13293D](https://img.shields.io/badge/-13293D-13293D) ![#006494](https://img.shields.io/badge/-006494-006494) ![#247BA0](https://img.shields.io/badge/-247BA0-247BA0) ![#1B98E0](https://img.shields.io/badge/-1B98E0-1B98E0) ![#E8F1F2](https://img.shields.io/badge/-E8F1F2-E8F1F2)

---

## 🔧 Hardware

- Placa **ESP32-S3 2.8" com tela de toque** (modelo ES3C28P / LCDWIKI):
  ILI9341 320x240, toque capacitivo, 16 MB de flash, PSRAM,
  codec de áudio ES8311 com alto-falante e microfone, LED RGB.
- Um cabo USB-C **que passe dados** (alguns só carregam).

## 🚀 Como montar

### 1. Arduino IDE

Instale o pacote de placas **esp32 da Espressif (versão 3.3.x)** e estas bibliotecas:

- **GFX Library for Arduino** (Arduino_GFX)
- **U8g2** (fontes e ícones)
- **ArduinoJson**

### 2. Opção de memória (obrigatória para a voz)

O programa precisa de 6 MB e dos modelos de voz gravados num endereço próprio.
Copie [`extras/boards.local.txt`](extras/boards.local.txt) para a pasta do pacote esp32:

```
%LOCALAPPDATA%\Arduino15\packages\esp32\hardware\esp32\<versão>\boards.local.txt
```

Reinicie a IDE. Vai aparecer a opção **"Assistente de Mesa (6MB APP + voz)"**.

> ⚠️ Se você atualizar o pacote esp32, esse arquivo some: é só copiar de novo.

### 3. Configurações da placa na IDE

| Opção | Valor |
|---|---|
| Placa | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| PSRAM | OPI PSRAM |
| Flash Size | 16MB |
| Partition Scheme | **Assistente de Mesa (6MB APP + voz)** |

### 4. Suas senhas

1. Copie `segredos_exemplo.h.txt` para **`segredos.h`** e preencha o nome e a senha do Wi-Fi.
2. *(Opcional, para a agenda)* Crie um projeto no [Google Apps Script](https://script.google.com),
   cole o conteúdo de `agenda_google_exemplo.gs`, invente uma chave e publique como app da Web.
   Coloque o endereço e a mesma chave em `segredos.h`.

> 🔒 `segredos.h` e `agenda_google.gs` estão no `.gitignore`: nunca suba esses arquivos.

### 5. Sua cidade

O clima vem do [Open-Meteo](https://open-meteo.com) (grátis, sem cadastro).
Troque a latitude e a longitude em `URL_CLIMA`, no começo do `assistente_mesa.ino`.

### 6. Gravar

Abra `assistente_mesa.ino`, escolha a porta e clique em **Carregar**. 🎉

---

## 📁 Arquivos

| Arquivo | O que tem |
|---|---|
| `assistente_mesa.ino` | Programa principal: telas, toque, Pomodoro, clima, desligar |
| `agenda.h` | Busca a agenda do Google e mostra os avisos |
| `tarefas.h` | Lista de tarefas, memória e página para o celular |
| `voz.h` | Comandos de voz (ESP-SR) |
| `som.h` | Sons, volume e ajuste do microfone |
| `descanso.h` | Descanso de tela: baixa e abre as fotos |
| `fontes_jost.h` | Fonte Jost convertida para a tela |
| `partitions.csv` | Mapa da memória flash |
| `ttf_para_gfx.py` | Conversor de fontes `.ttf` para a tela (Python + Pillow) |
| `NOTAS.md` | Anotações detalhadas e lições aprendidas |

## ⚙️ Ajustes rápidos

| O quê | Onde |
|---|---|
| Tempos do Pomodoro | `MINUTOS_FOCO`, `MINUTOS_PAUSA`, `MINUTOS_PAUSA_LONGA` no `.ino` |
| Horário do modo noturno | `NOITE_COMECA`, `NOITE_TERMINA`, `BRILHO_NOITE` no `.ino` |
| Cores | Constantes `AZ_...`, `CARTAO`, `CONTORNO` no `.ino` |
| Volume | `volumeSom` em `som.h` |
| Tempo do descanso e troca de foto | `DESCANSO_ESPERA`, `DESCANSO_TROCA` em `descanso.h` |
| Fotos do descanso | Lista `FOTOS_PAISAGEM` em `descanso.h` |
| Frases de voz | `FRASES_VOZ` em `voz.h` |

## 💡 Lições aprendidas

Algumas pegadinhas que custaram caro (mais detalhes em [`NOTAS.md`](NOTAS.md)):

- **Relógio piscando:** `getLocalTime(&t, 0)` às vezes falha sem nem ler a hora. Use `time()` + `localtime_r()`.
- **Tela tremendo:** enviar só o pedaço da tela que mudou, não a tela inteira.
- **Botões lentos depois de fechar o Monitor Serial:** `Serial.setTxTimeoutMs(0)` no `setup`.
- **Placa reiniciando no meio do https:** aumentar o *watchdog* para 15 s.
- **Tela a 80 MHz distorce:** fica em 40 MHz.
- **Fotos do Picsum não abriam:** são JPEG progressivo; passam pelo conversor [wsrv.nl](https://wsrv.nl).

## 🙏 Créditos

- Clima: [Open-Meteo](https://open-meteo.com)
- Fotos: [Lorem Picsum](https://picsum.photos), via [wsrv.nl](https://wsrv.nl)
- Fonte: [Jost](https://github.com/google/fonts/tree/main/ofl/jost) (licença OFL)
- Ícones e fonte do relógio: [U8g2](https://github.com/olikraus/u8g2)
- Reconhecimento de voz: [ESP-SR](https://github.com/espressif/esp-sr), da Espressif
- Paleta de cores: [coolors.co](https://coolors.co)
