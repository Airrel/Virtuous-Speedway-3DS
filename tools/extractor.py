"""Extrator dos dados do Virtua Racing Deluxe (32X) para o VirtuousSpeedway3D (o port nativo).

Lê a ROM do usuário e grava em extracted/ (tools/vrpaths.py) o que o port converte para o romfs (tools/make_romfs.py):
  - as 5 pistas inteiras, em OBJ (um grupo por bloco de células da grade), com colisão, trechos, céu e paleta;
  - os modelos avulsos (carros, oponentes, faixas, equipe de box, cenário, HUD), um OBJ cada;
  - as tabelas da física e as imagens e layouts da UI;
  - um JSON com o que foi extraído e de onde.

Uso (o build3ds.bat roda sozinho quando falta a pasta extracted/):
    python -I extractor.py                       (tudo; as ROMs são achadas pelo MD5 na pasta rom/)
    python -I extractor.py --rom "<USA>.32x" [--rom-jp "<JP>.32x"]
    python -I extractor.py --target track --track 0 --preview

A ROM USA é obrigatória; a JP é opcional (o logo SEGA, o céu de Bay Bridge e detalhes do cenário).
Sem dependências fora da biblioteca padrão do Python 3.

A ROM nunca é copiada. A saída é derivada da ROM: não versionar, não distribuir (README.md, "Legal").
Formatos: Docs/03_Data.md.
"""

import argparse
import hashlib
import json
import math
import os
import struct
import sys
import zlib

# ROM suportada: Virtua Racing Deluxe (USA).
ROM_SIZE = 3145728
ROM_MD5 = "72b1ad0f949f68da7d0a6339ecd51a3f"
ROM_JP_MD5 = "08cae0a96d9ee07001c6e1c247d407c6"  # Virtua Racing Deluxe (Japan): o logo SEGA, o céu de Bay Bridge, as vacas e o trator

# Grades 32 x 32 das pistas (offsets na ROM). Cada long é o endereço SH2 do modelo da célula.
GRIDS = [0x15C000, 0x15D000, 0x15E000, 0x15F000, 0x161000]
# Ordem das pistas confirmada pelos céus (write_sky: mar com ilhas = Bay Bridge) e pelos nomes da trilha
# original (Sand Park = a quinta).
TRACK_NAMES = ["BigForest", "BayBridge", "Acropolis", "Highland", "SandPark"]
GRID_SIDE = 32
EMPTY_CELL = 0x2207FFFE

# Paletas do 32X (256 cores BGR555). A corrida copia uma completa e depois sobrescreve as
# cores 32..95 com uma parcial (race_scene_init_004a32, $004AC4..$004AE0).
FULL_PALETTES_TABLE = 0x3A220   # $8BA220 visto pelo 68000
PARTIAL_PALETTES_TABLE = 0x3AE38    # $8BAE38 visto pelo 68000
FULL_PALETTES = 6
PARTIAL_PALETTES = 3
PARTIAL_FIRST_COLOR = 32
PARTIAL_COLORS = 64

# Escala dos vértices para unidades de mundo (as do 16.16 do SH2, onde uma célula = 64):
# a pista usa vertex << 11, os objetos vertex << 6 (hle.c, vertex_shift).
TRACK_DIVISOR = 32.0
OBJECT_DIVISOR = 1024.0

# ---- Modelos avulsos ----
#
# Cada tipo de carro tem um bloco de modelos na ROM que a corrida copia para a SDRAM do SH2 em
# 0x0603C000; as tabelas do 68000 apontam para a cópia. Endereço na SDRAM -> offset na ROM:
# base do bloco do tipo + (endereço - 0x0603C000).
CAR_SDRAM = 0x0603C000
CAR_BASES = [0x280000, 0x283D96, 0x286EE2]
CAR_NAMES = ["Type0_Formula", "Type1_StockCar", "Type2_Prototype"]  # na ordem dos blocos de CAR_BASES
CAR_RECORDS_TABLE = 0x0156C8  # 3 ponteiros 68000 para registros de 0x44 bytes, um por tipo
# As peças (+04..+1C) são pedaços de pneu e de carroceria, provavelmente da animação de box.
CAR_RECORD_FIELDS = [          # deslocamento no registro -> nome do modelo
    (0x00, "Body"), (0x04, "Part04"), (0x08, "Part08"), (0x0C, "Part0C"), (0x10, "Shadow"),
    (0x14, "Part14"), (0x18, "Part18"), (0x1C, "Part1C"), (0x20, "SteeringWheel"),
    (0x38, "Variant38"), (0x3C, "Variant3C"), (0x40, "Variant40")]
OPPONENTS_TABLE = 0x0158E4        # 3 ponteiros 68000; por tipo, 4 cores x (0, perto, médio, longe)
OPPONENT_LEVELS = ["Near", "Mid", "Far"]
OPPONENT_WHEELS_TABLE = 0x0158C0   # por tipo: (corpo perto, roda 1, roda 2)
BANNERS_TABLE = 0x015B4E           # 12 faixas de largada/checkpoint (6 START, 6 C.P.)
PIT_TABLE = (0x015B8E, 0x0162CA)  # quadros da animação da equipe de box (com repetições)
PIT_SEQUENCES = 0x015B7E           # $895B7E: 4 ponteiros SH2, um por mecânico, para os quadros
PIT_FRAMES = 28                    # C026 = 0..27; cada quadro = 4 ponteiros de modelo (0 = nenhum)
# Efeitos do carro do jogador: sequências de modelos prontos,
# um por quadro. O SH2 copia a ROM 0x28C43C para a SDRAM 0x06033000 (tabela de cópias em 0x024698);
# as tabelas do 68000 apontam para a cópia. Ordem e nomes = os índices de $9B54 (C00C..C024).
EFFECTS_SDRAM = 0x06033000
EFFECTS_BASE = 0x28C43C
EFFECT_TABLES = [   # (nome, tabela de ponteiros no 68000 -> offset na ROM, quadros)
    ("Smoke", 0x0159B0, 8),     # C00C: fumaça dos pneus (f80/f82)
    ("Sparks", 0x0159D0, 11),   # C012: faíscas do quique (f86)
    ("Exhaust", 0x0159FC, 10),  # C018: chama do escapamento na redução (f84)
    ("Grass", 0x015A24, 8),     # C01E/C024: grama das rodas traseiras (f98/f9A)
    ("Dirt", 0x015A44, 8),      # C00E/C010: terra das rodas traseiras (fE6/fE8)
]
# $CFAE: posição de cada um dos 8 registros de efeito (FF6178, 6 bytes: x, y, z), por tipo de carro.
EFFECT_POSITIONS_TABLE = 0x0155CC
EFFECT_RECORDS = 8
# Cenário animado de Big Forest ($385E): a tabela $883924 tem
# 2 objetos de 28 bytes, cada um uma base no mundo (x, altura, z, rumo, +$E, modelo) e a peça móvel
# relativa a ela (x, altura, z, rumo, +$E, modelo). Ordem do código: a roda-gigante (gira) e o barco
# (balança). As outras pistas têm outras rotinas ($383E por C8A0); as que o port usa estão logo abaixo.
BIG_FOREST_SCENERY = 0x003924
BAY_BRIDGE_BARRIERS = 0x003A4E   # $395C: 4 x (x, altura, z, rumo, +$E), modelo $22295A24 (StripedBarrier)
BAY_BRIDGE_TOWER = 0x003A76      # modelo $222A218E (Tower)
BAY_BRIDGE_WINDMILL = 0x003A80   # base $222A20DE (Windmill_House) e peça $222A2272 (Windmill_Blades)
HIGHLAND_STATUE = 0x003A9C       # $3AAA: x, altura, z, +$C, +$E, modelo $222A2508 (Statue)
SCENERY_OBJECTS = 2
SCENERY_BYTES = 28
SCENERY_MOTIONS = ["Spin", "Swing"]
# Faixas START/C.P. ($37B6): ponteiro por pista (C8A0 = pista x 4) para 3 faixas de 14 bytes (x, altura,
# z, rumo, largura x 256 e o ponteiro dos 6 quadros, BANNERS_TABLE START ou C.P.).
BANNER_TRACKS = 0x015A64
BANNERS_PER_TRACK = 3
BANNER_BYTES = 14
# Partículas: cada triângulo das faíscas, da grama e da terra é aumentado em volta do
# próprio centro (o centro, que dá a posição e o espalhamento, fica igual). Na ROM eles têm ~28
# unidades (~0,03 de mundo, 2~3 pixels), e o preenchimento do SH2 os engorda: as pontas de cada linha
# entram (+1 pixel), a borda esquerda desenha uma linha a mais e o meio é preenchido em pares de
# pixels (sh2raster.c do VRDE, conferido contra o 32X). No vídeo, ~7–9 linhas de 224 no original
# contra ~2,5 sem o aumento; a GPU do 3DS não engorda nada, e PARTICLE_ENLARGE compensa.
PARTICLE_SEQUENCES = ("Sparks", "Grass", "Dirt")
PARTICLE_ENLARGE = 2.5

LOOSE_MODELS = [                # (pasta, nome, offset na ROM)
    ("Scenery", "Structure_2A1498", 0x2A1498),
    ("Scenery", "FerrisWheel", 0x2A160C),
    ("Scenery", "Structure_2A1DBE", 0x2A1DBE),
    ("Scenery", "Boat", 0x2A1EB8),
    ("Scenery", "StripedBarrier", 0x295A24),
    ("Scenery", "Tower", 0x2A218E),
    ("Scenery", "Windmill_House", 0x2A20DE),
    ("Scenery", "Windmill_Blades", 0x2A2272),
    ("Scenery", "Statue", 0x2A2508),
    ("Scenery", "Triangle_290230", 0x290230),
    # Mapas de curso do HUD: tabela 0x015670, registros de 16 bytes (ponteiro, 0, 0x00640000,
    # 0xF0000000), um por pista. O 0 tem o traçado de Big Forest (conferido de cima).
    ("HUD", "Map_Track0_BigForest", 0x294E12),
    ("HUD", "Map_Track1", 0x295034),
    ("HUD", "Map_Track2", 0x2952B8),
    ("HUD", "Map_Track3", 0x29551A),
    ("HUD", "Map_Track4", 0x295790),
    ("HUD", "Needle", 0x2959D6),
    ("HUD", "Text_GOAL", 0x29660C),
    ("HUD", "Text_GAMEOVER", 0x295ADE),
    ("HUD", "MenuMap_29A2EE", 0x29A2EE),  # contornos de curso com normais; provavelmente de menu
    ("HUD", "MenuMap_29D32C", 0x29D32C),
    ("Others", "Car_WithWheels_2BDAE6", 0x2BDAE6),
    ("Others", "Car_WithWheels_2BEA76", 0x2BEA76),
    ("Others", "Car_WithWheels_2BF710", 0x2BF710),
    ("Others", "Car_289CC8", 0x289CC8),
    ("Others", "Object_28C43C", 0x28C43C),
    ("Others", "Cars_2B5FF6", 0x2B5FF6),
    ("Others", "Cars_2B9122", 0x2B9122),
]

# ---- Tabelas de física ----
# Offsets na ROM. Endereços do 68000 em $900000..$9FFFFF são o banco 1: offset = end - $800000.
PHYSICS_TABLES = [  # (nome no JSON, offset, quantidade de words, com sinal)
    ("sine", 0x130000, 257, True),               # $930000: quarto de onda, amplitude 256
    ("gearRatio", 0x00A1F0, 7, False),       # $88A1F0: subir = v*r>>8, descer = (v<<8)/r
    ("upshiftThreshold", 0x00A1E2, 7, False),         # $88A1E2: câmbio automático, sobe acima disto
    ("downshiftThreshold", 0x139EDE, 7, True),         # $939EDE: desce abaixo disto
    ("dragMT", 0x13910E, 134, False),         # $93910E: torque/arrasto, índice = velocidade >> 7
    ("dragAT", 0x138FCE, 134, False),         # $938FCE: idem, câmbio automático
    ("speed", 0x13925E, 1600, True),        # $93925E: atrito por velocidade, 4 tabelas seguidas (Formula AT,
                                            #   Formula MT, Stock Car AT, MT); $C27C aponta uma ($A18E)
    ("speedLimit", 0x00A218, 96, False),   # $88A218: 6 linhas (carro x AT/MT) de 16
    # Reação à batida e volta à pista:
    ("atanRange1", 0x130202, 256, True),         # $930202: atan2_calc ($8FC8), |razão| < $400
    ("atanRange2", 0x130402, 153, True),         # $930402: idem, $400 <= |razão| < $D8F
    ("crashOffsets", 0x139EEC, 164, True), # $939EEC: field_check_guard ($80CC), 4 words por tick
    ("spinHeading", 0x00A2D8, 60, True),          # $88A2D8: effect_timer_mgmt ($A350), f6E por tick
    # Inclinação do carro ($70AA): ângulo pela diferença de altura entre cantos
    ("sideTilt", 0x13A02C, 512, True),  # $93A02C: rolagem, cantos 1 - 0 (largura)
    ("frontTilt", 0x13A42C, 512, True),  # $93A42C: arfagem, cantos 2 - 0 (comprimento)
    ("opponentRoll", 0x13A82C, 512, True),  # $93A82C: $7AB6, rolagem dos oponentes, +$32 - +$C6
    ("opponentPitch", 0x13AC2C, 512, True),  # $93AC2C: $7AB6, arfagem dos oponentes, +$C8 - +$32
]
# IA dos oponentes:
PHYSICS_TABLES += [
    ("aiAccel", 0x019DA4, 400, True),     # $899DA4: $A3EA, aceleração da IA por f04 (menos f16, / $67)
    ("aiBaseSpeed", 0x137E7E, 144, True),  # $937E7E -> RAM FAD8 ($A80A): +$0A/+$B6 de cada oponente;
                                           #   tipo x 48 + dificuldade x 16 + oponente (15 usados)
    ("aiProfile", 0x137F9E, 216, True),    # $937F9E -> RAM FBF8 ($A144, C280): tipo x 72 +
                                           #   dificuldade x 24 + pista x 4 + (+$C2 >> 4)
    ("aiProfileIndex", 0x13814E, 15, True),  # $93814E ($CD4C): +$C2 de cada oponente
    # Demo (conferido com o trace do BizHawk): o roteiro ($BC40) chama $A050 a cada tick,
    # que aponta C280 para esta tabela: tipo x 24 + pista x 4 + (+$C2 >> 4) (C8A0 = pista x 4).
    ("demoProfile", 0x00A0B4, 72, True),
]
GRID_TABLE = 0x1382BA   # $9382BA ($CDD2): por tipo de carro, ponteiros; [24 + pista x 4] -> 16 x (x, y, z, rumo)
AI_LINES_TABLE = 0x018A7C  # $898A7C ($CD4C): por pista, 15 ponteiros para a linha de corrida de cada oponente
PHYSICS_TABLES_BYTES = [  # (nome no JSON, offset, quantidade de bytes)
    ("targetShift", 0x007E74, 6),           # $887E74: race_state_read_sound_trigger, por pista
]
# Câmeras ($B77C e $B8A4/$B990): o registro do carro (+$34, RAM $C744) aponta
# para 16 ponteiros, um por transição (vista antiga x 4 + nova, vistas 0 = cockpit .. 3), cada um
# para 21 longs (altura $C054 na word alta, distância $C056 na baixa). A transição lê do quadro 20
# ao 1; o 1 é a vista de chegada. Os 16 seguintes (+$40, $C8BC) são os da tela dividida (2 jogadores).
RECORD_CAMERAS = 0x34
CAMERA_TRANSITIONS = 16
CAMERA_FRAMES = 21
CAR_PARAMETERS_TABLE = 0x018818  # $898818: 3 ponteiros (um por tipo de carro) para blocos de
                                    # [long tabela de marchas] + 14 words (RAM $C0E6..$C0FA)
CAR_PARAMETERS = 14

# Marca de "polígono sem luz" no UV: índice + PALETTE_WIDTH (source/shaders/palette.v.pica).
PALETTE_WIDTH = 256
PALETTE_HEIGHT = 8

# Polígonos no mesmo plano, um sobre o outro (faixas, zebras, marcas no asfalto): o original
# desenha por ordem e não tem z-buffer; aqui o de cima é elevado na direção da sua frente, para
# não brigar no z-buffer. Valores em unidades de mundo (uma célula = 64), antes da --scale.
LAYER_ELEVATION = 0.1        # por camada (0,05 ainda briga no z-buffer do 3DS)
PLANE_TOLERANCE = 0.0625    # distância máxima ao plano para contar como "mesmo plano"
MIN_PARALLEL = 0.999      # produto escalar mínimo entre as normais
# Na pista inteira (compute_track_layers): faixas muito finas têm normal imprecisa e algumas ficam
# até ~0.08 fora do plano do asfalto, então os limites são mais largos.
TRACK_TOLERANCE = 0.125
TRACK_PARALLEL = 0.995
# Paredes (z-fighting em janelas e placas de Highland e Sand Park no aparelho): o erro de profundidade
# cresce com a distância, e janelas e placas são vistas de longe; no chão, 0,1 continua bastando. Com a
# profundidade em float24 (16 bits de mantissa), o erro é ~z² / (65536 * 2 * near): no far 255 (o do
# original), ~0,25 com near 2 e ~0,57 com near 0,875 (cockpit) — 0,25 ainda briga no aparelho. Só muda a
# posição dos vértices na extração, sem custo em tempo de execução. Em parede (|normal.y| abaixo de
# VERTICAL_LIMIT), a camada sobe WALL_LAYER_ELEVATION, e conta como "mesmo plano" o polígono menor até
# WALL_TOLERANCE à frente do maior.
WALL_LAYER_ELEVATION = 0.6
WALL_TOLERANCE = 0.3
# Sobreposição em parede pela área da interseção (compute_track_layers): pelo menos isto, em unidades², e esta
# fração da área do menor; abaixo, é emenda de vizinhos pelo arredondamento das coordenadas.
WALL_MIN_OVERLAP = 0.1
WALL_MIN_OVERLAP_SHARE = 0.02
# Modelos do cockpit (vista 0): ficam a 0,2..1,8 da câmera, numa câmera própria de near
# curto. A regra da pista (o menor por cima, sobreposição nos dois sentidos) acha os pares que a da
# ordem não acha (as duas peças da face do volante sobre o cubo); a elevação é proporcional à
# distância: a pista resolve com 0,1 a ~10 unidades com near 2, e a precisão cai com z² / near, então
# a 0,2..0,5 com near 0,05..0,1 bastam ~0,01. Com 0,1 a peça sairia quase do tamanho do volante.
COCKPIT_LAYER_ELEVATION = 0.01
COCKPIT_TOLERANCE = 0.02
# Modelos dos carros fora do cockpit: ficam a ~3..40 da câmera de perseguição (near 2).
# Com os 0,1 da pista, o miolo da roda traseira (0,002 acima do pneu no original) sairia 0,1 para fora,
# quase um terço da largura do pneu. Pela regra z² / near, 0,02 ainda sobra perto de 100 unidades.
CAR_LAYER_ELEVATION = 0.02
# Face de trás na pista (track_back_faces): só nos polígonos de dois lados que ficam por
# cima de outro chão (as vigas da ponte de Big Forest), não nos que ficam sobre a água (o tabuleiro
# sobre o lago, nunca visto por baixo). Folga mínima até o polígono de baixo, em unidades de mundo.
BACK_FACE_GAP = 2.0
# Cores da água por pista (índices de paleta). Big Forest: o lago, 132..134 (azuis da paleta 0).
# As outras pistas não têm cores aqui: nelas, qualquer chão embaixo conta.
TRACK_WATER_COLORS = {0: (132, 133, 134)}
# Decoração vista dos dois lados (track_back_faces): um polígono de dois lados quase
# vertical (árvores, treliça da ponte, bandeiras, mastros, placas, guard-rail) ganha a face de trás só
# se a pista fica dos dois lados do seu plano: algum ponto das linhas de corrida (as 4 dos oponentes e
# a do box, com DECORATION_MARGIN para cada lado, para as câmeras deslocadas da demo) na frente e algum
# atrás, até DECORATION_VIEW_DISTANCE (o far da câmera da corrida). Visto só por
# trás, o polígono é invertido, sem custo. Sem teste de oclusão: na dúvida, ganha a face. Unidades de
# mundo.
DECORATION_VIEW_DISTANCE = 4080 / 16.0
DECORATION_MARGIN = 10.0
VERTICAL_LIMIT = 0.7   # |normal.y| abaixo disto: polígono quase vertical
# Polígono alto visto por baixo (Bay Bridge): um polígono de dois lados virado para cima,
# sem chão embaixo (em Bay Bridge o mar não é polígono), ganha a face de trás se a pista passa por baixo
# dele: um ponto das linhas de corrida a até ELEVATED_VIEW_DISTANCE, com o chão (um polígono virado para
# cima, que não é água) mais de ELEVATED_HEIGHT abaixo do polígono (acima da câmera de perseguição). Pega
# os cabos da ponte (52 polígonos, cores 134/135), que no original passam por cima do carro. Unidades
# de mundo.
ELEVATED_VIEW_DISTANCE = 40.0
ELEVATED_HEIGHT = 8.0
# Mais baixo (comparado com o vídeo da demo de Bay Bridge): os trechos do cabo perto do tabuleiro, no começo,
# no meio e no fim da ponte (12 polígonos, 4,6 a 7 acima do chão), sumiriam de perto. Também ganha a face
# de trás o polígono mais de ELEVATED_LOW_HEIGHT acima do chão se a câmera, ELEVATED_CAMERA_HEIGHT acima
# do chão do ponto de vista, fica mais de ELEVATED_MARGIN atrás do plano dele (vê o lado de baixo). Só a
# altura menor pegaria ~90 polígonos de chão em ladeira por pista; com o lado do plano, são +45 em Bay Bridge e
# +5 em Big Forest.
ELEVATED_LOW_HEIGHT = 4.0
ELEVATED_CAMERA_HEIGHT = 1.0
ELEVATED_MARGIN = 1.0
BACK_FACE = 1          # valores de track_back_faces / add_model(back_faces=...)
FLIP_FACE = 2

MATERIAL_OPAQUE = "VR_Opaque"
MATERIAL_TRANSPARENT = "VR_Transparent"
# Grupo em que nenhum polígono opaco tem normal (a pista inteira): material sem cálculo de luz. Num grupo
# misto, os sem luz ficam no VR_Opaque (o shader já os reconhece pela marca no UV), para o grupo não virar
# dois draw calls.
MATERIAL_UNLIT = "VR_Unlit"


class Rom:
    def __init__(self, data):
        self.data = data

    def word(self, o):
        return struct.unpack_from(">H", self.data, o)[0]

    def sword(self, o):
        return struct.unpack_from(">h", self.data, o)[0]

    def long(self, o):
        return struct.unpack_from(">I", self.data, o)[0]

    def from_sh2(self, address):
        """Endereço do SH2 (cartucho em 0x02000000, com ou sem cache) -> offset na ROM."""
        a = address & ~0x20000000
        if 0x02000000 <= a < 0x02000000 + len(self.data):
            return a - 0x02000000
        raise ValueError("endereço SH2 fora da ROM: 0x%08X" % address)

    def from_68000(self, address):
        """Endereço do 68000 no modo 32X -> offset na ROM (só a janela fixa $880000..$8FFFFF)."""
        if 0x880000 <= address < 0x900000:
            return address - 0x880000
        raise ValueError("endereço 68000 fora da janela fixa: 0x%06X" % address)


def offset_modelo_carro(rom, value, type_index):
    """Ponteiro de uma tabela de carro (cópia na SDRAM ou ROM direto) -> offset na ROM, ou None."""
    a = value & ~0x20000000
    if CAR_SDRAM <= a < 0x06040000:
        return CAR_BASES[type_index] + (a - CAR_SDRAM)
    if 0x02000000 <= a < 0x02000000 + len(rom.data):
        return a - 0x02000000
    return None


class Polygon:
    __slots__ = ("color", "indices", "normal", "dither", "two_sided")

    def __init__(self, color, indices, normal, dither, two_sided=False):
        self.color = color            # índice de paleta (byte alto da palavra de cor)
        self.indices = indices    # 3 ou 4 vértices, na ordem do original
        self.normal = normal      # (x, y, z) inteiros do original, ou None
        self.dither = dither      # True: só metade dos pixels (vira 50% de transparência)
        # Sem o bit 4 do cabeçalho o SH2 desenha os dois lados (hle.c: "drawn only when facing the
        # camera" é o bit 0x10). Os efeitos são todos de dois lados.
        self.two_sided = two_sided


def read_model(rom, offset):
    """Formato do modelo:
    word n_vertices, word (não usado), n x (int16 x, y, z), polígonos até o tipo 0x0C."""
    n = rom.word(offset)
    p = offset + 4
    vertices = []
    for i in range(n):
        vertices.append((rom.sword(p), rom.sword(p + 2), rom.sword(p + 4)))
        p += 6

    polygons = []
    slots = [0, 0, 0, 0]
    while True:
        header = rom.word(p)
        p += 2
        type_index = (header >> 8) & 0x0E
        if type_index == 0x0C:
            break
        color = rom.word(p)
        p += 2
        # Bits 9..11: o que o polígono herda do anterior (faixa de polígonos).
        if type_index == 0:
            slots[0] = rom.word(p) // 16
            slots[1] = rom.word(p + 2) // 16
            p += 4
        elif type_index == 2:
            slots[1] = slots[3]
        elif type_index == 4:
            slots[0] = slots[3]
            slots[1] = slots[2]
        else:
            slots[0] = slots[2]
        slots[2] = rom.word(p) // 16
        p += 2
        triangle = (color & 1) != 0
        if triangle:
            slots[3] = slots[2]
        else:
            slots[3] = rom.word(p) // 16
            p += 2
        normal = None
        if header & 0x20:
            normal = (rom.sword(p), rom.sword(p + 2), rom.sword(p + 4))
            p += 6
        indices = slots[:3] if triangle else slots[:4]
        for i in indices:
            if i >= n:
                raise ValueError("modelo em 0x%X: índice de vértice %d >= %d" % (offset, i, n))
        polygons.append(Polygon(color >> 8, list(indices), normal, (color & 2) != 0, (header & 0x10) == 0))
    return vertices, polygons


def read_palette(rom, full, partial):
    """256 cores RGBA 0..255. A parcial (ou None) sobrescreve as cores 32..95."""
    def bgr555(v):
        r, g, b = v & 31, (v >> 5) & 31, (v >> 10) & 31
        return (r * 255 // 31, g * 255 // 31, b * 255 // 31)

    base = rom.from_68000(rom.long(FULL_PALETTES_TABLE + 4 * full))
    colors = [bgr555(rom.word(base + 2 * i)) for i in range(256)]
    if partial is not None:
        base = rom.from_68000(rom.long(PARTIAL_PALETTES_TABLE + 4 * partial))
        for i in range(PARTIAL_COLORS):
            colors[PARTIAL_FIRST_COLOR + i] = bgr555(rom.word(base + 2 * i))
    return colors


# ---- Geometria e conversão de eixos ----
#
# Original: x à direita, y para CIMA, z para a frente (canhoto, o espaço do jogo). A face da frente
# é a que tem cross(v1 - v0, v2 - v0) apontando para LONGE de quem olha: as faces horizontais
# vistas de cima têm esse produto com y < 0. Com y para baixo, as árvores ficariam de cabeça para
# baixo e as normais invertidas.
#
# OBJ: destro, y para cima, face da frente em sentido anti-horário. O leitor (tools/convert_models.py)
# espelha o x de volta (destro -> canhoto), então o OBJ guarda (-x, y, z) para chegar a (x, y, z).
# Com esse espelho, a ordem original dos vértices já fica anti-horária vista de frente no OBJ,
# e a normal geométrica calculada no OBJ aponta para a frente.

def to_obj(v, divisor, scale):
    return (-v[0] / divisor * scale, v[1] / divisor * scale, v[2] / divisor * scale)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def normalize(v):
    m = (v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) ** 0.5
    if m == 0:
        return (0.0, 1.0, 0.0)
    return (v[0] / m, v[1] / m, v[2] / m)


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def project(p, n):
    """Ponto no plano de normal n, em 2D: descarta o eixo dominante da normal."""
    k = max(range(3), key=lambda i: abs(n[i]))
    return tuple(p[i] for i in range(3) if i != k)


def inside(point, polygon):
    x, y = point
    result = False
    for i in range(len(polygon)):
        (ax, ay), (bx, by) = polygon[i], polygon[i - 1]
        if (ay > y) != (by > y) and x < ax + (y - ay) * (bx - ax) / (by - ay):
            result = not result
    return result


def overlap_area(subject, clip):
    """Área da interseção de dois polígonos convexos em 2D (Sutherland-Hodgman)."""
    def signed(pts):
        return sum(pts[i - 1][0] * pts[i][1] - pts[i][0] * pts[i - 1][1] for i in range(len(pts))) / 2.0
    if signed(clip) < 0:
        clip = list(reversed(clip))
    out = list(subject)
    for i in range(len(clip)):
        a, b = clip[i - 1], clip[i]
        if not out:
            break
        def side(p):
            return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
        source, out = out, []
        for j in range(len(source)):
            p, q = source[j - 1], source[j]
            sp, sq = side(p), side(q)
            if sq >= 0:
                if sp < 0:
                    t = sp / (sp - sq)
                    out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
                out.append(q)
            elif sp >= 0:
                t = sp / (sp - sq)
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return abs(signed(out)) if len(out) >= 3 else 0.0


def compute_layers(pos, polygons, tolerance):
    """Camada de cada polígono: 0 = base; n = está no mesmo plano e por cima (o centro dentro)
    de um polígono anterior da camada n - 1. A ordem do modelo é a ordem de desenho do original,
    então o de cima é o que vem depois."""
    previous = []  # (indices, normal, distância do plano, camada)
    layers = []
    for pol in polygons:
        a, b, c = (pos[i] for i in pol.indices[:3])
        n = normalize(cross(sub(b, a), sub(c, a)))
        center = tuple(sum(pos[i][k] for i in pol.indices) / len(pol.indices) for k in range(3))
        layer = 0
        for indices, nq, dq, cq in previous:
            if cq + 1 <= layer:
                continue
            if dot(n, nq) < MIN_PARALLEL or abs(dot(nq, center) - dq) > tolerance:
                continue
            if inside(project(center, nq), [project(pos[i], nq) for i in indices]):
                layer = cq + 1
        previous.append((pol.indices, n, dot(n, a), layer))
        layers.append(layer)
    return layers


def polygon_area(pts):
    """Área de um polígono plano em 3D (metade do módulo da soma dos produtos vetoriais)."""
    acc = (0.0, 0.0, 0.0)
    for i in range(len(pts)):
        c = cross(pts[i], pts[(i + 1) % len(pts)])
        acc = (acc[0] + c[0], acc[1] + c[1], acc[2] + c[2])
    return 0.5 * (dot(acc, acc) ** 0.5)


def opponent_lines(rom, track):
    """A primeira linha de corrida dos oponentes da pista ($898A7C) e a distância entre as 4."""
    table = from_68000_banks(rom.long(AI_LINES_TABLE + 4 * track))
    first = from_68000_banks(rom.long(table))
    return first, from_68000_banks(rom.long(table + 4)) - first


def track_view_points(rom, track, scale, margin):
    """Pontos (x, z) no espaço do OBJ de onde a câmera vê a pista: as 4 linhas de corrida
    dos oponentes e a do box ($898A04, as mesmas tabelas de write_segments), cada trecho com o meio e
    'margin' para cada lado. Registros de 6 bytes (x, z, fator); posição do 68000 / 16 = mundo."""
    p = [from_68000_banks(rom.long(SEGMENTS_TABLE + 20 * track + 4 * k)) for k in range(5)]
    center, line, target, box, racing_line = p
    lanes, step = opponent_lines(rom, track)
    count = step // 6
    lines = [(lanes + step * k, count) for k in range(4)]
    if not lanes <= racing_line < lanes + 4 * step:   # Sand Park: a linha do jogador é uma quinta
        lines.append((racing_line, count))
    lines.append((box, max(rom.data[line:center]) + 3))
    points = []
    for start, n in lines:
        pts = [to_obj((rom.sword(start + 6 * i), 0, rom.sword(start + 6 * i + 2)), 16.0, scale)
               for i in range(n)]
        for a, b in zip(pts, pts[1:]):
            dx, dz = b[0] - a[0], b[2] - a[2]
            d = math.hypot(dx, dz) or 1.0
            sx, sz = -dz / d * margin, dx / d * margin
            for x, z in ((a[0], a[2]), ((a[0] + b[0]) / 2, (a[2] + b[2]) / 2)):
                points += [(x - sx, z - sz), (x, z), (x + sx, z + sz)]
    return points


def track_back_faces(items, water, gap, view_points, view_distance, elevated_distance, elevated_height,
                     elevated_low=None, camera_height=0.0, margin=0.0, cell=16.0):
    """Quais polígonos da pista ganham a face de trás (BACK_FACE) ou são invertidos (FLIP_FACE),
    items = lista de (pontos no espaço do OBJ, Polygon), na ordem da pista. Só os de dois
    lados (sem o bit 0x10):
    - virado para cima, com um polígono que não é água embaixo do centro ou de algum vértice a mais
      de 'gap': dá para vê-lo por baixo, de cima da pista. Em Big Forest, as 58 vigas da ponte (cores
      156/157); o tabuleiro sobre o lago (364 polígonos) fica sem. Sem chão embaixo, se algum ponto de
      view_points a até elevated_distance tem um chão (não água) mais de elevated_height abaixo dele: os
      cabos de Bay Bridge (ELEVATED_VIEW_DISTANCE). Ou mais de elevated_low abaixo, com a câmera
      (camera_height acima desse chão) mais de margin atrás do plano: os trechos baixos dos cabos;
    - quase vertical (decoração): pelos lados do plano onde há pontos de view_points até
      view_distance (track_view_points). Dos dois lados, face de trás; só atrás, invertido."""
    normals = []
    boxes = []
    buckets = {}
    for k, (pts, _) in enumerate(items):
        normals.append(normalize(cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))))
        xs = [p[0] for p in pts]
        zs = [p[2] for p in pts]
        boxes.append((min(xs), max(xs), min(zs), max(zs)))
        for gx in range(int(math.floor(min(xs) / cell)), int(math.floor(max(xs) / cell)) + 1):
            for gz in range(int(math.floor(min(zs) / cell)), int(math.floor(max(zs) / cell)) + 1):
                buckets.setdefault((gx, gz), []).append(k)

    def inside_xz(x, z, pts):
        inside = False
        for k in range(len(pts)):
            x1, z1 = pts[k][0], pts[k][2]
            x2, z2 = pts[(k + 1) % len(pts)][0], pts[(k + 1) % len(pts)][2]
            if (z1 > z) != (z2 > z) and x < x1 + (z - z1) * (x2 - x1) / (z2 - z1):
                inside = not inside
        return inside

    def under(p, own):
        """o polígono mais alto embaixo do ponto, a mais de 'gap', ou None"""
        best, top = None, None
        for j in buckets.get((int(math.floor(p[0] / cell)), int(math.floor(p[2] / cell))), []):
            b = boxes[j]
            if j == own or not (b[0] <= p[0] <= b[1] and b[2] <= p[2] <= b[3]):
                continue
            pts = items[j][0]
            if not inside_xz(p[0], p[2], pts):
                continue
            n = normals[j]
            if abs(n[1]) < 1e-6:
                h = max(q[1] for q in pts)
            else:
                h = pts[0][1] - (n[0] * (p[0] - pts[0][0]) + n[2] * (p[2] - pts[0][2])) / n[1]
            if h < p[1] - gap and (top is None or h > top):
                best, top = j, h
        return best

    view_buckets = {}
    for x, z in view_points:
        view_buckets.setdefault((int(math.floor(x / cell)), int(math.floor(z / cell))), []).append((x, z))
    reach = int(view_distance // cell) + 1

    def floors(x, z):
        """as alturas dos polígonos virados para cima (não água) no ponto: a pista pode ter dois andares"""
        out = []
        for j in buckets.get((int(math.floor(x / cell)), int(math.floor(z / cell))), []):
            b = boxes[j]
            n = normals[j]
            if n[1] <= VERTICAL_LIMIT or items[j][1].color in water or not (b[0] <= x <= b[1] and b[2] <= z <= b[3]):
                continue
            pts = items[j][0]
            if inside_xz(x, z, pts):
                out.append(pts[0][1] - (n[0] * (x - pts[0][0]) + n[2] * (z - pts[0][2])) / n[1])
        return out

    view_floors = {}
    for x, z in view_points:
        hs = floors(x, z)
        if hs:
            view_floors.setdefault((int(math.floor(x / cell)), int(math.floor(z / cell))), []).append((x, z, min(hs)))
    elevated_reach = int(elevated_distance // cell) + 1

    def seen_from_below(c, low, n, p0):
        """algum ponto de vista a até elevated_distance com chão mais de elevated_height abaixo de low, ou
        mais de elevated_low abaixo e a câmera atrás do plano (normal n, ponto p0)"""
        bx, bz = int(math.floor(c[0] / cell)), int(math.floor(c[2] / cell))
        for gx in range(bx - elevated_reach, bx + elevated_reach + 1):
            for gz in range(bz - elevated_reach, bz + elevated_reach + 1):
                for x, z, h in view_floors.get((gx, gz), ()):
                    if (x - c[0]) ** 2 + (z - c[2]) ** 2 > elevated_distance ** 2:
                        continue
                    if h < low - elevated_height:
                        return True
                    if elevated_low is not None and h < low - elevated_low and                             n[0] * (x - p0[0]) + n[1] * (h + camera_height - p0[1]) + n[2] * (z - p0[2]) < -margin:
                        return True
        return False

    def sides(c, nx, nz):
        """(frente, trás): há pontos de vista na frente / atrás do plano vertical, até view_distance"""
        front = back = False
        bx, bz = int(math.floor(c[0] / cell)), int(math.floor(c[2] / cell))
        for gx in range(bx - reach, bx + reach + 1):
            for gz in range(bz - reach, bz + reach + 1):
                for x, z in view_buckets.get((gx, gz), ()):
                    if (x - c[0]) ** 2 + (z - c[2]) ** 2 > view_distance * view_distance:
                        continue
                    s = nx * (x - c[0]) + nz * (z - c[2])
                    if s > 0:
                        front = True
                    elif s < 0:
                        back = True
                    if front and back:
                        return front, back
        return front, back

    result = []
    for k, (pts, pol) in enumerate(items):
        mode = 0
        n = normals[k]
        if pol.two_sided and n[1] > VERTICAL_LIMIT:   # no OBJ, a frente virada para cima tem y > 0
            c = tuple(sum(p[i] for p in pts) / len(pts) for i in range(3))
            for p in list(pts) + [c]:
                j = under(p, k)
                if j is not None and items[j][1].color not in water:
                    mode = BACK_FACE
                    break
            if mode == 0 and seen_from_below(c, min(p[1] for p in pts), n, pts[0]):
                mode = BACK_FACE
        elif pol.two_sided and abs(n[1]) < VERTICAL_LIMIT:
            h = math.hypot(n[0], n[2])
            c = tuple(sum(p[i] for p in pts) / len(pts) for i in range(3))
            front, back = sides(c, n[0] / h, n[2] / h)
            if front and back:
                mode = BACK_FACE
            elif back:
                mode = FLIP_FACE
        result.append(mode)
    return result


def ray_triangle(origin, direction, a, b, c):
    """t tal que origin + t * direction cai no triângulo abc (com folga mínima nas bordas), ou None."""
    m = cross(sub(b, a), sub(c, a))
    den = dot(m, direction)
    if abs(den) < 1e-9:
        return None
    t = dot(m, sub(a, origin)) / den
    p = (origin[0] + direction[0] * t, origin[1] + direction[1] * t, origin[2] + direction[2] * t)
    v0, v1, v2 = sub(b, a), sub(c, a), sub(p, a)
    d00, d01, d11, d20, d21 = dot(v0, v0), dot(v0, v1), dot(v1, v1), dot(v2, v0), dot(v2, v1)
    det = d00 * d11 - d01 * d01
    if det == 0:
        return None
    v = (d11 * d20 - d01 * d21) / det
    w = (d00 * d21 - d01 * d20) / det
    if v < -1e-6 or w < -1e-6 or v + w > 1 + 1e-6:
        return None
    return t


def surface_height(samples, base, direction):
    """Maior altura da superfície de 'base' acima das amostras, medida ao longo de 'direction' (o lado desenhado),
    com a base já em triângulos como vai para o OBJ (leque a partir do vértice 0, como triangles()): um quad
    grande não é plano, e um triângulo dele pode passar até ~0,15 acima do plano de Newell. None se nenhuma
    amostra cai sobre a base."""
    best = None
    for k in range(1, len(base) - 1):
        for s in samples:
            t = ray_triangle(s, direction, base[0], base[k], base[k + 1])
            if t is not None and (best is None or t > best):
                best = t
    return best


def compute_track_layers(polygons, tolerance, step=8.0, inset_amount=0.25, modes=None, wall_tolerance=None,
                         kinds=None, elevation=None, wall_elevation=None):
    """Camadas da pista inteira (contra o z-fighting no 3DS). poligonos = lista de
    listas de pontos, na ordem dos modelos. Num par no mesmo plano que se sobrepõe, **o menor fica
    por cima** (faixas, zebras e marcas são menores que o asfalto embaixo); com área igual, o que vem
    depois. Diferente de compute_layers, compara também polígonos de células vizinhas e não
    depende da ordem do modelo: no original a ordem de desenho sai da ordenação do SH2, e várias
    faixas vêm antes do asfalto no modelo.

    Sobreposição: o centro de P, ou um vértice de P recuado 'recuo' em direção ao centro, dentro de
    Q (projetado no plano de Q), ou o centro de Q dentro de P (formas que se cruzam). O recuo pega faixas compridas cujo centro cai na emenda de dois
    polígonos de asfalto, sem confundir vizinhos que só dividem uma aresta.

    modes (track_back_faces): compara os lados realmente desenhados. Com ele, um par só conta se tem faces
    desenhadas para o mesmo lado, o que inclui normais opostas quando o extrator inverteu ou duplicou uma
    delas. wall_tolerance: ver WALL_TOLERANCE.

    Com kinds (a cor de cada polígono), um polígono sobre outro da mesma cor fica na mesma camada dele, não na
    seguinte: as peças de um número ou de um logo ficam num plano só (se cada peça que toca outra subisse mais uma
    camada, o número descolaria da placa). Com elevation (e wall_elevation),
    devolve também a elevação de cada polígono, medida na superfície real do de baixo (os triângulos de um quad
    não plano podem passar por cima do logo elevado só pelo plano) e somada à do de baixo; e a sobreposição pela
    área da interseção passa a valer também no chão (faixas que se cruzam sem o centro de uma cair na outra)."""
    data = []
    for pts in polygons:
        # Normal de Newell e plano pelo centro: os quads grandes do asfalto não são planos
        # (coordenadas inteiras), e o plano dos 3 primeiros vértices erra o de uma faixa por cima.
        acc = (0.0, 0.0, 0.0)
        for i in range(len(pts)):
            c = cross(pts[i], pts[(i + 1) % len(pts)])
            acc = (acc[0] + c[0], acc[1] + c[1], acc[2] + c[2])
        n = normalize(acc)
        center = tuple(sum(p[k] for p in pts) / len(pts) for k in range(3))
        inset = [tuple(p[k] + (center[k] - p[k]) * inset_amount for k in range(3)) for p in pts]
        data.append((pts, n, dot(n, center), center, inset, polygon_area(pts)))
    buckets = {}
    for i, (pts, n, d, center, inset, area) in enumerate(data):
        xs = [p[0] for p in pts]
        zs = [p[2] for p in pts]
        for gx in range(int(min(xs) // step), int(max(xs) // step) + 1):
            for gz in range(int(min(zs) // step), int(max(zs) // step) + 1):
                buckets.setdefault((gx, gz), []).append(i)
    order = sorted(range(len(data)), key=lambda i: (-data[i][5], i))
    layers = [None] * len(data)
    lifting = elevation is not None
    lifts = [0.0] * len(data)
    for i in order:
        pts, n, d, center, inset, area = data[i]
        lift = 0.0
        candidates = set()
        xs = [p[0] for p in pts]
        zs = [p[2] for p in pts]
        for gx in range(int(min(xs) // step), int(max(xs) // step) + 1):
            for gz in range(int(min(zs) // step), int(max(zs) // step) + 1):
                candidates.update(buckets.get((gx, gz), ()))
        layer = 0
        for j in candidates:
            if layers[j] is None or (not lifting and layers[j] + 1 <= layer):
                continue  # ainda não processado (é menor), ou não aumentaria a camada
            ptsq, nq, dq = data[j][0], data[j][1], data[j][2]
            parallel = dot(n, nq)
            if modes is None:
                if parallel < TRACK_PARALLEL:
                    continue
            else:
                # Só brigam faces desenhadas para o mesmo lado. Normais opostas, cada uma de um lado só,
                # nunca brigam: uma delas sempre é descartada pelo culling.
                front_i, back_i = modes[i] != FLIP_FACE, modes[i] != 0
                front_j, back_j = modes[j] != FLIP_FACE, modes[j] != 0
                if parallel >= TRACK_PARALLEL:
                    if not ((front_i and front_j) or (back_i and back_j)):
                        continue
                elif parallel <= -TRACK_PARALLEL:
                    if not ((front_i and back_j) or (back_i and front_j)):
                        continue
                else:
                    continue
            gap = min(abs(dot(nq, center) - dq), abs(dot(n, data[j][3]) - d))
            if gap > tolerance:
                if wall_tolerance is None or abs(n[1]) >= VERTICAL_LIMIT or gap > wall_tolerance:
                    continue
                side = -1 if modes is not None and modes[i] == FLIP_FACE else 1
                if side * dot(n, sub(center, data[j][3])) < 0:
                    continue  # o menor está atrás do maior: não é decoração sobre ele
            q2 =[project(p, nq) for p in ptsq]
            p2 = [project(p, nq) for p in pts]
            if (any(inside(project(p, nq), q2) for p in [center] + inset)
                    or inside(project(data[j][3], nq), p2)):
                pass
            elif ((lifting or abs(n[1]) < VERTICAL_LIMIT)
                  and overlap_area(p2, q2) > max(WALL_MIN_OVERLAP, area * WALL_MIN_OVERLAP_SHARE)):
                # Em parede, cruzamentos que o centro e os vértices recuados não pegam (a folha da palmeira
                # de Bay Bridge sobre o topo do tronco): conta a área da interseção. Com elevation, no chão também.
                pass
            else:
                continue
            same = kinds is not None and kinds[i] == kinds[j]
            layer = max(layer, layers[j] + (0 if same else 1))
            if lifting:
                side = -1.0 if modes is not None and modes[j] == FLIP_FACE else 1.0
                up = (nq[0] * side, nq[1] * side, nq[2] * side)
                samples = [center] + inset + list(pts)
                height = surface_height(samples, ptsq, up)
                if height is None:
                    height = max(dot(up, sub(data[j][3], s)) for s in samples)
                own = 0.0 if same else (wall_elevation if abs(n[1]) < VERTICAL_LIMIT else elevation)
                lift = max(lift, lifts[j] + height + own)
        layers[i] = layer
        lifts[i] = lift if layer > 0 else 0.0
    if lifting:
        return layers, lifts
    return layers


def triangles(indices):
    if len(indices) == 3:
        return [indices]
    return [[indices[0], indices[1], indices[2]], [indices[0], indices[2], indices[3]]]


class ObjWriter:
    """Acumula grupos e grava um OBJ com posições, normais (uma por face) e UV."""

    def __init__(self, elevation, tolerance):
        self.elevation = elevation      # já com a escala
        self.wall_elevation = elevation  # polígonos quase verticais; a pista usa WALL_LAYER_ELEVATION
        self.tolerance = tolerance  # já com a escala
        self.raised = 0
        self.back_faces = 0  # faces de trás dos polígonos de dois lados (add_model)
        self.flipped = 0     # polígonos invertidos (FLIP_FACE: vistos só por trás)
        self.v_lines = []
        self.vn_lines = []
        self.vt_lines = []
        self.uv_index = {}
        self.groups = []  # (nome, {material: [faces]}); modelos com o mesmo nome viram um grupo só

    def uv(self, u):
        if u not in self.uv_index:
            self.vt_lines.append("vt %d 0" % u)
            self.uv_index[u] = len(self.vt_lines)
        return self.uv_index[u]

    def add_model(self, name, vertices, polygons, divisor, scale, layers=None, two_sided=False, back_faces=None,
                  lifts=None):
        """two_sided: os polígonos de dois lados do original (Polygon.two_sided) ganham também a face
        de trás, com a ordem invertida e a mesma normal (o original pinta os dois lados com a mesma
        cor). Uma face a mais em vez de um material sem culling: no 3DS o draw call pesa mais.
        back_faces: em vez da regra acima, por polígono, 0, BACK_FACE (ganha a face de trás) ou
        FLIP_FACE (só a face de trás: invertido), da pista (track_back_faces).
        lifts: a elevação de cada polígono já calculada (compute_track_layers com elevation, a pista), no
        lugar de camada x elevação."""
        base_v = len(self.v_lines)
        pos = [to_obj(v, divisor, scale) for v in vertices]
        for p in pos:
            self.v_lines.append("v %.6f %.6f %.6f" % p)
        faces = {MATERIAL_OPAQUE: [], MATERIAL_TRANSPARENT: []}
        lit = any(p.normal is not None and not p.dither for p in polygons)
        if layers is None:
            layers = compute_layers(pos, polygons, self.tolerance)
        if back_faces is None:
            back_faces = [two_sided and pol.two_sided for pol in polygons]
        if lifts is None:
            lifts = [None] * len(polygons)
        for pol, layer, back, lift in zip(polygons, layers, back_faces, lifts):
            a, b, c = (pos[i] for i in pol.indices[:3])
            front = normalize(cross(sub(b, a), sub(c, a)))
            # Com normal: a do original, nos eixos do OBJ, e o polígono recebe o degrau de luz.
            # Sem normal: a geométrica, e a marca "sem luz" no UV (o original não ilumina).
            if pol.normal is not None:
                n = normalize((-pol.normal[0], pol.normal[1], pol.normal[2]))
                u = pol.color
            else:
                n = front
                u = pol.color + PALETTE_WIDTH
            self.vn_lines.append("vn %.6f %.6f %.6f" % n)
            vn = len(self.vn_lines)
            vt = self.uv(u)
            material = MATERIAL_TRANSPARENT if pol.dither else MATERIAL_OPAQUE
            # Polígono por cima de outro no mesmo plano: vértices próprios, elevados na direção da
            # frente (os originais são compartilhados com os vizinhos e ficam onde estão).
            if lift is not None and lift <= 1e-6:
                layer = 0   # já está à frente do de baixo, ou é da mesma cor dele: fica onde está
            if layer > 0:
                d = lift if lift is not None else (
                    self.wall_elevation if abs(front[1]) < VERTICAL_LIMIT else self.elevation) * layer
                if back == FLIP_FACE:   # visto só por trás: elevado para o lado de trás
                    d = -d
                number = {}
                for i in pol.indices:
                    p = pos[i]
                    self.v_lines.append("v %.6f %.6f %.6f" % (
                        p[0] + front[0] * d, p[1] + front[1] * d, p[2] + front[2] * d))
                    number[i] = len(self.v_lines)
                self.raised += 1
            else:
                number = dict((i, base_v + i + 1) for i in pol.indices)
            flip = back == FLIP_FACE
            if flip:
                self.flipped += 1
            for tri in triangles(pol.indices):
                if not flip:
                    faces[material].append(" ".join(
                        "%d/%d/%d" % (number[i], vt, vn) for i in tri))
                if back:
                    faces[material].append(" ".join(
                        "%d/%d/%d" % (number[i], vt, vn) for i in reversed(tri)))
                    if not flip:
                        self.back_faces += 1
        for group in self.groups:
            if group[0] == name:
                for material in faces:
                    group[1][material].extend(faces[material])
                group[2] = group[2] or lit
                return
        self.groups.append([name, faces, lit])

    def write_file(self, file_path, header):
        with open(file_path, "w", newline="\n") as f:
            for line in header:
                f.write("# %s\n" % line)
            f.write("mtllib %s\n" % (os.path.splitext(os.path.basename(file_path))[0] + ".mtl"))
            f.write("\n".join(self.v_lines) + "\n")
            f.write("\n".join(self.vt_lines) + "\n")
            f.write("\n".join(self.vn_lines) + "\n")
            for name, faces, lit in self.groups:
                # "g" além de "o": o tools/convert_models.py separa as malhas por grupo (g); só com "o", a
                # pista inteira viraria uma malha (sem culling por bloco).
                f.write("o %s\ng %s\n" % (name, name))
                for material in (MATERIAL_OPAQUE, MATERIAL_TRANSPARENT):
                    if faces[material]:
                        mtl_name = MATERIAL_UNLIT if material == MATERIAL_OPAQUE and not lit else material
                        f.write("usemtl %s\n" % mtl_name)
                        for face in faces[material]:
                            f.write("f %s\n" % face)
        mtl = os.path.splitext(file_path)[0] + ".mtl"
        with open(mtl, "w", newline="\n") as f:
            for material in (MATERIAL_OPAQUE, MATERIAL_TRANSPARENT, MATERIAL_UNLIT):
                f.write("newmtl %s\nKd 1 1 1\n" % material)


# ---- PNG sem dependências ----

def write_png(file_path, width, height, rgba_rows):
    """rgba_rows: lista de linhas (de cima para baixo), cada uma bytes RGBA."""
    def block(type_index, data):
        c = struct.pack(">I", len(data)) + type_index + data
        return c + struct.pack(">I", zlib.crc32(type_index + data) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + line for line in rgba_rows)
    png = b"\x89PNG\r\n\x1a\n"
    png += block(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += block(b"IDAT", zlib.compress(raw, 9))
    png += block(b"IEND", b"")
    with open(file_path, "wb") as f:
        f.write(png)


def write_palette_png(file_path, colors):
    """256 x 8, com v = 0 na linha de BAIXO do PNG: as 4 linhas de baixo são opacas (o material opaco lê
    v = 0.25) e as 4 de cima têm alpha 128 (o material transparente lê v = 0.75; source/render/Renderer.cpp)."""
    opaque = b"".join(bytes((r, g, b, 255)) for r, g, b in colors)
    half = b"".join(bytes((r, g, b, 128)) for r, g, b in colors)
    lines = [half] * (PALETTE_HEIGHT // 2) + [opaque] * (PALETTE_HEIGHT // 2)
    write_png(file_path, PALETTE_WIDTH, PALETTE_HEIGHT, lines)


def write_preview(file_path, models, colors, size=768):
    """Vista de cima (x para a direita, z para cima), pintada de baixo para cima, para
    conferir a pista e a paleta sem rodar o jogo."""
    tris = []
    for vertices, polygons in models:
        for pol in polygons:
            for tri in triangles(pol.indices):
                pts = [vertices[i] for i in tri]
                height = sum(p[1] for p in pts) / 3.0  # y para cima
                tris.append((height, pts, colors[pol.color]))
    if not tris:
        return
    xs = [p[0] for _, pts, _ in tris for p in pts]
    zs = [p[2] for _, pts, _ in tris for p in pts]
    x0, x1, z0, z1 = min(xs), max(xs), min(zs), max(zs)
    s = (size - 8) / float(max(x1 - x0, z1 - z0, 1))
    img = [bytearray(b"\x10\x10\x18" * size) for _ in range(size)]
    tris.sort(key=lambda t: t[0])  # mais baixo primeiro
    for _, pts, color in tris:
        q = [((p[0] - x0) * s + 4, size - 1 - ((p[2] - z0) * s + 4)) for p in pts]
        ymin = max(int(min(p[1] for p in q)), 0)
        ymax = min(int(max(p[1] for p in q)) + 1, size - 1)
        for y in range(ymin, ymax + 1):
            cy = y + 0.5
            cross_xs = []
            for i in range(3):
                (ax, ay), (bx, by) = q[i], q[(i + 1) % 3]
                if (ay <= cy < by) or (by <= cy < ay):
                    cross_xs.append(ax + (cy - ay) * (bx - ax) / (by - ay))
            if len(cross_xs) < 2:
                continue
            xa = max(int(min(cross_xs) + 0.5), 0)
            xb = min(int(max(cross_xs) + 0.5), size)
            line = img[y]
            for x in range(xa, xb):
                line[3 * x:3 * x + 3] = bytes(color)
    lines = [bytes(b"".join(bytes(line[3 * x:3 * x + 3]) + b"\xff" for x in range(size)))
              for line in img]
    write_png(file_path, size, size, lines)


def write_sheet(file_path, models, colors, size=160, columns=8):
    """Folha de prévias: cada modelo numa célula, em perspectiva (de cima e de lado), com as faces
    de trás descartadas e pintadas de trás para a frente. Para conferir sem rodar o jogo; a
    ordem das células é a do Models.json da pasta."""
    import math
    yaw, tilt = math.radians(35), math.radians(25)
    cg, sg, ci, si = math.cos(yaw), math.sin(yaw), math.cos(tilt), math.sin(tilt)

    def rotate(v):
        x, y, z = v
        x2, z2 = x * cg - z * sg, x * sg + z * cg
        return (x2, y * ci - z2 * si, y * si + z2 * ci)

    background = bytes((24, 24, 32))
    sheet_lines = max((len(models) + columns - 1) // columns, 1)
    width, height = columns * size, sheet_lines * size
    screen = [bytearray(background * width) for _ in range(height)]
    for k, (vertices, polygons) in enumerate(models):
        if not vertices:
            continue
        lin, col = divmod(k, columns)
        p = [rotate(v) for v in vertices]
        xs, ys = [q[0] for q in p], [q[1] for q in p]
        esc = (size - 12) / float(max(max(xs) - min(xs), max(ys) - min(ys), 1))
        cx, cy = (max(xs) + min(xs)) / 2.0, (max(ys) + min(ys)) / 2.0
        tris = []
        for pol in polygons:
            a, b, c = (vertices[i] for i in pol.indices[:3])
            front = cross(sub(c, a), sub(b, a))  # a frente do original é o lado oposto ao cross
            if rotate(front)[2] > 0:
                continue
            for tri in triangles(pol.indices):
                q = [p[i] for i in tri]
                tris.append((sum(v[2] for v in q) / 3.0, q, colors[pol.color]))
        tris.sort(key=lambda t: -t[0])
        x0, y0 = col * size, lin * size
        for _, q, color in tris:
            pts = [((v[0] - cx) * esc + size / 2.0, size / 2.0 - (v[1] - cy) * esc) for v in q]
            ya = max(int(min(t[1] for t in pts)), 0)
            yb = min(int(max(t[1] for t in pts)) + 1, size - 3)
            for y in range(ya, yb + 1):
                cyl = y + 0.5
                crossings = []
                for i in range(3):
                    (ax, ay), (bx, by) = pts[i], pts[(i + 1) % 3]
                    if (ay <= cyl < by) or (by <= cyl < ay):
                        crossings.append(ax + (cyl - ay) * (bx - ax) / (by - ay))
                if len(crossings) < 2:
                    continue
                xa = max(int(min(crossings) + 0.5), 0)
                xb = min(int(max(crossings) + 0.5), size - 3)
                line = screen[y0 + y]
                for x in range(xa, xb):
                    line[3 * (x0 + x):3 * (x0 + x) + 3] = bytes(color)
    alpha = bytes((255,))
    lines = [b"".join(bytes(l[3 * x:3 * x + 3]) + alpha for x in range(width)) for l in screen]
    write_png(file_path, width, height, lines)


def model_catalog(rom):
    """Lista (pasta relativa, nome, offset na ROM, paleta parcial) de todos os modelos avulsos."""
    entries = []
    for type_index in range(len(CAR_BASES)):
        folder = "Cars/" + CAR_NAMES[type_index]
        record = rom.from_68000(rom.long(CAR_RECORDS_TABLE + 4 * type_index))
        for field_offset, name in CAR_RECORD_FIELDS:
            off = offset_modelo_carro(rom, rom.long(record + field_offset), type_index)
            if off is not None:
                entries.append((folder, name, off, type_index))
        table = rom.from_68000(rom.long(OPPONENTS_TABLE + 4 * type_index))
        for color in range(4):
            for n, level in enumerate(OPPONENT_LEVELS):
                off = offset_modelo_carro(rom, rom.long(table + 16 * color + 4 * (n + 1)), type_index)
                if off is not None:
                    entries.append((folder, "Opponent_Color%d_%s" % (color, level), off, type_index))
        for n in (1, 2):
            off = offset_modelo_carro(rom, rom.long(OPPONENT_WHEELS_TABLE + 12 * type_index + 4 * n), type_index)
            if off is not None:
                entries.append((folder, "Opponent_Wheel%d" % n, off, type_index))
    for i in range(12):
        off = rom.from_sh2(rom.long(BANNERS_TABLE + 4 * i))
        entries.append(("Banners", "Banner_%s_%d" % ("START" if i < 6 else "CP", i % 6), off, 0))
    seen = set()
    start, end = PIT_TABLE
    for o in range(start, end + 1, 2):
        v = rom.long(o) & ~0x20000000
        if not 0x02000000 <= v < 0x02000000 + len(rom.data):
            continue
        off = v - 0x02000000
        if off in seen:
            continue
        try:
            vs, ps = read_model(rom, off)
        except (ValueError, struct.error):
            continue
        if not 3 <= len(vs) <= 400 or not ps:
            continue
        seen.add(off)
        entries.append(("PitCrew", "Frame_%03d" % len(seen), off, 0))
    for name, table, count in EFFECT_TABLES:
        for i in range(count):
            off = EFFECTS_BASE + ((rom.long(table + 4 * i) & ~0x20000000) - EFFECTS_SDRAM)
            entries.append(("Effects", "%s_%02d" % (name, i), off, 0))
    for folder, name, off in LOOSE_MODELS:
        entries.append((folder, name, off, 0))
    return entries


# Os 8 registros de FF6178 como o $3F86 os monta (lido na ROM): sequência e flag (2 = desenhado na
# matriz do carro espelhada da esquerda para a direita, hle.c).
EFFECT_RECORD_LAYOUT = [("Smoke", 2), ("Smoke", 1), ("Sparks", 1), ("Exhaust", 1),
                        ("Grass", 2), ("Grass", 1), ("Dirt", 2), ("Dirt", 1)]


def enlarge_particles(vertices, polygons, factor):
    """Cada polígono ganha vértices próprios, afastados do centro dele por factor (PARTICLE_ENLARGE)."""
    out_vertices = []
    for p in polygons:
        corners = [vertices[i] for i in p.indices]
        center = [sum(c[k] for c in corners) / float(len(corners)) for k in range(3)]
        first = len(out_vertices)
        for c in corners:
            out_vertices.append(tuple(center[k] + (c[k] - center[k]) * factor for k in range(3)))
        p.indices = list(range(first, len(out_vertices)))
    return out_vertices, polygons


# Asa da frente do Formula (comparada com vídeo do original): a placa branca (y 71..92 no
# modelo de fora) fica um pouco acima do assoalho do bico (y 70) e atravessa as
# laterais dele. O original desenha por ordem, sem z-buffer, e o bico azul sai por cima da placa; com
# z-buffer, a placa cortaria o bico. A asa desce FRONT_WING_DROP unidades do modelo (1024 = 1 de mundo), o bastante
# para a placa inteira ficar abaixo do bico. Asa = polígonos com todos os vértices em z >= FRONT_WING_Z
# (a frente do carro; o bico e as hastes da suspensão têm vértices mais para trás); só descem os vértices
# que nenhum outro polígono usa (a ponta do bico fica onde está). Só na carroceria de fora e nas amassadas
# dela: no cockpit (Part14, Variant40) o bico já fica inteiro acima da placa (y >= 82 contra 14..34), e o
# volante e as rodas têm coordenadas próprias.
FRONT_WING_FOLDERS = ("Cars/Type0_Formula",)
FRONT_WING_MODELS = ("Body", "Variant38", "Variant3C")
FRONT_WING_Z = 250
FRONT_WING_DROP = 24


def drop_front_wing(vertices, polygons):
    """Desce a asa da frente (FRONT_WING_DROP). Devolve os vértices novos e quantos desceram."""
    wing = [all(vertices[i][2] >= FRONT_WING_Z for i in p.indices) for p in polygons]
    other = set(i for p, w in zip(polygons, wing) if not w for i in p.indices)
    moved = set(i for p, w in zip(polygons, wing) if w for i in p.indices) - other
    out = [(x, y - FRONT_WING_DROP, z) if i in moved else (x, y, z) for i, (x, y, z) in enumerate(vertices)]
    return out, len(moved)


def scenery_entries(rom):
    """Os objetos de BIG_FOREST_SCENERY: (números da base e da peça, nomes dos modelos)."""
    names = {off: name for folder, name, off in LOOSE_MODELS}
    entries = []
    for i in range(SCENERY_OBJECTS):
        p = BIG_FOREST_SCENERY + SCENERY_BYTES * i
        base = [rom.sword(p + 2 * k) for k in range(5)]
        piece = [rom.sword(p + 14 + 2 * k) for k in range(5)]
        models = [names[rom.from_sh2(rom.long(p + 10))], names[rom.from_sh2(rom.long(p + 24))]]
        entries.append((base, piece, models))
    return entries


def banner_entries(rom):
    """As faixas de BANNER_TRACKS, pista a pista: x, altura, z, rumo, largura e o tipo (0 START, 1 C.P.)."""
    frames = {0x880000 + BANNERS_TABLE: 0, 0x880000 + BANNERS_TABLE + 24: 1}  # endereços do 68000
    values = []
    for track in range(5):
        p = rom.from_68000(rom.long(BANNER_TRACKS + 4 * track))
        for i in range(BANNERS_PER_TRACK):
            q = p + BANNER_BYTES * i
            values += [rom.sword(q + 2 * k) for k in range(5)] + [frames[rom.long(q + 10)]]
    return values


def scenery_data(rom):
    """Models.json da pasta Scenery: os modelos de cada objeto animado, na ordem dos registros
    FF65B0 (base e peça de cada um), para a cena."""
    return {"animated": [{"base": models[0], "piece": models[1], "motion": SCENERY_MOTIONS[i]}
                         for i, (base, piece, models) in enumerate(scenery_entries(rom))]}


def effect_data(rom):
    """Models.json da pasta Effects (listas de objetos, sem dicionários): as
    sequências (nomes dos quadros, na ordem do índice de $9B54), os 8 registros do $3F86 e a posição
    de cada registro por tipo de carro ($8955CC, em 1/256 de unidade de mundo, como as peças do carro)."""
    sequences = [{"name": name, "frames": ["%s_%02d" % (name, i) for i in range(count)]}
                 for name, _, count in EFFECT_TABLES]
    records = [{"sequence": name, "flag": flag} for name, flag in EFFECT_RECORD_LAYOUT]
    positions = []
    for type_index in range(len(CAR_BASES)):
        base = rom.from_68000(rom.long(EFFECT_POSITIONS_TABLE + 4 * type_index))
        positions.append({"car": CAR_NAMES[type_index], "points": [
            {"x": rom.sword(base + 6 * k), "y": rom.sword(base + 6 * k + 2), "z": rom.sword(base + 6 * k + 4)}
            for k in range(EFFECT_RECORDS)]})
    return {"sequences": sequences, "records": records, "positions": positions}


# ---- Colisão e superfície ----
# track_data_index_calc_table_lookup ($73E8): tabela em $742C, um par (mapa, dados) por pista. O
# mapa é 64 x 64 words (tiles de 512 unidades de posição); cada word, x2, é o offset nos dados de um
# registro: word n-1 (negativa = vazio) + n polígonos de superfície de 28 bytes (4 arestas, plano
# de altura em +$12/+$14/+$16, tipo em +$18, flag em +$19).
COLLISION_TABLE = 0x00742C           # $88742C: pares de longs (mapa, dados) do 68000
COLLISION_ALT_TABLE = 0x00745C       # $88745C: a tabela de +$E4 ($73E8); só Highland tem (o cruzamento)
COLLISION_MAP_BYTES = 64 * 64 * 2
# track_data_extract_033 ($76A2): 4 páginas de $800 bytes por tipo de carro, em $930612 (3 longs):
# por ângulo, (dx, dz) em bytes com sinal de cada canto do carro.
CORNERS_TABLE = 0x130612
# Inclinação dos oponentes ($7AB6): pontos de medida do chão por rumo, 2 metades
# de $800 bytes com (dx, dz) com sinal (lateral -> +$C6, traseiro -> +$C8).
GROUND_POINTS = 0x93661E
GROUND_POINTS_BYTES = 0x1000
CORNERS_BYTES = 4 * 0x800
# A caixa da batida entre carros ($CCFA -> $C8E4): 8 words por tipo de carro, em $9305D6 (3 longs).
HIT_BOX_TABLE = 0x1305D6
# Trechos da pista: $898A04, um bloco de 5 longs (20 bytes) por pista,
# copiado na largada para $C700, $C704, $C708, $C70C e +$18/+$B2 do carro ($CCB6):
#   $C708 alvo da volta à pista: byte por (índice da linha + 2) x 2 (+1 no box) -> trecho
#   $C704 linha: byte por trecho -> índice na linha de corrida (+$25 do carro)
#   $C700 centro: (x, z) words por trecho (+$20/+$22 do carro)
#   $C70C linha de corrida do box: (x, z, fator) por índice
#   long 5 linha de corrida: (x, z, fator) por índice (4 linhas seguidas; o jogador usa a 1ª)
# Na ROM as quatro primeiras ficam em sequência (alvo, linha, centro, linha de corrida).
SEGMENTS_TABLE = 0x018A04


def from_68000_banks(address):
    if 0x880000 <= address < 0x900000:
        return address - 0x880000
    if 0x900000 <= address < 0xA00000:
        return address - 0x800000  # banco 1
    raise ValueError("endereço 68000 fora da ROM: 0x%06X" % address)


def write_collision(rom, track, folder):
    """Grava CollisionMap.bytes (o mapa de 64 x 64 words) e CollisionData.bytes (os registros de
    polígonos de superfície, a partir do início dos dados da pista), cópias exatas da ROM. Com a
    tabela alternativa (Highland, $745C): o mapa dela vem depois do normal, com os words somados à
    distância entre os dois blocos de dados, e os dados vão até o fim do bloco alternativo; assim um
    offset só indexa os dois."""
    def records_end(grid_map, data):
        end = data
        for i in range(64 * 64):
            record = data + rom.word(grid_map + 2 * i) * 2
            n = rom.word(record)
            if n & 0x8000:
                end = max(end, record + 2)
            else:
                end = max(end, record + 2 + (n + 1) * 0x1C)
        return end

    grid_map = from_68000_banks(rom.long(COLLISION_TABLE + 8 * track))
    data = from_68000_banks(rom.long(COLLISION_TABLE + 8 * track + 4))
    end = records_end(grid_map, data)
    map_bytes = rom.data[grid_map:grid_map + COLLISION_MAP_BYTES]
    if rom.long(COLLISION_ALT_TABLE + 8 * track) != 0:
        alt_map = from_68000_banks(rom.long(COLLISION_ALT_TABLE + 8 * track))
        alt_data = from_68000_banks(rom.long(COLLISION_ALT_TABLE + 8 * track + 4))
        if alt_data < end or (alt_data - data) % 2 != 0:
            raise ValueError("dados alternativos de colisão fora do esperado: %X (fim %X)" % (alt_data, end))
        shift = (alt_data - data) // 2
        words = [rom.word(alt_map + 2 * i) + shift for i in range(64 * 64)]
        map_bytes += struct.pack(">%dH" % len(words), *words)
        end = records_end(alt_map, alt_data)
    with open(os.path.join(folder, "CollisionMap.bytes"), "wb") as f:
        f.write(map_bytes)
    with open(os.path.join(folder, "CollisionData.bytes"), "wb") as f:
        f.write(rom.data[data:end])
    return end - data


def write_segments(rom, track, folder):
    """Grava Segments.bytes: cabeçalho de 8 words (offset no arquivo de cada tabela: alvo $C708,
    linha $C704, centro $C700, linha de corrida, linha de corrida do box $C70C, o fim, a primeira
    linha dos oponentes e a distância entre elas, $898A7C) seguido das tabelas, cópias exatas da ROM.
    Tamanhos pela distância entre os ponteiros; a linha do box não tem vizinho conhecido e é cortada
    no maior índice que a linha $C704 pode dar (+2, como o $A470 lê). Em Sand Park as 4 linhas dos
    oponentes ficam antes da do jogador, entre o centro e ela; nas outras, a do jogador é a primeira."""
    p = [from_68000_banks(rom.long(SEGMENTS_TABLE + 20 * track + 4 * k)) for k in range(5)]
    center, line, target, box, racing_line = p  # ordem do bloco: $C700, $C704, $C708, $C70C, +$18
    assert target < line < center < racing_line < box, "ordem dos trechos diferente do esperado"
    line_number = center - line
    max_index = max(rom.data[line:line + line_number]) + 3
    parts = [rom.data[target:line], rom.data[line:center], rom.data[center:racing_line],
              rom.data[racing_line:box], rom.data[box:box + 6 * max_index]]
    header = 16
    offsets = []
    pos = header
    for part in parts:
        offsets.append(pos)
        pos += len(part)
    offsets.append(pos)
    lanes, step = opponent_lines(rom, track)
    if not center <= lanes or lanes + 4 * step > box:
        raise ValueError("linhas dos oponentes fora do esperado: %X" % lanes)
    offsets += [offsets[2] + lanes - center, step]
    with open(os.path.join(folder, "Segments.bytes"), "wb") as f:
        f.write(struct.pack(">8H", *offsets))
        for part in parts:
            f.write(part)
    return line_number, len(parts[3]) // 6


# ---- Céu: o plano B do Mega Drive atrás do 32X ----
# Na corrida, $D1D4 monta o fundo: $15EA descomprime os tiles (Kosinski, tabela $1608, índice em
# $D3FC[C8A0]) para a RAM e os manda à VRAM $0220 (tile 17 em diante); $155E descomprime o mapa
# (Enigma, tabela $1586, índice em $D414[C89C], tile inicial +$11) e o manda à VRAM $C000 (só as
# 28 primeiras linhas, 224 pixels); as cores vêm de $8BB1C4[C8A0] (4 linhas de 16, via $FF8480).
# O mapa tem 128 células de largura: 1024 pixels, exatamente uma volta do rumo ($9040: rolagem =
# rumo >> 6). Na vertical o plano fica parado durante a corrida (C882 = -8 em $D2E0/$D3E0).
SKY_KOSINSKI_TABLE = 0x1608   # (fonte, destino) por índice, 8 bytes
SKY_ENIGMA_TABLE = 0x1586     # entradas de 10 bytes ANTES de $1586 + 10 x índice: fonte, destino, tile inicial
SKY_TILES_BY_TRACK = 0xD3FC   # long por C8A0 (pista x 4): índice dos tiles
SKY_MAP_BY_TRACK = 0xD414     # long por C89C x 4: índice do mapa
SKY_COLORS_BY_TRACK = 0x8BB1C4  # ponteiro por C8A0 para 64 cores do Mega Drive
SKY_COMMON_TILES = (0x14E0, 7)  # $14BE(7): Nemesis -> VRAM $0020 (tiles 1..16, comuns às pistas)
SKY_PLANE_WIDTH = 128         # células
SKY_VSCROLL = -8              # C882 na corrida de 1 jogador
SKY_TEXTURE_HEIGHT = 256      # potência de 2 (GPU do 3DS); 224 = a altura da tela
# As mesmas tabelas na ROM japonesa: o código de $14C0..$1610 está $132 adiante, os índices
# por pista em $DAAA/$DAC2 (mesmos valores) e as cores no mesmo $8BB1C4 (o código de $C2A4 é igual).
SKY_TABLES_USA = {"kosinski": SKY_KOSINSKI_TABLE, "enigma": SKY_ENIGMA_TABLE, "tiles": SKY_TILES_BY_TRACK,
                  "map": SKY_MAP_BY_TRACK, "colors": SKY_COLORS_BY_TRACK, "common": SKY_COMMON_TILES[0]}
SKY_TABLES_JP = {"kosinski": 0x173A, "enigma": 0x16B8, "tiles": 0xDAAA, "map": 0xDAC2,
                 "colors": 0x8BB1C4, "common": 0x1612}
SKY_FROM_JP = (1,)            # pistas que usam o céu da ROM japonesa, se ela existir (Bay Bridge, por escolha)
# Células da pista lidas da ROM japonesa, se ela existir: as duas vacas de Acropolis. No JP as células
# (13, 16) e (15, 16) têm os mesmos polígonos do USA mais os 43 da vaca malhada, com as cores da mesma paleta 2
# (igual nas duas ROMs); as outras 3 células diferentes de Acropolis só trocam a cor 129 por 126 num polígono e
# ficam do USA. A colisão é sempre a do USA.
# Highland: estas células do JP têm os mesmos polígonos do USA e só acrescentam outros: o trator
# em (22, 17), as 3 placas de seta em (20, 20), (20, 21) e (21, 21) e as faixas finas no chão em (21, 16) e
# (22, 18). Em (20, 20) a lista de vértices de 13 polígonos começa em outro vértice, sem mudar a forma. Das
# outras diferenças, 23 células só mudam a ordem dos dados e as 22 restantes retocam o relevo; ficam do USA.
TRACK_CELLS_FROM_JP = {2: ((13, 16), (15, 16)), 3: ((22, 17), (20, 20), (20, 21), (21, 21), (21, 16), (22, 18))}


def load_jp_rom(args):
    """A ROM japonesa (--rom-jp), ou None se ela falta ou o MD5 não bate (sem --force)."""
    if not args.rom_jp or not os.path.exists(args.rom_jp):
        return None
    with open(args.rom_jp, "rb") as f:
        jp = f.read()
    if hashlib.md5(jp).hexdigest() != ROM_JP_MD5 and not args.force:
        return None
    return Rom(jp)


def kosinski(data, p):
    """Descompressor Kosinski da Sega ($0013B4): campo de descrição de 16 bits little-endian, lido
    bit a bit a partir do menos significativo e recarregado logo depois do 16º bit."""
    out = bytearray()
    st = {"field": data[p] | data[p + 1] << 8, "bits": 16, "p": p + 2}

    def bit():
        b = st["field"] & 1
        st["field"] >>= 1
        st["bits"] -= 1
        if st["bits"] == 0:
            q = st["p"]
            st["field"] = data[q] | data[q + 1] << 8
            st["p"] = q + 2
            st["bits"] = 16
        return b

    def byte():
        v = data[st["p"]]
        st["p"] += 1
        return v

    while True:
        if bit():
            out.append(byte())
            continue
        if bit():
            lo = byte()
            hi = byte()
            offset = ((hi & 0xF8) << 5 | lo) - 0x2000
            count = hi & 7
            if count == 0:
                count = byte()
                if count == 0:
                    break
                if count == 1:
                    continue
                count += 1
            else:
                count += 2
        else:
            count = (bit() << 1 | bit()) + 2
            offset = byte() - 0x100
        start = len(out) + offset
        for i in range(count):
            out.append(out[start + i])
    return bytes(out)


def enigma(data, p, art):
    """Descompressor Enigma da Sega ($001236): mapas de plano. 'art' é somado a todas as entradas."""
    length = data[p]
    mask = data[p + 1]
    inc = (struct.unpack_from(">H", data, p + 2)[0] + art) & 0xFFFF
    common = (struct.unpack_from(">H", data, p + 4)[0] + art) & 0xFFFF
    st = {"pos": (p + 6) * 8}

    def bits(n):
        v = 0
        for _ in range(n):
            v = v << 1 | (data[st["pos"] >> 3] >> (7 - (st["pos"] & 7))) & 1
            st["pos"] += 1
        return v

    def inline():
        v = 0
        for i in range(4, -1, -1):
            if mask & (1 << i) and bits(1):
                v |= 1 << (11 + i)
        return (v | bits(length)) + art & 0xFFFF

    out = []
    while True:
        if bits(1) == 0:
            mode = bits(1)
            for _ in range(bits(4) + 1):
                if mode == 0:
                    out.append(inc)
                    inc = (inc + 1) & 0xFFFF
                else:
                    out.append(common)
            continue
        mode = bits(2)
        count = bits(4)
        if mode == 3 and count == 0xF:
            break
        count += 1
        if mode == 3:
            out.extend(inline() for _ in range(count))
            continue
        v = inline()
        for _ in range(count):
            out.append(v)
            if mode == 1:
                v = (v + 1) & 0xFFFF
            elif mode == 2:
                v = (v - 1) & 0xFFFF
    return out


def nemesis(data, p):
    """Descompressor Nemesis da Sega ($0010F4): tiles 4bpp, códigos de Huffman por nibble, modo XOR."""
    header = struct.unpack_from(">H", data, p)[0]
    xor, tiles = header & 0x8000, header & 0x7FFF
    p += 2
    codes = {}
    nybble = 0
    b = data[p]
    p += 1
    while b != 0xFF:
        if b & 0x80:
            nybble = b & 0x0F
            b = data[p]
            p += 1
        codes[(b & 0x0F, data[p])] = (nybble, ((b >> 4) & 7) + 1)
        p += 1
        b = data[p]
        p += 1
    st = {"pos": p * 8}

    def bit():
        v = (data[st["pos"] >> 3] >> (7 - (st["pos"] & 7))) & 1
        st["pos"] += 1
        return v

    nybbles = []
    while len(nybbles) < tiles * 64:
        code = 0
        for n in range(1, 9):
            code = code << 1 | bit()
            if n == 6 and code == 0x3F:  # código em linha: 3 bits de repetição + o nibble
                count = (bit() << 2 | bit() << 1 | bit()) + 1
                nybbles.extend([bit() << 3 | bit() << 2 | bit() << 1 | bit()] * count)
                break
            if (n, code) in codes:
                v, count = codes[(n, code)]
                nybbles.extend([v] * count)
                break
        else:
            raise ValueError("Nemesis: código inválido perto de 0x%06X" % (st["pos"] >> 3))
    out = bytearray()
    previous = 0
    for r in range(tiles * 8):
        row = 0
        for k in range(8):
            row = row << 4 | nybbles[r * 8 + k]
        if xor:
            row ^= previous
            previous = row
        out += struct.pack(">I", row)
    return bytes(out)


def smooth_sky_rows(rows, width):
    """O céu sem pontilhado (a opção SMOOTH SKY, VideoSettings::SmoothSky; a regra roda aqui uma vez, na extração,
    em vez de num shader a cada quadro): só onde há um padrão de pontilhado as duas cores viram a média; bordas, contornos e detalhes de um texel ficam como estão. Nos texels da textura, com
    volta na horizontal (a volta do rumo) e a borda repetida na vertical.
      - centro de padrão: esquerda = direita, diferentes dele, e em volta um xadrez (cima e baixo = esquerda, as
        diagonais de cima = ele) ou listras verticais (cima e baixo = ele, e A B A B na linha). Vira
        (esquerda + 2 x ele + direita) / 4;
      - vizinho de um centro (esquerda, direita, cima, baixo, nessa ordem): vira a média com o centro.
    As cores do céu são do BGR333 (passos de 36), então "mesma cor" é igualdade."""
    h = len(rows)
    px = [[bytes(r[x * 4:x * 4 + 3]) for x in range(width)] for r in rows]

    def get(x, y):
        return px[min(max(y, 0), h - 1)][x % width]

    def is_center(x, y):
        c, l, r = get(x, y), get(x - 1, y), get(x + 1, y)
        if l != r or c == l:
            return False
        u, d = get(x, y - 1), get(x, y + 1)
        checker = u == l and d == l and get(x - 1, y - 1) == c and get(x + 1, y - 1) == c
        stripes = u == c and d == c and (get(x - 2, y) == c or get(x + 2, y) == c)
        return checker or stripes

    center = [[is_center(x, y) for x in range(width)] for y in range(h)]

    def at(x, y):
        return center[y][x % width] if 0 <= y < h else False

    out = []
    for y in range(h):
        line = bytearray()
        for x in range(width):
            c = get(x, y)
            if center[y][x]:
                l, r = get(x - 1, y), get(x + 1, y)
                c = bytes((l[i] + 2 * c[i] + r[i]) // 4 for i in range(3))
            else:
                for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    if at(x + dx, y + dy):
                        n = get(x + dx, y + dy)
                        c = bytes((c[i] + n[i]) // 2 for i in range(3))
                        break
            line += c + b"\xff"
        out.append(bytes(line))
    return out


def write_sky(rom, track, folder, tables=None, smooth_path=None):
    """Sky.png: o plano de fundo da pista como a tela do original o mostra (1024 de largura = uma
    volta; a linha 8 da textura é a linha 0 do plano, pela rolagem vertical -8; as 8 de cima ficam
    com a cor do céu). Com smooth_path, grava também o céu sem pontilhado (smooth_sky_rows). Devolve (largura,
    altura) do plano em células."""
    k = tables or SKY_TABLES_USA
    data = rom.data
    vram = bytearray(0x10000)
    index = SKY_COMMON_TILES[1]
    common = nemesis(data, from_68000_banks(rom.long(k["common"] + (index - 1) * 8 + 4)))
    vram[0x20:0x20 + len(common)] = common
    tiles_index = rom.long(k["tiles"] + track * 4) & 0xFF
    tiles = kosinski(data, from_68000_banks(rom.long(k["kosinski"] + tiles_index * 8)))
    vram[0x220:0x220 + len(tiles)] = tiles
    map_index = rom.long(k["map"] + track * 4) & 0xFF
    entry = k["enigma"] + 10 * map_index
    cells = enigma(data, from_68000_banks(rom.long(entry - 10)), rom.word(entry - 2))
    colors_at = from_68000_banks(rom.long(from_68000_banks(k["colors"] + track * 4)))
    colors = []
    for i in range(64):
        c = rom.word(colors_at + 2 * i)
        colors.append((((c >> 1) & 7) * 36, ((c >> 5) & 7) * 36, ((c >> 9) & 7) * 36))
    width = SKY_PLANE_WIDTH
    height = len(cells) // width

    def plane_line(y):
        line = bytearray()
        for cx in range(width):
            e = cells[(y // 8) * width + cx]
            base = (e & 0x7FF) * 32
            sy = 7 - y % 8 if e & 0x1000 else y % 8
            palette = (e >> 13) & 3
            for x in range(8):
                sx = 7 - x if e & 0x800 else x
                b = vram[base + sy * 4 + sx // 2]
                n = b >> 4 if sx % 2 == 0 else b & 0x0F
                line += bytes(colors[palette * 16 + n] + (255,))
        return bytes(line)

    # As linhas acima do plano (rolagem -8) ficam com a cor mais comum da linha 0, o céu: repetir a
    # linha 0 fazia riscos verticais onde uma nuvem encosta no topo.
    first = plane_line(0)
    pixels = [first[i:i + 4] for i in range(0, len(first), 4)]
    fill = max(set(pixels), key=pixels.count) * (width * 8)
    rows = []
    for r in range(SKY_TEXTURE_HEIGHT):
        y = r + SKY_VSCROLL
        rows.append(fill if y < 0 else plane_line(min(y, height * 8 - 1)))
    write_png(os.path.join(folder, "Sky.png"), width * 8, SKY_TEXTURE_HEIGHT, rows)
    if smooth_path:
        os.makedirs(os.path.dirname(smooth_path), exist_ok=True)
        write_png(smooth_path, width * 8, SKY_TEXTURE_HEIGHT, smooth_sky_rows(rows, width * 8))
    return width, height


# Demo da tela de título:
# a largada da demo chama $CDD2 com d0 = 0, o bloco [pista x 4] da tabela $9382BA (a corrida usa
# [24 + pista x 4]); e o roteiro da câmera ($BC40) lê $897000[pista]: registros de 16 bytes (byte
# comando, byte duração, 6 words C086/C054/C056/C0AE/C0B0/C0B2, word extra), até o comando $10.
DEMO_SCRIPT_TABLE = 0x017000  # $897000
DEMO_SCRIPT_END = 0x10
DEMO_SCRIPT_RECORD_INTS = 9   # no JSON: comando, duração, as 6 words e o extra


def extract_tables(rom, args, md5):
    """Grava Tables/Physics.json com as tabelas usadas pela simulação (source/sim, via tools/pack_tables.py)."""
    def read_words(off, n, signed):
        return [(rom.data[off + 2 * i] << 8 | rom.data[off + 2 * i + 1]) - (0x10000 if signed and rom.data[off + 2 * i] & 0x80 else 0)
                for i in range(n)]

    def from_68000_banks(address):
        if 0x880000 <= address < 0x900000:
            return address - 0x880000
        if 0x900000 <= address < 0xA00000:
            return address - 0x800000  # banco 1
        raise ValueError("endereço 68000 fora da ROM: 0x%06X" % address)

    output = {"rom_md5": md5}
    for name, off, n, signed in PHYSICS_TABLES:
        output[name] = read_words(off, n, signed)
    for name, off, n in PHYSICS_TABLES_BYTES:
        output[name] = list(rom.data[off:off + n])
    cars = []
    for type_index in range(len(CAR_BASES)):
        block = from_68000_banks(rom.long(CAR_PARAMETERS_TABLE + 4 * type_index))
        gears = from_68000_banks(rom.long(block))
        record = from_68000_banks(rom.long(CAR_RECORDS_TABLE + 4 * type_index))
        cameras = from_68000_banks(rom.long(record + RECORD_CAMERAS))
        views = []
        for transition in range(CAMERA_TRANSITIONS):
            quadros = from_68000_banks(rom.long(cameras + 4 * transition))
            views.extend(read_words(quadros, 2 * CAMERA_FRAMES, True))
        cars.append({"name": CAR_NAMES[type_index], "gears": read_words(gears, 7, False),
                       "parameters": read_words(block + 4, CAR_PARAMETERS, True), "cameraViews": views,
                     "hitBox": read_words(from_68000_banks(rom.long(HIT_BOX_TABLE + 4 * type_index)), 8, True)})
    output["cars"] = cars
    # Grid dos 16 carros (x, altura, z, rumo) por tipo de carro e pista: tipo x 320 + pista x 64 + carro x 4.
    grid = []
    for type_index in range(len(CAR_BASES)):
        pointers = from_68000_banks(rom.long(GRID_TABLE + 4 * type_index))
        for track in range(5):
            table = from_68000_banks(rom.long(pointers + 24 + 4 * track))
            grid += read_words(table, 64, True)
    output["grid"] = grid
    # Grid da demo, no mesmo arranjo (tipo x 320 + pista x 64 + carro x 4): o carro 0 é o jogador.
    grid = []
    for type_index in range(len(CAR_BASES)):
        pointers = from_68000_banks(rom.long(GRID_TABLE + 4 * type_index))
        for track in range(5):
            table = from_68000_banks(rom.long(pointers + 4 * track))
            grid += read_words(table, 64, True)
    output["demoGrid"] = grid
    # Roteiro da câmera da demo, por pista: demoScriptStart[pista] = índice do primeiro registro em
    # demoScript (DEMO_SCRIPT_RECORD_INTS ints por registro); o último de cada pista é o comando $10.
    script, starts = [], []
    for track in range(5):
        starts.append(len(script) // DEMO_SCRIPT_RECORD_INTS)
        record = from_68000_banks(rom.long(DEMO_SCRIPT_TABLE + 4 * track))
        while True:
            command = rom.data[record]
            script += [command, rom.data[record + 1]] + read_words(record + 2, 7, True)
            if command == DEMO_SCRIPT_END:
                break
            record += 16
    output["demoScript"] = script
    output["demoScriptStart"] = starts
    # Linha de corrida de cada oponente em Big Forest: 0..3 (a principal e as 3 alternativas, de 990 bytes,
    # na ordem da ROM a partir de $9644B4, o +$18 do jogador).
    lines = from_68000_banks(rom.long(AI_LINES_TABLE))
    output["aiLine0"] = [(rom.long(lines + 4 * i) - 0x9644B4) // 990 for i in range(15)]
    # Cenário animado de Big Forest ($385E): por objeto, base (x, altura, z, rumo, +$E) e peça (idem).
    output["sceneryBigForest"] = [v for base, piece, models in scenery_entries(rom) for v in base + piece]
    # Cenário de Bay Bridge ($395C): as 4 barreiras listradas ($3A4E, a primeira no alcance vai
    # a FF65B0), a torre ($3A76, FF65C4, junto com o moinho) e o moinho ($3A80: casa e pás, como $38C0),
    # cada um com x, altura, z, rumo e +$E.
    bay = [rom.sword(BAY_BRIDGE_BARRIERS + 2 * k) for k in range(4 * 5)]
    bay += [rom.sword(BAY_BRIDGE_TOWER + 2 * k) for k in range(5)]
    bay += [rom.sword(BAY_BRIDGE_WINDMILL + 2 * k) for k in range(5)]
    bay += [rom.sword(BAY_BRIDGE_WINDMILL + 14 + 2 * k) for k in range(5)]
    output["sceneryBayBridge"] = bay
    output["sceneryHighland"] = [rom.sword(HIGHLAND_STATUE + 2 * k) for k in range(5)]
    # Faixas START/C.P. ($37B6): 5 pistas x 3 faixas x (x, altura, z, rumo, largura, tipo).
    output["bannerTable"] = banner_entries(rom)
    # Recordes do ranking ($EF08, padrão em Kosinski) e as tabelas de texto das linhas do SH2.
    output["rankingDefaults"] = list(kosinski(rom.data, RANKING_DEFAULTS))
    output["bestLapDefaults"] = list(rom.data[BEST_LAP_DEFAULTS:BEST_LAP_DEFAULTS + BEST_LAP_BYTES])
    output["rankLabels"] = list(rom.data[RANK_LABELS:RANK_LABELS + RANK_LABEL_BYTES])
    output["viewIconChars"] = list(rom.data[VIEW_ICON_CHARS:VIEW_ICON_CHARS + VIEW_ICON_BYTES])
    # HUD da corrida (source/sim/HudList.cpp): a lista de registros, os sprites que o 68000 troca e as tabelas
    # dos dígitos.
    output["hudRecords"] = list(rom.data[HUD_RECORDS:HUD_RECORDS + HUD_RECORD_COUNT * 16])
    output["hudSuffixes"] = [rom.long(HUD_SUFFIXES + 4 * i) for i in range(HUD_SUFFIX_COUNT)]
    output["hudTrackNames"] = [rom.long(HUD_TRACK_NAMES + 4 * i) for i in range(HUD_TRACK_COUNT)]
    output["hudTachSprites"] = [rom.long(HUD_TACH_SPRITES + 4 * i) for i in range(len(CAR_BASES))]
    output["hudBoardRecords"] = list(rom.data[HUD_BOARD_RECORDS:HUD_BOARD_RECORDS + HUD_BOARD_RECORD_COUNT * 16])
    output["hudBoardDigits"] = [rom.long(HUD_BOARD_DIGITS + 4 * i) for i in range(10)]
    output["hudBoardSuffixes"] = [rom.long(HUD_BOARD_SUFFIXES + 4 * i) for i in range(HUD_BOARD_SUFFIX_COUNT)]
    # INSTANT REPLAY: a lista do HUD do replay e as câmeras de TV de cada pista.
    output["hudReplayRecords"] = list(rom.data[HUD_REPLAY_RECORDS:HUD_REPLAY_RECORDS + HUD_RECORD_COUNT * 16])
    # Time Attack: a lista do HUD ($CA00), o "/N" das voltas ($D450) e as
    # melhores voltas com as duas parciais padrão (FDAA, $C80A).
    output["hudTimeAttackRecords"] = list(rom.data[HUD_TIME_ATTACK_RECORDS:HUD_TIME_ATTACK_RECORDS + HUD_RECORD_COUNT * 16])
    output["hudLapsSprites"] = [rom.long(HUD_LAPS_SPRITES + 4 * i) for i in range(HUD_LAPS_SPRITE_COUNT)]
    output["timeAttackDefaults"] = list(rom.data[TIME_ATTACK_DEFAULTS:TIME_ATTACK_DEFAULTS + TIME_ATTACK_BYTES])
    cameras, sets = [], []
    address = REPLAY_CAMERAS
    for track in range(HUD_TRACK_COUNT):
        for _ in range(2):
            count = rom.word(address) + 1
            address += 2
            sets += [len(cameras) // 8, count]
            for k in range(count * 8):
                cameras.append(read_words(address + 2 * k, 1, True)[0])
            address += 16 * count
    output["replayCameras"] = cameras
    output["replayCameraSets"] = sets
    output["frameMilliseconds"] = read_words(FRAME_MILLISECONDS, 60, False)
    output["lapAdjust"] = read_words(LAP_ADJUST, HUD_TRACK_COUNT, True)
    # Inclinação dos oponentes ($7AB6): os pontos de medida do chão por rumo.
    points = from_68000_banks(GROUND_POINTS)
    output["groundPoints"] = [b - 256 if b >= 128 else b for b in rom.data[points:points + GROUND_POINTS_BYTES]]
    folder = os.path.join(args.output, "Tables")
    os.makedirs(folder, exist_ok=True)
    for type_index in range(len(CAR_BASES)):
        corners = from_68000_banks(rom.long(CORNERS_TABLE + 4 * type_index))
        with open(os.path.join(folder, "Corners_%s.bytes" % CAR_NAMES[type_index]), "wb") as f:
            f.write(rom.data[corners:corners + CORNERS_BYTES])
    with open(os.path.join(folder, "Physics.json"), "w", encoding="utf-8") as f:
        json.dump(output, f, ensure_ascii=False)
    print("tabelas: %d tabelas e %d carros -> %s" % (len(PHYSICS_TABLES), len(cars), folder))


# Logo da tela de título ("V.R. Virtua Racing DELUXE"), desenhado pelo SH2 no fim da demo: dois sprites de
# 320 x 96 da lista $899700 ($CA10 -> FF6800, registros 6 e 7), no formato de linhas do SH2 (word = linhas; por
# linha, pares (cor, quantidade) até "00 00"). O SH2 desenha os dois de trás para a frente: a metade de cima
# ($2F3FFA) sai girada 180 graus e a de baixo ($2F2F78) espelhada na horizontal. As cores são da paleta da corrida
# (a completa 0, a de Big Forest): conferido contra o vídeo de referência. O sprite $2F4B5A (o "V.R." grande,
# 320 x 192, registro 5, desenhado espelhado) é o que pisca a cada 2 ticks no registro de extra 1 do roteiro, no
# lugar do 3D (branco sobre preto; conferido no vídeo, ~43,5 s).
TITLE_BIG_LOGO = 0x2F4B5A
TITLE_LOGO_TOP = 0x2F3FFA
TITLE_LOGO_BOTTOM = 0x2F2F78
TITLE_LOGO_WIDTH = 320
TITLE_LOGO_HALF = 96
TITLE_TEXTURE_SIZE = (512, 256)  # potência de 2 (GPU do 3DS); o logo no canto de cima à esquerda
# O fundo do logo: azul com o xadrez de 8 x 8 (16 linhas em cima, 24
# embaixo), que repete a cada 16 colunas e cobre tudo fora do desenho (colunas 63..254, linhas 44..147;
# conferido pixel a pixel). UI/TitleBack.png = as colunas 0..15 do logo, 16 x 256 (as 192 linhas e o xadrez
# continuando embaixo), repetindo nas duas direções: atrás das metades do logo no fim da demo (tela de cima, 400 de
# largura) e na tela de baixo da corrida.
TITLE_BACK_WIDTH = 16


def read_sh2_rows(rom, address):
    """Sprite de linhas do SH2: lista de linhas, cada uma com os índices de cor."""
    rows = []
    count = rom.word(address)
    address += 2
    for _ in range(count):
        row = []
        while True:
            color, n = rom.data[address], rom.data[address + 1]
            address += 2
            if color == 0 and n == 0:
                break
            row += [color] * n
        rows.append(row)
    return rows


# Sobreposições da demo ($BE68). O 68000 liga
# registros da lista $899700 (copiada em FF6800 por $548E): +0 tipo (1 = sprite cru), +4 endereço no
# framebuffer, +8 sprite (no formato cru: word largura / 8, word altura, 1 byte por pixel). Registros 0
# (cabeçalho RANK NAME TIME V.R.MODE), 1 (RANKING), 2 (nome da pista, ponteiro de $88BEFC por pista), 3
# (PRESS START BUTTON) e 4 (© SEGA). As linhas do ranking (FF6900, 20 bytes) o SH2 ($06004084) monta
# como um texto de 28 caracteres: o lugar (tabela de 4 letras em $0600410C), o nome, o tempo
# "m'ss\"mmm" e 7 caracteres do ícone do V.R. MODE (tabela de 8 em $06004184); o $060041A4 desenha
# cada caractere da fonte de $02029D6C (ASCII x 128: 8 x 16, 14 linhas desenhadas), 2 linhas abaixo do
# endereço da linha ($88C05C). Linha da tela = (endereço - $4020000) / 512 - 32, conferida no vídeo de
# referência (o © SEGA nas linhas 192..199); coluna = (endereço - $4020000) % 512.
OVERLAY_LIST = 0x019700
OVERLAY_SPRITES = ("header", "ranking", "track", "pressStart", "sega")
TRACK_NAME_SPRITES = 0x00BEFC
RANKING_ROWS = 0x00C05C
RANKING_ROW_COUNT = 5
RANKING_TEXT_OFFSET = 0x400
RANKING_FONT = 0x029D6C
RANKING_GLYPHS = 128
RANKING_GLYPH_HEIGHT = 14
RANK_LABELS = 0x02410C
RANK_LABEL_BYTES = 30 * 4
VIEW_ICON_CHARS = 0x024184
VIEW_ICON_BYTES = 4 * 8
RANKING_DEFAULTS = 0x01AF3C  # Kosinski ($C7E8 -> $EF08): 3 tipos x 6 pistas x 20 recordes de 8 bytes
# Melhores voltas ($C7E8: $8848EA copia 32 longs e $884922 mais 4 de $89B6AC em $FA48): 3 tipos x 6 pistas
# x 8 bytes (nome, vista, tempo), lidos pela NAME ENTRY ($88FD02).
BEST_LAP_DEFAULTS = 0x01B6AC
BEST_LAP_BYTES = 0x90
# HUD da corrida. $C9B6 copia a lista $898C80 (32
# registros de 16 bytes: +0 tipo, +1 fonte, +4 endereço no framebuffer, +8 sprite ou dígitos) em FF6800,
# que o SH2 desenha ($06003CB4). Tipos: 1 sprite cru; 2 linha de volta m'ss"mmm (fonte 8 x 8 de
# $06003DCC[fonte], 64 bytes por caractere, 8 pixels por caractere na tela); 3 o mesmo em 8 x 16 e 4/6
# números de 2/3 dígitos (fonte 8 x 16 de $06003E3C[fonte], 128 bytes), os três 2 linhas abaixo do
# endereço; 9 sprite de linhas desenhado da direita para a esquerda a partir do endereço ($06003FC6).
HUD_RECORDS = 0x018C80
HUD_RECORD_COUNT = 32
HUD_SUFFIXES = 0x018C24
HUD_SUFFIX_COUNT = 17
HUD_TRACK_NAMES = 0x018C0C
HUD_TRACK_COUNT = 6
HUD_TACH_SPRITES = 0x018C68  # por tipo de carro ($CAD0); os de $898C74 são de outro init ($4E82 -> $CB3E)
HUD_SH2_PROGRAM = 0x020000   # o programa do SH2 em $06000000 é a cópia da ROM a partir daqui
HUD_SMALL_FONTS = 0x023DCC   # $06003DCC: 3 fontes 8 x 8
HUD_BIG_FONTS = 0x023E3C     # $06003E3C: 3 fontes 8 x 16
HUD_GLYPHS = 15              # 0..9, ', ", +, - e o ± (os 3 últimos: o sinal da parcial do Time Attack, $8334)
HUD_COUNTDOWN = (0x2F002C, 0x2F038A, 0x2F095A, 0x2EEF3A)  # 1, 2, 3, GO! ($9F5C..$9FA6)
# A largada com luzes das outras pistas ($3D5A..$3DD4; sprites de linhas, tipo 9): o painel
# (FF6980) e o poste (FF6990) de $3D5A, a luz acesa (FF69C0) de $3DA6 e as trocas do $3DD4 (FF69C8,
# FF6998). As posições de FF6980/FF6990 são as do $3D5A, não as da lista.
HUD_START_LIGHTS = (0x2F0FBE, 0x2F22A2, 0x2F1D4A, 0x2F29EE, 0x2F1716)
HUD_START_LIGHT_POSITIONS = (0x040268F8, 0x0402C8EC)
HUD_LAP_MESSAGES = (0x2E070C, 0x2DFB7C)                    # LAP TIME, BEST LAP ($330A, $334C)
HUD_MAP_DOT_COLORS = 0x13816C  # $93816C: por tipo de carro, a cor (+$E) dos 15 oponentes no mapa ($CC54)
HUD_NEEDLE_RECORD = 0x00CB02   # $CB02: registro NEEDLE (FF6740) por tipo de carro, 20 bytes
HUD_MAP_RECORD = 0x015668      # $895668: registro COURSE_MAP (FF672C) por pista, 16 bytes ($CBCA)
# Placar do fim ($41E4 -> $CA20 e $4202..$4272): 8 registros
# de $898E80 (tipo 7 = sprite de linhas, A = sprite cru, 8 = tempo, todos com x no +2), o dígito da
# colocação ($8997C4, 0..9) e o sufixo ($899780[colocação]: ST, ND, RD, TH), de linhas.
# INSTANT REPLAY: $C9BC troca a lista do HUD pela $898F00 (o "REPLAY" no registro 11, as linhas das voltas
# acesas, velocidade e colocação mais abaixo); $6C46 copia as câmeras de TV de $89B844: por pista, 2
# conjuntos de (quantas - 1, registros de 8 words: x, y, z, arfagem, rumo, rolagem, zoom, tipo).
HUD_REPLAY_RECORDS = 0x018F00
REPLAY_CAMERAS = 0x01B844
# Time Attack ($885100): $CA00 copia a lista $899300 no lugar da $898C80 (as voltas "LAP n/N" embaixo à
# esquerda, LAP TIME e FASTEST LAP em cima à direita, a parcial no centro, sem TIME nem colocação); $D450 põe
# no registro 2 o "/N" de $898BFC[painel LAPS]. FDAA ($C80A copia 54 longs de $89B73C): por pista (36 bytes)
# e tipo de carro (12), a melhor volta e as duas parciais dela.
HUD_TIME_ATTACK_RECORDS = 0x019300
HUD_LAPS_SPRITES = 0x018BFC
HUD_LAPS_SPRITE_COUNT = 4
TIME_ATTACK_DEFAULTS = 0x01B73C
TIME_ATTACK_BYTES = 216
HUD_BOARD_RECORDS = 0x018E80
HUD_BOARD_RECORD_COUNT = 8
HUD_BOARD_DIGITS = 0x0197C4
HUD_BOARD_SUFFIXES = 0x019780
HUD_BOARD_SUFFIX_COUNT = 17
# GOAL e GAME OVER ($40C8, $42BA: o ponteiro no +16 do registro FF6754): modelos 3D planos (z = 0), uma
# cor, desenhados pelo SH2 por cima da cena ($06001E7E, $06002F60).
HUD_END_MODELS = (0x29660C, 0x295ADE)
FRAME_MILLISECONDS = 0x01980C
LAP_ADJUST = 0x00B2D8
HUD_TEXTURE = 512
HUD_TEXTURE_HEIGHT = 1024     # no máximo; o PNG fica com 512 se couber (o placar do fim tem dígitos grandes)
FRAMEBUFFER = 0x04020000
FRAMEBUFFER_LINE = 512
FIRST_SCREEN_LINE = 32
OVERLAY_TEXTURE = 256


def raw_sprite(rom, address):
    width, height = rom.word(address) * 8, rom.word(address + 2)
    pixels = rom.data[address + 4:address + 4 + width * height]
    return [list(pixels[y * width:(y + 1) * width]) for y in range(height)]


def screen_position(address):
    offset = address - FRAMEBUFFER
    return offset % FRAMEBUFFER_LINE, offset // FRAMEBUFFER_LINE - FIRST_SCREEN_LINE


def extract_demo_overlay(rom, folder, colors):
    """Grava UI/DemoOverlay.png (a fonte do ranking em células de 8 x 16, 16 por linha, e os sprites
    das sobreposições, numa textura de 256 x 256 com alpha) e UI/DemoOverlay.json (onde cada coisa está
    na textura e na tela de 320 x 224 do original)."""
    atlas = [[0] * OVERLAY_TEXTURE for _ in range(OVERLAY_TEXTURE)]
    for code in range(RANKING_GLYPHS):
        base = RANKING_FONT + code * 128
        for y in range(16):
            for x in range(8):
                atlas[(code // 16) * 16 + y][(code % 16) * 8 + x] = rom.data[base + y * 8 + x]
    sprites, positions = {}, {}
    pictures = []
    for index, name in enumerate(OVERLAY_SPRITES):
        record = OVERLAY_LIST + 16 * index
        positions[name] = screen_position(rom.long(record + 4))
        if name == "track":
            for track in range(5):
                pictures.append(("track%d" % track, raw_sprite(rom, rom.long(TRACK_NAME_SPRITES + 4 * track) & 0xFFFFFF)))
        else:
            pictures.append((name, raw_sprite(rom, rom.long(record + 8) & 0xFFFFFF)))
    x, y, row_height = 0, 128, 0
    for name, picture in pictures:
        height, width = len(picture), len(picture[0])
        if x + width > OVERLAY_TEXTURE:
            x, y, row_height = 0, y + row_height, 0
        for yy in range(height):
            atlas[y + yy][x:x + width] = picture[yy]
        sprites[name] = [x, y, width, height]
        x += width
        row_height = max(row_height, height)
    if y + row_height > OVERLAY_TEXTURE:
        raise ValueError("DemoOverlay: os sprites não cabem na textura")
    lines = [b"".join(bytes(colors[c]) + b"\xff" if c else b"\x00\x00\x00\x00" for c in row)
             for row in atlas]
    write_png(os.path.join(folder, "DemoOverlay.png"), OVERLAY_TEXTURE, OVERLAY_TEXTURE, lines)
    rows = [v for i in range(RANKING_ROW_COUNT)  # x0, y0, x1, y1... (lista plana)
            for v in screen_position(rom.long(RANKING_ROWS + 4 * i) + RANKING_TEXT_OFFSET)]
    layout = {"sprites": sprites, "positions": positions, "rows": rows, "glyphHeight": RANKING_GLYPH_HEIGHT}
    with open(os.path.join(folder, "DemoOverlay.json"), "w", encoding="utf-8") as f:
        json.dump(layout, f)


def extract_race_hud(rom, folder, colors):
    """Grava UI/RaceHud.png (atlas de 512 x 512 com alpha: os sprites crus e de linhas do HUD, as fontes
    de dígitos e as cores do ponteiro) e UI/RaceHud.json: spriteAddresses (o ponteiro de cada sprite como
    o SH2 o vê, $22xxxxxx) e spriteRects (u, v, largura, altura, dx: os de linhas saem espelhados e são
    desenhados a partir de x + dx), smallFont/bigFont (u, v de cada caractere: 3 fontes x glyphCount),
    recordPositions (x, y de cada registro na tela de 320 x 224), o ponteiro do conta-giros (vértices,
    quads, cor de cada quad no atlas e o registro x, y, escala por tipo de carro), o mapa (x, y e
    profundidade por pista) e as cores dos pontos dos oponentes no mapa (15 por tipo de carro)."""
    size = HUD_TEXTURE
    atlas = [[None] * size for _ in range(HUD_TEXTURE_HEIGHT)]

    def sh2_rom(pointer):
        return pointer & 0xFFFFFF

    raw, rows = [], []
    for i in range(HUD_RECORD_COUNT):
        record = HUD_RECORDS + 16 * i
        kind, pointer = rom.data[record], rom.long(record + 8)
        if pointer >> 24 != 0x22:
            continue
        if kind == 9:
            rows.append(pointer)
        elif i not in (24, 28):  # 24: a contagem (linhas, abaixo); 28: nunca ligado na corrida
            raw.append(pointer)
    for i in range(HUD_RECORD_COUNT):  # o replay: o "REPLAY" (registro 11, de linhas)
        record = HUD_REPLAY_RECORDS + 16 * i
        kind, pointer = rom.data[record], rom.long(record + 8)
        if pointer >> 24 == 0x22 and rom.data[HUD_RECORDS + 16 * i] != kind:
            (rows if kind == 9 else raw).append(pointer)
    for i in range(HUD_RECORD_COUNT):  # o Time Attack: os sprites da lista dele (todos, mesmo os apagados)
        record = HUD_TIME_ATTACK_RECORDS + 16 * i
        kind, pointer = rom.data[record], rom.long(record + 8)
        if pointer >> 24 == 0x22 and i not in (24, 28):
            (rows if kind == 9 else raw).append(pointer)
    raw += [rom.long(HUD_LAPS_SPRITES + 4 * i) for i in range(HUD_LAPS_SPRITE_COUNT)]
    for i in range(HUD_BOARD_RECORD_COUNT):
        record = HUD_BOARD_RECORDS + 16 * i
        kind, pointer = rom.data[record], rom.long(record + 8)
        if pointer >> 24 == 0x22:
            (rows if kind == 7 else raw).append(pointer)
    rows += [rom.long(HUD_BOARD_DIGITS + 4 * i) for i in range(10)]
    rows += [rom.long(HUD_BOARD_SUFFIXES + 4 * i) for i in range(HUD_BOARD_SUFFIX_COUNT)]
    raw += [rom.long(HUD_SUFFIXES + 4 * i) for i in range(HUD_SUFFIX_COUNT)]
    raw += [rom.long(HUD_TRACK_NAMES + 4 * i) for i in range(HUD_TRACK_COUNT)]
    raw += [0x22000000 | a for a in HUD_LAP_MESSAGES]
    rows += [rom.long(HUD_TACH_SPRITES + 4 * i) for i in range(len(CAR_BASES))]
    rows += [0x22000000 | a for a in HUD_COUNTDOWN]
    rows += [0x22000000 | a for a in HUD_START_LIGHTS]
    pictures, addresses = [], []
    for pointer in raw + rows:
        if pointer in addresses:
            continue
        addresses.append(pointer)
        if pointer in rows:
            lines = read_sh2_rows(rom, sh2_rom(pointer))
            width = max(len(r) for r in lines)
            picture = [([0] * (width - len(r)) + r[::-1]) for r in lines]  # da direita para a esquerda
            pictures.append((picture, -width))
        else:
            pictures.append((raw_sprite(rom, sh2_rom(pointer)), 0))

    rects = []
    x, y, row_height = 0, 0, 0
    order = sorted(range(len(pictures)), key=lambda k: -len(pictures[k][0]))
    placed = {}
    for k in order:
        picture, dx = pictures[k]
        height, width = len(picture), len(picture[0])
        if x + width > size:
            x, y, row_height = 0, y + row_height, 0
        for yy in range(height):
            for xx in range(width):
                if picture[yy][xx]:
                    atlas[y + yy][x + xx] = colors[picture[yy][xx]]
        placed[k] = [x, y, width, height, dx]
        x += width + 1
        row_height = max(row_height, height + 1)
    for k in range(len(pictures)):
        rects += placed[k]
    y += row_height

    def glyphs(table, height, top):
        uvs = []
        for font in range(3):
            base = rom.long(table + 4 * font) - 0x06000000 + HUD_SH2_PROGRAM
            for g in range(HUD_GLYPHS):
                gx, gy = g * 8, top + font * (height + 1)
                for yy in range(height):
                    for xx in range(8):
                        c = rom.data[base + g * 8 * height + yy * 8 + xx]
                        if c:
                            atlas[gy + yy][gx + xx] = colors[c]
                uvs += [gx, gy]
        return uvs

    small = glyphs(HUD_SMALL_FONTS, 8, y)
    y += 3 * 9
    big = glyphs(HUD_BIG_FONTS, 16, y)
    y += 3 * 17

    vertices, polygons = read_model(rom, rom.from_sh2(0x222959D6))
    needle_vertices = [c for v in vertices for c in v[:2]]
    needle_quads, needle_colors = [], []
    for n, polygon in enumerate(polygons):
        indices = polygon.indices + polygon.indices[-1:] * (4 - len(polygon.indices))
        needle_quads += indices
        cx = HUD_GLYPHS * 8 + 2 + n * 5
        for yy in range(4):
            for xx in range(4):
                atlas[y + yy][cx + xx] = colors[polygon.color]
        needle_colors += [cx + 2, y + 2]

    # GOAL e GAME OVER: vértices (x, y, z), quads e a cor de cada quad no atlas, os dois modelos em
    # sequência (endFirstQuad: o primeiro quad de cada um e o total). As cores ficam na mesma faixa das do
    # ponteiro, à direita delas (o atlas cabe em 512 linhas com os sprites do Time Attack).
    end_vertices, end_quads, end_colors, end_first = [], [], [], []
    cx = HUD_GLYPHS * 8 + 2 + len(polygons) * 5
    for address in HUD_END_MODELS:
        vertices, polygons = read_model(rom, address)
        base = len(end_vertices) // 3
        end_first.append(len(end_quads) // 4)
        end_vertices += [c for v in vertices for c in v]
        for polygon in polygons:
            indices = polygon.indices + polygon.indices[-1:] * (4 - len(polygon.indices))
            end_quads += [base + i for i in indices]
        for yy in range(4):
            for xx in range(4):
                atlas[y + yy][cx + xx] = colors[polygons[0].color]
        end_colors += [cx + 2, y + 2]
        cx += 5
    end_first.append(len(end_quads) // 4)
    y += 5
    if y > HUD_TEXTURE_HEIGHT:
        raise ValueError("RaceHud: o atlas não cabe na textura (y = %d)" % y)
    height = HUD_TEXTURE if y <= HUD_TEXTURE else HUD_TEXTURE_HEIGHT
    print("RaceHud: atlas %d x %d, usado até a linha %d" % (size, height, y))
    needle_records = []
    for t in range(len(CAR_BASES)):
        a = HUD_NEEDLE_RECORD + 20 * t
        needle_records += [rom.sword(a + 2), rom.sword(a + 4), rom.word(a + 14)]
    map_records = []
    for t in range(HUD_TRACK_COUNT):
        a = HUD_MAP_RECORD + 16 * t
        map_records += [rom.sword(a), rom.sword(a + 2), rom.sword(a + 4)]
    dots = []
    for t in range(len(CAR_BASES)):
        table = from_68000_banks(rom.long(HUD_MAP_DOT_COLORS + 4 * t))
        dots += [rom.word(table + 2 * i) for i in range(15)]

    lines = [b"".join(bytes(c) + b"\xff" if c is not None else b"\x00\x00\x00\x00" for c in row)
             for row in atlas[:height]]
    write_png(os.path.join(folder, "RaceHud.png"), size, height, lines)
    positions = []
    for i in range(HUD_RECORD_COUNT):
        positions += list(screen_position(rom.long(HUD_RECORDS + 16 * i + 4)))
    layout = {"spriteAddresses": addresses, "spriteRects": rects, "glyphCount": HUD_GLYPHS,
              "smallFont": small, "bigFont": big, "recordPositions": positions,
              "needleVertices": needle_vertices, "needleQuads": needle_quads, "needleColors": needle_colors,
              "needleRecords": needle_records, "mapRecords": map_records, "mapDotColors": dots,
              "boardDigits": [rom.long(HUD_BOARD_DIGITS + 4 * i) for i in range(10)],
              "boardSuffixes": [rom.long(HUD_BOARD_SUFFIXES + 4 * i) for i in range(HUD_BOARD_SUFFIX_COUNT)],
              "endVertices": end_vertices, "endQuads": end_quads, "endColors": end_colors,
              "endFirstQuad": end_first,
              "startLights": [0x22000000 | a for a in HUD_START_LIGHTS],
              "startLightPositions": [c for a in HUD_START_LIGHT_POSITIONS for c in screen_position(a)]}
    with open(os.path.join(folder, "RaceHud.json"), "w", encoding="utf-8") as f:
        json.dump(layout, f)


# Logo SEGA da ROM japonesa (o preferido, quando ela existe). Laço $894D6E,
# instalado por $894BD6 (50 quadros pretos antes): estados C082 ($14DC6): 0 zera; 1 desenha o primeiro
# quadro ($90F872); 2 desenha os 27 quadros de $14F82[C084] (START pula para o último, C084 = $1A);
# 3 segura o último ($92FF10) 40 ticks; 4 apaga em 9 passos (A008 = $0902, $14ED2: cores x 8/8 .. 0/8)
# e instala a demo. Cada quadro é uma imagem no formato de linhas do 32X ($14F48): word largura, word
# linhas - 1, word cores, as cores (BGR555), e por linha: word palavras - 1 e as palavras
# (quantidade - 1) << 8 | cor; desenhada a partir de $844000 + $9A00, ou seja, linha 77 da tela, coluna 0
# (conferido pixel a pixel com o BizHawk). Os quadros 11..26 repetem a imagem com paletas diferentes (o
# brilho branco e ciano).
SEGA_LOGO_FIRST = 0x10F872
SEGA_LOGO_FRAMES = 0x014F82
SEGA_LOGO_FRAME_COUNT = 27
# O logo da ROM americana, para quem não tem a japonesa: laço em $143C6, primeiro quadro em $90E732
# (desenhado também em $9A00, a linha 77) e 16 quadros na tabela $1462A (o primeiro é o próprio $90E732; START
# pula para o último, C084 = $0F). Mesmo formato de linhas; animação diferente da japonesa.
SEGA_LOGO_USA = (0x10E732, 0x01462A, 16)
SEGA_LOGO_LINE = 77
SEGA_LOGO_TEXTURE = (1024, 512)


def decode_line_sprite(rom, offset):
    """Formato de linhas do 32X: (cores BGR555, linhas de índices)."""
    count = rom.word(offset + 4)
    colors = [rom.word(offset + 6 + 2 * i) for i in range(count)]
    p = offset + 6 + 2 * count
    rows = []
    for _ in range(rom.word(offset + 2) + 1):
        words = rom.word(p) + 1
        p += 2
        row = []
        for _ in range(words):
            v = rom.word(p)
            p += 2
            row += [v & 0xFF] * ((v >> 8) + 1)
        rows.append(row)
    return colors, rows


def extract_sega_logo(rom, folder, first=SEGA_LOGO_FIRST, table=SEGA_LOGO_FRAMES, count=SEGA_LOGO_FRAME_COUNT):
    """Grava UI/SegaLogo.png (as imagens diferentes do logo, recortadas, numa textura de 1024 x 512) e
    UI/SegaLogo.json: rects (u, v, largura, altura de cada imagem, v do topo, em sequência), first (a
    imagem do primeiro desenho), frames (a imagem de cada um dos 27 quadros) e position (x, y na tela
    de 320 x 224)."""
    def bgr555(v):
        return bytes(((v & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, ((v >> 10) & 31) * 255 // 31, 255))

    addresses = [first] + [rom.long(table + 4 * i) - 0x800000 for i in range(count)]
    pictures, keys, frames = [], {}, []
    for a in addresses:
        colors, rows = decode_line_sprite(rom, a)
        key = (tuple(colors), tuple(tuple(r) for r in rows))
        if key not in keys:
            keys[key] = len(pictures)
            pictures.append((colors, rows))
        frames.append(keys[key])
    # o recorte que cobre todos os quadros (o resto é a cor 0, preta)
    xs = [x for _, rows in pictures for row in rows for x, c in enumerate(row) if c]
    ys = [y for _, rows in pictures for y, row in enumerate(rows) if any(row)]
    left, right, top, bottom = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    width, height = right - left, bottom - top
    tw, th = SEGA_LOGO_TEXTURE
    per_row = tw // width
    if (len(pictures) + per_row - 1) // per_row * height > th:
        raise ValueError("SegaLogo: as imagens não cabem na textura")
    atlas = [[bytes((0, 0, 0, 255))] * tw for _ in range(th)]
    rects = []
    for i, (colors, rows) in enumerate(pictures):
        u, v = (i % per_row) * width, (i // per_row) * height
        for y in range(height):
            line = rows[top + y]
            for x in range(width):
                atlas[v + y][u + x] = bgr555(colors[line[left + x]])
        rects += [u, v, width, height]  # lista plana, 4 números por retângulo
    write_png(os.path.join(folder, "SegaLogo.png"), tw, th, [b"".join(r) for r in atlas])
    layout = {"rects": rects, "first": frames[0], "frames": frames[1:],
              "position": [left, SEGA_LOGO_LINE + top]}
    with open(os.path.join(folder, "SegaLogo.json"), "w", encoding="utf-8") as f:
        json.dump(layout, f)
    print("logo SEGA: %d imagens de %d x %d, %d quadros -> %s" % (len(pictures), width, height, count, folder))


# MODE SELECT. Instalação $8926D2:
#  - Mega Drive: tiles Nemesis da lista $14E0 (entradas 7, 9 e 10: VRAM $0020, $2000, $5E00), paleta
#    $8BB4FC. Plano B ($C000) = o xadrez de $E1BC: por linha de células, 6 vezes os 8 bytes (de trás
#    para a frente) da linha (linha % 4) da tabela $E20C, + $2F0, paleta 0; rolagem horizontal fixa -4
#    ($8002 = $FFFC). $12FC0 apaga 35 x 9 células (linha 16, coluna 3): o buraco da faixa do 32X.
#    Plano A ($A000) = a moldura de $E22C (x 1, y 1, 38 x 26 células, tiles $100+, paleta 1): cantos
#    6/7, lados 1 e 3, alternando +0/+1 ao longo do anel; o lado direito e o de baixo com flip H+V.
#    Os tracejados andam porque $E52C grava, a cada quadro, as cores 17..24 a partir de $E5AC + fase
#    (A012 = 0..7).
#  - 32X: a faixa (Kosinski $0EA840, 336 x 72, cores 208..217 de $892A00) copiada em x 20, linha 128;
#    as cores dela não têm o bit 15, então ficam atrás do Mega Drive e só aparecem pelo buraco
#    (x 20..299). O destaque da opção ($12F72, comando $27 do SH2) soma 16 (cores 224..233, com o
#    bit 15: na frente); o escurecido do 2P (comando $2F) subtrai 64 (cores 144..153 de $8929E0).
#    O título (Kosinski $0EB790, 128 x 16) vai em x 96, linha 6.
#  - O modelo da opção ($892BFA[A019]) com a paleta $892C72[A019] (cores 0..127), no registro de
#    objeto FF6100: posição/ângulos de $892C12[A019] (x, y, z, X, Z) e o rumo A014 (+$80 por tick
#    de 3 quadros). O comando $2B do SH2: câmera identidade, translação x << 12, y << 8, z << 12
#    (vértices << 6), rotação Y (rumo) e depois X; projeção com foco $70 e centro (160, 64), recorte
#    x 16..303, y 16..127, luz (0x2D3F7, -0x20000, 0x20000) / 0x40000. Conferido contra o BizHawk
#    (silhuetas dos quadros 1150 e 1180, IoU 0,9; a tela mostra o registro de 2 ticks antes).
MODE_SELECT_NEMESIS = ((7, 0x0020), (9, 0x2000), (10, 0x5E00))
MODE_SELECT_MD_PALETTE = 0x8BB4FC
MODE_SELECT_CHECKER = 0x00E20C
MODE_SELECT_CHECKER_TILE = 0x2F0
MODE_SELECT_SCROLL = 4
MODE_SELECT_FRAME = (1, 1, 0x26, 0x1A)   # x, y, largura, altura em células
MODE_SELECT_DASH_COLORS = 0x00E5AC
MODE_SELECT_DASH_FIRST = 17
MODE_SELECT_PHASES = 8
MODE_SELECT_STRIP = (0x0EA840, 336, 72, 20, 128, 280)  # Kosinski, largura, altura, x, y, largura visível
MODE_SELECT_TITLE = (0x0EB790, 128, 16, 96, 6)
MODE_SELECT_32X_COLORS = ((0x0129E0, 144, 16), (0x012A00, 208, 32))  # (tabela, primeira cor, cores)
MODE_SELECT_HIGHLIGHT = 16
MODE_SELECT_DIMMED = -64
MODE_SELECT_PANELS = (0x012F9C, 5)         # (long endereço no framebuffer, word largura)
MODE_SELECT_FRAMEBUFFER = 0x04014000      # a faixa: coluna = (endereço - isto) % 512
MODE_SELECT_MODELS = 0x012BFA
MODE_SELECT_PALETTES = 0x012C72
MODE_SELECT_RECORDS = 0x012C12
MODE_SELECT_OPTIONS = 6
MODE_SELECT_EXTRA_MODEL = (1, 0x222B90F8)  # o segundo modelo do Time Attack (gira com A038)
MODE_SELECT_CAMERA = [0x70, 160, 64, 16, 16, 304, 128]  # foco, centro x/y, recorte esq/cima/dir/baixo
MODE_SELECT_LIGHT = [0x2D3F7 / 0x40000, -0x20000 / 0x40000, 0x20000 / 0x40000]
MODE_SELECT_ATLAS = 512


def md_color(c):
    return (((c >> 1) & 7) * 36, ((c >> 5) & 7) * 36, ((c >> 9) & 7) * 36)


def x32_color(c):
    return ((c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31, ((c >> 10) & 31) * 255 // 31)


def md_tile_pixel(vram, entry, x, y):
    """(paleta, índice) do pixel x, y (0..7) de uma entrada de mapa do Mega Drive."""
    base = (entry & 0x7FF) * 32
    sy = 7 - y if entry & 0x1000 else y
    sx = 7 - x if entry & 0x800 else x
    b = vram[base + sy * 4 + sx // 2]
    return (entry >> 13) & 3, b >> 4 if sx % 2 == 0 else b & 0x0F


def mode_select_frame_map():
    """O anel de $E22C: {(coluna, linha): entrada}."""
    x, y, w, h = MODE_SELECT_FRAME
    base = 1 << 13 | 0x100
    cells = {}
    alternate = [0]

    def nxt(tile, flip):
        v = base + tile + alternate[0] + flip
        alternate[0] ^= 1
        return v

    cells[(x, y)] = base + 6
    for i in range(h - 2):
        cells[(x, y + 1 + i)] = nxt(1, 0)
    cells[(x, y + h - 1)] = nxt(7, 0)
    for i in range(w - 2):
        cells[(x + 1 + i, y + h - 1)] = nxt(3, 0)
    flip = 0x1800
    cells[(x + w - 1, y + h - 1)] = nxt(5, flip)
    for i in range(h - 2):
        cells[(x + w - 1, y + h - 2 - i)] = nxt(1, flip)
    cells[(x + w - 1, y)] = nxt(7, flip)
    for i in range(w - 2):
        cells[(x + w - 2 - i, y)] = nxt(3, flip)
    return cells


def mode_select_vram(rom, palette=MODE_SELECT_MD_PALETTE):
    """Os tiles do Mega Drive do MODE SELECT (VRAM) e a paleta dele (CRAM, 64 cores; a das OPTIONS,
    OPTIONS_MD_PALETTE, só troca as cores do xadrez)."""
    vram = bytearray(0x10000)
    for index, dest in MODE_SELECT_NEMESIS:
        tiles = nemesis(rom.data, from_68000_banks(rom.long(SKY_COMMON_TILES[0] + (index - 1) * 8 + 4)))
        vram[dest:dest + len(tiles)] = tiles
    palette_at = rom.from_68000(palette)
    return vram, [rom.word(palette_at + 2 * i) for i in range(64)]


def mode_select_frame(rom, vram, cram):
    """A moldura tracejada do MODE SELECT (a mesma da NAME ENTRY e do RESULT): os 4 lados na tela
    (x, y, largura, altura: cima, baixo, esquerda, direita) e, para cada fase dos tracejados, as 4
    imagens RGBA (linhas de tuplas; pixel 0 do tile = transparente)."""
    cells = mode_select_frame_map()
    fx, fy, fw, fh = MODE_SELECT_FRAME
    sides = [(fx * 8, fy * 8, fw * 8, 8), (fx * 8, (fy + fh - 1) * 8, fw * 8, 8),
             (fx * 8, (fy + 1) * 8, 8, (fh - 2) * 8), ((fx + fw - 1) * 8, (fy + 1) * 8, 8, (fh - 2) * 8)]
    dash = [rom.word(MODE_SELECT_DASH_COLORS + 2 * i) for i in range(2 * MODE_SELECT_PHASES)]
    phases = []
    for k in range(MODE_SELECT_PHASES):
        colors = list(cram)
        colors[MODE_SELECT_DASH_FIRST:MODE_SELECT_DASH_FIRST + 8] = dash[k:k + 8]
        images = []
        for sx, sy, sw, sh in sides:
            rows = []
            for y in range(sh):
                row = []
                for x in range(sw):
                    px, py = sx + x, sy + y
                    p, n = md_tile_pixel(vram, cells[(px // 8, py // 8)], px % 8, py % 8)
                    row.append(md_color(colors[p * 16 + n]) + (255,) if n else (0, 0, 0, 0))
                rows.append(row)
            images.append(rows)
        phases.append(images)
    return sides, phases


def write_checker(rom, vram, cram, file_path):
    """O xadrez, plano x 0..511 (o padrão repete a cada 64 pixels e 32 linhas; a tela mostra x + 4)."""
    back = []
    for py in range(256):
        line = bytearray()
        phase = (py // 8) % 4
        for px in range(512):
            entry = rom.data[MODE_SELECT_CHECKER + phase * 8 + 7 - (px // 8) % 8] + MODE_SELECT_CHECKER_TILE
            p, n = md_tile_pixel(vram, entry, px % 8, py % 8)
            line += bytes(md_color(cram[p * 16 + n]) + (255,))
        back.append(bytes(line))
    write_png(file_path, 512, 256, back)


def extract_mode_select(rom, args):
    """Grava UI/ModeSelectBack.png (o xadrez, 512 x 256, repete), UI/ModeSelect.png (atlas de 512 x 512:
    a faixa normal, com destaque e escurecida, o título e as 8 fases dos 4 lados da moldura),
    UI/ModeSelect.json e Models/ModeSelect/OptionN (o modelo de cada opção com a paleta dela)."""
    data = rom.data
    folder = os.path.join(args.output, "UI")
    vram, cram = mode_select_vram(rom)

    write_checker(rom, vram, cram, os.path.join(folder, "ModeSelectBack.png"))

    size = MODE_SELECT_ATLAS
    atlas = [bytearray(size * 4) for _ in range(size)]

    def put(u, v, rgba):
        atlas[v][u * 4:u * 4 + 4] = bytes(rgba)

    # A faixa: normal, + destaque e escurecida, uma embaixo da outra; o título embaixo delas.
    colors32 = {}
    for table, first, count in MODE_SELECT_32X_COLORS:
        for i in range(count):
            colors32[first + i] = x32_color(rom.word(table + 2 * i))
    address, width, height, strip_x, strip_y, visible = MODE_SELECT_STRIP
    strip = kosinski(data, address)
    for row, offset in enumerate((0, MODE_SELECT_HIGHLIGHT, MODE_SELECT_DIMMED)):
        for y in range(height):
            for x in range(width):
                put(x, row * height + y, colors32[strip[y * width + x] + offset] + (255,))
    title_v = 3 * height
    address, title_w, title_h, title_x, title_y = MODE_SELECT_TITLE
    title = kosinski(data, address)
    for y in range(title_h):
        for x in range(title_w):
            c = title[y * title_w + x]
            put(x, title_v + y, colors32[c] + (255,) if c else (0, 0, 0, 0))

    # A moldura: para cada fase, os lados de cima e de baixo (304 x 8) a partir da linha 256 e os da
    # esquerda e da direita (8 x 192) a partir da coluna 336.
    sides, frame_phases = mode_select_frame(rom, vram, cram)
    frame_atlas = []
    for k, images in enumerate(frame_phases):
        corners = [(0, 256 + 16 * k), (0, 256 + 16 * k + 8), (336 + 16 * k, 0), (344 + 16 * k, 0)]
        for rows, (u, v) in zip(images, corners):
            for y, row in enumerate(rows):
                for x, rgba in enumerate(row):
                    put(u + x, v + y, rgba)
            frame_atlas += [u, v]
    write_png(os.path.join(folder, "ModeSelect.png"), size, size, [bytes(r) for r in atlas])

    panels = []
    table, count = MODE_SELECT_PANELS
    for i in range(count):
        address = rom.long(table + 6 * i)
        panels += [(address - MODE_SELECT_FRAMEBUFFER) % FRAMEBUFFER_LINE, rom.word(table + 6 * i + 4)]

    # Os modelos: um por pasta, porque o material da pasta liga a Palette.png dela.
    models, positions, angles = [], [], []
    for i in range(MODE_SELECT_OPTIONS):
        dest = os.path.join(args.output, "Models", "ModeSelect", "Option%d" % i)
        os.makedirs(dest, exist_ok=True)
        palette_at = rom.from_68000(rom.long(MODE_SELECT_PALETTES + 4 * i))
        colors = [x32_color(rom.word(palette_at + 2 * c)) for c in range(128)] + [(0, 0, 0)] * 128
        write_palette_png(os.path.join(dest, "Palette.png"), colors)
        entries = [("Option%d" % i, rom.long(MODE_SELECT_MODELS + 4 * i))]
        if MODE_SELECT_EXTRA_MODEL[0] == i:
            entries.append(("Option%dExtra" % i, MODE_SELECT_EXTRA_MODEL[1]))
        for name, address in entries:
            vertices, polygons = read_model(rom, rom.from_sh2(address))
            obj = ObjWriter(CAR_LAYER_ELEVATION * args.scale, PLANE_TOLERANCE * args.scale)
            obj.add_model(name, vertices, polygons, OBJECT_DIVISOR, args.scale, two_sided=True)
            obj.write_file(os.path.join(dest, name + ".obj"), [
                "Virtua Racing Deluxe (32X) - MODE SELECT, opcao %d (SH2 0x%08X)" % (i, address),
                "Gerado por tools/extractor.py. Derivado da ROM: nao distribuir.",
            ])
        models.append("Option%d" % i)
        r = MODE_SELECT_RECORDS + 16 * i
        # posição em unidades de mundo, como a da corrida: x e z / 16, y / 256 (vértices / 1024)
        positions += [rom.sword(r) / 16.0 * args.scale, rom.sword(r + 2) / 256.0 * args.scale,
                      rom.sword(r + 4) / 16.0 * args.scale]
        angles += [rom.sword(r + 6), rom.sword(r + 8)]

    layout = {
        "strip": [0, 0, visible, height, strip_x, strip_y], "stripRows": [0, height, 2 * height],
        "panels": panels, "title": [0, title_v, title_w, title_h, title_x, title_y],
        "frame": [c for s in sides for c in s], "frameAtlas": frame_atlas, "phases": MODE_SELECT_PHASES,
        "backScroll": MODE_SELECT_SCROLL, "models": models, "extraModel": "Option%dExtra" % MODE_SELECT_EXTRA_MODEL[0],
        "modelPositions": positions, "modelAngles": angles, "camera": MODE_SELECT_CAMERA,
        "light": MODE_SELECT_LIGHT,
    }
    with open(os.path.join(folder, "ModeSelect.json"), "w", encoding="utf-8") as f:
        json.dump(layout, f)
    print("MODE SELECT: fundo, atlas de %d x %d e %d modelos -> %s" % (size, size, len(models), folder))


# NAME ENTRY e RESULT. O fundo do Mega
# Drive é o mesmo do MODE SELECT (xadrez de $E1BC, moldura de $E22C em 1, 1, $26 x $1A, paleta $8BB4FC):
# o port usa o UI/ModeSelectBack.png, e a moldura vai no próprio UI/Records.png. O 32X:
# imagens Kosinski descomprimidas na SDRAM e copiadas no framebuffer pelo comando $22 do SH2 ($88E35A), com as 64 cores
# da tela a partir da 176 (bit 15: na frente do Mega Drive; o índice 0 deixa o Mega Drive aparecer).
#  - NAME ENTRY ($88FB98): paleta $8900A8; o laurel ($0F3D80, 216 x 80), CAR/COURSE ($0ECC90, 56 x 32),
#    os nomes do carro e da pista ($890084[FEB1] e $890090[FEA5], 88 x 16), os textos de $0F4620
#    (título, TOTAL, BEST LAP, FASTEST LAP, "Your ranking is", "You've made the fastest lap!"), as
#    colocações ($0EBB40, 20 de 40 x 16), os dígitos ($0EB980, 13 de 12 x 16: 0..9, ', " e -) e as
#    letras grandes ($0F4E40, 58 de 24 x 40: A..Z, a..z, ., !, ?, espaço, BS, END).
#  - RESULT ($8909AE): paleta $891062; o título ($0EC980, 80 x 16), os textos de $0ECE20 (TOTAL, o
#    cabeçalho LAP / TIME de 216 x 16, BEST LAP!) e o resto igual ao da NAME ENTRY. A volta mais rápida
#    é pintada com +8 (comando $2F do SH2, $88E406): os dígitos 176..179 viram 184..187 (vermelho).
# Posição na tela: endereço do framebuffer & $1FFFF; coluna = resto por 512, linha = quociente - 32
# (o bit $20000 dos endereços é só a escolha do modo de cópia do SH2).
RECORDS_FIRST_COLOR = 176
RECORDS_COLORS = 64
RECORDS_NAME_PALETTE = 0x0100A8
RECORDS_RESULT_PALETTE = 0x011062
RECORDS_CAR_NAMES = 0x010084       # 3 longs: Kosinski de 88 x 16
RECORDS_COURSE_NAMES = 0x010090    # 6 longs
RECORDS_CHARS = 0x010974           # os 58 caracteres do cursor (A026): A..Z, a..z, . ! ? espaço, 8 (BS), 3 (END)
RECORDS_CHAR_COUNT = 58
RECORDS_LAUREL = 0x0F3D80
RECORDS_LABELS = 0x0ECC90
RECORDS_NAME_TEXTS = 0x0F4620
RECORDS_RANKS = 0x0EBB40
RECORDS_RANK_COUNT = 20
RECORDS_DIGITS = 0x0EB980
RECORDS_DIGIT_COUNT = 13
RECORDS_LETTERS = 0x0F4E40
RECORDS_LETTER_COUNT = 58
RECORDS_RESULT_TITLE = 0x0EC980
RECORDS_RESULT_TEXTS = 0x0ECE20
RECORDS_BEST_ADD = 8
RECORDS_ATLAS = 512
# (nome, Kosinski, deslocamento, largura, altura, paleta, endereço no framebuffer)
RECORDS_PIECES = (
    ("nameTitle", RECORDS_NAME_TEXTS, 0x0000, 128, 16, RECORDS_NAME_PALETTE, 0x24004C60),
    ("nameLabels", RECORDS_LABELS, 0, 56, 32, RECORDS_NAME_PALETTE, 0x24008060),
    ("nameTotal", RECORDS_NAME_TEXTS, 0x0800, 56, 16, RECORDS_NAME_PALETTE, 0x2400C060),
    ("nameBestLap", RECORDS_NAME_TEXTS, 0x0B80, 72, 16, RECORDS_NAME_PALETTE, 0x2400E050),
    ("nameFastestLap", RECORDS_NAME_TEXTS, 0x1000, 104, 16, RECORDS_NAME_PALETTE, 0x2400E038),
    ("nameRanking", RECORDS_NAME_TEXTS, 0x1680, 168, 16, RECORDS_NAME_PALETTE, 0x24011050),
    ("nameFastestMade", RECORDS_NAME_TEXTS, 0x2100, 128, 32, RECORDS_NAME_PALETTE, 0x2400E030),
    ("laurel", RECORDS_LAUREL, 0, 216, 80, RECORDS_NAME_PALETTE, 0x24014034),
    ("resultTitle", RECORDS_RESULT_TITLE, 0, 80, 16, RECORDS_RESULT_PALETTE, 0x04004C78),
    ("resultLabels", RECORDS_LABELS, 0, 56, 32, RECORDS_RESULT_PALETTE, 0x04008048),
    ("resultTotal", RECORDS_RESULT_TEXTS, 0x0000, 56, 16, RECORDS_RESULT_PALETTE, 0x0400C048),
    ("resultHeader", RECORDS_RESULT_TEXTS, 0x0380, 216, 16, RECORDS_RESULT_PALETTE, 0x0400E038),
    ("resultBestLap", RECORDS_RESULT_TEXTS, 0x1100, 80, 16, RECORDS_RESULT_PALETTE, 0x04010038 + 0x88),
    ("resultReplay", RECORDS_RESULT_TEXTS, 0x1600, 128, 16, RECORDS_RESULT_PALETTE, 0x0401B030),
)
# INSTANT REPLAY ? YES NO ($8912A4, só com as 5 voltas feitas, A042 = 0): o YES ($1E00 dos textos) usa as
# cores 240..243 e o NO ($1F80) as 244..247, que $8919B8 escreve a cada quadro: $891A70 (azul) nas 8 e,
# nas 4 do cursor (A019), cada componente de $891A80 + A01A (0..31, de 2 em 2, ida e volta). Cada um sai
# em 16 níveis, A01A = 0, 2, ..., 30 (o 0 é o azul de $891A70).
RECORDS_YES = 0x1E00
RECORDS_NO = 0x1F80
RECORDS_PULSE = 0x011A80
RECORDS_PULSE_LEVELS = 16      # A01A / 2 (os ímpares da volta caem no par de baixo; o atlas não comporta 32)
# Onde vão os números e as letras (endereços do framebuffer; ver $890128 e $891122).
RECORDS_SPOTS = {
    "nameCar": 0x240080A0, "nameCourse": 0x2400A0A0, "nameTotalTime": 0x2402C0A0,
    "nameBestTime": 0x2402E0A0, "nameRank": 0x240310CC, "nameFastestTime": 0x2402F0C0,
    "nameLetters": 0x24034060, "resultCar": 0x04008090, "resultCourse": 0x0400A090,
    "resultTotalTime": 0x0402C090, "resultBoard": 0x04010038,
    "resultYes": 0x0401B0D0, "resultNo": 0x0401B100,
}
RECORDS_LETTER_STEP = 0x30          # $890796: as 3 letras em x, x + 48, x + 96
RECORDS_DIGIT_STEP = 8              # $890606: um caractere a cada 8 pixels
RECORDS_BOARD_TIME = 0x30           # $890DC0: o tempo da volta em x 48 da linha; a linha tem 16 de altura
RECORDS_BOARD_ROWS = 5              # 216 x 80: as 5 primeiras linhas do quadro


def records_position(address):
    offset = address & 0x1FFFF
    return [offset % FRAMEBUFFER_LINE, offset // FRAMEBUFFER_LINE - FIRST_SCREEN_LINE]


def extract_records(rom, args):
    """Grava UI/Records.png (atlas de 512 x 512 com alpha: as imagens do 32X da NAME ENTRY e do RESULT,
    cada uma com a paleta da tela dela) e UI/Records.json (onde cada imagem está no atlas e na tela)."""
    data = rom.data
    folder = os.path.join(args.output, "UI")
    os.makedirs(folder, exist_ok=True)
    colors = {pal: [x32_color(rom.word(pal + 2 * i)) for i in range(RECORDS_COLORS)]
              for pal in (RECORDS_NAME_PALETTE, RECORDS_RESULT_PALETTE)}
    blobs = {}

    def blob(address):
        if address not in blobs:
            blobs[address] = kosinski(data, address)
        return blobs[address]

    def rows_of(b, offset, width, height, add=0):
        return [[v + add if v else 0 for v in b[offset + y * width:offset + (y + 1) * width]] for y in range(height)]

    # As imagens: (nome, linhas de índices, paleta); as séries (letras, dígitos...) viram uma imagem por item.
    images = [(name, rows_of(blob(address), offset, width, height), pal)
              for name, address, offset, width, height, pal, fb in RECORDS_PIECES]

    def series(name, address, count, width, height, pal, add=0):
        for i in range(count):
            images.append(("%s%d" % (name, i), rows_of(blob(address), i * width * height, width, height, add), pal))

    series("letter", RECORDS_LETTERS, RECORDS_LETTER_COUNT, 24, 40, RECORDS_NAME_PALETTE)
    series("digit", RECORDS_DIGITS, RECORDS_DIGIT_COUNT, 12, 16, RECORDS_NAME_PALETTE)
    series("bestDigit", RECORDS_DIGITS, RECORDS_DIGIT_COUNT, 12, 16, RECORDS_RESULT_PALETTE, RECORDS_BEST_ADD)
    series("rank", RECORDS_RANKS, RECORDS_RANK_COUNT, 40, 16, RECORDS_NAME_PALETTE)
    for prefix, table, count in (("car", RECORDS_CAR_NAMES, 3), ("course", RECORDS_COURSE_NAMES, 6)):
        for i in range(count):
            images.append(("%s%d" % (prefix, i), rows_of(kosinski(data, rom.long(table + 4 * i)), 0, 88, 16),
                           RECORDS_NAME_PALETTE))
    # A moldura tracejada do Mega Drive (a do MODE SELECT), já em RGBA (paleta None): no mesmo atlas, a
    # Records não carrega o UI/ModeSelect.png só por ela.
    texts = blob(RECORDS_RESULT_TEXTS)
    pulse = [rom.word(RECORDS_PULSE + 2 * i) for i in range(12)]
    for prefix, offset, first in (("yes", RECORDS_YES, 240), ("no", RECORDS_NO, 244)):
        for level in range(RECORDS_PULSE_LEVELS):
            cols = []
            for k in range(4):
                r, g, b = (min(31, pulse[3 * k + j] + 2 * level) for j in range(3))
                cols.append(x32_color(r | g << 5 | b << 10) + (255,))
            pixels = rows_of(texts, offset, 24, 16)
            images.append(("%s%d" % (prefix, level),
                           [[cols[v - first] if v else (0, 0, 0, 0) for v in row] for row in pixels], None))
    sides, frame_phases = mode_select_frame(rom, *mode_select_vram(rom))
    for k, frame_images in enumerate(frame_phases):
        for s, rows in enumerate(frame_images):
            images.append(("frame%d_%d" % (k, s), rows, None))

    # Skyline (como no extract_select_screen; com a moldura as prateleiras não cabem mais): cada imagem,
    # das mais altas para as mais baixas (as mais largas antes; assim cabe), vai na coluna em que o topo
    # livre é o menor v, com 1 pixel de folga.
    size = RECORDS_ATLAS
    atlas = [bytearray(size * 4) for _ in range(size)]
    rects = {}
    sky = [0] * size
    for name, rows, pal in sorted(images, key=lambda img: (-len(img[1]), -len(img[1][0]))):
        width, height = len(rows[0]), len(rows)
        best = None
        for u in range(0, size - width + 1):
            v = max(sky[u:u + width])
            if best is None or v < best[1]:
                best = (u, v)
        u, v = best
        if v + height > size:
            raise ValueError("Records: o atlas de %d não comporta as imagens" % size)
        for y in range(height):
            for x in range(width):
                c = rows[y][x]
                if pal is None:
                    atlas[v + y][(u + x) * 4:(u + x) * 4 + 4] = bytes(c)
                elif c:
                    atlas[v + y][(u + x) * 4:(u + x) * 4 + 4] = bytes(colors[pal][c - RECORDS_FIRST_COLOR] + (255,))
        rects[name] = [u, v, width, height]
        for x in range(u, min(size, u + width + 1)):
            sky[x] = v + height + 1
    write_png(os.path.join(folder, "Records.png"), size, size, [bytes(r) for r in atlas])

    def flat(prefix, count):
        return [c for i in range(count) for c in rects["%s%d" % (prefix, i)]]

    layout = {name: rects[name] + records_position(fb) for name, a, o, w, h, p, fb in RECORDS_PIECES}
    layout.update({name: records_position(fb) for name, fb in RECORDS_SPOTS.items()})
    layout.update({
        "letters": flat("letter", RECORDS_LETTER_COUNT), "digits": flat("digit", RECORDS_DIGIT_COUNT),
        "bestDigits": flat("bestDigit", RECORDS_DIGIT_COUNT), "ranks": flat("rank", RECORDS_RANK_COUNT),
        "cars": flat("car", 3), "courses": flat("course", 6),
        "yes": flat("yes", RECORDS_PULSE_LEVELS), "no": flat("no", RECORDS_PULSE_LEVELS),
        "chars": list(data[RECORDS_CHARS:RECORDS_CHARS + RECORDS_CHAR_COUNT]),
        "letterStep": RECORDS_LETTER_STEP, "digitStep": RECORDS_DIGIT_STEP,
        "boardTime": RECORDS_BOARD_TIME, "boardRows": RECORDS_BOARD_ROWS,
        "frame": [c for s in sides for c in s], "phases": MODE_SELECT_PHASES,
        "frameAtlas": [c for k in range(MODE_SELECT_PHASES) for s in range(4) for c in rects["frame%d_%d" % (k, s)][:2]],
    })
    with open(os.path.join(folder, "Records.json"), "w", encoding="utf-8") as f:
        json.dump(layout, f)
    print("NAME ENTRY / RESULT: %d imagens num atlas de %d x %d -> %s" % (len(images), size, size, folder))


# OPTIONS ($893054, laço $893312). O fundo
# do Mega Drive é o do MODE SELECT com a paleta $8BB57C (só o xadrez muda: cinza) e a mesma moldura. O
# 32X: imagens Kosinski descomprimidas na SDRAM ($88E316) e copiadas no framebuffer ($88E35A), com as 64
# cores de $893292 a partir da 176. Os 6 itens (A019): LEVEL (A01A = FDA9, 3), B.G.M. (A01C, 26), S.E.
# (A01E, 13), VOICE (A020, 10), CONTROL e EXIT; o nome de cada valor sai das tabelas de ponteiros da
# SDRAM. O cursor pisca (A026, 8 passadas): o rótulo dele com o destaque do SH2 (+16 nos índices do
# retângulo $8934C8, 72 x 16) e o valor dele com as 4 cores de $8934E0 no lugar das suas (item i: as
# cores 188 + 4i .. 191 + 4i, normais em $8934E8); o EXIT só o rótulo.
OPTIONS_MD_PALETTE = 0x8BB57C
OPTIONS_PALETTE = 0x013292
OPTIONS_FIRST_COLOR = 176
OPTIONS_COLORS = 64
OPTIONS_HIGHLIGHT = 16
OPTIONS_VALUE_COLOR = 188           # as 4 cores do valor do item 0; + 4 por item
OPTIONS_VALUE_ON = 0x0134E0         # as 4 cores do valor do cursor
OPTIONS_LABEL_SPOTS = 0x0134C8      # 6 longs: o retângulo do destaque de cada rótulo
OPTIONS_LABEL_SIZE = (72, 16)
OPTIONS_ATLAS = 512
# (nome, Kosinski, base na SDRAM, largura, altura, endereço no framebuffer)
OPTIONS_PIECES = (
    ("title", 0x0EEB30, 0x06018000, 88, 16, 0x04004C74),
    ("labels", 0x0EEDD0, 0x0601AD00, 72, 160, 0x04009038),
    ("control", 0x0EF210, 0x0601DA00, 152, 32, 0x04015088),
)
# (série, Kosinski, base na SDRAM, tabela de ponteiros, quantos, largura, altura, endereço, item, comandos)
OPTIONS_VALUES = (
    ("levels", 0x0EF530, 0x06036100, 0x01ABEE, 3, 64, 16, 0x04009088, 0, None),
    ("bgms", 0x0EF780, 0x0601ED00, 0x01ABFA, 26, 120, 16, 0x0400C088, 1, 0x01AC62),
    ("ses", 0x0F0C00, 0x0602B780, 0x01AC7C, 13, 104, 16, 0x0400F088, 2, 0x01ACB0),
    ("voices", 0x0F1570, 0x06030C00, 0x01ACBE, 10, 136, 16, 0x04012088, 3, 0x01ACE6),
)
OPTIONS_CONTROL_ITEM = 4
OPTIONS_PASS_FRAMES = 2             # o laço: desenho e controle, um quadro cada
OPTIONS_BLINK_PASSES = 8            # A024 = FF2100 ($F), menos 1 por controle lido (2 por passada)
# O volume da música e dos efeitos (opções do port):
# os rótulos MUSIC: e SFX: e a barra de "I" montados com as letras das próprias imagens da ROM. A fonte é itálica e
# proporcional, mas as letras não se tocam: cada uma é um grupo de pixels ligados. (imagem, linha da imagem dos
# rótulos ou índice do valor, índice da letra da esquerda para a direita, quantos grupos a palavra tem)
OPTIONS_LABEL_INK = 220             # as 4 cores das letras dos rótulos (220 o corpo, 221..223 as bordas)
OPTIONS_VOLUME_GLYPHS = {
    "M": ("labels", 24, 4, 8),      # B.G.M.:
    "S": ("labels", 48, 0, 6),      # S.E.:
    "I": ("labels", 72, 2, 7),      # VOICE:
    "C": ("labels", 72, 3, 7),
    "X": ("labels", 144, 1, 4),     # EXIT
    "U": ("ses", 5, 2, 8),          # BOUNDING (cores dos valores, trocadas pelas dos rótulos)
    "F": ("bgms", 0, 0, 10),        # FASTEST LAP
    "bar": ("voices", 0, 1, 9),     # o I de TIME BONUS, nas cores dos valores
}
OPTIONS_COLON = ("labels", 0, 5, 7)  # os dois pontos de LEVEL: (os grupos 5 e 6)
OPTIONS_LETTER_GAP = 2              # pixels entre duas letras na linha em que ficam mais perto (como na ROM)
OPTIONS_COLON_GAP = 4               # do ponto mais à direita da última letra aos dois pontos (LEVEL:)
OPTIONS_BAR_GAP = 3                 # entre dois I da barra
# Sub-telas das OPTIONS (opções do port). Os rótulos e os valores novos montados
# com as letras das imagens da ROM, como o MUSIC: e o SFX: (mais as letras de OPTIONS_VOLUME_GLYPHS). Os números
# (DEPTH OF VIEW, DEPTH LEVEL) usam os dígitos 12 x 16 dos tempos dos menus ($0EB980, NAME ENTRY / CAR SELECT), um a
# cada 8 pixels como lá, porque o texto da ROM não tem o 6, o 7 e o 9; o ponto é o do B.G.M.
OPTIONS_EXTRA_GLYPHS = {
    "L": ("labels", 0, 0, 7),       # LEVEL:
    "E": ("labels", 0, 1, 7),
    "V": ("labels", 0, 2, 7),
    "O": ("labels", 72, 1, 7),      # VOICE:
    "N": ("labels", 96, 2, 9),      # CONTROL:
    "R": ("labels", 96, 4, 9),
    "T": ("labels", 144, 3, 4),     # EXIT
    ".": ("labels", 24, 1, 8),      # B.G.M.:
    "A": ("bgms", 0, 1, 10),        # FASTEST LAP
    "P": ("bgms", 0, 9, 10),
    "D": ("bgms", 1, 0, 13),        # DEMONSTRATION
    "H": ("bgms", 6, 0, 8),         # HIGHLAND
    "G": ("bgms", 6, 2, 8),
    "3": ("bgms", 10, 10, 11),      # TIME EXTEND 3
    "W": ("voices", 7, 1, 3),       # TWO
    "B": ("labels", 24, 0, 8),      # B.G.M.:
    "Y": ("bgms", 4, 2, 9),         # BAY BRIDGE
    "K": ("bgms", 7, 6, 7),         # SAND PARK (o S e o A num grupo só)
}
# (nome no JSON, texto, com os dois pontos): rótulos alinhados como os da ROM (os dois pontos onde estão os do
# LEVEL:; sem eles, a borda direita onde está a do EXIT). Mais largos que os 72 da ROM, crescem para a esquerda.
OPTIONS_EXTRA_LABELS = (
    ("masterLabel", "MASTER", True), ("engineLabel", "ENGINE", True),
    ("depthViewLabel", "DEPTH OF VIEW", True), ("depthLevelLabel", "DEPTH LEVEL", True),
    ("defaultLabel", "DEFAULT", False),
    # Os itens das sub-telas na lista principal, sem os dois pontos (alinhados à esquerda no jogo).
    ("controlSettingsLabel", "CONTROL SETTINGS", False), ("audioSettingsLabel", "AUDIO SETTINGS", False),
    ("videoSettingsLabel", "VIDEO SETTINGS", False),
    # VIDEO SETTINGS do 3DS: o LoD dos oponentes.
    ("carLodLabel", "CAR LOD", True),
    # O céu sem pontilhado (smooth_sky_rows).
    ("smoothSkyLabel", "SMOOTH SKY", True),
    # CONTROL SETTINGS do 3DS: as ações da corrida (esquerda e direita ficam no d-pad e no Circle Pad).
    ("accelLabel", "ACCEL", True), ("brakeLabel", "BRAKE", True), ("shiftUpLabel", "SHIFT UP", True),
    ("shiftDownLabel", "SHIFT DOWN", True), ("viewLabel", "VIEW", True),
)
# Os nomes dos botões do 3DS na fonte 8 x 16 do SH2 (a do ranking da demo, RANKING_FONT, ASCII),
# de " " a "_" (maiúsculas, números e símbolos), recolorida com as 4 cores do valor como os dígitos.
OPTIONS_FONT_FIRST, OPTIONS_FONT_COUNT = 0x20, 0x40
OPTIONS_EXTRA_VALUES = (("valueOff", "OFF"), ("valueOn", "ON"))   # nas cores dos valores, à esquerda
OPTIONS_EXTRA_ITEM = 3              # as cores de valor usadas (as do VOICE, como a barra do volume)
OPTIONS_WORD_GAP = 5                # o espaço entre duas palavras, além do OPTIONS_LETTER_GAP
OPTIONS_NUMBER_DIGITS = 0x0EB980    # 0..9, ', " e - (12 x 16 cada)
OPTIONS_NUMBER_STEP = 8             # $890606: um caractere a cada 8 pixels


def text_glyphs(rows):
    """As letras de uma imagem de texto: os grupos de pixels ligados (8 vizinhos), da esquerda para a direita, cada um
    como {(x, y): cor}."""
    h, w = len(rows), len(rows[0])
    seen = set()
    out = []
    for x0 in range(w):
        for y0 in range(h):
            if not rows[y0][x0] or (x0, y0) in seen:
                continue
            seen.add((x0, y0))
            stack, glyph = [(x0, y0)], {}
            while stack:
                x, y = stack.pop()
                glyph[(x, y)] = rows[y][x]
                for nx in (x - 1, x, x + 1):
                    for ny in (y - 1, y, y + 1):
                        if 0 <= nx < w and 0 <= ny < h and rows[ny][nx] and (nx, ny) not in seen:
                            seen.add((nx, ny))
                            stack.append((nx, ny))
            out.append(glyph)
    return out


def glyph_shift(placed, glyph, gap):
    """Quanto somar ao x da letra para ela ficar à direita do que já foi posto: gap pixels livres na mesma linha e sem
    encostar nas linhas vizinhas."""
    right = {}
    for (x, y) in placed:
        right[y] = max(right.get(y, -1), x)
    shift = None
    for (x, y) in glyph:
        for dy, g in ((0, gap), (-1, 1), (1, 1)):
            if y + dy in right:
                need = right[y + dy] + 1 + g - x
                shift = need if shift is None else max(shift, need)
    if shift is None:
        shift = max(x for x, y in placed) + 1 + gap - min(x for x, y in glyph)
    return shift


def options_volume(labels, value_rows):
    """Os rótulos MUSIC: e SFX: (e com o destaque do cursor, +16 nos índices como o labelOn) e o I da barra (normal e,
    no rgba com o item, nas cores do cursor), com o passo da barra."""
    def source(name, row):
        """As linhas da palavra e a 1ª das 4 cores dela (o EXIT e os valores usam outras; viram as dos rótulos)."""
        rows = labels[row:row + 16] if name == "labels" else value_rows[name][row]
        return rows, min(c for r in rows for c in r if c)

    def pick(name, row, index, count, recolor=True):
        rows, base = source(name, row)
        glyphs = text_glyphs(rows)
        if len(glyphs) != count:
            raise ValueError("OPTIONS: %s %d tem %d letras, esperava %d" % (name, row, len(glyphs), count))
        g = glyphs[index]
        if recolor:
            g = {p: c - base + OPTIONS_LABEL_INK for p, c in g.items()}
        return g

    name, row, index, count = OPTIONS_COLON
    colon = dict(pick(name, row, index, count))
    colon.update(pick(name, row, index + 1, count))
    colon_x = min(x for x, y in colon)
    width = len(labels[0])

    def word(text):
        placed = {}
        for ch in text:
            g = pick(*OPTIONS_VOLUME_GLYPHS[ch])
            dx = glyph_shift(placed, g, OPTIONS_LETTER_GAP) if placed else -min(x for x, y in g)
            placed.update({(x + dx, y): c for (x, y), c in g.items()})
        dx = max(x for x, y in placed) + OPTIONS_COLON_GAP - colon_x
        placed.update({(x + dx, y): c for (x, y), c in colon.items()})
        # alinhado à direita como os outros: os dois pontos onde estão os do LEVEL:
        dx = -dx
        rows = [[0] * width for _ in range(16)]
        for (x, y), c in placed.items():
            rows[y][x + dx] = c
        return rows

    out = []
    for name, text in (("musicLabel", "MUSIC"), ("sfxLabel", "SFX")):
        rows = word(text)
        out.append((name, rows))
        out.append((name + "On", [[c + OPTIONS_HIGHLIGHT if c else 0 for c in r] for r in rows]))
    bar = pick(*OPTIONS_VOLUME_GLYPHS["bar"], recolor=False)
    x0 = min(x for x, y in bar)
    bar = {(x - x0, y): c for (x, y), c in bar.items()}
    step = glyph_shift(bar, bar, OPTIONS_BAR_GAP)
    rows = [[0] * (max(x for x, y in bar) + 1) for _ in range(16)]
    for (x, y), c in bar.items():
        rows[y][x] = c
    out.append(("volumeBar", rows))
    out.append(("volumeBarOn", rows))
    return out, step


def options_extra(data, labels, value_rows):
    """Sub-telas das OPTIONS: os rótulos de OPTIONS_EXTRA_LABELS (normais e com o destaque, +16), os valores de
    OPTIONS_EXTRA_VALUES e os números (dígitos e ponto), nas cores do valor do item OPTIONS_EXTRA_ITEM (a lista dá
    (nome, linhas, item): com item, o rgba põe as cores do cursor). Também a largura de cada rótulo à direita."""
    glyphs = dict(OPTIONS_VOLUME_GLYPHS)
    glyphs.update(OPTIONS_EXTRA_GLYPHS)
    label_ink = OPTIONS_LABEL_INK
    value_ink = OPTIONS_VALUE_COLOR + 4 * OPTIONS_EXTRA_ITEM

    def pick(name, row, index, count, ink):
        rows = labels[row:row + 16] if name == "labels" else value_rows[name][row]
        base = min(c for r in rows for c in r if c)
        found = text_glyphs(rows)
        if len(found) != count:
            raise ValueError("OPTIONS: %s %d tem %d letras, esperava %d %s" % (name, row, len(found), count, [(min(x for x, y in g), max(x for x, y in g)) for g in found]))
        return {p: c - base + ink for p, c in found[index].items()}

    def compose(text, ink):
        placed = {}
        space = 0
        for ch in text:
            if ch == " ":
                space += OPTIONS_WORD_GAP
                continue
            g = pick(*glyphs[ch], ink=ink)
            dx = glyph_shift(placed, g, OPTIONS_LETTER_GAP + space) if placed else -min(x for x, y in g)
            space = 0
            placed.update({(x + dx, y): c for (x, y), c in g.items()})
        return placed

    def to_rows(placed, width, dx):
        rows = [[0] * width for _ in range(16)]
        for (x, y), c in placed.items():
            rows[y][x + dx] = c
        return rows

    name, row, index, count = OPTIONS_COLON
    colon = dict(pick(name, row, index, count, label_ink))
    colon.update(pick(name, row, index + 1, count, label_ink))
    colon_x = min(x for x, y in colon)
    exit_glyphs = text_glyphs(labels[144:160])
    exit_right = max(x for g in exit_glyphs for x, y in g)
    width = len(labels[0])

    out = []
    for key, text, with_colon in OPTIONS_EXTRA_LABELS:
        placed = compose(text, label_ink)
        if with_colon:
            dx = max(x for x, y in placed) + OPTIONS_COLON_GAP - colon_x
            placed.update({(x + dx, y): c for (x, y), c in colon.items()})
            shift = -dx                      # os dois pontos onde estão os do LEVEL:
        else:
            shift = exit_right - max(x for x, y in placed)   # a borda direita onde está a do EXIT
        left = min(x + shift for x, y in placed)
        grow = max(0, -left)                 # mais largo que a imagem da ROM: cresce para a esquerda
        rows = to_rows(placed, width + grow, shift + grow)
        out.append((key, rows, None))
        out.append((key + "On", [[c + OPTIONS_HIGHLIGHT if c else 0 for c in r] for r in rows], None))
    for key, text in OPTIONS_EXTRA_VALUES:
        placed = compose(text, value_ink)
        rows = to_rows(placed, max(x for x, y in placed) + 1, 0)
        out.append((key, rows, None))
        out.append((key + "On", rows, OPTIONS_EXTRA_ITEM))

    # Os dígitos: as cores de cada um trocadas, em ordem, pelas 4 do valor (corpo e bordas).
    b = kosinski(data, OPTIONS_NUMBER_DIGITS)
    cells = [[list(b[i * 192 + y * 12:i * 192 + (y + 1) * 12]) for y in range(16)] for i in range(10)]
    used = sorted({c for cell in cells for r in cell for c in r if c})
    if len(used) > 4:
        raise ValueError("OPTIONS: os dígitos usam %d cores (%s), esperava até 4" % (len(used), used))
    remap = {c: value_ink + i for i, c in enumerate(used)}
    for i, cell in enumerate(cells):
        rows = [[remap[c] if c else 0 for c in r] for r in cell]
        out.append(("number%d" % i, rows, None))
        out.append(("numberOn%d" % i, rows, OPTIONS_EXTRA_ITEM))
    font = [[list(data[RANKING_FONT + code * 128 + y * 8:RANKING_FONT + code * 128 + (y + 1) * 8]) for y in range(16)]
            for code in range(OPTIONS_FONT_FIRST, OPTIONS_FONT_FIRST + OPTIONS_FONT_COUNT)]
    # O contorno (cor 1) é comum; letras (226, 249) e números (26, 30) têm duas cores próprias cada: em cada
    # caractere, as cores dele em ordem viram as do valor em ordem.
    for i, cell in enumerate(font):
        used = sorted({c for r in cell for c in r if c})
        remap = {c: value_ink + min(k, 3) for k, c in enumerate(used)}
        rows = [[remap[c] if c else 0 for c in r] for r in cell]
        out.append(("font%d" % i, rows, None))
        out.append(("fontOn%d" % i, rows, OPTIONS_EXTRA_ITEM))
    point = pick(*glyphs["."], ink=value_ink)
    x0 = min(x for x, y in point)
    rows = to_rows(point, max(x for x, y in point) - x0 + 1, -x0)
    out.append(("numberPoint", rows, None))
    out.append(("numberPointOn", rows, OPTIONS_EXTRA_ITEM))
    return out


def extract_options(rom, args):
    """Grava UI/OptionsBack.png (o xadrez cinza), UI/Options.png (atlas: o título, os rótulos, os nomes dos
    valores e o texto do CONTROL, normais e com o cursor, e as 8 fases da moldura) e UI/Options.json."""
    data = rom.data
    folder = os.path.join(args.output, "UI")
    os.makedirs(folder, exist_ok=True)
    vram, cram = mode_select_vram(rom, OPTIONS_MD_PALETTE)
    write_checker(rom, vram, cram, os.path.join(folder, "OptionsBack.png"))
    colors = [x32_color(rom.word(OPTIONS_PALETTE + 2 * i)) for i in range(OPTIONS_COLORS)]
    on = [x32_color(rom.word(OPTIONS_VALUE_ON + 2 * i)) for i in range(4)]

    def rgba(rows, item=None):
        """Índices -> RGBA; com item, as 4 cores do valor dele trocadas pelas do cursor."""
        out = []
        for row in rows:
            line = []
            for c in row:
                if not c:
                    line.append((0, 0, 0, 0))
                    continue
                k = c - OPTIONS_VALUE_COLOR - 4 * item if item is not None else -1
                line.append((on[k] if 0 <= k < 4 else colors[c - OPTIONS_FIRST_COLOR]) + (255,))
            out.append(line)
        return out

    def rows_of(b, offset, width, height):
        return [list(b[offset + y * width:offset + (y + 1) * width]) for y in range(height)]

    images = []
    pieces = {}
    for name, address, base, width, height, fb in OPTIONS_PIECES:
        pieces[name] = rows_of(kosinski(data, address), 0, width, height)
        images.append((name, rgba(pieces[name])))
    images.append(("controlOn", rgba(pieces["control"], OPTIONS_CONTROL_ITEM)))
    # O destaque de cada rótulo: o retângulo dele, dentro da imagem dos rótulos, com +16 nos índices.
    lx, ly = records_position(OPTIONS_PIECES[1][5])
    label_spots = [records_position(rom.long(OPTIONS_LABEL_SPOTS + 4 * i)) for i in range(6)]
    lw, lh = OPTIONS_LABEL_SIZE
    for i, (x, y) in enumerate(label_spots):
        rows = [[c + OPTIONS_HIGHLIGHT if c else 0 for c in row[x - lx:x - lx + lw]]
                for row in pieces["labels"][y - ly:y - ly + lh]]
        images.append(("labelOn%d" % i, rgba(rows)))
    commands = {}
    value_rows = {}
    for name, address, base, table, count, width, height, fb, item, command_table in OPTIONS_VALUES:
        b = kosinski(data, address)
        value_rows[name] = []
        for i in range(count):
            offset = rom.long(table + 4 * i) - base
            rows = rows_of(b, offset, width, height)
            value_rows[name].append(rows)
            images.append(("%s%d" % (name, i), rgba(rows)))
            images.append(("%sOn%d" % (name, i), rgba(rows, item)))
        if command_table is not None:
            commands[name] = list(data[command_table:command_table + count])
    volume, bar_step = options_volume(pieces["labels"], value_rows)
    for name, rows in volume:
        images.append((name, rgba(rows, OPTIONS_VALUES[3][8] if name == "volumeBarOn" else None)))
    extra = options_extra(data, pieces["labels"], value_rows)
    for name, rows, item in extra:
        images.append((name, rgba(rows, item)))
    sides, frame_phases = mode_select_frame(rom, vram, cram)
    for k, frame_images in enumerate(frame_phases):
        for s, rows in enumerate(frame_images):
            images.append(("frame%d_%d" % (k, s), rows))

    # Skyline, como no extract_records; a altura dobra se não couber em 512.
    size = OPTIONS_ATLAS
    height_used = 0
    atlas = [bytearray(size * 4) for _ in range(2 * size)]
    rects = {}
    sky = [0] * size
    for name, rows in sorted(images, key=lambda img: (-len(img[1]), -len(img[1][0]))):
        width, height = len(rows[0]), len(rows)
        best = None
        for u in range(0, size - width + 1):
            v = max(sky[u:u + width])
            if best is None or v < best[1]:
                best = (u, v)
        u, v = best
        if v + height > 2 * size:
            raise ValueError("Options: o atlas não comporta as imagens")
        for y in range(height):
            for x in range(width):
                atlas[v + y][(u + x) * 4:(u + x) * 4 + 4] = bytes(rows[y][x])
        rects[name] = [u, v, width, height]
        height_used = max(height_used, v + height)
        for x in range(u, min(size, u + width + 1)):
            sky[x] = v + height + 1
    atlas_height = size if height_used <= size else 2 * size
    write_png(os.path.join(folder, "Options.png"), size, atlas_height, [bytes(r) for r in atlas[:atlas_height]])

    def flat(prefix, count):
        return [c for i in range(count) for c in rects["%s%d" % (prefix, i)]]

    layout = {name: rects[name] + records_position(fb) for name, a, b, w, h, fb in OPTIONS_PIECES}
    layout["controlOn"] = rects["controlOn"] + records_position(OPTIONS_PIECES[2][5])
    layout["labelOn"] = flat("labelOn", 6)
    layout["labelSpots"] = [c for spot in label_spots for c in spot]
    for name, address, base, table, count, width, height, fb, item, command_table in OPTIONS_VALUES:
        layout[name] = flat(name, count)
        layout[name + "On"] = flat(name + "On", count)
        layout[name + "Spot"] = records_position(fb)
    for name, rows in volume:
        layout[name] = rects[name]
    for name, rows, item in extra:
        if not name.startswith("number") and not name.startswith("font"):
            layout[name] = rects[name]
    layout["numbers"] = flat("number", 10)
    layout["numbersOn"] = flat("numberOn", 10)
    layout["numberPoint"] = rects["numberPoint"]
    layout["numberPointOn"] = rects["numberPointOn"]
    layout["numberStep"] = OPTIONS_NUMBER_STEP
    layout["font"] = flat("font", OPTIONS_FONT_COUNT)
    layout["fontOn"] = flat("fontOn", OPTIONS_FONT_COUNT)
    layout["fontFirst"] = OPTIONS_FONT_FIRST
    layout.update({
        "volumeBarStep": bar_step,
        "bgmCommands": commands["bgms"], "seCommands": commands["ses"], "voiceCommands": commands["voices"],
        "passFrames": OPTIONS_PASS_FRAMES, "blinkPasses": OPTIONS_BLINK_PASSES,
        "frame": [c for s in sides for c in s], "phases": MODE_SELECT_PHASES,
        "frameAtlas": [c for k in range(MODE_SELECT_PHASES) for s in range(4) for c in rects["frame%d_%d" % (k, s)][:2]],
    })
    with open(os.path.join(folder, "Options.json"), "w", encoding="utf-8") as f:
        json.dump(layout, f)
    print("OPTIONS: %d imagens num atlas de %d x %d -> %s" % (len(images), size, atlas_height, folder))


# RECORDS do MODE SELECT ($891D0A, laço $892056). O fundo do Mega Drive é o do MODE SELECT (xadrez, paleta
# $8BB4FC, a mesma moldura). O 32X: imagens Kosinski descomprimidas na SDRAM ($88E316) e copiadas no
# framebuffer ($88E35A); as cores 1..47 vêm de
# $891F38 e as 144..239 de $891F96. Os painéis do tipo de carro e da pista recebem o destaque do SH2 (comando
# $27, $88E3B4): +16 na escolha da linha ativa (A01A) e -64 na da outra. A lista: 6 linhas do ranking a partir
# de A02C (0..15), cada uma com o nome (fonte de 12 x 16, um caractere a cada 8 pixels, $892618), o tempo
# ($89259C) e o ícone do V.R. MODE ($8926A6); a rolagem anda $400 (2 linhas) por passada, 8 passadas. O
# cabeçalho é desenhado por cima da lista e o comando $2C apaga as linhas 128..151 antes do FASTEST LAP.
RANKINGS_PALETTES = ((0x011F38, 1, 47), (0x011F96, 144, 96))   # (tabela, primeira cor, cores)
RANKINGS_HIGHLIGHT = 16
RANKINGS_DIMMED = -64
RANKINGS_ATLAS = 512
# (nome, Kosinski, deslocamento, largura, altura, endereço no framebuffer)
RANKINGS_PIECES = (
    ("title", 0x0EDF70, 0x0000, 88, 16, 0x04004C74),
    ("fastestLabel", 0x0EDF70, 0x0580, 56, 16, 0x04035018),
    ("carRow", 0x0EDF70, 0x0900, 288, 16, 0x04019010),
    ("courseRow", 0x0EDF70, 0x1B00, 288, 16, 0x0401C010),
    ("header", 0x0EE770, 0x0000, 272, 16, 0x04008020),
    ("help", 0x0EEA40, 0x0000, 136, 8, 0x040378A2),
)
# (série, Kosinski, quantos, largura, altura)
RANKINGS_SERIES = (
    ("ranks", 0x0EBB40, 20, 40, 16),
    ("digits", 0x0EB980, 13, 12, 16),
    ("icons", 0x0EC6F0, 4, 56, 16),
    ("font", 0x0EC150, 55, 12, 16),     # A..Z, a..z, . (52), ! (53) e o ? (54) dos outros
)
RANKINGS_CAR_PANELS = 0x0121FA      # 3 longs: o retângulo do destaque (largura $60 no primeiro, $61 nos outros)
RANKINGS_COURSE_PANELS = 0x012206   # 5 x (long endereço, word largura)
RANKINGS_ROWS = (0x0402A020, 0x0402A060)   # A034 (a colocação) e A030 (o nome) da primeira linha
RANKINGS_FASTEST = 0x04035060
RANKINGS_ROW_LINES = 16
RANKINGS_SHOWN = 6                  # $892534: 6 linhas desenhadas
RANKINGS_CLIP = 128                 # o comando $2C apaga a partir desta linha
RANKINGS_NAME_STEP = 8
RANKINGS_TIME_X = 40                # do começo do nome: 3 x 8 + 16
RANKINGS_ICON_X = 144               # 40 + 9 x 8 + 32
RANKINGS_SCROLL = (2, 8, 15)        # linhas por passada, passadas por linha, A02C máximo


def extract_rankings(rom, args):
    """Grava UI/Rankings.png (atlas: título, cabeçalho, painéis normais, com destaque e escurecidos,
    colocações, dígitos, ícones do V.R. MODE, a fonte dos nomes, a ajuda e as 8 fases da moldura) e
    UI/Rankings.json (onde cada imagem está no atlas e na tela)."""
    data = rom.data
    folder = os.path.join(args.output, "UI")
    os.makedirs(folder, exist_ok=True)
    colors = {}
    for table, first, count in RANKINGS_PALETTES:
        for i in range(count):
            colors[first + i] = x32_color(rom.word(table + 2 * i))

    def rgba(rows, add=0):
        return [[colors[c + add] + (255,) if c else (0, 0, 0, 0) for c in row] for row in rows]

    def rows_of(b, offset, width, height):
        return [list(b[offset + y * width:offset + (y + 1) * width]) for y in range(height)]

    blobs = {}

    def blob(address):
        if address not in blobs:
            blobs[address] = kosinski(data, address)
        return blobs[address]

    images = []
    pieces = {}
    for name, address, offset, width, height, fb in RANKINGS_PIECES:
        pieces[name] = rows_of(blob(address), offset, width, height)
        images.append((name, rgba(pieces[name])))
    for name, address, count, width, height in RANKINGS_SERIES:
        for i in range(count):
            images.append(("%s%d" % (name, i), rgba(rows_of(blob(address), i * width * height, width, height))))
    # Os painéis: o retângulo de cada um dentro da faixa, com o destaque (+16) e escurecido (-64).
    panels = {}
    for row, table, count in (("carRow", RANKINGS_CAR_PANELS, 3), ("courseRow", RANKINGS_COURSE_PANELS, 5)):
        rx, ry = records_position([p for p in RANKINGS_PIECES if p[0] == row][0][5])
        spots = []
        for i in range(count):
            if row == "carRow":
                address, width = rom.long(table + 4 * i), 0x60 if i == 0 else 0x61
            else:
                address, width = rom.long(table + 6 * i), rom.word(table + 6 * i + 4)
            x, y = records_position(address)
            spots += [x, y]
            cut = [r[x - rx:x - rx + width] for r in pieces[row][y - ry:y - ry + 16]]
            images.append(("%sOn%d" % (row, i), rgba(cut, RANKINGS_HIGHLIGHT)))
            images.append(("%sDim%d" % (row, i), rgba(cut, RANKINGS_DIMMED)))
        panels[row] = spots
    sides, frame_phases = mode_select_frame(rom, *mode_select_vram(rom))
    for k, frame_images in enumerate(frame_phases):
        for s, rows in enumerate(frame_images):
            images.append(("frame%d_%d" % (k, s), rows))

    # Skyline, como no extract_records.
    size = RANKINGS_ATLAS
    atlas = [bytearray(size * 4) for _ in range(size)]
    rects = {}
    sky = [0] * size
    for name, rows in sorted(images, key=lambda img: (-len(img[1]), -len(img[1][0]))):
        width, height = len(rows[0]), len(rows)
        best = None
        for u in range(0, size - width + 1):
            v = max(sky[u:u + width])
            if best is None or v < best[1]:
                best = (u, v)
        u, v = best
        if v + height > size:
            raise ValueError("Rankings: o atlas de %d não comporta as imagens" % size)
        for y in range(height):
            for x in range(width):
                atlas[v + y][(u + x) * 4:(u + x) * 4 + 4] = bytes(rows[y][x])
        rects[name] = [u, v, width, height]
        for x in range(u, min(size, u + width + 1)):
            sky[x] = v + height + 1
    write_png(os.path.join(folder, "Rankings.png"), size, size, [bytes(r) for r in atlas])

    def flat(prefix, count):
        return [c for i in range(count) for c in rects["%s%d" % (prefix, i)]]

    layout = {name: rects[name] + records_position(fb) for name, a, o, w, h, fb in RANKINGS_PIECES}
    for name, address, count, width, height in RANKINGS_SERIES:
        layout[name] = flat(name, count)
    for row, spots in panels.items():
        count = len(spots) // 2
        layout[row + "On"] = flat(row + "On", count)
        layout[row + "Dim"] = flat(row + "Dim", count)
        layout[row + "Spots"] = spots
    rank_x, top = records_position(RANKINGS_ROWS[0])
    name_x, _ = records_position(RANKINGS_ROWS[1])
    layout.update({
        "rankX": rank_x, "nameX": name_x, "rowTop": top, "rowLines": RANKINGS_ROW_LINES,
        "rowsShown": RANKINGS_SHOWN, "clipLine": RANKINGS_CLIP, "fastestRow": records_position(RANKINGS_FASTEST),
        "nameStep": RANKINGS_NAME_STEP, "timeX": RANKINGS_TIME_X, "iconX": RANKINGS_ICON_X,
        "scrollLines": RANKINGS_SCROLL[0], "scrollPasses": RANKINGS_SCROLL[1], "lastTop": RANKINGS_SCROLL[2],
        "frame": [c for s in sides for c in s], "phases": MODE_SELECT_PHASES,
        "frameAtlas": [c for k in range(MODE_SELECT_PHASES) for s in range(4) for c in rects["frame%d_%d" % (k, s)][:2]],
    })
    with open(os.path.join(folder, "Rankings.json"), "w", encoding="utf-8") as f:
        json.dump(layout, f)
    print("RECORDS: %d imagens num atlas de %d x %d -> %s" % (len(images), size, size, folder))


# CAR SELECT + TRANSMISSION ($88E5CE) e COURSE SELECT ($88D48A). O fundo do Mega Drive é o do MODE SELECT
# (xadrez, paleta $8BB4FC); as molduras saem de $88E22C com a linha de paleta d0: a da linha ativa tem
# os tracejados andando ($88E52C, as cores 1..8 da linha), as outras ficam com essas cores em 0 (preto).
# O 32X: imagens Kosinski descomprimidas na SDRAM ($88E316) e copiadas no framebuffer ($88E35A), com as
# 64 cores da tela a partir da 176; o destaque da escolha é o comando $27 do SH2 ($88E3B4), que soma 16
# aos índices do retângulo. Cada modelo tem a paleta dele (128 cores a partir da 0).
SELECT_FIRST_COLOR = 176
SELECT_COLORS = 64
SELECT_HIGHLIGHT = 16
SELECT_DIGIT_COUNT = 13             # 0..9, ', " e - (os mesmos 12 x 16 da NAME ENTRY, $0EB980)
SELECT_ATLAS = 512
SELECT_SCREENS = {
    "CarSelect": {
        "palette": 0x00E88C,
        # (Kosinski, largura, altura, endereço no framebuffer)
        "pieces": {"title": (0x0E90A0, 112, 16, 0x04004C68), "transmissionTitle": (0x0E9240, 136, 16, 0x0401985C)},
        # (Kosinski, largura, altura, endereço, tabela dos retângulos de destaque, quantos)
        "rows": [(0x0E9680, 288, 48, 0x04012010, 0x00EFA4, 3), (0x0E9450, 288, 24, 0x0401B010, 0x00EFB6, 2)],
        "frames": [(1, 1, 0x26, 0x14, 1), (1, 0x16, 0x26, 5, 2)],  # células x, y, largura, altura; linha de paleta
        "digits": None, "times": [],
        "models": [0x222BDAE6, 0x222BEA76, 0x222BF710],    # $88EFC2, $88F040, $88F0BE
        "modelPalettes": (0x00EACE, 3),
        # ($88E7B2: FF2000..FF2010) x, y, z, ângulo X, ângulo Z de cada carro
        "records": [(0, -0x80, 0x3C, 0x80, 0), (0, -0xA0, 0x44, 0xBC, 0), (0, -0x80, 0x3C, 0x80, 0)],
        "folder": "CarSelect", "model": "Car",
    },
    "CourseSelect": {
        "palette": 0x00D7B2,
        "pieces": {"title": (0x0E8C00, 144, 16, 0x24004C58), "bestBar": (0x0E8A00, 288, 24, 0x24014010)},
        "rows": [(0x0E8000, 288, 48, 0x24018010, 0x00DE98, 5)],
        "frames": [(1, 1, 0x26, 0x1A, 1)],
        "digits": 0x0EB980,
        "times": [0x24034850, 0x240348E8],                 # $88DD54 (melhor tempo), $88DD90 (melhor volta)
        "models": None, "modelTable": (0x00DA90, 5),
        "modelPalettes": (0x00DAA8, 5),
        "recordTable": 0x00D832,                           # 5 x (x, y, z, ângulo X, ângulo Z)
        "folder": "CourseSelect", "model": "Course",
    },
    # O COURSE SELECT do Time Attack ($88D4A4 com A024 = 1, desenho $88DECE): a mesma rotina, com a faixa das
    # pistas mais acima ($88DEEE), a caixa de cima menor e uma segunda caixa com a faixa LAPS ($E8E10 no lugar
    # da barra dos tempos) e o título LAPS ($E8FB0 no lugar dos dígitos), sem tempos. Os modelos e os
    # registros são os do COURSE SELECT (só o layout é gravado).
    "TimeAttackCourse": {
        "palette": 0x00D7B2,
        "pieces": {"title": (0x0E8C00, 144, 16, 0x24004C58), "lapsTitle": (0x0E8FB0, 56, 16, 0x2401AC88)},
        # A faixa LAPS não tem tabela: $88E15E calcula o destaque (veja TIME_ATTACK_LAPS_PANELS).
        "rows": [(0x0E8000, 288, 48, 0x24014010, 0x00E19E, 5), (0x0E8E10, 288, 16, 0x2401C010, None, 4)],
        "frames": [(1, 1, 0x26, 0x16, 1), (1, 0x17, 0x26, 4, 2)],
        "digits": None,
        "times": [],
        "models": None, "modelTable": (0x00DA90, 5),
        "modelPalettes": (0x00DAA8, 5),
        "recordTable": 0x00D832,
        "folder": "CourseSelect", "model": "Course", "sharedModels": True,
    },
}

# $88E15E: o destaque da volta n (5, 10, 15, 20) começa em $401C010 + n * $48, com largura $49 na primeira e
# $48 (um pixel antes) nas outras. (endereço, largura) de cada painel.
TIME_ATTACK_LAPS_PANELS = [(0x0401C010 + n * 0x48 - (1 if n else 0), 0x48 if n else 0x49) for n in range(4)]


def select_frame_map(x, y, w, h, line):
    """O anel de $88E22C nas células dadas, com a linha de paleta dada: {(coluna, linha): entrada}."""
    base = line << 13 | 0x100
    cells = {}
    alternate = [0]

    def nxt(tile, flip):
        v = base + tile + alternate[0] + flip
        alternate[0] ^= 1
        return v

    cells[(x, y)] = base + 6
    for i in range(h - 2):
        cells[(x, y + 1 + i)] = nxt(1, 0)
    cells[(x, y + h - 1)] = nxt(7, 0)
    for i in range(w - 2):
        cells[(x + 1 + i, y + h - 1)] = nxt(3, 0)
    flip = 0x1800
    cells[(x + w - 1, y + h - 1)] = nxt(5, flip)
    for i in range(h - 2):
        cells[(x + w - 1, y + h - 2 - i)] = nxt(1, flip)
    cells[(x + w - 1, y)] = nxt(7, flip)
    for i in range(w - 2):
        cells[(x + w - 2 - i, y)] = nxt(3, flip)
    return cells


def extract_select_screens(rom, args):
    for name, spec in SELECT_SCREENS.items():
        extract_select_screen(rom, args, name, spec)


def extract_select_screen(rom, args, name, spec):
    """Grava UI/<name>.png (atlas de 512 x 512 com alpha), UI/<name>.json e os modelos com as paletas
    deles em Models/<pasta>/<Modelo>N (como o MODE SELECT)."""
    data = rom.data
    folder = os.path.join(args.output, "UI")
    os.makedirs(folder, exist_ok=True)
    colors32 = [x32_color(rom.word(spec["palette"] + 2 * i)) for i in range(SELECT_COLORS)]

    def rgba(c):
        return colors32[c - SELECT_FIRST_COLOR] + (255,) if c else (0, 0, 0, 0)

    def picture(address, width, height, add=0, offset=0):
        b = kosinski(data, address)
        return [[(v + add if v else 0) for v in b[offset + y * width:offset + (y + 1) * width]] for y in range(height)]

    # As imagens (nome, linhas de RGBA): peças, faixas normal e com destaque, dígitos, lados das molduras.
    images = []
    for piece, (address, width, height, fb) in spec["pieces"].items():
        images.append((piece, [[rgba(c) for c in row] for row in picture(address, width, height)]))
    for r, (address, width, height, fb, table, count) in enumerate(spec["rows"]):
        images.append(("row%d" % r, [[rgba(c) for c in row] for row in picture(address, width, height)]))
        images.append(("row%dHighlight" % r,
                       [[rgba(c) for c in row] for row in picture(address, width, height, SELECT_HIGHLIGHT)]))
    if spec["digits"]:
        for i in range(SELECT_DIGIT_COUNT):
            images.append(("digit%d" % i, [[rgba(c) for c in row]
                                           for row in picture(spec["digits"], 12, 16, 0, i * 12 * 16)]))

    vram = bytearray(0x10000)
    for index, dest in MODE_SELECT_NEMESIS:
        tiles = nemesis(data, from_68000_banks(rom.long(SKY_COMMON_TILES[0] + (index - 1) * 8 + 4)))
        vram[dest:dest + len(tiles)] = tiles
    palette_at = rom.from_68000(MODE_SELECT_MD_PALETTE)
    cram = [rom.word(palette_at + 2 * i) for i in range(64)]
    dash = [rom.word(MODE_SELECT_DASH_COLORS + 2 * i) for i in range(2 * MODE_SELECT_PHASES)]
    frames = []
    for f, (fx, fy, fw, fh, line) in enumerate(spec["frames"]):
        cells = select_frame_map(fx, fy, fw, fh, line)
        sides = [(fx * 8, fy * 8, fw * 8, 8), (fx * 8, (fy + fh - 1) * 8, fw * 8, 8),
                 (fx * 8, (fy + 1) * 8, 8, (fh - 2) * 8), ((fx + fw - 1) * 8, (fy + 1) * 8, 8, (fh - 2) * 8)]
        frames.append(sides)
        first = line * 16 + 1
        for k in range(MODE_SELECT_PHASES + 1):  # a última fase: a moldura parada, tracejado preto
            colors = list(cram)
            colors[first:first + 8] = dash[k:k + 8] if k < MODE_SELECT_PHASES else [0] * 8
            for s, (sx, sy, sw, sh) in enumerate(sides):
                rows = []
                for y in range(sh):
                    row = []
                    for x in range(sw):
                        px, py = sx + x, sy + y
                        p, n = md_tile_pixel(vram, cells[(px // 8, py // 8)], px % 8, py % 8)
                        row.append(md_color(colors[p * 16 + n]) + (255,) if n else (0, 0, 0, 0))
                    rows.append(row)
                images.append(("frame%dPhase%dSide%d" % (f, k, s), rows))

    # Skyline: cada imagem (das mais largas para as mais estreitas) vai na coluna em que o topo livre
    # fica mais alto na tela (menor v), com 1 pixel de folga.
    size = SELECT_ATLAS
    atlas = [bytearray(size * 4) for _ in range(size)]
    rects = {}
    sky = [0] * size
    for key, rows in sorted(images, key=lambda img: (-len(img[1][0]), -len(img[1]))):
        width, height = len(rows[0]), len(rows)
        best = None
        for u in range(0, size - width + 1):
            v = max(sky[u:u + width])
            if best is None or v < best[1]:
                best = (u, v)
        u, v = best
        if v + height > size:
            raise ValueError("%s: o atlas de %d não comporta as imagens" % (name, size))
        for y in range(height):
            for x in range(width):
                atlas[v + y][(u + x) * 4:(u + x) * 4 + 4] = bytes(rows[y][x])
        rects[key] = [u, v, width, height]
        for x in range(u, min(size, u + width + 1)):
            sky[x] = v + height + 1
    write_png(os.path.join(folder, name + ".png"), size, size, [bytes(r) for r in atlas])

    layout = {"phases": MODE_SELECT_PHASES, "frames": [], "frameAtlas": [], "pieces": [], "pieceNames": [],
              "rows": [], "panels": [], "digits": [], "timeSpots": [], "timeStep": RECORDS_DIGIT_STEP}
    for f, sides in enumerate(frames):
        layout["frames"] += [c for s in sides for c in s]
        for k in range(MODE_SELECT_PHASES + 1):
            for s in range(4):
                layout["frameAtlas"] += rects["frame%dPhase%dSide%d" % (f, k, s)][:2]
    for piece, (address, width, height, fb) in spec["pieces"].items():
        layout["pieces"] += rects[piece] + records_position(fb)
        layout["pieceNames"].append(piece)
    for r, (address, width, height, fb, table, count) in enumerate(spec["rows"]):
        x, y = records_position(fb)
        layout["rows"] += rects["row%d" % r][:2] + rects["row%dHighlight" % r][:2] + [x, y, width, height]
        for i in range(count):
            if table is None:
                address, panel_width = TIME_ATTACK_LAPS_PANELS[i]
            else:
                address, panel_width = rom.long(table + 6 * i), rom.word(table + 6 * i + 4)
            px, py = records_position(address)
            layout["panels"] += [r, px, panel_width]
    if spec["digits"]:
        layout["digits"] = [c for i in range(SELECT_DIGIT_COUNT) for c in rects["digit%d" % i]]
    for fb in spec["times"]:
        layout["timeSpots"] += records_position(fb)

    # Os modelos: um por pasta (o material da pasta liga a Palette.png dela).
    models, positions, angles = [], [], []
    if spec["models"]:
        addresses = spec["models"]
    else:
        table, count = spec["modelTable"]
        addresses = [rom.long(table + 4 * i) for i in range(count)]
    records = spec.get("records") or [tuple(rom.sword(spec["recordTable"] + 10 * i + 2 * k) for k in range(5))
                                      for i in range(len(addresses))]
    pal_table, pal_count = spec["modelPalettes"]
    for i, address in enumerate(addresses):
        model = "%s%d" % (spec["model"], i)
        models.append(model)
        x, y, z, ax, az = records[i]
        positions += [x / 16.0 * args.scale, y / 256.0 * args.scale, z / 16.0 * args.scale]
        angles += [ax, az]
        if spec.get("sharedModels"):
            continue
        dest = os.path.join(args.output, "Models", spec["folder"], model)
        os.makedirs(dest, exist_ok=True)
        pal_at = rom.from_68000(rom.long(pal_table + 4 * i))
        write_palette_png(os.path.join(dest, "Palette.png"),
                          [x32_color(rom.word(pal_at + 2 * c)) for c in range(128)] + [(0, 0, 0)] * 128)
        vertices, polygons = read_model(rom, rom.from_sh2(address))
        obj = ObjWriter(CAR_LAYER_ELEVATION * args.scale, PLANE_TOLERANCE * args.scale)
        obj.add_model(model, vertices, polygons, OBJECT_DIVISOR, args.scale, two_sided=True)
        obj.write_file(os.path.join(dest, model + ".obj"), [
            "Virtua Racing Deluxe (32X) - %s, modelo %d (SH2 0x%08X)" % (name, i, address),
            "Gerado por tools/extractor.py. Derivado da ROM: nao distribuir.",
        ])
    layout.update({"models": models, "modelPositions": positions, "modelAngles": angles,
                   "camera": MODE_SELECT_CAMERA, "light": MODE_SELECT_LIGHT})
    with open(os.path.join(folder, name + ".json"), "w", encoding="utf-8") as f:
        json.dump(layout, f)
    print("%s: %d imagens num atlas de %d x %d e %d modelos -> %s" % (name, len(images), size, size,
                                                                    len(models), folder))


def extract_title(rom, args):
    """Grava UI/TitleLogo.png (o logo de 320 x 192 como aparece na tela) e UI/TitleBigLogo.png (o "V.R."
    grande), cada um numa textura de 512 x 256, no canto de cima à esquerda."""
    colors = read_palette(rom, 0, None)
    top = read_sh2_rows(rom, TITLE_LOGO_TOP)
    bottom = read_sh2_rows(rom, TITLE_LOGO_BOTTOM)
    logo = [top[TITLE_LOGO_HALF - 1 - y][::-1] for y in range(TITLE_LOGO_HALF)]
    logo += [bottom[y][::-1] for y in range(TITLE_LOGO_HALF)]
    big = [row[::-1] for row in read_sh2_rows(rom, TITLE_BIG_LOGO)]
    folder = os.path.join(args.output, "UI")
    os.makedirs(folder, exist_ok=True)
    for name, picture in (("TitleLogo.png", logo), ("TitleBigLogo.png", big)):
        write_title_texture(os.path.join(folder, name), picture, colors)
    back = [b"".join(bytes(colors[c]) + b"\xff" for c in row[:TITLE_BACK_WIDTH]) for row in logo]
    # o resto da textura continua o xadrez (período 16 linhas): o de baixo para baixo e, nas 16 últimas
    # linhas, o de cima (a linha -1 com Repeat é a 255), para o fundo passar das bordas do logo
    while len(back) < TITLE_TEXTURE_SIZE[1] - 16:
        back.append(back[len(back) - 16])
    back += back[:16]
    write_png(os.path.join(folder, "TitleBack.png"), TITLE_BACK_WIDTH, TITLE_TEXTURE_SIZE[1], back)
    extract_demo_overlay(rom, folder, colors)
    extract_race_hud(rom, folder, colors)
    extract_mode_select(rom, args)
    extract_records(rom, args)
    extract_options(rom, args)
    extract_rankings(rom, args)
    extract_select_screens(rom, args)
    if args.rom_jp:
        with open(args.rom_jp, "rb") as f:
            data = f.read()
        if hashlib.md5(data).hexdigest() != ROM_JP_MD5 and not args.force:
            print("ROM japonesa inesperada (MD5 %s): logo SEGA da americana." % hashlib.md5(data).hexdigest())
            extract_sega_logo(rom, folder, *SEGA_LOGO_USA)
        else:
            extract_sega_logo(Rom(data), folder)
    else:
        print("sem a ROM japonesa: logo SEGA da americana")
        extract_sega_logo(rom, folder, *SEGA_LOGO_USA)
    print("logo: %d x %d -> %s" % (TITLE_LOGO_WIDTH, 2 * TITLE_LOGO_HALF, folder))


def write_title_texture(file_path, picture, colors):
    width, height = TITLE_TEXTURE_SIZE
    black = bytes((0, 0, 0, 255))
    lines = []
    for y, row in enumerate(picture):
        if len(row) != TITLE_LOGO_WIDTH:
            raise ValueError("%s: linha %d com %d pixels" % (file_path, y, len(row)))
        line = b"".join(bytes(colors[c]) + b"\xff" for c in row)
        lines.append(line + black * (width - TITLE_LOGO_WIDTH))
    lines += [black * width] * (height - len(lines))
    write_png(file_path, width, height, lines)


# Montagem do carro do jogador ($C974 -> $C980 -> $C9A2 x 3 -> $C9AE): o registro
# do carro é copiado para o buffer de cena como registros de $14 bytes (+0 flag, +2/+4/+6 posição,
# +8/+A/+C ângulos, +$10 modelo): corpo (+00 do registro), três peças nas posições da tabela
# apontada por +$24 (x, y, z em 1/256 de unidade de mundo, relativas ao corpo) e a sombra (+10) na
# origem do corpo. Por quadro, $3010 só gira as peças: X = fBC (rodas), Y = f90 (esterço, as duas
# primeiras).
CAR_ASSEMBLY = [(0x04, "FrontWheel1", True), (0x08, "FrontWheel2", True), (0x0C, "RearAxle", False)]


def car_assembly(rom, type_index, scale):
    record = rom.from_68000(rom.long(CAR_RECORDS_TABLE + 4 * type_index))
    address = rom.long(record + 0x24)
    table = from_68000_banks(address)
    names = dict(CAR_RECORD_FIELDS)
    pieces = [{"role": "Body", "model": names[0x00], "x": 0.0, "y": 0.0, "z": 0.0, "steers": False}]
    for i, (field_offset, role, steers) in enumerate(CAR_ASSEMBLY):
        x, y, z = (rom.sword(table + 6 * i + 2 * k) for k in range(3))
        pieces.append({"role": role, "model": names[field_offset], "x": x / 256.0 * scale,
                      "y": y / 256.0 * scale, "z": z / 256.0 * scale, "steers": steers})
    pieces.append({"role": "Shadow", "model": names[0x10], "x": 0.0, "y": 0.0, "z": 0.0, "steers": False})
    # Rodas dos oponentes ($CC06): o registro do carro é copiado para a RAM em $C710, e
    # +$2C ($C73C) aponta para 2 x (x, y, z), as posições das rodas 1 e 2 (Opponent_Wheel1/2), relativas
    # ao corpo, iguais para os 15 oponentes; só aparecem no detalhe "perto" ($36DE).
    wheels_table = from_68000_banks(rom.long(record + 0x2C))
    opponent_wheels = []
    for i, name in enumerate(("Opponent_Wheel1", "Opponent_Wheel2")):
        x, y, z = (rom.sword(wheels_table + 6 * i + 2 * k) for k in range(3))
        opponent_wheels.append({"model": name, "x": x / 256.0 * scale, "y": y / 256.0 * scale,
                                "z": z / 256.0 * scale})
    return {"table": "0x%06X" % address,
            "parts": pieces,
            "cockpit": car_cockpit(rom, record, scale),
            "opponentWheels": opponent_wheels}


# Cockpit (vista 0) ($B8DC..$B95C, desenho em hle.c cockpit_matrices): o corpo é
# o modelo +$14 do registro (+$40 com f8A != 0); se +$18 existe (só o Formula), as rodas +$18 e +$1C
# nas posições da tabela +$28; se +$30 existe, o volante (+$20) na posição da tabela +$30. Posições
# em 1/256 de unidade de mundo, relativas ao corpo.
def car_cockpit(rom, record, scale):
    names = dict(CAR_RECORD_FIELDS)

    def position(table, i):
        x, y, z = (rom.sword(table + 6 * i + 2 * k) for k in range(3))
        return {"x": x / 256.0 * scale, "y": y / 256.0 * scale, "z": z / 256.0 * scale}

    cockpit = {"body": names[0x14], "bodyVariant": names[0x40], "wheels": [], "steeringWheel": None}
    if rom.long(record + 0x18) != 0:
        table = from_68000_banks(rom.long(record + 0x28))
        for i, field in enumerate((0x18, 0x1C)):
            wheel = position(table, i)
            wheel["model"] = names[field]
            cockpit["wheels"].append(wheel)
    if rom.long(record + 0x30) != 0:
        steering_wheel = position(from_68000_banks(rom.long(record + 0x30)), 0)
        steering_wheel["model"] = names[0x20]
        cockpit["steeringWheel"] = steering_wheel
    return cockpit


def extract_models(rom, args, md5):
    base = os.path.join(args.output, "Models")
    by_folder = {}
    for folder, name, off, partial in model_catalog(rom):
        by_folder.setdefault((folder, partial), []).append((name, off))
    total = 0
    for (folder, partial), entries in sorted(by_folder.items()):
        dest = os.path.join(base, *folder.split("/"))
        os.makedirs(dest, exist_ok=True)
        colors = read_palette(rom, args.palette if args.palette is not None else 0, partial)
        write_palette_png(os.path.join(dest, "Palette.png"), colors)
        record = []
        models = []
        assembly = None
        cockpit_models = set()
        if folder.startswith("Cars/"):
            assembly = car_assembly(rom, CAR_NAMES.index(folder.split("/")[1]), args.scale)
            c = assembly["cockpit"]
            cockpit_models.update([c["body"], c["bodyVariant"]] + [r["model"] for r in c["wheels"]])
            if c["steeringWheel"]:
                cockpit_models.add(c["steeringWheel"]["model"])
        # Dupla face (Polygon.two_sided) em todos os modelos avulsos, menos o mapa do HUD, que só é
        # visto de cima. A pista também fica sem: o chão nunca é visto por baixo, e a face a mais
        # custaria ~3400 triângulos em Big Forest.
        two_sided = folder != "HUD"
        for name, off in entries:
            vertices, polygons = read_model(rom, off)
            if folder == "Effects" and name.split("_")[0] in PARTICLE_SEQUENCES:
                vertices, polygons = enlarge_particles(vertices, polygons, PARTICLE_ENLARGE)
            dropped = 0
            if folder in FRONT_WING_FOLDERS and name in FRONT_WING_MODELS:
                vertices, dropped = drop_front_wing(vertices, polygons)
            if name in cockpit_models:
                obj = ObjWriter(COCKPIT_LAYER_ELEVATION * args.scale, COCKPIT_TOLERANCE * args.scale)
                pos = [to_obj(v, OBJECT_DIVISOR, args.scale) for v in vertices]
                layers = compute_track_layers([[pos[i] for i in p.indices] for p in polygons],
                                              COCKPIT_TOLERANCE * args.scale, step=0.5 * args.scale)
                obj.add_model(name, vertices, polygons, OBJECT_DIVISOR, args.scale, layers, two_sided)
            else:
                elevation = CAR_LAYER_ELEVATION if folder.startswith("Cars/") else args.elevation
                obj = ObjWriter(elevation * args.scale, PLANE_TOLERANCE * args.scale)
                obj.add_model(name, vertices, polygons, OBJECT_DIVISOR, args.scale, two_sided=two_sided)
            obj.write_file(os.path.join(dest, name + ".obj"), [
                "Virtua Racing Deluxe (32X) - modelo %s (ROM 0x%06X)" % (name, off),
                "Gerado por tools/extractor.py. Derivado da ROM: nao distribuir.",
            ])
            models.append((vertices, polygons))
            record.append({"name": name, "rom": "0x%06X" % off, "vertices": len(vertices),
                             "polygons": len(polygons),
                             "with_normal": sum(1 for p in polygons if p.normal is not None),
                             "transparent": sum(1 for p in polygons if p.dither),
                             "raised": obj.raised, "back_faces": obj.back_faces,
                             "wing_dropped": dropped})
            total += 1
        output = {"folder": folder, "partial_palette": partial, "scale": args.scale,
                 "rom_md5": md5, "models": record}
        if assembly is not None:
            output["assembly"] = assembly
        if folder == "PitCrew":
            output["sequences"] = pit_crew_sequences(rom, entries)
        if folder == "Effects":
            output.update(effect_data(rom))
        if folder == "Scenery":
            output.update(scenery_data(rom))
        with open(os.path.join(dest, "Models.json"), "w", encoding="utf-8") as f:
            json.dump(output, f, indent=1, ensure_ascii=False)
        if args.preview:
            previews = os.path.join(args.output, "Previews")
            os.makedirs(previews, exist_ok=True)
            write_sheet(os.path.join(previews, "Models_%s.png" % folder.replace("/", "_")), models, colors)
        print("%s: %d modelos" % (folder, len(entries)))
    print("modelos: %d -> %s" % (total, base))


def pit_crew_sequences(rom, entries):
    """A animação da equipe de box (lida em $3CC4): para cada um dos 4 mecânicos
    ($895B7E), 28 quadros de 4 modelos (o mecânico, o pneu velho, a roda e o pneu novo; vazio = None).
    Os modelos já vêm na pose e no lugar: o jogo os desenha todos na posição do mecânico."""
    names = dict((off, name) for name, off in entries)
    crews = []
    for c in range(4):
        base = rom.from_sh2(rom.long(PIT_SEQUENCES + 4 * c))
        frames = []
        for f in range(PIT_FRAMES):
            slots = []
            for k in range(4):
                v = rom.long(base + 16 * f + 4 * k)
                if v == 0:
                    slots.append(None)
                    continue
                off = rom.from_sh2(v)
                if off not in names:
                    raise ValueError("modelo da equipe fora do catálogo: 0x%06X" % off)
                slots.append(names[off])
            frames.append(slots)
        crews.append(frames)
    return crews


# ---- Programa ----

#As pastas e a busca das ROMs pelo MD5 são as do port (tools/vrpaths.py).
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   #com python -I a pasta do script não entra no caminho
import vrpaths  # noqa: E402


def default_output_folder():
    return vrpaths.EXTRACTED


def default_jp_rom():
    return vrpaths.find_rom(ROM_JP_MD5)


def extract_track(rom, args, md5):
    """Uma pista (args.track): OBJ, colisão, trechos, céu, paleta e o JSON."""
    if not 0 <= args.track < len(GRIDS):
        print("--track deve ser de 0 a %d" % (len(GRIDS) - 1))
        return 1
    if args.palette is None:
        args.palette = args.track  #conferido em Big Forest: paleta 0 = lago azul, paleta 1 = lago vermelho
    name = TRACK_NAMES[args.track]
    folder = os.path.join(args.output, "Tracks", name)
    os.makedirs(folder, exist_ok=True)

    # Pista: um grupo por célula, já na posição de mundo (os vértices da pista são de mundo).
    grid = GRIDS[args.track]
    obj = ObjWriter(args.elevation * args.scale, PLANE_TOLERANCE * args.scale)
    obj.wall_elevation = WALL_LAYER_ELEVATION * args.scale
    models = []
    cells = []
    read_count = []
    jp_cells = TRACK_CELLS_FROM_JP.get(args.track, ())
    jp_rom = load_jp_rom(args) if jp_cells else None
    if jp_cells and jp_rom is None:
        print("%s: sem a ROM japonesa, as células %s saem da americana" % (TRACK_NAMES[args.track], jp_cells))
    for line in range(GRID_SIDE):
        for column in range(GRID_SIDE):
            address = rom.long(grid + 4 * (GRID_SIDE * line + column))
            if address == EMPTY_CELL:
                continue
            cell_rom = jp_rom if jp_rom is not None and (line, column) in jp_cells else rom
            address = cell_rom.long(grid + 4 * (GRID_SIDE * line + column))
            vertices, polygons = read_model(cell_rom, cell_rom.from_sh2(address))
            read_count.append((line, column, address, vertices, polygons))
    all_items = []
    for _, _, _, vertices, polygons in read_count:
        pos = [to_obj(v, TRACK_DIVISOR, args.scale) for v in vertices]
        all_items.extend([pos[i] for i in pol.indices] for pol in polygons)
    # Face de trás só onde dá para ver o polígono por baixo (as vigas da ponte) ou pelos dois lados
    # (a decoração): track_back_faces.
    view_points = track_view_points(rom, args.track, args.scale, DECORATION_MARGIN * args.scale)
    track_back = track_back_faces(
        [(pts, pol) for pts, pol in zip(all_items, (pol for _, _, _, _, ps in read_count for pol in ps))],
        TRACK_WATER_COLORS.get(args.track, ()), BACK_FACE_GAP * args.scale,
        view_points, DECORATION_VIEW_DISTANCE * args.scale,
        ELEVATED_VIEW_DISTANCE * args.scale, ELEVATED_HEIGHT * args.scale, ELEVATED_LOW_HEIGHT * args.scale,
        ELEVATED_CAMERA_HEIGHT * args.scale, ELEVATED_MARGIN * args.scale)
    # Camadas da pista inteira (o menor por cima, entre células também): ver compute_track_layers.
    # Com kinds, a mesma cor fica no mesmo plano, e a elevação é medida na superfície real do de baixo; em parede,
    # a folga é WALL_LAYER_ELEVATION.
    track_kinds = [(pol.color, pol.normal is None, pol.dither)
                   for _, _, _, _, ps in read_count for pol in ps]
    track_layers, track_lifts = compute_track_layers(
        all_items, TRACK_TOLERANCE * args.scale, modes=track_back, wall_tolerance=WALL_TOLERANCE * args.scale,
        kinds=track_kinds, elevation=args.elevation * args.scale, wall_elevation=WALL_LAYER_ELEVATION * args.scale)
    back_count = sum(1 for m in track_back if m == BACK_FACE)
    flip_count = sum(1 for m in track_back if m == FLIP_FACE)
    start = 0
    for line, column, address, vertices, polygons in read_count:
        layers = track_layers[start:start + len(polygons)]
        lifts = track_lifts[start:start + len(polygons)]
        back = track_back[start:start + len(polygons)]
        start += len(polygons)
        # Um grupo do OBJ por bloco de células: cada grupo é um draw call, e as 211
        # células de Big Forest uma a uma passariam da meta de < 100 por quadro no 3DS. O
        # bloco ainda é pequeno o bastante para o culling por grupo (source/render/Renderer.cpp)
        # descartar o que sai da câmera.
        if args.block > 1:
            group = "block_%02d_%02d" % (line // args.block, column // args.block)
        else:
            group = "cell_%02d_%02d" % (line, column)
        obj.add_model(group, vertices, polygons,
                             TRACK_DIVISOR, args.scale, layers, back_faces=back, lifts=lifts)
        models.append((vertices, polygons))
        cells.append({"row": line, "column": column, "model": "0x%08X" % address,
                        "vertices": len(vertices), "polygons": len(polygons)})

    obj_path = os.path.join(folder, name + ".obj")
    obj.write_file(obj_path, [
        "Virtua Racing Deluxe (32X) - pista %s (grade 0x%X)" % (name, grid),
        "Gerado por tools/extractor.py. Derivado da ROM: nao distribuir.",
        "UV.u = indice de paleta; >= %d = poligono sem luz (indice + %d)" % (PALETTE_WIDTH, PALETTE_WIDTH),
    ])

    size = write_collision(rom, args.track, folder)
    print("%s: colisão = mapa 64 x 64 + %d bytes de polígonos de superfície" % (name, size))
    segments, points = write_segments(rom, args.track, folder)
    print("%s: %d trechos, linha de corrida com %d pontos" % (name, segments, points))
    sky_rom, sky_tables, sky_from = rom, None, "americana"
    if args.track in SKY_FROM_JP:
        jp = jp_rom if jp_rom is not None else load_jp_rom(args)
        if jp is not None:
            sky_rom, sky_tables, sky_from = jp, SKY_TABLES_JP, "japonesa"
        if sky_tables is None:
            print("%s: sem a ROM japonesa, o céu sai da americana" % name)
    # O céu sem pontilhado (a opção SMOOTH SKY da VIDEO SETTINGS), ao lado do Sky.png.
    smooth_sky = os.path.join(folder, "SkySmooth.png")
    sky_w, sky_h = write_sky(sky_rom, args.track, folder, sky_tables, smooth_sky)
    print("%s: céu (ROM %s) = plano de %d x %d células -> Sky.png e SkySmooth.png" % (name, sky_from, sky_w, sky_h))

    partial = None if args.partial < 0 else args.partial
    colors = read_palette(rom, args.palette, partial)
    write_palette_png(os.path.join(folder, "Palette.png"), colors)

    if args.preview:
        previews = os.path.join(args.output, "Previews")
        os.makedirs(previews, exist_ok=True)
        write_preview(os.path.join(previews, "%s_palette%d.png" % (name, args.palette)), models, colors)

    total_polygons = sum(c["polygons"] for c in cells)
    with open(os.path.join(folder, name + ".json"), "w", encoding="utf-8") as f:
        json.dump({
            "track": name, "grid": "0x%X" % grid, "full_palette": args.palette,
            "partial_palette": partial, "scale": args.scale, "rom_md5": md5,
            "layer_elevation": args.elevation, "raised_polygons": obj.raised,
            "back_face_polygons": back_count, "back_faces": obj.back_faces,
            "flipped_polygons": flip_count,
            "block": args.block, "objects": len(obj.groups),
            "cells": cells, "polygons": total_polygons,
        }, f, indent=1, ensure_ascii=False)

    print("%s: %d células em %d objetos, %d polígonos (%d elevados por estarem sobre outro, %d com face de trás, "
          "%d invertidos) -> %s"
          % (name, len(cells), len(obj.groups), total_polygons, obj.raised, back_count, flip_count, folder))
    return 0


def main():
    #O console do Windows pode estar numa codificação sem acentos (ex.: cp932).
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    ap = argparse.ArgumentParser(description="Extrai pista e paleta do Virtua Racing Deluxe (32X).")
    ap.add_argument("--rom", default=None,
                    help="Virtua Racing Deluxe (USA) (padrão: a ROM com o MD5 dela na pasta rom/ do ARMPort)")
    ap.add_argument("--rom-jp", default=None,
                    help="Virtua Racing Deluxe (Japan), opcional: o logo SEGA, o céu de Bay Bridge e detalhes do "
                         "cenário (padrão: a ROM com o MD5 dela na pasta rom/)")
    ap.add_argument("--target", choices=["port", "track", "models", "tables", "ui", "all"], default="port",
                    help="o que extrair (padrão: port, tudo o que o port usa, com as 5 pistas)")
    ap.add_argument("--output", default=default_output_folder(), help="pasta de saída (padrão: extracted/ do ARMPort)")
    ap.add_argument("--track", type=int, default=0, help="grade da pista, 0..4 (0 = Big Forest)")
    ap.add_argument("--palette", type=int, default=None,
                    help="paleta completa, 0..%d (padrão: a da pista; a 0 é a de Big Forest)" % (FULL_PALETTES - 1))
    ap.add_argument("--partial", type=int, default=0,
                    help="paleta parcial (cores 32..95), 0..%d; -1 para não aplicar" % (PARTIAL_PALETTES - 1))
    ap.add_argument("--scale", type=float, default=1.0,
                    help="unidades de saída por unidade de mundo do original (uma célula = 64)")
    ap.add_argument("--elevation", type=float, default=LAYER_ELEVATION,
                    help="elevação por camada dos polígonos sobrepostos no mesmo plano, em unidades de mundo")
    ap.add_argument("--block", type=int, default=4,
                    help="células por lado em cada objeto da pista (4 = blocos de 4 x 4 células; 1 = uma por "
                         "célula). No aparelho, 2 x 2 (69 objetos) fica mais lento que "
                         "4 x 4 (24): no 3DS o draw call pesa mais que os vértices que o culling mais fino poupa")
    ap.add_argument("--preview", action="store_true", help="grava também uma vista de cima em PNG")
    ap.add_argument("--force", action="store_true", help="aceita ROM com MD5 diferente")
    args = ap.parse_args()
    if args.rom is None:
        args.rom = vrpaths.find_rom(ROM_MD5)
        if args.rom is None:
            print("Falta a ROM: ponha a sua cópia do Virtua Racing Deluxe (USA), .32x, MD5 %s, em %s"
                  % (ROM_MD5, vrpaths.ROM_DIR))
            return 1
    if args.rom_jp is None:
        args.rom_jp = default_jp_rom()
    print("ROM: %s%s" % (args.rom, "; JP: " + args.rom_jp if args.rom_jp else "; sem a JP (opcional)"))

    with open(args.rom, "rb") as f:
        data = f.read()
    md5 = hashlib.md5(data).hexdigest()
    if len(data) != ROM_SIZE or md5 != ROM_MD5:
        print("ROM inesperada (tamanho %d, MD5 %s). Esperada: Virtua Racing Deluxe (USA), MD5 %s."
              % (len(data), md5, ROM_MD5))
        if not args.force:
            return 1
    rom = Rom(data)

    if args.target in ("tables", "all", "port"):
        extract_tables(rom, args, md5)
    if args.target == "tables":
        return 0
    if args.target in ("ui", "all", "port"):
        extract_title(rom, args)
    if args.target == "ui":
        return 0
    if args.target in ("models", "all", "port"):
        extract_models(rom, args, md5)
    if args.target == "models":
        return 0

    if args.target == "port":
        for track in range(len(GRIDS)):
            args.track, args.palette = track, None
            if extract_track(rom, args, md5):
                return 1
        return 0
    return extract_track(rom, args, md5)


if __name__ == "__main__":
    sys.exit(main())
