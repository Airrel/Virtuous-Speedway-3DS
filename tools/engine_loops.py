"""Loops do motor do port tirados direto das gravações do 32X (Docs/06_Sound.md).

As gravações: BizHawk com o valor do motor travado em degraus de $40, 44,1 kHz, steps_car<N>.wav/.txt. Saem da ROM
do usuário pelo tools/rom_sounds.py (extracted/EngineSteps, nas OPTIONS); sem elas, valem as gravações de corrida da
pasta privada do autor (tools/vrpaths.py), a menos de 0,4 dB das outras. Cada degrau vira um loop, de $1A5E até o
primeiro valor depois do teto do carro, sem passa-baixa e com um ganho só para todos (o volume segue o do original,
constante do lento ao teto). O RaceSound toca o loop mais próximo do valor e troca de loop com uma transição curta, em
vez de misturar dois loops o tempo todo, o que cancela harmônicos.

Cada loop: quadros +8..+38 do degrau (o tom já estável), um número inteiro de períodos do fundamental (0,08 a
0,3 s; na marcha lenta, o período inteiro do ruído lento do FM), cortado no ponto de melhor emenda. O Prototype é
diferente: o timbre dele ondula devagar (uma volta a cada ~2,7-3,3 s, quase periódica), e um loop curto congelaria um
instante dessa volta (2 a 3 dB de diferença por faixa contra a média do original, audível). O loop dele cobre uma
volta inteira: o comprimento sai da média das envoltórias de 3 faixas (a volta que mais se repete), o começo do trecho
onde a volta mais se repete, e o fim, um número inteiro de períodos do fundamental com a melhor emenda e uma transição
de 2048 amostras. Depois o loop é girado para começar no pico da faixa grave, a mesma fase em todos os degraus: o
RaceSound continua na mesma fração da volta quando troca de loop. Ganho: GAIN, calibrado para o loop do Formula na
marcha lenta ficar com o volume de motor parado escolhido ouvindo no aparelho. Python puro (o build usa o Python do
Windows sem numpy); só refaz o que mudou.

Saída: <romfs>/sound/EngineLoops32X/<Carro>_<valor>.vrs (DSP-ADPCM pelo tools/dspadpcm, 44.100 Hz, mono).
Derivado da ROM: só na pasta de build.

Uso: python -I engine_loops.py <pasta do romfs> [--force]
"""
import array
import math
import os
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from vrpaths import ARM, EXTRACTED, private  # noqa: E402
from convert_sounds import find_encoder  # noqa: E402  (o mesmo codificador dos outros sons: o pronto de tools/bin)
#As gravações da ROM do usuário (tools/rom_sounds.py) ou, sem elas, as de corrida da pasta privada.
RECORDINGS = os.path.join(EXTRACTED, "EngineSteps")
if not os.path.exists(os.path.join(RECORDINGS, "steps_car0.txt")):
    RECORDINGS = private("LAB", "Reference", "RaceTrace")
GAIN = 3.007
TMP = os.path.join(ARM, "build", "tmp")

FRAME = 735          # amostras por quadro a 44,1 kHz
RATE = 44100
IDLE = 0x1A5E
STEP = 0x40
# (nome, gravação, fundamental na marcha lenta em Hz, período inteiro da marcha lenta, passo, teto na corrida, loop de
# uma volta da ondulação); na ordem dos comandos do motor ($A0, $A1, $A2), a mesma do LoopCars do
# source/audio/RaceSound.cpp
CARS = [("StockCar", 1, 11.99, 14714, 118.0, 0x1E00, False),
        ("Prototype", 2, 17.65, 12509, 174.0, 0x21A0, True),
        ("Formula", 0, 19.11, 13853, 94.0, 0x21D0, False)]
SLOW = (140, 220)    # quadros: a volta da ondulação do Prototype (medida entre 165 e 199)
SLOW_FADE = 2048     # amostras da transição na emenda do loop longo
LOCAL = 16           # quadros comparados no começo e no fim da volta


def values(top):
    """Degraus até o mais próximo do teto (o RaceSound escolhe o loop mais próximo do valor)."""
    v = IDLE
    out = []
    while v <= top + STEP // 2:
        out.append(v)
        v += STEP
    return out


def load_left(path):
    w = wave.open(path)
    n, ch = w.getnframes(), w.getnchannels()
    a = array.array("h")
    a.frombytes(w.readframes(n))
    if sys.byteorder != "little":
        a.byteswap()
    return a[0::ch]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x))


def seam_error(seg, a, L):
    e = s = 0.0
    for k in range(-64, 64, 2):
        d = seg[a + k] - seg[a + L + k]
        e += d * d
        s += seg[a + k] * seg[a + k]
    return e / (s + 1.0)


def cut_loop(seg, f0, length=None):
    if length:
        lengths = [length]
    else:
        # os 10 números de períodos cujo comprimento cai mais perto de um número inteiro de amostras
        cands = []
        for n in range(max(1, int(0.08 * f0)), int(0.3 * f0) + 1):
            exact = n * RATE / f0
            cands.append((abs(exact - round(exact)), int(round(exact))))
        lengths = [L for _, L in sorted(cands)[:10]]
    best = None
    for L in lengths:
        for a in range(400, len(seg) - L - 400, 9):
            e = seam_error(seg, a, L)
            if best is None or e < best[0]:
                best = (e, a, L)
    return seg[best[1]:best[1] + best[2]]


def envelope(seg):
    """Por quadro, o log da energia em 3 faixas (até ~150 Hz, ~150-500 Hz, ~500-2500 Hz): filtros de um polo sobre a
    média de 4 amostras (Python puro, rápido o bastante)."""
    rate = RATE / 4.0
    a0, a1, a2 = (1.0 - math.exp(-2.0 * math.pi * fc / rate) for fc in (150.0, 500.0, 2500.0))
    l0 = l1 = l2 = 0.0
    out = []
    for f in range(len(seg) // FRAME):
        e0 = e1 = e2 = 0.0
        for i in range(f * FRAME, f * FRAME + FRAME - 3, 4):
            s = (seg[i] + seg[i + 1] + seg[i + 2] + seg[i + 3]) * 0.25
            l0 += a0 * (s - l0)
            l1 += a1 * (s - l1)
            l2 += a2 * (s - l2)
            d1 = l1 - l0
            d2 = l2 - l1
            e0 += l0 * l0
            e1 += d1 * d1
            e2 += d2 * d2
        out.append((math.log10(e0 + 1.0), math.log10(e1 + 1.0), math.log10(e2 + 1.0)))
    return out


def env_distance(env, a, b, n):
    return sum((env[a + i][k] - env[b + i][k]) ** 2 for i in range(n) for k in range(3))


def slow_loop(seg, f0):
    """O loop de uma volta da ondulação (o Prototype), girado para começar no pico da faixa grave."""
    env = envelope(seg)
    # o comprimento: a volta com a menor distância média entre a envoltória e ela mesma deslocada
    length = min(range(SLOW[0], SLOW[1] + 1),
                 key=lambda L: env_distance(env, 0, L, len(env) - L) / (len(env) - L))
    # o começo: onde os LOCAL quadros depois dele mais se parecem com os de uma volta depois (com folga para a transição)
    last = len(env) - length - LOCAL - (SLOW_FADE // FRAME + 2)
    start = min(range(1, last), key=lambda a: env_distance(env, a, a + length, LOCAL))
    # o fim: um número inteiro de períodos do fundamental perto da volta, com a melhor emenda
    target = length * FRAME
    n0 = int(round(target * f0 / RATE))
    best = None
    for n in range(n0 - 2, n0 + 3):
        for d in range(-3, 4):
            L = int(round(n * RATE / f0)) + d
            for a in range(max(400, start * FRAME - FRAME), start * FRAME + FRAME, 7):
                if a + L + SLOW_FADE + 400 > len(seg):
                    continue
                e = seam_error(seg, a, L)
                if best is None or e < best[0]:
                    best = (e, a, L)
    _, a, L = best
    loop = seg[a:a + L]
    for i in range(SLOW_FADE):
        w = i / SLOW_FADE
        loop[i] = seg[a + i] * w + seg[a + L + i] * (1.0 - w)
    # a fase: o pico da faixa grave (média de 9 quadros) dentro da volta
    frames = L // FRAME
    first = a // FRAME
    smooth = [sum(env[(first + f + k) % len(env)][0] for k in range(-4, 5)) for f in range(frames)]
    r = max(range(frames), key=lambda f: smooth[f]) * FRAME
    return loop[r:] + loop[:r]


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    out = os.path.join(os.path.abspath(sys.argv[1]), "sound", "EngineLoops32X")
    force = "--force" in sys.argv
    if not RECORDINGS:
        print("32X engine: no engine recordings (tools/rom_sounds.py, needs BizHawk); no engine loops")
        return
    encoder = find_encoder()
    if not encoder:
        print("32X engine: no encoder (tools/dspadpcm); no engine loops")
        return
    os.makedirs(out, exist_ok=True)
    os.makedirs(TMP, exist_ok=True)
    stamp = max(os.path.getmtime(os.path.abspath(__file__)), os.path.getmtime(encoder))
    jobs = []
    for name, rec, f_idle, idle_period, step, top, slow in CARS:
        wav = os.path.join(RECORDINGS, "steps_car%d.wav" % rec)
        txt = os.path.join(RECORDINGS, "steps_car%d.txt" % rec)
        newest = max(stamp, os.path.getmtime(wav), os.path.getmtime(txt))
        for v in values(top):
            dst = os.path.join(out, "%s_%04X.vrs" % (name, v))
            if force or not os.path.exists(dst) or os.path.getmtime(dst) < newest:
                jobs.append(name)
                break
    if not jobs:
        print("32X engine: nothing to redo")
        return
    loops = {}
    for name, rec, f_idle, idle_period, step, top, slow in CARS:
        x = load_left(os.path.join(RECORDINGS, "steps_car%d.wav" % rec))
        first, count = {}, {}
        for line in open(os.path.join(RECORDINGS, "steps_car%d.txt" % rec)):
            if not line.startswith("#"):
                frame, v = line.split()[:2]
                first.setdefault(int(v), int(frame))
                count[int(v)] = count.get(int(v), 0) + 1
        for v in values(top):
            if slow and count[v] < SLOW[1] + LOCAL + 60:
                raise SystemExit("32X engine: the %s recording has only %d frames per step (redo it with "
                                 "tools/rom_sounds.py --force)" % (name, count[v]))
            end = first[v] + (count[v] - 2 if slow else 38)
            seg = [float(s) for s in x[(first[v] + 8) * FRAME:end * FRAME]]
            mean = sum(seg) / len(seg)
            seg = [s - mean for s in seg]
            f0 = f_idle * (1 + (v - IDLE) / step)
            if slow:
                loops[(name, v)] = slow_loop(seg, f0)
            else:
                loops[(name, v)] = cut_loop(seg, f0, idle_period if v == IDLE else None)
    gain = GAIN
    for name, rec, f_idle, idle_period, step, top, slow in CARS:
        for v in values(top):
            y = array.array("h", (max(-32768, min(32767, int(round(s * gain)))) for s in loops[(name, v)]))
            if sys.byteorder != "little":
                y.byteswap()
            pcm = os.path.join(TMP, "engine.pcm")
            with open(pcm, "wb") as f:
                f.write(y.tobytes())
            subprocess.run([encoder, os.path.join(out, "%s_%04X.vrs" % (name, v)), str(RATE), "0", pcm], check=True)
        print("32X engine: %s, %d loops" % (name, len(values(top))))
    print("32X engine: gain %.3f" % gain)


if __name__ == "__main__":
    main()
