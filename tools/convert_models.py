"""Converte os OBJ do extrator (extracted/, do tools/extractor.py) para o formato binário do port (.vrm), pronto para virar
vertex/index buffer no PICA200. Formato e regras: Docs/03_Data.md.

A malha sai como a reimplementação anterior em C# a montava (nada é recalculado, as normais vêm do OBJ):
- um grupo (`g`) por malha; os `usemtl` VR_Opaque, VR_Transparent e VR_Unlit viram 3 faixas de índices
  (submalhas), nessa ordem;
- um vértice por combinação (posição, uv, normal) do OBJ, dentro do grupo;
- espaço canhoto do jogo: x do OBJ negado (posição e normal), y e z como estão;
- triângulos na ordem do OBJ, que é a ordem do original: vistos de frente, horários no espaço canhoto;
- uv.x guardado como está: índice de paleta, + 256 para polígono sem luz (o v é sempre 0 e não entra).

Uso: python -I convert_models.py <pasta de saída do romfs> [--force]
  Models/<pasta>/<nome>.obj  ->  <romfs>/models/<pasta>/<nome>.vrm
  Tracks/<pista>/<pista>.obj ->  <romfs>/tracks/<pista>/Track.vrm
Grava também <romfs>/models/index.txt com a lista de todos os .vrm (para a conferência no aparelho).
Só reconverte o que mudou (o OBJ ou este script mais novos que a saída), a não ser com --force.
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from vrpaths import EXTRACTED  # noqa: E402
MATERIALS = {"VR_Opaque": 0, "VR_Transparent": 1, "VR_Unlit": 2}
NAME_SIZE = 32
VERSION = 1


def parse_obj(path):
    """Devolve [(nome do grupo, [ [triângulos (3 x (v, vt, vn))] por material ])] e as listas v, vt, vn."""
    positions, uvs, normals = [], [], []
    groups = []
    current = None
    material = 0
    for line in open(path, encoding="utf-8"):
        parts = line.split()
        if not parts:
            continue
        kind = parts[0]
        if kind == "v":
            positions.append((float(parts[1]), float(parts[2]), float(parts[3])))
        elif kind == "vt":
            uvs.append((float(parts[1]), float(parts[2])))
        elif kind == "vn":
            normals.append((float(parts[1]), float(parts[2]), float(parts[3])))
        elif kind == "g":
            current = (parts[1] if len(parts) > 1 else "default", [[], [], []])
            groups.append(current)
        elif kind == "usemtl":
            if parts[1] not in MATERIALS:
                raise ValueError("%s: material desconhecido %s" % (path, parts[1]))
            material = MATERIALS[parts[1]]
        elif kind == "f":
            if len(parts) != 4:
                raise ValueError("%s: face com %d cantos (o extrator só grava triângulos)" % (path, len(parts) - 1))
            if current is None:
                current = ("default", [[], [], []])
                groups.append(current)
            corners = []
            for c in parts[1:]:
                v, vt, vn = c.split("/")
                corners.append((int(v) - 1, int(vt) - 1, int(vn) - 1))
            current[1][material].append(corners)
    return groups, positions, uvs, normals


def convert(src, dst):
    groups, positions, uvs, normals = parse_obj(src)
    groups = [g for g in groups if any(g[1])]   #grupos sem triângulos não viram malha
    vertex_data = bytearray()
    index_data = bytearray()
    table = bytearray()
    total_vertices = 0
    total_indices = 0
    for name, by_material in groups:
        remap = {}
        local = []
        first_vertex = total_vertices
        ranges = []
        for tris in by_material:
            first_index = total_indices
            for tri in tris:
                for corner in tri:
                    k = remap.get(corner)
                    if k is None:
                        k = remap[corner] = len(local)
                        local.append(corner)
                    index_data += struct.pack("<H", k)
                    total_indices += 1
            ranges.append((first_index - 0, total_indices - first_index))
        if len(local) > 65535:
            raise ValueError("%s: grupo %s com %d vértices (índices de 16 bits)" % (src, name, len(local)))
        lo = [1e30] * 3
        hi = [-1e30] * 3
        for v, vt, vn in local:
            x, y, z = positions[v]
            nx, ny, nz = normals[vn]
            p = (-x, y, z)
            for i in range(3):
                lo[i] = min(lo[i], p[i])
                hi[i] = max(hi[i], p[i])
            vertex_data += struct.pack("<7f", -x, y, z, -nx, ny, nz, uvs[vt][0])
        total_vertices += len(local)
        encoded = name.encode("ascii")[:NAME_SIZE - 1]
        table += encoded + b"\0" * (NAME_SIZE - len(encoded))
        table += struct.pack("<6f", *lo, *hi)
        table += struct.pack("<II", first_vertex, len(local))
        table += struct.pack("<3I", *[r[0] for r in ranges])
        table += struct.pack("<3I", *[r[1] for r in ranges])
    if len(index_data) % 4:
        index_data += b"\0\0"
    header = b"VRMD" + struct.pack("<HHII", VERSION, len(groups), total_vertices, total_indices)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "wb") as f:
        f.write(header + table + vertex_data + index_data)
    return len(groups), total_vertices, total_indices


def jobs():
    for d, _, files in os.walk(os.path.join(EXTRACTED, "Models")):
        for f in sorted(files):
            if f.endswith(".obj"):
                rel = os.path.relpath(os.path.join(d, f), os.path.join(EXTRACTED, "Models"))
                yield os.path.join(d, f), os.path.join("models", rel[:-4] + ".vrm")
    for track in sorted(os.listdir(os.path.join(EXTRACTED, "Tracks"))):
        src = os.path.join(EXTRACTED, "Tracks", track, track + ".obj")
        if os.path.exists(src):
            yield src, os.path.join("tracks", track, "Track.vrm")


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    out = os.path.abspath(sys.argv[1])
    force = "--force" in sys.argv
    script_time = os.path.getmtime(os.path.abspath(__file__))
    done = 0
    listed = []
    for src, rel in sorted(jobs(), key=lambda j: j[1]):
        dst = os.path.join(out, rel)
        listed.append(rel.replace("\\", "/"))
        if not force and os.path.exists(dst) and os.path.getmtime(dst) >= max(os.path.getmtime(src), script_time):
            continue
        g, v, i = convert(src, dst)
        done += 1
        if rel.startswith("tracks"):
            print("  %s: %d grupos, %d vértices, %d triângulos" % (rel, g, v, i // 3))
    index = os.path.join(out, "models", "index.txt")
    os.makedirs(os.path.dirname(index), exist_ok=True)
    with open(index, "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(listed) + "\n")
    print("modelos: %d convertidos, %d no total" % (done, len(listed)))


if __name__ == "__main__":
    main()
