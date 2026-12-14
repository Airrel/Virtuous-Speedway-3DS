"""Monta a pasta do romfs do port (build/romfs) a partir de extracted/ (tools/extractor.py). O conteúdo é derivado da ROM:
fica só na pasta de build, nunca no código-fonte.

Conteúdo:
  tables/Physics.bin              (tools/pack_tables.py)
  tables/Corners_<carro>.bytes    cantos dos 3 carros
  tracks/<pista>/CollisionMap.bytes, CollisionData.bytes, Segments.bytes
  models/**.vrm, tracks/<pista>/Track.vrm, models/index.txt   (tools/convert_models.py)
  **.t3x, textures.txt                                          (tools/convert_textures.py)
  sound/**.vrs, sound/index.txt                                 (tools/convert_sounds.py; os sons da ROM vêm antes do
                                                                tools/rom_sounds.py, com o BizHawk, e a pasta sound/
                                                                do usuário os substitui)
  sound/EngineLoops32X/*.vrs, o motor do 32X                    (tools/engine_loops.py)
  models/Cars/<carro>/Assembly.txt                              (tools/pack_cars.py)
  ui/<nome>.txt, os layouts da UI                               (tools/pack_ui.py)
  models/PitCrew/Sequences.txt, a animação dos mecânicos        (tools/pack_pit_crew.py)

Uso: python -I make_romfs.py <pasta do romfs>
"""
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from vrpaths import EXTRACTED  # noqa: E402
TRACKS = ["BigForest", "BayBridge", "Acropolis", "Highland", "SandPark"]
CARS = ["Type0_Formula", "Type1_StockCar", "Type2_Prototype"]


def main():
    out = os.path.abspath(sys.argv[1])
    #Uma extração incompleta (sem masterLabel em UI/Options.json ou sem o céu sem pontilhado, SkySmooth.png, de
    #alguma pista) é de um extrator mais antigo: refaz tudo (~10 s).
    with open(os.path.join(EXTRACTED, "UI", "Options.json"), encoding="utf-8") as f:
        stale = "masterLabel" not in json.load(f)
    stale = stale or any(not os.path.exists(os.path.join(EXTRACTED, "Tracks", t, "SkySmooth.png")) for t in TRACKS)
    if stale:
        subprocess.run([sys.executable, "-I", os.path.join(HERE, "extractor.py"), "--output", EXTRACTED], check=True)
    tables = os.path.join(out, "tables")
    os.makedirs(tables, exist_ok=True)
    subprocess.run([sys.executable, "-I", os.path.join(HERE, "pack_tables.py"),
                    os.path.join(EXTRACTED, "Tables", "Physics.json"), os.path.join(tables, "Physics.bin")], check=True)
    for car in CARS:
        shutil.copyfile(os.path.join(EXTRACTED, "Tables", "Corners_%s.bytes" % car),
                        os.path.join(tables, "Corners_%s.bytes" % car))
    for track in TRACKS:
        dst = os.path.join(out, "tracks", track)
        os.makedirs(dst, exist_ok=True)
        for name in ("CollisionMap.bytes", "CollisionData.bytes", "Segments.bytes"):
            shutil.copyfile(os.path.join(EXTRACTED, "Tracks", track, name), os.path.join(dst, name))
    #O rom_sounds.py grava os sons da ROM em extracted/ (com o BizHawk; sem ele, avisa e segue) antes de converter.
    for tool in ("rom_sounds.py", "convert_models.py", "convert_textures.py", "convert_sounds.py", "engine_loops.py",
                 "pack_cars.py", "pack_ui.py", "pack_pit_crew.py"):
        subprocess.run([sys.executable, "-I", os.path.join(HERE, tool), out], check=True)
    print("romfs in " + out)


if __name__ == "__main__":
    main()
