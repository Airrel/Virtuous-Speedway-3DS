"""Os layouts da UI (Docs/05_UI.md): cada extracted/UI/<nome>.json do extrator (posições e retângulos dos atlas)
vira <romfs>/ui/<nome>.txt, uma linha por valor (null não gera linha):

  <caminho> n1 n2 ...      lista de números ou número sozinho (caminho com pontos: sprites.header)
  <caminho> "texto"        texto (raro)

Listas de listas e de objetos viram <caminho>.0, <caminho>.1... O jogo lê com vrassets::UiLayout. Os números
vêm da ROM, então o resultado fica só no build.

Uso: python -I pack_ui.py <pasta do romfs>
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from vrpaths import EXTRACTED  # noqa: E402
UI = os.path.join(EXTRACTED, "UI")


def number(v):
    if isinstance(v, bool):
        return str(int(v))
    if isinstance(v, int):
        return str(v)
    return repr(float(v))


def flatten(path, value, lines):
    if isinstance(value, dict):
        for k, v in value.items():
            flatten(path + "." + k if path else k, v, lines)
    elif isinstance(value, list):
        if all(isinstance(v, (int, float)) for v in value):
            lines.append(path + " " + " ".join(number(v) for v in value) if value else path)
        else:
            for i, v in enumerate(value):
                flatten("%s.%d" % (path, i), v, lines)
    elif isinstance(value, (int, float)):
        lines.append(path + " " + number(value))
    elif isinstance(value, str):
        lines.append(path + " " + json.dumps(value))
    elif value is None:
        pass
    else:
        raise ValueError("tipo inesperado em %s" % path)


def main():
    out = os.path.join(os.path.abspath(sys.argv[1]), "ui")
    os.makedirs(out, exist_ok=True)
    count = 0
    for name in sorted(os.listdir(UI)):
        if not name.endswith(".json"):
            continue
        with open(os.path.join(UI, name), encoding="utf-8") as f:
            data = json.load(f)
        lines = []
        flatten("", data, lines)
        with open(os.path.join(out, name[:-5] + ".txt"), "w", encoding="ascii", newline="\n") as f:
            f.write("\n".join(lines) + "\n")
        count += 1
    print("ui: %d layouts" % count)


if __name__ == "__main__":
    main()
