"""Converte os sons para .vrs (DSP-ADPCM, o formato que o DSP do 3DS decodifica sozinho), com o tools/dspadpcm (C++).
O codificador vem pronto em tools/bin (compilado do mesmo fonte), para quem monta o jogo não precisar de compilador;
só se o fonte mudar ele é recompilado pelo tools/build_tools.bat. Formato: Docs/03_Data.md.

Duas fontes, pela ordem (Docs/06_Sound.md):
1. extracted/Sound: os sons gravados da ROM do usuário pelo tools/rom_sounds.py (com o BizHawk), com os pontos de
   laço de extracted/Sound/loops.txt;
2. a pasta sound/ do usuário (tools/vrpaths.py): cada arquivo
   dela substitui o da ROM com o mesmo nome (sem a extensão), por exemplo a trilha própria no lugar da música da ROM.
Sem nenhuma das duas ou sem codificador, avisa e não converte: o jogo sai sem som.

Taxa original (sem reamostrar); motores em mono, música em estéreo.
- WAV (efeitos, vozes, loops do motor): lidos com o módulo wave (16 bits), com os canais do arquivo.
- MP3 (música, motores): precisam de um decodificador externo, o ffmpeg: o da chave ffmpeg do build.ini ou, sem
  ela, o do PATH. As de Pitchables/ (motores) saem em mono, as outras em estéreo. Sem ffmpeg, ficam de fora com um aviso.

Nomes: o caminho relativo à pasta de sons, com espaços trocados por "_" (o make não aceita espaços).
  sound/SFX/3 BRAKE.wav -> <romfs>/sound/SFX/3_BRAKE.vrs
O loop fica 0 (quem toca decide), menos nas músicas da ROM com ponto de laço (versão 2 do .vrs). Grava
<romfs>/sound/index.txt.

Uso: python -I convert_sounds.py <pasta de saída do romfs> [--force] [--verify]
  --verify decodifica cada .vrs de até 20 s de volta e mostra a relação sinal/ruído contra o PCM de entrada.
     python -I convert_sounds.py --stamp-prebuilt
  depois de mudar o dspadpcm.cpp e compilar (tools/build_tools.bat): atualiza o tools/bin/dspadpcm.exe e o hash.
"""
import array
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
from vrpaths import ARM, EXTRACTED, SOUND, ffmpeg as find_ffmpeg, setting  # noqa: E402
ROM_SOUND = os.path.join(EXTRACTED, "Sound")
TOOLS = os.path.join(ARM, "build", "tools")
BUILT = os.path.join(TOOLS, "dspadpcm.exe")
PREBUILT = os.path.join(HERE, "bin", "dspadpcm.exe")
PREBUILT_HASH = os.path.join(HERE, "bin", "dspadpcm.sha256")   #o SHA-256 do fonte de onde o PREBUILT foi compilado
SOURCE = os.path.join(HERE, "dspadpcm", "dspadpcm.cpp")
TMP = os.path.join(ARM, "build", "tmp")
MONO_MP3 = ("Pitchables",)   #MP3 decodificados em mono: os motores; a música fica estéreo
VERIFY_SECONDS = 20           #o decodificador do --verify é Python puro: a música inteira levaria minutos


def source_hash():
    """O SHA-256 do fonte do codificador, sem os CR (um clone com autocrlf não muda o hash)."""
    with open(SOURCE, "rb") as f:
        return hashlib.sha256(f.read().replace(b"\r", b"")).hexdigest()


def prebuilt_matches():
    if not os.path.exists(PREBUILT) or not os.path.exists(PREBUILT_HASH):
        return False
    with open(PREBUILT_HASH, encoding="ascii") as f:
        return f.read().strip() == source_hash()


def find_encoder():
    """O codificador a usar, ou None. Ordem: o compilado aqui (build/tools), se for mais novo que o fonte; o pronto
    de tools/bin, se veio do fonte atual; senão compila (tools/build_tools.bat, que precisa do Visual Studio)."""
    if os.path.exists(BUILT) and os.path.getmtime(BUILT) >= os.path.getmtime(SOURCE):
        return BUILT
    if prebuilt_matches():
        return PREBUILT
    print("sounds: the encoder source changed; compiling (tools/build_tools.bat)")
    env = dict(os.environ)
    if setting("vcvars"):
        env["VR_VCVARS"] = setting("vcvars")   #o build_tools.bat é batch: recebe a chave do build.ini pelo ambiente
    r = subprocess.run(["cmd", "/c", os.path.join(HERE, "build_tools.bat")], env=env)
    return BUILT if r.returncode == 0 and os.path.exists(BUILT) else None


def stamp_prebuilt():
    """--stamp-prebuilt: copia o build/tools/dspadpcm.exe para tools/bin e grava o hash do fonte (para o autor, depois
    de mudar o dspadpcm.cpp e rodar o tools/build_tools.bat)."""
    os.makedirs(os.path.dirname(PREBUILT), exist_ok=True)
    shutil.copyfile(BUILT, PREBUILT)
    with open(PREBUILT_HASH, "w", encoding="ascii", newline="\n") as f:
        f.write(source_hash() + "\n")
    print("tools/bin/dspadpcm.exe updated (%s)" % source_hash()[:12])


def read_wav(path):
    w = wave.open(path)
    if w.getsampwidth() != 2:
        raise ValueError(path + ": 16-bit WAV only")
    rate, channels = w.getframerate(), w.getnchannels()
    return rate, split_channels(w.readframes(w.getnframes()), channels)


def split_channels(raw, channels):
    """PCM de 16 bits intercalado -> um array('h') por canal (array, e não lista: a música tem milhões de
    amostras)."""
    samples = array.array("h")
    samples.frombytes(raw[:len(raw) // 2 * 2])
    if sys.byteorder != "little":
        samples.byteswap()
    return [samples[c::channels] for c in range(channels)]


def read_mp3(path, ffmpeg, mono):
    """Decodifica com o ffmpeg para PCM de 16 bits na taxa original."""
    probe = subprocess.run([ffmpeg, "-hide_banner", "-i", path], capture_output=True, text=True,
                           encoding="utf-8", errors="replace").stderr
    rate = None
    for part in probe.split(","):
        part = part.strip()
        if part.endswith(" Hz"):
            rate = int(part[:-3])
            break
    channels = 1 if mono else 2
    raw = subprocess.run([ffmpeg, "-v", "error", "-i", path, "-f", "s16le", "-acodec", "pcm_s16le",
                          "-ac", str(channels), "-"], capture_output=True, check=True).stdout
    return rate, split_channels(raw, channels)


def decode(vrs):
    """Decodificador DSP-ADPCM de referência (para --verify)."""
    data = open(vrs, "rb").read()
    _, _, channels, rate, count, _, size = struct.unpack("<4sHHIIII", data[:24])
    out = []
    pos = 24 + 40 * 2
    for c in range(channels):
        coefs = struct.unpack("<16h", data[24 + 40 * c:24 + 40 * c + 32])
        while pos % 32:
            pos += 1
        frames = data[pos:pos + size]
        pos += size
        h1 = h2 = 0
        pcm = []
        for f in range(0, len(frames), 8):
            ps = frames[f]
            c1, c2 = coefs[(ps >> 4) * 2], coefs[(ps >> 4) * 2 + 1]
            scale = 1 << (ps & 15)
            for b in frames[f + 1:f + 8]:
                for nib in (b >> 4, b & 15):
                    n = nib - 16 if nib >= 8 else nib
                    v = ((n * scale) << 11) + 1024 + c1 * h1 + c2 * h2
                    v = max(-32768, min(32767, v >> 11))
                    pcm.append(v)
                    h2, h1 = h1, v
        out.append(pcm[:count])
    return rate, out


def snr(ref, got):
    import math
    sig = sum(x * x for x in ref) or 1
    err = sum((a - b) ** 2 for a, b in zip(ref, got)) or 1
    return 10 * math.log10(sig / err)


def rom_loops():
    """Os pontos de laço das músicas da ROM: nome (relativo, sem extensão) -> amostra."""
    path = os.path.join(ROM_SOUND, "loops.txt")
    out = {}
    if os.path.exists(path):
        for line in open(path, encoding="utf-8"):
            if line.strip() and not line.startswith("#"):
                name, point = line.rstrip("\n").rsplit(" ", 1)
                out[name] = int(point)
    return out


def jobs():
    """(fonte, destino relativo ao romfs, ponto do laço, da ROM?), a pasta do usuário por cima da da ROM."""
    found = {}
    loops = rom_loops()
    for root, from_rom in ((ROM_SOUND, True), (SOUND, False)):
        if not os.path.isdir(root):
            continue
        for d, _, files in os.walk(root):
            for f in sorted(files):
                if f.endswith((".wav", ".mp3")):
                    src = os.path.join(d, f)
                    rel = os.path.splitext(os.path.relpath(src, root))[0]
                    key = rel.replace("\\", "/")
                    loop = loops.get(key, 0) if from_rom else 0
                    found[key.replace(" ", "_").lower()] = (src, os.path.join("sound", rel.replace(" ", "_") + ".vrs"),
                                                            loop, from_rom)
    return found.values()


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    if "--stamp-prebuilt" in sys.argv:
        stamp_prebuilt()
        return
    out = os.path.abspath(sys.argv[1])
    force = "--force" in sys.argv
    verify = "--verify" in sys.argv
    ffmpeg = find_ffmpeg()
    if not os.path.isdir(SOUND) and not os.path.isdir(ROM_SOUND):
        print("sounds: no ROM sounds (tools/rom_sounds.py, needs BizHawk) and no %s folder; the game will have no "
              "sound" % SOUND)
        return
    encoder = find_encoder()
    if not encoder:
        print("sounds: no encoder (tools/bin/dspadpcm.exe does not match the source and it could not be compiled); "
              "the game will have no sound")
        return
    os.makedirs(TMP, exist_ok=True)
    stamp = max(os.path.getmtime(os.path.abspath(__file__)), os.path.getmtime(encoder))
    loops_file = os.path.join(ROM_SOUND, "loops.txt")
    #ao lado do romfs, não dentro (são caminhos desta máquina)
    sources_file = os.path.join(os.path.dirname(out), os.path.basename(out) + "_sound_sources.txt")
    previous = {}
    if os.path.exists(sources_file):
        for line in open(sources_file, encoding="utf-8"):
            rel, _, src = line.rstrip("\n").partition("\t")
            previous[rel] = src
    sources = []
    listed, done, skipped, from_rom = [], 0, 0, 0
    for src, rel, loop, rom in sorted(jobs(), key=lambda j: j[1]):
        dst = os.path.join(out, rel)
        is_mp3 = src.endswith(".mp3")
        if is_mp3 and not ffmpeg:
            skipped += 1
            continue
        listed.append(rel.replace("\\", "/"))
        sources.append(rel.replace("\\", "/") + "\t" + src)
        from_rom += rom
        newest = max(os.path.getmtime(src), stamp, os.path.getmtime(loops_file) if rom and os.path.exists(loops_file) else 0)
        #a fonte pode ter trocado (a do usuário saiu e voltou a da ROM): refaz também se o .vrs for mais novo que ela
        #mas veio de outra fonte (o registro em build/romfs_sound_sources.txt)
        if not force and not verify and os.path.exists(dst) and os.path.getmtime(dst) >= newest \
                and previous.get(rel.replace("\\", "/")) == src:
            continue
        if is_mp3:
            mono = os.path.relpath(src, SOUND).split(os.sep)[0] in MONO_MP3
            rate, channels = read_mp3(src, ffmpeg, mono)
        else:
            rate, channels = read_wav(src)
        pcm_files = []
        for c, samples in enumerate(channels):
            p = os.path.join(TMP, "channel%d.pcm" % c)
            with open(p, "wb") as f:
                f.write(samples.tobytes() if sys.byteorder == "little" else struct.pack("<%dh" % len(samples), *samples))
            pcm_files.append(p)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        subprocess.run([encoder, dst, str(rate), str(loop)] + pcm_files, check=True)
        done += 1
        if verify:
            seconds = len(channels[0]) / rate
            if seconds <= VERIFY_SECONDS:
                _, decoded = decode(dst)
                quality = "SNR %5.1f dB" % min(snr(a, b) for a, b in zip(channels, decoded))
            else:
                quality = "(long: SNR not measured)"
            print("  %-48s %5d Hz %d channel(s) %7.2f s  %s" % (rel, rate, len(channels), seconds, quality))
    #Um som que saiu das duas fontes (por exemplo a vinheta do logo, sem a ROM japonesa) sai também do romfs: o jogo
    #abre alguns pelo caminho, sem o index.txt. Só os que este script gerou (o registro anterior), não os do motor.
    gone = 0
    for rel in set(previous) - set(listed):
        path = os.path.join(out, rel)
        if os.path.exists(path):
            os.remove(path)
            gone += 1
    with open(os.path.join(out, "sound", "index.txt"), "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(listed) + "\n")
    with open(sources_file, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(sources) + "\n")
    print("sounds: %d converted, %d in total (%d from the ROM, %d from the %s folder)%s%s" % (
        done, len(listed), from_rom, len(listed) - from_rom, SOUND,
        ", %d MP3 skipped (no ffmpeg)" % skipped if skipped else "",
        ", %d removed (no source)" % gone if gone else ""))


if __name__ == "__main__":
    main()
