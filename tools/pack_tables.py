"""Empacota extracted/Tables/Physics.json em Physics.bin, o arquivo que o port lê (romfs no 3DS,
pasta de dados no PC). O conteúdo vem da ROM: gerar fora do código-fonte (pasta de build ou temporária).

Formato (little endian), lido por source/sim/TablesFile.cpp:
  "VRPT", u32 versão (1), u32 número de entradas
  por entrada: u16 tamanho do nome, nome (ASCII), u32 número de ints, int32 x n
Os campos dos carros viram "cars/<n>/<campo>"; o nome do carro vai como os códigos dos caracteres.

Uso: python -I pack_tables.py <Physics.json> <Physics.bin>
"""
import json
import struct
import sys


def main():
    j = json.load(open(sys.argv[1], encoding="utf-8"))
    entries = []
    for name, value in j.items():
        if isinstance(value, list) and value and isinstance(value[0], int):
            entries.append((name, value))
    for i, car in enumerate(j["cars"]):
        for field, value in car.items():
            if field == "name":
                value = [ord(c) for c in value]
            entries.append(("cars/%d/%s" % (i, field), value))
    out = [b"VRPT", struct.pack("<II", 1, len(entries))]
    for name, value in entries:
        n = name.encode("ascii")
        out.append(struct.pack("<H", len(n)) + n + struct.pack("<I", len(value)))
        out.append(struct.pack("<%di" % len(value), *value))
    with open(sys.argv[2], "wb") as f:
        f.write(b"".join(out))
    print("%d entradas -> %s" % (len(entries), sys.argv[2]))


if __name__ == "__main__":
    main()
