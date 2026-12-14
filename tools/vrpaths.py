r"""As pastas e os programas que as ferramentas do port usam (Docs/02_Build.md). Tudo tem um padrão dentro da pasta do
projeto ou no lugar de instalação comum; o build.ini (opcional, fora do git; modelo comentado em build.example.ini)
troca o que tiver uma linha para isso. Nada é adivinhado procurando pastas: o que não é padrão vem do build.ini.

  chave      padrão                                 para que serve
  devkitpro  C:\devkitPro                           o devkitPro (make, tex3ds)
  python     py -3 ou python do PATH                o Python (só o build3ds.bat lê esta)
  rom        rom/                                   as ROMs (.32x; a USA é obrigatória, a JP opcional), achadas pelo MD5
  extracted  extracted/                             a saída do tools/extractor.py (derivada da ROM)
  sound      sound/                                 os sons próprios (WAV/MP3), que substituem os da ROM pelo nome
  bizhawk    a pasta BizHawk* dentro do projeto     o BizHawk, que grava os sons da ROM (tools/rom_sounds.py)
  ffmpeg     o ffmpeg do PATH                       decodifica os MP3 da pasta sound/
  vcvars     o Visual Studio achado pelo vswhere    só para recompilar o codificador (tools/build_tools.bat)
  deploy     (nenhum)                               pasta para onde copiar o .3dsx (e o .cia) depois do build
  pause      auto                                   esperar uma tecla no fim: yes, no ou auto (só com dois cliques)
  cia        no                                     gerar também o .cia (instalável no menu HOME): yes ou no
  makerom    tools/bin/makerom.exe ou o do PATH     monta o .cia
  bannertool tools/bin/bannertool.exe ou o do PATH  monta o banner do .cia
  emulator   (nenhum)                               o Azahar portátil dos testes do autor (tests/)
  private    (nenhum)                               a pasta privada do autor, com o material de referência dos testes

Os caminhos relativos são relativos à pasta do projeto. Cada chave também pode vir de uma variável de ambiente (ENV,
abaixo), que vale acima do build.ini: é para scripts e testes, não para o uso normal.
Uso: sys.path.insert(0, <pasta tools>) e import vrpaths (com python -I a pasta do script não entra no caminho).
"""
import configparser
import glob
import hashlib
import os
import shutil

ARM = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
CONFIG = os.path.join(ARM, "build.ini")
ENV = {"devkitpro": "DEVKITPRO_WIN", "python": "VR_PYTHON", "rom": "VR_ROM_DIR", "extracted": "VR_EXTRACTED",
       "sound": "VR_SOUND", "bizhawk": "VR_BIZHAWK", "ffmpeg": "VR_FFMPEG", "vcvars": "VR_VCVARS",
       "deploy": "VR_DEPLOY", "pause": "VR_PAUSE", "emulator": "VR_EMULATOR", "private": "VR_PRIVATE",
       "cia": "VR_CIA", "makerom": "VR_MAKEROM", "bannertool": "VR_BANNERTOOL"}


def _read_config():
    """As linhas do build.ini, chave -> valor (as seções só organizam o arquivo). Valores vazios contam como ausentes."""
    if not os.path.exists(CONFIG):
        return {}
    parser = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=(";", "#"))
    with open(CONFIG, encoding="utf-8-sig") as f:
        parser.read_file(f)
    values = {}
    for section in parser.sections():
        for key, value in parser.items(section):
            value = value.strip().strip('"')
            if value:
                values[key.lower()] = value
    return values


SETTINGS = _read_config()


def unknown_settings():
    """As chaves do build.ini que nenhuma ferramenta lê (um erro de digitação, provavelmente)."""
    return sorted(k for k in SETTINGS if k not in ENV)


def setting(key, default=None):
    """O valor de uma chave: a variável de ambiente, senão o build.ini, senão o padrão."""
    return os.environ.get(ENV[key]) or SETTINGS.get(key) or default


def path_setting(key, default=None):
    """Como setting(), para caminhos: relativos à pasta do projeto, devolvidos absolutos (ou None)."""
    value = setting(key)
    if not value:
        return os.path.abspath(default) if default else None
    return os.path.abspath(os.path.join(ARM, os.path.expandvars(value)))


PRIVATE = path_setting("private")
ROM_DIR = path_setting("rom", os.path.join(ARM, "rom"))
EXTRACTED = path_setting("extracted", os.path.join(ARM, "extracted"))
SOUND = path_setting("sound", os.path.join(ARM, "sound"))

ROM_USA_MD5 = "72b1ad0f949f68da7d0a6339ecd51a3f"   #Virtua Racing Deluxe (USA)
ROM_JP_MD5 = "08cae0a96d9ee07001c6e1c247d407c6"    #Virtua Racing Deluxe (Japan)


def devkitpro():
    return path_setting("devkitpro", r"C:\devkitPro")


def ffmpeg():
    """O ffmpeg do build.ini, ou o do PATH, ou None."""
    return path_setting("ffmpeg") or shutil.which("ffmpeg")


def tool(key):
    """Um programa do build do .cia (chaves makerom e bannertool): o do build.ini, senão o de tools/bin, senão o do
    PATH, ou None."""
    p = path_setting(key)
    if p:
        return p if os.path.isfile(p) else None
    bundled = os.path.join(ARM, "tools", "bin", key + ".exe")
    return bundled if os.path.isfile(bundled) else shutil.which(key)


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
        raise SystemExit("This tool needs %s, from the author's private folder (the 'private' setting in "
                         "build.ini): it is not part of the repository." % "/".join(parts))
    return p


def emulator():
    """A pasta do Azahar portátil dos testes no emulador (chave emulator)."""
    p = path_setting("emulator")
    if not p or not os.path.isdir(p):
        raise SystemExit("The emulator tests need the 'emulator' setting in build.ini (the Azahar portable folder)")
    return p


def bizhawk():
    """A pasta do BizHawk (com o EmuHawk.exe) que grava os sons da ROM (tools/rom_sounds.py): a chave bizhawk, ou uma
    pasta BizHawk* dentro do projeto (o passo a passo do README: basta extrair o zip ali). None se não houver."""
    p = path_setting("bizhawk")
    candidates = [p] if p else sorted(glob.glob(os.path.join(ARM, "BizHawk*")), reverse=True)
    for c in candidates:
        if os.path.isfile(os.path.join(c, "EmuHawk.exe")):
            return os.path.abspath(c)
    return None


def find_rom(md5, folders=None):
    """A ROM com esse MD5 numa das pastas (padrão: a pasta rom), qualquer nome."""
    if folders is None:
        folders = [ROM_DIR]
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
