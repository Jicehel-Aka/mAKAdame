#!/usr/bin/env python3
"""
 gen_pieces.py — Sprites 2D des pions de dames (mAKAdames)

 Aucun asset externe. Un pion de dames est un DISQUE : on le dessine en
 supersampling x8 puis on seuille, exactement comme pour AKA Chess.

 Quatre sprites : pion blanc, pion noir, dame blanche, dame noire.
 La dame se distingue par une COURONNE gravée — pas par une simple couleur :
 sur un ecran de 320x240, deux teintes proches ne se distinguent pas, une forme
 si.

 Sortie : BGR565, cle de transparence magenta 0xF81F.
"""
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
import sys, os

S    = 8
SIZE = 18            # case de 20 px -> pion de 18 px, 1 px de marge
BIG  = SIZE * S

LIGHT_SQ = (222, 196, 160)      # cases claires (non jouables)
DARK_SQ  = (166, 122,  86)      # cases sombres (jouables) — eclaircies : un
                                # pion noir s'y noyait a (120,80,56)

WHITE_P = {'body': (238, 232, 216), 'shade': (186, 178, 158), 'line': (40, 32, 26)}
BLACK_P = {'body': ( 66,  62,  70), 'shade': ( 34,  32,  38), 'line': (12, 12, 16)}
CROWN   = (236, 190,  70)       # or : la couronne doit sauter aux yeux

MAGENTA = (255, 0, 255)


def circ(d, cx, cy, r, fill=255):
    d.ellipse([(cx-r)*S, (cy-r)*S, (cx+r)*S, (cy+r)*S], fill=fill)

def poly(d, pts, fill=255):
    d.polygon([(x*S, y*S) for x, y in pts], fill=fill)


def shape_disc(d):
    circ(d, 9.0, 9.0, 8.3)

def shape_crown(d):
    """
    Couronne gravee sur le disque.

    Premiere version : trois pointes FINES, dessinees comme une ligne brisee.
    Resultat : a 18 px, apres le seuillage, une tache doree informe. A cette
    taille, un trait de moins de 2 px ne survit pas.

    Ici : socle EPAIS + trois pointes LARGES. Chaque element fait au moins 2 px
    apres reduction. C'est laid en vectoriel, c'est net en pixel-art.
    """
    poly(d, [(4.2, 12.2), (13.8, 12.2), (13.8, 9.6), (4.2, 9.6)])   # socle
    poly(d, [(4.2, 9.8), (4.2, 5.8), (7.0, 9.0)])                   # pointe gauche
    poly(d, [(6.6, 9.4), (9.0, 4.8), (11.4, 9.4)])                  # pointe centrale
    poly(d, [(13.8, 9.8), (13.8, 5.8), (11.0, 9.0)])                # pointe droite


def build(with_crown):
    img = Image.new('L', (BIG, BIG), 0)
    shape_disc(ImageDraw.Draw(img))
    small = np.asarray(img.resize((SIZE, SIZE), Image.BOX), np.float32) / 255.0
    body = small > 0.45

    eroded  = ndimage.binary_erosion(body, np.ones((3, 3)), border_value=0)
    outline = body & ~eroded

    # Anneau interieur : donne du relief au jeton et evite le "gros point" plat.
    inner   = ndimage.binary_erosion(eroded, np.ones((3, 3)), border_value=0)
    inner2  = ndimage.binary_erosion(inner,  np.ones((3, 3)), border_value=0)
    ring    = inner & ~inner2

    ys, xs = np.mgrid[0:SIZE, 0:SIZE]
    shade  = eroded & ((xs - ys) >= 3)          # lumiere en haut a gauche
    fill   = eroded & ~shade

    crown = np.zeros((SIZE, SIZE), bool)
    if with_crown:
        ci = Image.new('L', (BIG, BIG), 0)
        shape_crown(ImageDraw.Draw(ci))
        cs = np.asarray(ci.resize((SIZE, SIZE), Image.BOX), np.float32) / 255.0
        crown = (cs > 0.45) & eroded

    return body, outline, ring, shade, fill, crown


def colorize(layers, pal):
    body, outline, ring, shade, fill, crown = layers
    rgb = np.full((SIZE, SIZE, 3), MAGENTA, np.uint8)
    rgb[fill]    = pal['body']
    rgb[shade]   = pal['shade']
    rgb[ring]    = pal['shade']
    rgb[outline] = pal['line']
    rgb[crown]   = CROWN
    return rgb


def to_bgr565(rgb):
    r = (rgb[:, :, 0].astype(np.uint16) >> 3) & 0x1F
    g = (rgb[:, :, 1].astype(np.uint16) >> 2) & 0x3F
    b = (rgb[:, :, 2].astype(np.uint16) >> 3) & 0x1F
    return (b << 11) | (g << 5) | r


PIECES = [
    ('w_man',  False, WHITE_P),
    ('w_king', True,  WHITE_P),
    ('b_man',  False, BLACK_P),
    ('b_king', True,  BLACK_P),
]


def preview(path):
    Z, CELL = 10, 20
    canvas = np.zeros((CELL, CELL * 4, 3), np.uint8)
    for i, (name, crown, pal) in enumerate(PIECES):
        canvas[:, i*CELL:(i+1)*CELL] = DARK_SQ      # les pions sont TOUJOURS sur
                                                    # une case sombre : c'est le
                                                    # seul fond a tester
        L = build(crown)
        rgb = colorize(L, pal)
        sub = canvas[1:1+SIZE, i*CELL+1:i*CELL+1+SIZE]
        sub[L[0]] = rgb[L[0]]
    Image.fromarray(canvas).resize((CELL*4*Z, CELL*Z), Image.NEAREST).save(path)
    print("apercu ->", path)


def emit(out_dir):
    os.makedirs(out_dir, exist_ok=True)
    arrays = []
    for name, crown, pal in PIECES:
        rgb = colorize(build(crown), pal)
        arrays.append((f"piece_{name}", to_bgr565(rgb)))

    with open(os.path.join(out_dir, 'draughts_pieces.h'), 'w') as f:
        f.write("/*\n  draughts_pieces.h — GENERE par tools/gen_pieces.py, ne pas editer.\n"
                f"  BGR565, {SIZE}x{SIZE}, cle magenta 0xF81F.\n*/\n"
                "#pragma once\n#include <cstdint>\n\n")
        f.write(f"constexpr int PIECE_SPRITE_SIZE = {SIZE};\n\n")
        for sym, _ in arrays:
            f.write(f"extern const uint16_t {sym}[{SIZE*SIZE}];\n")
        f.write("\n// [couleur][dame ?]  0 = blanc, 1 = noir\n")
        f.write("extern const uint16_t* const PIECE_SPRITES[2][2];\n")

    with open(os.path.join(out_dir, 'draughts_pieces.cpp'), 'w') as f:
        f.write('#include "draughts_pieces.h"\n\n')
        for sym, data in arrays:
            f.write(f"const uint16_t {sym}[{SIZE*SIZE}] = {{\n")
            flat = data.flatten()
            for i in range(0, len(flat), 12):
                f.write("  " + ",".join(f"0x{v:04X}" for v in flat[i:i+12]) + ",\n")
            f.write("};\n\n")
        f.write("const uint16_t* const PIECE_SPRITES[2][2] = {\n"
                "  { piece_w_man, piece_w_king },\n"
                "  { piece_b_man, piece_b_king },\n"
                "};\n")
    print(f"genere -> {out_dir}/draughts_pieces.{{h,cpp}}  "
          f"({len(arrays)} sprites, {len(arrays)*SIZE*SIZE*2/1024:.1f} Ko)")


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'main/assets/gfx'
    preview('/tmp/dames_preview.png')
    emit(out)
