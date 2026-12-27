#!/usr/bin/env python3
"""Gera a pixel art do MGIPTV (capa, ícone do hbmenu e logo do app).

Tudo é desenhado em baixa resolução e ampliado sem suavização.
Uso (na raiz do repositório): python3 art/generate.py   (requer Pillow)
"""
import random
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent

INK = (14, 10, 30)
WHITE = (250, 248, 255)
CYAN = (56, 214, 255)
BLUE = (30, 110, 220)
RED = (255, 74, 92)
DKRED = (170, 34, 68)
YELLOW = (255, 214, 74)
GREEN = (82, 224, 132)
PINK = (255, 110, 199)
BODY = (52, 46, 88)
BODY_HI = (96, 88, 150)

FONT = {
    "M": ["X...X", "XX.XX", "X.X.X", "X.X.X", "X...X", "X...X", "X...X"],
    "G": [".XXX.", "X...X", "X....", "X.XXX", "X...X", "X...X", ".XXX."],
    "I": ["XXXXX", "..X..", "..X..", "..X..", "..X..", "..X..", "XXXXX"],
    "P": ["XXXX.", "X...X", "X...X", "XXXX.", "X....", "X....", "X...."],
    "T": ["XXXXX", "..X..", "..X..", "..X..", "..X..", "..X..", "..X.."],
    "V": ["X...X", "X...X", "X...X", "X...X", "X...X", ".X.X.", "..X.."],
}

# Fonte miúda (3x5) para o subtítulo.
SMALL = {
    "A": "010101111101101", "B": "110101110101110", "C": "011100100100011",
    "D": "110101101101110", "E": "111100110100111", "F": "111100110100100", "H": "101101111101101",
    "I": "111010010010111", "L": "100100100100111", "M": "101111111101101",
    "N": "110101101101101", "O": "010101101101010", "P": "110101110100100",
    "R": "110101110101101", "S": "011100010001110", "T": "111010010010010",
    "V": "101101101101010", "W": "1000110001101011010101010",
}


def word(d, text, x, y, s, top, bottom, shadow):
    """Título grande com sombra, contorno e degradê em duas faixas."""
    cells = []
    for i, ch in enumerate(text):
        for r, row in enumerate(FONT[ch]):
            for c, v in enumerate(row):
                if v == "X":
                    cells.append((x + (i * 6 + c) * s, y + r * s, r))
    for px, py, _ in cells:
        d.rectangle([px - 1 + s // 2, py + s - 1, px + s + s // 2, py + s + s // 2 + 1], fill=shadow)
    for px, py, _ in cells:
        d.rectangle([px - 1, py - 1, px + s, py + s], fill=INK)
    for px, py, r in cells:
        d.rectangle([px, py, px + s - 1, py + s - 1], fill=top if r < 4 else bottom)
        if r == 0:
            d.line([px, py, px + s - 1, py], fill=WHITE)


def small(d, text, x, y, color):
    for ch in text:
        if ch != " ":
            for i, v in enumerate(SMALL[ch]):
                if v == "1":
                    d.point((x + i % (len(SMALL[ch]) // 5), y + i // (len(SMALL[ch]) // 5)), fill=color)
        x += len(SMALL[ch]) // 5 + 1 if ch != " " else 4


def small_width(text):
    return sum(len(SMALL[c]) // 5 + 1 if c != " " else 4 for c in text) - 1


def box(d, x0, y0, x1, y1, fill, outline=INK):
    """Retângulo com contorno e cantos cortados."""
    d.rectangle([x0 + 1, y0, x1 - 1, y1], fill=outline)
    d.rectangle([x0, y0 + 1, x1, y1 - 1], fill=outline)
    d.rectangle([x0 + 1, y0 + 1, x1 - 1, y1 - 1], fill=fill)


def console(d, x, y):
    """Portátil genérico (58x38) com barras de cor e botão de play."""
    box(d, x, y + 2, x + 11, y + 37, CYAN)
    box(d, x + 46, y + 2, x + 57, y + 37, RED)
    box(d, x + 10, y, x + 47, y + 39, BODY)
    d.line([x + 12, y + 1, x + 45, y + 1], fill=BODY_HI)
    # tela com barras de teste
    d.rectangle([x + 13, y + 4, x + 44, y + 33], fill=INK)
    for i, color in enumerate([WHITE, YELLOW, CYAN, GREEN, PINK, RED, BLUE, BODY_HI]):
        d.rectangle([x + 13 + i * 4, y + 4, x + 16 + i * 4, y + 33], fill=color)
    d.ellipse([x + 19, y + 9, x + 38, y + 28], fill=INK)
    d.ellipse([x + 20, y + 10, x + 37, y + 27], outline=WHITE)
    d.polygon([(x + 26, y + 13), (x + 26, y + 24), (x + 34, y + 18)], fill=WHITE)
    # alto-falante
    for i in range(5):
        d.point((x + 23 + i * 3, y + 36), fill=INK)
    # analógicos e botões
    for cx, cy in [(x + 5, y + 10), (x + 52, y + 27)]:
        d.ellipse([cx - 3, cy - 3, cx + 3, cy + 3], fill=INK)
        d.point((cx - 1, cy - 1), fill=BODY_HI)
    for cx, cy in [(x + 52, y + 8), (x + 49, y + 11), (x + 55, y + 11), (x + 52, y + 14)]:
        d.rectangle([cx - 1, cy - 1, cx, cy], fill=INK)
    d.rectangle([x + 4, y + 23, x + 6, y + 31], fill=INK)
    d.rectangle([x + 1, y + 26, x + 9, y + 28], fill=INK)


def sky(d, w, h, stars, seed):
    bands = [(16, 10, 40), (26, 14, 58), (42, 18, 76), (66, 24, 92),
             (102, 32, 104), (150, 46, 108), (204, 70, 104), (246, 116, 92)]
    step = h / len(bands)
    for i, color in enumerate(bands):
        y0, y1 = round(i * step), round((i + 1) * step) - 1
        d.rectangle([0, y0, w, y1], fill=color)
        if i:  # dithering na transição
            for x in range(0, w, 2):
                d.point((x, y0), fill=bands[i - 1])
                d.point((x + 1, y0 + 1), fill=bands[i - 1])
    rnd = random.Random(seed)
    for _ in range(stars):
        x, y = rnd.randrange(w), rnd.randrange(int(h * 0.55))
        d.point((x, y), fill=rnd.choice([WHITE, CYAN, YELLOW, BODY_HI]))
    for _ in range(stars // 18):
        x, y = rnd.randrange(3, w - 3), rnd.randrange(3, int(h * 0.45))
        d.line([x - 2, y, x + 2, y], fill=BODY_HI)
        d.line([x, y - 2, x, y + 2], fill=BODY_HI)
        d.point((x, y), fill=WHITE)


def cover():
    w, h = 320, 160
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    sky(d, w, h, 190, 7)
    rnd = random.Random(21)
    # skyline ao fundo e à frente
    for color, base, lo, hi, lit in [((58, 22, 78), 150, 14, 38, (150, 90, 150)),
                                     (INK, 160, 14, 32, YELLOW)]:
        x = -4
        while x < w:
            bw, bh = rnd.randrange(12, 26), rnd.randrange(lo, hi)
            d.rectangle([x, base - bh, x + bw, h], fill=color)
            for wx in range(x + 2, x + bw - 2, 4):
                for wy in range(base - bh + 3, base - 2, 5):
                    if rnd.random() < 0.22:
                        d.rectangle([wx, wy, wx + 1, wy + 1], fill=lit)
            x += bw + rnd.randrange(0, 4)
    # antena parabólica com ondas de sinal
    d.polygon([(22, 128), (34, 128), (30, 108), (26, 108)], fill=INK)
    d.chord([9, 76, 49, 116], 45, 225, fill=(170, 164, 210), outline=INK)
    d.line([23, 102, 41, 84], fill=INK, width=2)
    d.rectangle([40, 82, 43, 85], fill=RED, outline=INK)
    for r in (9, 15, 21):
        d.arc([42 - r, 83 - r, 42 + r, 83 + r], 285, 350, fill=CYAN, width=2)
    # título
    title_w = 35 * 6  # 6 letras, escala 6
    word(d, "MGIPTV", (w - title_w) // 2 + 3, 16, 6, YELLOW, RED, DKRED)
    subtitle = "IPTV HOMEBREW PARA SWITCH"
    sw = small_width(subtitle)
    box(d, (w - sw) // 2 - 4, 66, (w + sw) // 2 + 4, 76, INK, CYAN)
    small(d, subtitle, (w - sw) // 2, 69, WHITE)
    console_img = Image.new("RGBA", (58, 40))
    console(ImageDraw.Draw(console_img), 0, 0)
    big = console_img.resize((116, 80), Image.NEAREST)
    img.paste(big, ((w - 116) // 2, 78), big)
    # tags laterais
    for text, x, y, color in [("AO VIVO", 58, 92, RED), ("FILMES", 228, 92, CYAN),
                              ("SERIES", 228, 110, GREEN)]:
        tw = small_width(text)
        box(d, x, y, x + tw + 10, y + 10, INK, color)
        d.rectangle([x + 3, y + 4, x + 4, y + 6], fill=color)
        small(d, text, x + 7, y + 3, WHITE)
    img.resize((w * 4, h * 4), Image.NEAREST).save(ROOT / "art" / "cover.png")


def icon():
    img = Image.new("RGB", (64, 64))
    d = ImageDraw.Draw(img)
    sky(d, 64, 64, 30, 3)
    console(d, 3, 4)
    d.rectangle([0, 46, 63, 63], fill=INK)
    d.line([0, 46, 63, 46], fill=CYAN)
    # "MGIPTV" em escala 2 não cabe em 64px: duas linhas, "MG" grande + "IPTV"
    title = Image.new("RGBA", (64, 18))
    t = ImageDraw.Draw(title)
    word(t, "MG", 2, 2, 2, YELLOW, RED, DKRED)
    word(t, "IPTV", 27, 5, 1, WHITE, CYAN, BLUE)
    img.paste(title, (4, 46), title)
    img.resize((256, 256), Image.NEAREST).save(
        ROOT / "resources" / "icon" / "icon.jpg", quality=97, subsampling=0)


def logo():
    img = Image.new("RGBA", (69, 74))
    d = ImageDraw.Draw(img)
    console(d, 5, 3)
    word(d, "MG", 24, 46, 2, YELLOW, RED, DKRED)
    word(d, "IPTV", 23, 64, 1, WHITE, CYAN, BLUE)
    img.resize((207, 222), Image.NEAREST).save(ROOT / "resources" / "img" / "logo_switch.png")


def header():
    """Só o console, para o cabeçalho de 40 px (metade exata da altura)."""
    img = Image.new("RGBA", (58, 40))
    console(ImageDraw.Draw(img), 0, 0)
    img.resize((116, 80), Image.NEAREST).save(ROOT / "resources" / "img" / "logo_header.png")


if __name__ == "__main__":
    cover()
    icon()
    logo()
    header()
