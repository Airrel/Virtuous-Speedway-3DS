"""Monta a descrição dos 3 carros para o port (Docs/04_Render.md), a partir dos Models.json do extrator:
<romfs>/models/Cars/<tipo>/Assembly.txt, texto simples (uma linha por item, lida com sscanf pelo
source/render/CarView.cpp):

  part <papel> <modelo> x y z           peças do carro do jogador (Body, FrontWheel1/2, RearAxle, Shadow)
  cockpitBody <modelo>                  corpo do cockpit (vista 0)
  cockpitWheel <modelo> x y z           rodas do cockpit (o Stock Car e o Prototype não têm)
  steeringWheel <modelo> x y z          volante, filho do corpo do cockpit
  opponentWheel <modelo> x y z          as duas rodas do oponente "perto" (eixo da frente e de trás)
  effect x y z                          os 8 registros de efeito do tipo ($8955CC / 256, sem o espelho)

Posições em unidades de mundo, no espaço canhoto do jogo (o extrator já nega o x, como nos vértices).

Uso: python -I pack_cars.py <pasta de saída do romfs>
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from vrpaths import EXTRACTED  # noqa: E402
MODELS = os.path.join(EXTRACTED, "Models")
CARS = ["Type0_Formula", "Type1_StockCar", "Type2_Prototype"]


def num(v):
    return repr(float(v))


def main():
    out = os.path.abspath(sys.argv[1])
    effects = json.load(open(os.path.join(MODELS, "Effects", "Models.json"), encoding="utf-8"))
    escala = effects["scale"] / 256.0
    for k, car in enumerate(CARS):
        a = json.load(open(os.path.join(MODELS, "Cars", car, "Models.json"), encoding="utf-8"))["assembly"]
        lines = []
        for p in a["parts"]:
            lines.append("part %s %s %s %s %s" % (p["role"], p["model"], num(p["x"]), num(p["y"]), num(p["z"])))
        c = a["cockpit"]
        lines.append("cockpitBody %s" % c["body"])
        for w in c.get("wheels") or []:
            lines.append("cockpitWheel %s %s %s %s" % (w["model"], num(w["x"]), num(w["y"]), num(w["z"])))
        s = c.get("steeringWheel")
        if s and s.get("model"):
            lines.append("steeringWheel %s %s %s %s" % (s["model"], num(s["x"]), num(s["y"]), num(s["z"])))
        for w in a["opponentWheels"]:
            lines.append("opponentWheel %s %s %s %s" % (w["model"], num(w["x"]), num(w["y"]), num(w["z"])))
        for p in effects["positions"][k]["points"]:
            lines.append("effect %s %s %s" % (num(p["x"] * escala), num(p["y"] * escala), num(p["z"] * escala)))
        dst = os.path.join(out, "models", "Cars", car, "Assembly.txt")
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        text = "\n".join(lines) + "\n"
        if not os.path.exists(dst) or open(dst, encoding="ascii").read() != text:
            with open(dst, "w", encoding="ascii", newline="\n") as f:
                f.write(text)
    print("cars: %d descriptions" % len(CARS))


if __name__ == "__main__":
    main()
