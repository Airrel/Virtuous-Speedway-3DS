"""Grava os sons da ROM do usuário com o BizHawk (Docs/06_Sound.md): as músicas, os efeitos, as vozes e
os degraus do motor, como o driver de som do 32X os toca. Nada é sintetizado aqui: o emulador toca a ROM e este script
só pede cada som e corta a gravação.

Como: o EmuHawk abre a ROM USA (achada pelo MD5) com o tools/record_sounds.lua e o dump de áudio ligado. O roteiro
entra nas OPTIONS (a tela fica em silêncio) e escreve cada comando direto nas caixas do driver na RAM do 68000, como
o sound test do jogo: C8A5 as músicas ($81-$9F) e o motor ($A0-$A2), C8A4 os efeitos e as vozes, C822 = $F0 para
calar entre um e outro. O motor segue o valor em $FF8760 também nas OPTIONS: o roteiro o anda em degraus de $40 (os
mesmos da gravação na corrida, conferidos a menos de 0,4 dB). A gravação inteira (~24 min de jogo) leva ~2 min.

Depois, em Python puro:
- efeitos e vozes: mono, sem o nível de repouso (o DC; o PWM das vozes muda o repouso), cortados do primeiro ao último
  som, normalizados a RMS 6500 com limitador em 29200, para todos saírem com o mesmo volume; as luzes da largada
  ($A6, $A7) ficam no nível da gravação;
- músicas: estéreo, cortadas no fim do som; com ganho de até 1,3 sem saturar. As que o driver repete (menus e
  replay) saem com um laço só: o período é um número inteiro de quadros (o driver anda a 60 Hz), mas a forma de onda
  não se repete amostra a amostra (a fase do FM), então a emenda é uma transição curta e o ponto do laço vai para
  loops.txt (o .vrs versão 2, tools/dspadpcm);
- motor: os degraus brutos por carro em extracted/EngineSteps, que o tools/engine_loops.py transforma em loops;
- a vinheta do logo SEGA (SFX/SEGALOGO): só a ROM japonesa a tem (o PWM do SH2 na abertura). Com ela, uma segunda
  gravação curta, da ligação até o fim do logo, sem apertar nada; mono, no nível da gravação (só limitada a não
  saturar). Sem ela, o arquivo não existe e o logo fica mudo, como na ROM USA.

Saída (derivada da ROM, nunca no repositório): extracted/Sound/<os mesmos nomes da pasta sound/>.wav, loops.txt e
extracted/EngineSteps/steps_car<N>.wav/.txt. Os sons da pasta sound/ do usuário substituem estes pelo nome
(tools/convert_sounds.py). Sem o BizHawk (tools/vrpaths.py: VR_BIZHAWK ou uma pasta BizHawk* no projeto), avisa e
segue sem os sons da ROM.

Uso: python -I rom_sounds.py [<pasta do romfs, ignorada>] [--force] [--keep] [--reuse]
  --keep guarda as gravações inteiras em build/tmp (rom_sounds.wav e, com a ROM japonesa, rom_sounds_logo.wav), para
  conferir; --reuse corta de novo essas gravações sem rodar o BizHawk (só serve se o roteiro não mudou).
"""
import array
import hashlib
import json
import math
import os
import subprocess
import sys
import time
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from vrpaths import ARM, EXTRACTED, ROM_JP_MD5, ROM_USA_MD5, bizhawk, find_rom  # noqa: E402

OUT = os.path.join(EXTRACTED, "Sound")
STEPS = os.path.join(EXTRACTED, "EngineSteps")
TMP = os.path.join(ARM, "build", "tmp")
FR = 735             # amostras por quadro a 44,1 kHz (o dump do BizHawk)
RATE = 44100
GAP = 60             # quadros de silêncio entre dois sons
QUIET = 48           # amostra acima disso (sem o DC) conta como som

# O caminho até as OPTIONS: START no título, START no MODE SELECT, esquerda (EXIT -> OPTIONS) e START.
BOOT = [(300, "Start"), (700, "Start"), (1050, "Left"), (1100, "Start")]
FIRST = 1500

# Músicas: (comando, nome, quadros gravados, laço). Os nomes são os da trilha (a ordem do sound test), os mesmos que
# o source/audio/RaceSound.cpp toca. Laço: (começo, período) em quadros desde o comando, medidos nas gravações: o
# começo é um ponto qualquer depois do qual tudo repete (o 21 tem ~68 s de introdução).
MUSIC = [
    (0x9B, "Music/OriginalSoundtrack/01. Demonstration", 2880, None),
    (0x81, "Music/OriginalSoundtrack/02. Select BGM", None, (120, 4123)),
    (0x82, "Music/OriginalSoundtrack/03. Big Forest", 1200, None),
    (0x83, "Music/OriginalSoundtrack/04. Bay Bridge", 1200, None),
    (0x84, "Music/OriginalSoundtrack/05. Acropolis", 1200, None),
    (0x99, "Music/OriginalSoundtrack/06. Highland", 1200, None),
    (0x9E, "Music/OriginalSoundtrack/07. Sand Park", 1200, None),
    (0x85, "Music/OriginalSoundtrack/08. Time Extend 1", 1200, None),
    (0x86, "Music/OriginalSoundtrack/09. Time Extend 2", 1200, None),
    (0x87, "Music/OriginalSoundtrack/10. Time Extend 3", 1200, None),
    (0x88, "Music/OriginalSoundtrack/11. Time Extend 4", 1200, None),
    (0x89, "Music/OriginalSoundtrack/12. Time Extend 5", 1200, None),
    (0x94, "Music/OriginalSoundtrack/13. Laps 1", 1200, None),
    (0x8A, "Music/OriginalSoundtrack/14. Laps 2", 1200, None),
    (0x8B, "Music/OriginalSoundtrack/15. Laps 3", 1200, None),
    (0x8C, "Music/OriginalSoundtrack/16. Laps 4", 1200, None),
    (0x8D, "Music/OriginalSoundtrack/17. Laps 5", 1200, None),
    (0x90, "Music/OriginalSoundtrack/18. Pit In", 1200, None),
    (0x91, "Music/OriginalSoundtrack/19. Pit Out", 1200, None),
    (0x96, "Music/OriginalSoundtrack/20. Get Goal", 1200, None),
    (0x92, "Music/OriginalSoundtrack/21. Name Entry", None, (4170, 4337)),
    (0x9A, "Music/OriginalSoundtrack/22. Replay", None, (120, 10547)),
    (0x8F, "Music/OriginalSoundtrack/23. Records", None, (150, 5114)),
    (0x8E, "Music/OriginalSoundtrack/24. Result", None, (450, 4337)),
    (0x98, "Music/OriginalSoundtrack/25. 2P Battle", 1200, None),
    (0x93, "Music/OriginalSoundtrack/26. Time Attack", 1200, None),
    (0x97, "Music/OriginalSoundtrack/27. Fastest Lap", 1200, None),
    (0x95, "Music/OriginalSoundtrack/28. Game Over", 1200, None),
]
MUSIC_GAIN = 1.3

# Efeitos e vozes: (caixa, comando, nome). O $9D (o START da demo) vem pela caixa das músicas.
EFFECTS = [
    ("C8A5", 0x9D, "SFX/DEMOSTART"),
    ("C8A4", 0xBC, "SFX/0 PASSINGV8"), ("C8A4", 0xBB, "SFX/1 PASSINGV10"), ("C8A4", 0xB3, "SFX/2 PASSINGV12"),
    ("C8A4", 0xB1, "SFX/3 BRAKE"), ("C8A4", 0xD2, "SFX/4 ROADNOISE"), ("C8A4", 0xB7, "SFX/5 BOUNDING"),
    ("C8A4", 0xB5, "SFX/6 HITOBJECT1"), ("C8A4", 0xB8, "SFX/7 HITOBJECT2"), ("C8A4", 0xB0, "SFX/8 CRUSH"),
    ("C8A4", 0xB4, "SFX/9 SLIP1"), ("C8A4", 0xBD, "SFX/10 SLIP2"), ("C8A4", 0xB2, "SFX/11 SPIN"),
    ("C8A4", 0xBA, "SFX/12 PITWORK"), ("C8A4", 0xA9, "SFX/13 SELECT"), ("C8A4", 0xA8, "SFX/14 DECIDE"),
    ("C8A4", 0xA6, "SFX/STARTLIGHT1"), ("C8A4", 0xA7, "SFX/STARTLIGHT2"),
    ("C8A4", 0xBF, "Voices/0 TIMEBONUS"), ("C8A4", 0xBE, "Voices/1 FINALLAP"), ("C8A4", 0xC5, "Voices/2 CONGRATULATIONS"),
    ("C8A4", 0xC9, "Voices/3 TITLELOGO"), ("C8A4", 0xCB, "Voices/4 FASTESTLAP"), ("C8A4", 0xC4, "Voices/5 GETGOAL"),
    ("C8A4", 0xC0, "Voices/6 THREE"), ("C8A4", 0xC1, "Voices/7 TWO"), ("C8A4", 0xC2, "Voices/8 ONE"),
    ("C8A4", 0xC3, "Voices/9 GO"),
]
EFFECT_FRAMES = 240              # 4 s; o mais longo ($CB) tem 2,3 s
EFFECT_RMS = 6500.0
LIMIT = 29200.0
RAW_LEVEL = (0xA6, 0xA7)         # as luzes da largada: no nível da gravação, sem normalizar
# Cortes fixos (segundos, fade em segundos): o DECIDE ($A8) termina logo depois do 2º bipe, em 0,172 s com 6 ms de
# fade, como soa no MiSTer (Docs/06_Sound.md).
CUTS = {0xA8: (0.172, 0.006)}
HIGH_PASS = 5.0                  # Hz: tira o DC da música (o repouso muda durante e depois dela)

# A vinheta do logo SEGA da ROM japonesa: começa no quadro ~28 depois de ligar e termina no ~250 (3,7 s); depois
# disso a ROM fica calada até o ~310, quando começa a tela de título. LOGO_FRAMES grava até o meio desse silêncio,
# que também dá o nível de repouso.
LOGO_NAME = "SFX/SEGALOGO"
LOGO_FRAMES = 290
LOGO_REST = 30                   # quadros do fim da gravação usados como repouso

# Motor: (gravação, comando, teto na corrida, quadros por degrau), os mesmos do tools/engine_loops.py; degraus de $40.
# O Prototype fica 320 quadros em cada um: o timbre dele ondula devagar (~3 s, Docs/06_Sound.md) e o loop dele cobre
# essa volta inteira.
ENGINES = [(0, 0xA2, 0x21D0, 40), (1, 0xA0, 0x1E00, 40), (2, 0xA1, 0x21A0, 320)]
ENGINE_IDLE, ENGINE_STEP = 0x1A5E, 0x40


def schedule():
    """O roteiro do record_sounds.lua e o que tem em cada trecho da gravação."""
    lines = ["pad %d %s 4" % (f, b) for f, b in BOOT]
    parts = []
    f = FIRST

    def play(box, command, frames, item):
        nonlocal f
        lines.append("w8 %d %s %X" % (f, box, command))
        parts.append((item, f, f + frames))
        f += frames
        lines.append("w8 %d C822 F0" % f)
        f += GAP

    for command, name, frames, loop in MUSIC:
        play("C8A5", command, frames or loop[0] + loop[1] + 120, ("music", command, name, loop))
    for box, command, name in EFFECTS:
        play(box, command, EFFECT_FRAMES, ("effect", command, name, None))
    for rec, command, top, hold in ENGINES:
        lines.append("w8 %d C8A5 %X" % (f, command))
        f += 2
        start = f
        steps = []
        v = ENGINE_IDLE
        while v <= top + ENGINE_STEP // 2:
            lines.append("w16 %d 8760 %X" % (f, v))
            lines.append("w16 %d 8790 %X" % (f, v))
            steps.append((f, v, hold))
            f += hold
            v += ENGINE_STEP
        parts.append((("engine", rec, steps, None), start, f))
        lines.append("w8 %d C822 F0" % f)
        f += GAP
    lines.insert(0, "frames %d" % (f + 10))
    return lines, parts, f + 10


def bizhawk_version(exe):
    """A versão do EmuHawk.exe ("2.11.1"), do ProductVersion do recurso de versão do Windows (sem o "+<commit>")."""
    import ctypes
    from ctypes import wintypes
    ver = ctypes.windll.version
    size = ver.GetFileVersionInfoSizeW(exe, None)
    if not size:
        return None
    data = ctypes.create_string_buffer(size)
    if not ver.GetFileVersionInfoW(exe, 0, size, data):
        return None
    ptr, length = ctypes.c_void_p(), wintypes.UINT()
    if not ver.VerQueryValueW(data, "\\VarFileInfo\\Translation", ctypes.byref(ptr), ctypes.byref(length)) \
            or length.value < 4:
        return None
    lang, codepage = ctypes.cast(ptr, ctypes.POINTER(wintypes.WORD * 2)).contents
    key = "\\StringFileInfo\\%04x%04x\\ProductVersion" % (lang, codepage)
    if not ver.VerQueryValueW(data, key, ctypes.byref(ptr), ctypes.byref(length)):
        return None
    return ctypes.wstring_at(ptr.value, length.value).rstrip("\0").split("+")[0].strip() or None


def silent_config(exe):
    """A configuração do EmuHawk só para a gravação, em build/tmp (a do usuário, na pasta do BizHawk, não muda): som
    desligado e volume 0. A gravação vem do dump (--dump-type=wave), não das caixas de som, e sai idêntica byte a byte
    assim; nada toca no PC. SoundOutputMethod 3 (a saída nula, Dummy) também vai, mas o EmuHawk 2.11 a troca de volta
    pelo XAudio2 ao abrir: quem evita o som é o SoundEnabled. LastWrittenFrom leva a versão do EmuHawk: sem ela, ele
    abre a janela "Mismatched version in config file" e espera um clique."""
    config = {"SoundOutputMethod": 3, "SoundEnabled": False, "SoundEnabledNormal": False, "SoundEnabledRWFF": False,
              "SoundVolume": 0, "SoundVolumeRWFF": 0}
    version = bizhawk_version(exe)
    if version:
        config["LastWrittenFrom"] = version
        config["LastWrittenFromDetailed"] = "Version " + version
    path = os.path.join(TMP, "bizhawk_config.ini")
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        json.dump(config, fh)
    return path


def record(rom, emuhawk_dir, lines, total, wav):
    script = os.path.join(TMP, "rom_sounds_schedule.txt")
    with open(script, "w", encoding="ascii", newline="\n") as fh:
        fh.write("\n".join(lines) + "\n")
    env = dict(os.environ, VR_SOUND_SCHEDULE=script, VR_SOUND_LOG=os.path.join(TMP, "rom_sounds_log.txt"))
    if os.path.exists(wav):
        os.remove(wav)
    exe = os.path.join(emuhawk_dir, "EmuHawk.exe")
    cmd = [exe, "--config=" + silent_config(exe),
           "--lua=" + os.path.join(HERE, "record_sounds.lua"),
           "--dump-type=wave", "--dump-name=" + wav, "--dump-length=%d" % total, "--dump-close", rom]
    #A gravação leva uns 2 minutos; 15 sem terminar é o BizHawk parado numa janela de aviso ou erro.
    try:
        subprocess.run(cmd, cwd=emuhawk_dir, env=env, check=True, timeout=15 * 60)
    except subprocess.TimeoutExpired:
        raise SystemExit("ROM sounds: BizHawk did not finish in 15 minutes and was closed (look for an error window "
                         "next time). Run build3ds.bat again; if it happens again, report it with the BizHawk version.")
    w = wave.open(wav)
    if w.getframerate() != RATE or w.getnchannels() != 2 or w.getnframes() < total * FR:
        raise SystemExit("ROM sounds: the BizHawk recording is incomplete (%d of %d frames)" % (
            w.getnframes() // FR, total))


def read_frames(w, f0, f1):
    """Os quadros f0..f1 da gravação como (esquerdo, direito), arrays de float."""
    w.setpos(f0 * FR)
    a = array.array("h")
    a.frombytes(w.readframes((f1 - f0) * FR))
    if sys.byteorder != "little":
        a.byteswap()
    return array.array("f", a[0::2]), array.array("f", a[1::2])


def level(w, f0, f1):
    """O nível de repouso (DC) num trecho em silêncio: a média dos dois canais."""
    left, right = read_frames(w, f0, f1)
    return sum(left) / len(left), sum(right) / len(right)


def is_quiet(x, base):
    return max(abs(v - base) for v in x) <= QUIET


def active(x):
    """Do primeiro ao último índice com som (|x| > QUIET), ou None."""
    first = next((i for i, v in enumerate(x) if abs(v) > QUIET), None)
    if first is None:
        return None
    last = next(i for i in range(len(x) - 1, -1, -1) if abs(x[i]) > QUIET)
    return first, last


def high_pass(x, rest):
    """Bloqueio de DC de 1 polo (HIGH_PASS), partindo do repouso rest (sem degrau no começo)."""
    r = 1 - 2 * math.pi * HIGH_PASS / RATE
    out = array.array("f", bytes(4 * len(x)))
    prev, y = rest, 0.0
    for i, v in enumerate(x):
        y = v - prev + r * y
        prev = v
        out[i] = y
    return out


def fade(x, start, length, rising):
    for i in range(length):
        t = i / length
        x[start + i] *= t if rising else 1 - t


def limiter(x, limit):
    """Limitador simples: o ganho de cada amostra é o menor que ela e as vizinhas (5 ms) pedem, com volta suave."""
    from collections import deque
    need = [min(1.0, limit / abs(v)) if v else 1.0 for v in x]
    look = 220
    n = len(x)
    g = [1.0] * n
    window = deque()          # o mínimo numa janela de ±5 ms (fila monotônica)
    for i in range(n + look):
        if i < n:
            while window and need[window[-1]] >= need[i]:
                window.pop()
            window.append(i)
        j = i - look           # a amostra cuja janela [j - look, j + look] está completa
        if j >= 0:
            while window[0] < j - look:
                window.popleft()
            g[j] = need[window[0]]
    out = array.array("f", x)
    prev = 1.0
    for i in range(len(x)):   # volta ao ganho 1 em ~20 ms, sem passar do que a amostra pede
        prev = min(g[i], prev + 1.0 / 880)
        out[i] = x[i] * prev
    return out


def write_wav(path, channels):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    n = len(channels[0])
    pcm = array.array("h", bytes(2 * n * len(channels)))
    for c, x in enumerate(channels):
        pcm[c::len(channels)] = array.array("h", (max(-32768, min(32767, int(round(v)))) for v in x))
    if sys.byteorder != "little":
        pcm.byteswap()
    with wave.open(path, "wb") as w:
        w.setnchannels(len(channels))
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())


def cut_effect(w, command, name, f0, f1):
    left, right = read_frames(w, f0, f1)
    mono = array.array("f", ((a + b) * 0.5 for a, b in zip(left, right)))
    # o repouso: o fim do trecho, se já calou (as vozes do PWM mudam o repouso), ou o silêncio antes do comando
    tail = mono[-20 * FR:]
    base = sum(tail) / len(tail)
    if not is_quiet(tail, base):
        base = sum(level(w, f0 - GAP + 5, f0 - 5)) / 2
    x = array.array("f", (v - base for v in mono))
    span = active(x)
    if span is None:
        raise SystemExit("ROM sounds: $%02X (%s) came out silent" % (command, name))
    first, last = max(0, span[0] - 16), min(len(x), span[1] + 441)
    if span[1] >= len(mono) - 20 * FR:
        print("  warning: $%02X (%s) did not end within %d frames" % (command, name, f1 - f0))
    tail = 441
    if command in CUTS:
        last = first + int(CUTS[command][0] * RATE)
        tail = int(CUTS[command][1] * RATE)
    x = x[first:last]
    fade(x, 0, 16, True)
    fade(x, len(x) - tail, tail, False)
    if command not in RAW_LEVEL:
        rms = math.sqrt(sum(v * v for v in x) / len(x))
        x = limiter(array.array("f", (v * EFFECT_RMS / rms for v in x)), LIMIT)
    write_wav(os.path.join(OUT, name + ".wav"), [x])
    return len(x)


def cut_music(w, command, name, loop, f0, f1):
    #O repouso antes da música varia (o C822 = $F0 que calou a anterior pode deixar o DAC em outro nível): o filtro
    #parte da primeira amostra do trecho, ainda em silêncio.
    ch = [high_pass(x, x[0]) for x in read_frames(w, f0, f1)]
    mono = array.array("f", ((a + b) * 0.5 for a, b in zip(*ch)))
    span = active(mono)
    if span is None:
        raise SystemExit("ROM sounds: $%02X (%s) came out silent" % (command, name))
    first = max(0, span[0] - 16)
    loop_point = 0
    if loop:
        start, period = loop
        # o ponto do laço em múltiplo de 14 amostras (o quadro do DSP-ADPCM), contado do começo do corte
        loop_point = (start * FR - first) // 14 * 14
        end = loop_point + period * FR
        ch = [c[first:first + end] for c in ch]
        # a emenda: o fim do arquivo passa aos poucos para o trecho logo antes do ponto do laço, que é por onde a
        # música continua depois do salto
        xf = 2048
        for c in ch:
            for i in range(xf):
                t = (i + 1) / (xf + 1)
                c[end - xf + i] = c[end - xf + i] * (1 - t) + c[loop_point - xf + i] * t
    else:
        last = min(len(mono), span[1] + 441)
        if span[1] >= len(mono) - FR * 20:
            print("  warning: $%02X (%s) did not end within %d frames" % (command, name, f1 - f0))
        ch = [c[first:last] for c in ch]
        for c in ch:
            fade(c, 0, 16, True)
            fade(c, len(c) - 441, 441, False)
    peak = max(max(abs(v) for v in c) for c in ch)
    gain = min(MUSIC_GAIN, 32000.0 / peak)
    ch = [array.array("f", (v * gain for v in c)) for c in ch]
    write_wav(os.path.join(OUT, name + ".wav"), ch)
    return len(ch[0]), loop_point


def cut_logo(wav):
    """A vinheta do logo: mono, do primeiro ao último som, no nível da gravação (limitada a 32000 de pico)."""
    w = wave.open(wav)
    left, right = read_frames(w, 0, LOGO_FRAMES)
    w.close()
    mono = array.array("f", ((a + b) * 0.5 for a, b in zip(left, right)))
    tail = mono[-LOGO_REST * FR:]
    base = sum(tail) / len(tail)
    x = array.array("f", (v - base for v in mono))
    span = active(x)
    if span is None:
        raise SystemExit("ROM sounds: the logo jingle (Japanese ROM) came out silent")
    x = x[max(0, span[0] - 16):min(len(x), span[1] + 441)]
    fade(x, 0, 16, True)
    fade(x, len(x) - 441, 441, False)
    peak = max(abs(v) for v in x)
    if peak > 32000.0:
        x = array.array("f", (v * 32000.0 / peak for v in x))
    write_wav(os.path.join(OUT, LOGO_NAME + ".wav"), [x])
    return len(x)


def save_engine(w, rec, steps, f0, f1):
    """Os degraus brutos (estéreo, como saem do BizHawk) e o quadro de cada valor, relativo ao começo do trecho."""
    os.makedirs(STEPS, exist_ok=True)
    w.setpos(f0 * FR)
    data = w.readframes((f1 - f0) * FR)
    with wave.open(os.path.join(STEPS, "steps_car%d.wav" % rec), "wb") as out:
        out.setnchannels(2)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(data)
    with open(os.path.join(STEPS, "steps_car%d.txt" % rec), "w", encoding="ascii", newline="\n") as fh:
        fh.write("# frame value (tools/rom_sounds.py)\n")
        for f, v, hold in steps:
            for k in range(hold):
                fh.write("%d %d\n" % (f - f0 + k, v))


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    force = "--force" in sys.argv
    keep = "--keep" in sys.argv
    rom = find_rom(ROM_USA_MD5)
    emuhawk_dir = bizhawk()
    if not rom:
        print("ROM sounds: no USA ROM in rom/; no ROM sounds")
        return
    if not emuhawk_dir:
        print("ROM sounds: no BizHawk (a BizHawk* folder in ARMPort, or VR_BIZHAWK); no ROM sounds")
        return
    lines, parts, total = schedule()
    jp = find_rom(ROM_JP_MD5)
    # refaz só se o roteiro, este script, o Lua ou a presença da ROM japonesa mudaram
    digest = hashlib.md5()
    for p in (os.path.abspath(__file__), os.path.join(HERE, "record_sounds.lua")):
        digest.update(open(p, "rb").read())
    digest.update(ROM_USA_MD5.encode())
    digest.update((ROM_JP_MD5 if jp else "sem a ROM japonesa").encode())
    stamp = os.path.join(OUT, "stamp.txt")
    if not force and os.path.exists(stamp) and open(stamp).read().strip() == digest.hexdigest():
        print("ROM sounds: already recorded")
        return
    os.makedirs(TMP, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    wav = os.path.join(TMP, "rom_sounds.wav")
    t = time.time()
    if "--reuse" in sys.argv and os.path.exists(wav):
        keep = True
    else:
        print("ROM sounds: recording %d frames (%.0f min of game) in BizHawk..." % (total, total / 3600), flush=True)
        record(rom, emuhawk_dir, lines, total, wav)
        print("ROM sounds: recorded in %.0f s; cutting..." % (time.time() - t), flush=True)
    w = wave.open(wav)
    loops = []
    music = effects = 0
    for item, f0, f1 in parts:
        kind = item[0]
        if kind == "music":
            n, loop_point = cut_music(w, item[1], item[2], item[3], f0, f1)
            if loop_point:
                loops.append("%s %d" % (item[2], loop_point))
            music += n
        elif kind == "effect":
            effects += cut_effect(w, item[1], item[2], f0, f1)
        else:
            save_engine(w, item[1], item[2], f0, f1)
    w.close()
    logo = os.path.join(OUT, LOGO_NAME + ".wav")
    if jp:
        logo_wav = os.path.join(TMP, "rom_sounds_logo.wav")
        if not ("--reuse" in sys.argv and os.path.exists(logo_wav)):
            record(jp, emuhawk_dir, ["frames %d" % LOGO_FRAMES], LOGO_FRAMES, logo_wav)
        logo_seconds = cut_logo(logo_wav) / RATE
        if not keep:
            os.remove(logo_wav)
    elif os.path.exists(logo):
        os.remove(logo)
    with open(os.path.join(OUT, "loops.txt"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("# nome (relativo a extracted/Sound, sem .wav) e o ponto do laço em amostras (tools/rom_sounds.py)\n")
        fh.write("\n".join(loops) + "\n")
    if not keep:
        os.remove(wav)
    with open(stamp, "w") as fh:
        fh.write(digest.hexdigest() + "\n")
    print("ROM sounds: %d music tracks (%.0f s, %d looped), %d effects and voices, %d engines, %s, in %.0f s" % (
        len(MUSIC), music / RATE, len(loops), len(EFFECTS), len(ENGINES),
        "the logo jingle (%.1f s, Japanese ROM)" % logo_seconds if jp else "no logo jingle (no Japanese ROM)",
        time.time() - t))


if __name__ == "__main__":
    main()
