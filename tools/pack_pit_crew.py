"""Grava a animação dos 4 mecânicos do box no romfs: <romfs>/models/PitCrew/Sequences.txt.

A fonte é a "sequences" do Models/PitCrew/Models.json do extrator (tabela $895B7E): 4 mecânicos x 28 quadros x 4
modelos (o mecânico na pose, o pneu velho, a roda e o pneu novo) ou null. O arquivo, lido pelo
source/render/PitCrewView.cpp, tem uma linha por quadro, na ordem mecânico e quadro, com os 4 números de modelo (o NNN
de Frame_NNN.vrm) ou -1. Derivado da ROM: só na pasta de build.

Uso: python -I pack_pit_crew.py <pasta do romfs>
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from vrpaths import EXTRACTED  # noqa: E402
SOURCE = os.path.join(EXTRACTED, "Models", "PitCrew", "Models.json")
CREWS, FRAMES, SLOTS = 4, 28, 4


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    out = os.path.join(os.path.abspath(sys.argv[1]), "models", "PitCrew", "Sequences.txt")
    with open(SOURCE, encoding="utf-8") as f:
        sequences = json.load(f)["sequences"]
    assert len(sequences) == CREWS, "mecânicos: %d" % len(sequences)
    lines = []
    for crew in sequences:
        assert len(crew) == FRAMES, "quadros: %d" % len(crew)
        for frame in crew:
            assert len(frame) == SLOTS
            lines.append(" ".join(str(int(n[len("Frame_"):])) if n else "-1" for n in frame))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("mecânicos: %d quadros" % len(lines))


if __name__ == "__main__":
    main()
