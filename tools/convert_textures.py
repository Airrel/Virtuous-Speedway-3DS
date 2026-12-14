"""Converte os PNG do extrator (extracted/, menos Previews) para .t3x com o tex3ds do devkitPro.
Formatos (Docs/03_Data.md), escolhidos pelo conteúdo do PNG para não perder nada:
- Palette.png -> rgba8: o alpha 0,5 da metade de cima (cores dos polígonos transparentes) precisa de mais de 1 bit;
- PNG com alpha só 0 ou 255 (atlas de sprites e fontes) -> rgba5551: as cores do 32X têm 5 bits por canal
  (o extrator grava c * 255 / 31, e os 5 bits de cima voltam a c);
- PNG sem alpha (céus, fundos, logos) -> rgb565.
Sem mipmap e sem compressão, para os pixels saírem exatos. Os tamanhos já são potências de 2.

Uso: python -I convert_textures.py <pasta de saída do romfs> [--force]
  Models/<pasta>/Palette.png  ->  <romfs>/models/<pasta>/Palette.t3x
  Tracks/<pista>/<nome>.png   ->  <romfs>/tracks/<pista>/<nome>.t3x
  UI/<nome>.png               ->  <romfs>/ui/<nome>.t3x
Grava <romfs>/textures.txt (caminho, formato, largura, altura) para a conferência no aparelho.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from pngread import read_png  # noqa: E402

from vrpaths import EXTRACTED, devkitpro  # noqa: E402
TEX3DS = os.path.join(devkitpro(), "tools", "bin", "tex3ds.exe")   #o devkitPro do build.ini (padrão C:\devkitPro)


def jobs():
    for top, prefix in (("Models", "models"), ("Tracks", "tracks"), ("UI", "ui")):
        base = os.path.join(EXTRACTED, top)
        for d, _, files in os.walk(base):
            for f in sorted(files):
                if f.endswith(".png"):
                    rel = os.path.relpath(os.path.join(d, f), base)
                    yield os.path.join(d, f), os.path.join(prefix, rel[:-4] + ".t3x")


def choose_format(src):
    w, h, px = read_png(src)
    alphas = set(px[3::4])
    if os.path.basename(src) == "Palette.png":
        return "rgba8", w, h
    if alphas == {255}:
        return "rgb565", w, h
    if alphas <= {0, 255}:
        return "rgba5551", w, h
    raise ValueError("%s: partial alpha outside the palette: %s" % (src, sorted(alphas)[:8]))


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    out = os.path.abspath(sys.argv[1])
    force = "--force" in sys.argv
    script_time = os.path.getmtime(os.path.abspath(__file__))
    listed = []
    done = 0
    for src, rel in sorted(jobs(), key=lambda j: j[1]):
        dst = os.path.join(out, rel)
        fmt, w, h = choose_format(src)
        listed.append("%s %s %d %d" % (rel.replace("\\", "/"), fmt, w, h))
        if not force and os.path.exists(dst) and os.path.getmtime(dst) >= max(os.path.getmtime(src), script_time):
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        subprocess.run([TEX3DS, "-f", fmt, "-z", "none", "-o", dst, src], check=True)
        done += 1
    with open(os.path.join(out, "textures.txt"), "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(listed) + "\n")
    print("textures: %d converted, %d in total" % (done, len(listed)))


if __name__ == "__main__":
    main()
