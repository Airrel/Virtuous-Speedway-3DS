"""As pastas que as ferramentas do port usam (Docs/02_Build.md). O projeto se monta sozinho: tudo fica dentro da
pasta dele, e cada pasta pode ser trocada por uma variável de ambiente.

  rom/        as ROMs do usuário (.32x; a USA é obrigatória, a JP opcional), achadas pelo MD5     VR_ROM_DIR
  extracted/  a saída do tools/extractor.py (derivada da ROM: nunca vai para o repositório)       VR_EXTRACTED
  sound/      os sons (WAV/MP3) que o usuário tiver; sem ela, o jogo sai sem som                  VR_SOUND

  BizHawk*/   o BizHawk do usuário, que grava os sons da ROM (tools/rom_sounds.py)            VR_BIZHAWK

PRIVATE é uma pasta opcional do autor, fora do repositório, com material de referência: as ROMs, as gravações do
original, os traces golden, o emulador e o BizHawk, usados pelos testes do autor (e, na falta dos da pasta do projeto, pelos
sons). Vem de VR_PRIVATE ou, se ela estiver ali, da pasta acima do projeto; em outras máquinas é None, e as
ferramentas que dependem dela avisam e param.
Uso: sys.path.insert(0, <pasta tools>) e import vrpaths (com python -I a pasta do script não entra no caminho).
"""
import hashlib
import os

ARM = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))


def _folder(variable, default):
    return os.path.abspath(os.environ.get(variable) or default)


def _private():
    p = os.environ.get("VR_PRIVATE")
    if p:
        return os.path.abspath(p)
    up = os.path.normpath(os.path.join(ARM, ".."))
    return up if os.path.isdir(os.path.join(up, "LAB")) else None


PRIVATE = _private()
ROM_DIR = _folder("VR_ROM_DIR", os.path.join(ARM, "rom"))
EXTRACTED = _folder("VR_EXTRACTED", os.path.join(ARM, "extracted"))
#Sem a pasta sound/ do projeto, usa os sons da pasta privada, se ela existir.
_sound = os.path.join(ARM, "sound")
if not os.environ.get("VR_SOUND") and not os.path.isdir(_sound) and PRIVATE:
    _sound = os.path.join(PRIVATE, "Assets", "Sound")
SOUND = _folder("VR_SOUND", _sound)

ROM_USA_MD5 = "72b1ad0f949f68da7d0a6339ecd51a3f"   #Virtua Racing Deluxe (USA)
ROM_JP_MD5 = "08cae0a96d9ee07001c6e1c247d407c6"    #Virtua Racing Deluxe (Japan)


def private(*parts):
    """Um caminho dentro da pasta privada (PRIVATE), ou None se ele não existir nesta máquina."""
    if not PRIVATE:
        return None
    p = os.path.join(PRIVATE, *parts)
    return p if os.path.exists(p) else None


def require_private(*parts):
    """Como private(), mas para as ferramentas que só existem na máquina do autor: sem o caminho, explica e sai."""
    p = private(*parts)
    if p is None:
        raise SystemExit("Esta ferramenta precisa de %s, da pasta privada do autor (VR_PRIVATE): não faz "
                         "parte do repositório." % "/".join(parts))
    return p


def emulator():
    """A pasta do Azahar portátil (VR_EMULATOR, ou Tools/Emulator da pasta privada), para os testes no emulador."""
    import glob
    if os.environ.get("VR_EMULATOR"):
        return os.path.abspath(os.environ["VR_EMULATOR"])
    found = glob.glob(os.path.join(require_private("Tools", "Emulator"), "azahar*-windows"))
    if not found:
        raise SystemExit("Sem o Azahar em Tools/Emulator (ou defina VR_EMULATOR)")
    return found[0]


def bizhawk():
    """A pasta do BizHawk (com o EmuHawk.exe) que grava os sons da ROM (tools/rom_sounds.py): VR_BIZHAWK, ou uma pasta
    BizHawk* dentro do projeto, ou uma da pasta de referência da pasta privada. None se não houver."""
    import glob
    candidates = [os.environ["VR_BIZHAWK"]] if os.environ.get("VR_BIZHAWK") else []
    candidates += sorted(glob.glob(os.path.join(ARM, "BizHawk*")), reverse=True)
    if PRIVATE:
        candidates += sorted(glob.glob(os.path.join(PRIVATE, "LAB", "Reference", "BizHawk*")), reverse=True)
    for c in candidates:
        if os.path.isfile(os.path.join(c, "EmuHawk.exe")):
            return os.path.abspath(c)
    return None


def find_rom(md5, folders=None):
    """A ROM com esse MD5 numa das pastas (padrão: rom/ e a pasta de referência da pasta privada), qualquer nome."""
    if folders is None:
        folders = [ROM_DIR] + ([os.path.join(PRIVATE, "LAB", "Reference")] if PRIVATE else [])
    for folder in folders:
        if not os.path.isdir(folder):
            continue
        for name in sorted(os.listdir(folder)):
            path = os.path.join(folder, name)
            if name.lower().endswith((".32x", ".bin")) and os.path.isfile(path) and os.path.getsize(path) < (16 << 20):
                with open(path, "rb") as f:
                    if hashlib.md5(f.read()).hexdigest() == md5:
                        return path
    return None
