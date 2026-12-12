"""Converte uma fonte TTF (ex.: Jost) para o formato GFXfont (Adafruit/Arduino_GFX).
Gera caracteres de 0x20 a 0xFF (Latin-1: inclui ç, ã, é, °...).
Uso: python ttf_para_gfx.py fonte.ttf saida.h  NOME:TAMANHO:PESO [NOME:TAMANHO:PESO ...]
"""
import sys
from PIL import Image, ImageDraw, ImageFont

ttf, saida, pedidos = sys.argv[1], sys.argv[2], sys.argv[3:]

def gerar(nome, tamanho, peso):
    fonte = ImageFont.truetype(ttf, tamanho)
    try:
        fonte.set_variation_by_axes([peso])
    except Exception as e:
        print("aviso: sem eixo de peso:", e)
    bits_total = bytearray()
    glifos = []
    for code in range(0x20, 0x100):
        ch = chr(code)
        if 0x7F <= code <= 0x9F:            # caracteres de controle: vazio
            glifos.append((len(bits_total), 0, 0, 0, 0, 0))
            continue
        if code == 0xA0:
            ch = ' '
        avanco = round(fonte.getlength(ch))
        l, t, r, b = fonte.getbbox(ch, anchor='ls')
        w, h = r - l, b - t
        if w <= 0 or h <= 0:
            glifos.append((len(bits_total), 0, 0, avanco, 0, 0))
            continue
        img = Image.new('L', (w, h), 0)
        ImageDraw.Draw(img).text((-l, -t), ch, font=fonte, fill=255, anchor='ls')
        # bits seguidos, linha após linha, bit mais alto primeiro
        acc, n, inicio = 0, 0, len(bits_total)
        px = img.load()
        for y in range(h):
            for x in range(w):
                acc = (acc << 1) | (1 if px[x, y] >= 128 else 0)
                n += 1
                if n == 8:
                    bits_total.append(acc); acc, n = 0, 0
        if n:
            bits_total.append(acc << (8 - n))
        glifos.append((inicio, w, h, avanco, l, t))
    sobe, desce = fonte.getmetrics()
    if len(bits_total) > 65535:
        raise SystemExit(f"{nome}: fonte grande demais ({len(bits_total)} bytes)")
    linhas = [f"// {nome}: Jost {tamanho}px, peso {peso} ({len(bits_total)} bytes)",
              f"const uint8_t {nome}_bits[] PROGMEM = {{"]
    for i in range(0, len(bits_total), 16):
        linhas.append("  " + ", ".join(f"0x{v:02X}" for v in bits_total[i:i + 16]) + ",")
    linhas.append("};")
    linhas.append(f"const GFXglyph {nome}_glifos[] PROGMEM = {{")
    for code, g in zip(range(0x20, 0x100), glifos):
        linhas.append(f"  {{{g[0]}, {g[1]}, {g[2]}, {g[3]}, {g[4]}, {g[5]}}},  // 0x{code:02X}")
    linhas.append("};")
    linhas.append(f"const GFXfont {nome} PROGMEM = {{(uint8_t *){nome}_bits, (GFXglyph *){nome}_glifos, 0x20, 0xFF, {sobe + desce}}};")
    linhas.append("")
    return "\n".join(linhas)

partes = ["// Gerado automaticamente a partir da fonte Jost (licença SIL OFL 1.1,",
          "// https://github.com/google/fonts/tree/main/ofl/jost). Inspirada na Futura.",
          "// Caracteres 0x20-0xFF (Latin-1). Use o texto convertido com paraLatin1().",
          "#pragma once", "#include <Arduino_GFX_Library.h>", ""]
for p in pedidos:
    nome, tam, peso = p.split(":")
    partes.append(gerar(nome, int(tam), int(peso)))
    print("ok", nome)
open(saida, "w", encoding="utf-8").write("\n".join(partes))
