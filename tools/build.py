"""O build do VirtuousSpeedway3D (Docs/02_Build.md), chamado pelo build3ds.bat. Saída: build/VirtuousSpeedway3D.3dsx e,
com cia = yes no build.ini, build/VirtuousSpeedway3D.cia.
  1. confere o build.ini (avisa de chaves desconhecidas) e o devkitPro;
  2. sem a extração da ROM, roda o tools/extractor.py (acha as ROMs pelo MD5);
  3. monta build/romfs (tools/make_romfs.py: sons, modelos, texturas, tabelas);
  4. chama o make no msys2 do devkitPro;
  5. com cia = yes, monta o .cia (bannertool e makerom, VirtuousSpeedway3D.rsf) com o mesmo .elf e o mesmo romfs;
  6. com a chave deploy, copia o .3dsx (e o .cia).
As mensagens são em inglês: é o que quem monta o jogo lê. A lógica fica aqui, e não no .bat, porque o batch não
lê .ini direito nem dá mensagens de erro claras.

Uso: python -I build.py [clean] [--double-click]
  clean           apaga a saída do make (não toca em extracted/ nem em build/romfs)
  --double-click  o build3ds.bat foi aberto com dois cliques (com pause = auto, espera uma tecla no fim)
"""
import os
import re
import shutil
import subprocess
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
import vrpaths  # noqa: E402
from vrpaths import ARM, EXTRACTED, ROM_DIR, ROM_USA_MD5  # noqa: E402

NAME = "VirtuousSpeedway3D"
BUILD = os.path.join(ARM, "build")
OUTPUT = os.path.join(BUILD, NAME + ".3dsx")
CIA = os.path.join(BUILD, NAME + ".cia")
DEVKITPRO_URL = "https://github.com/devkitPro/installer/releases"
CIA_TOOLS = {"makerom": "https://github.com/3DSGuy/Project_CTR/releases",
             "bannertool": "https://github.com/diasurgical/bannertool/releases"}


class BuildError(Exception):
    pass


def run(cmd, **kw):
    """Roda um passo; a saída vai direto para o console. Um passo que falha já explicou o motivo."""
    if subprocess.run(cmd, **kw).returncode != 0:
        raise BuildError(None)


def python_tool(name, *args):
    run([sys.executable, "-I", os.path.join(HERE, name)] + list(args))


def msys_path(path):
    """D:\\a\\b -> /D/a/b, o caminho que o bash do msys2 entende."""
    drive, rest = os.path.splitdrive(path)
    return "/" + drive.rstrip(":") + rest.replace("\\", "/")


def check_settings():
    unknown = vrpaths.unknown_settings()
    if unknown:
        print("Warning: build.ini has settings no tool reads (typo?): " + ", ".join(unknown))


def find_bash():
    dkp = vrpaths.devkitpro()
    bash = os.path.join(dkp, "msys2", "usr", "bin", "bash.exe")
    if not os.path.isfile(bash):
        raise BuildError("devkitPro was not found in %s.\nInstall it with the \"3DS Development\" option (%s), or, if "
                         "it is somewhere else, set it in build.ini:\n  [paths]\n  devkitpro = <your devkitPro "
                         "folder>\n(copy build.example.ini to build.ini to start)." % (dkp, DEVKITPRO_URL))
    return bash


def prepare_data():
    if vrpaths.setting("rom") is None:
        os.makedirs(ROM_DIR, exist_ok=True)
    if not os.path.exists(os.path.join(EXTRACTED, "Tables", "Physics.json")):
        if not vrpaths.find_rom(ROM_USA_MD5):
            raise BuildError("Your ROM was not found. Put your copy of Virtua Racing Deluxe (USA), a .32x file "
                             "with MD5 %s, in:\n  %s\n(any file name; to use another folder, set rom in build.ini)."
                             % (ROM_USA_MD5, ROM_DIR))
        print("Extracting the game data from your ROM (first build only)...", flush=True)
        python_tool("extractor.py")
    python_tool("make_romfs.py", os.path.join(ARM, "build", "romfs"))


def make(bash, target):
    script = "export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM; cd \"%s\" && make %s" % (
        msys_path(ARM), target)
    run([bash, "-lc", script])


def want_cia():
    return (vrpaths.setting("cia") or "no").lower() in ("yes", "true", "1")


def cia_tools():
    """makerom e bannertool (vrpaths.tool), conferidos antes do build longo: sem eles, explica onde baixar."""
    found = {key: vrpaths.tool(key) for key in CIA_TOOLS}
    missing = [key for key, path in found.items() if not path]
    if missing:
        one = len(missing) == 1
        raise BuildError("cia = yes needs %s, which %s not found. Put %s in tools\\bin, or set %s path in build.ini."
                         "\nDownload: %s" % (" and ".join(missing), "was" if one else "were",
                                             " and ".join(k + ".exe" for k in missing), "its" if one else "their",
                                             "  ".join(CIA_TOOLS[k] for k in missing)))
    return found


def silent_wav(path):
    """O som do banner (o que o menu HOME toca ao escolher o jogo): meio segundo de silêncio, nada da ROM."""
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(22050)
        w.writeframes(bytes(22050))


def version_args():
    """O VERSION (0.8.0) na versão do título: o menu HOME e o FBI a mostram."""
    with open(os.path.join(ARM, "VERSION"), encoding="utf-8") as f:
        parts = (f.read().strip().split(".") + ["0", "0"])[:3]
    return ["-major", parts[0], "-minor", parts[1], "-micro", parts[2]]


def makefile_value(name):
    """Um valor do Makefile (APP_TITLE, APP_AUTHOR): os textos do ícone ficam num lugar só."""
    with open(os.path.join(ARM, "Makefile"), encoding="utf-8") as f:
        m = re.search(r"^%s\s*:=\s*(.+)$" % name, f.read(), re.M)
    return m.group(1).strip()


def cia_smdh(tools):
    """O ícone do .cia: o nome do jogo também no lugar da descrição. O menu HOME mostra a descrição (a long
    description do SMDH) como nome; o .smdh do .3dsx, do Makefile, leva a descrição de verdade para o Homebrew
    Launcher."""
    title = makefile_value("APP_TITLE")
    path = os.path.join(BUILD, NAME + "_cia.smdh")
    run([tools["bannertool"], "makesmdh", "-s", title, "-l", title, "-p", makefile_value("APP_AUTHOR"),
         "-i", os.path.join(ARM, makefile_value("APP_ICON")), "-r", "regionfree", "-f", "visible,allow3d,recordusage",
         "-o", path], stdout=subprocess.DEVNULL)
    return path


def make_cia(tools):
    """O .cia com o .elf e o romfs do .3dsx, um ícone próprio (cia_smdh) e a descrição do título em
    VirtuousSpeedway3D.rsf."""
    #O som do banner: Logo/Banner.wav (até 3 s, PCM 16-bit); sem ele, meio segundo de silêncio.
    wav = os.path.join(ARM, "Logo", "Banner.wav")
    bnr = os.path.join(BUILD, "banner.bnr")
    smdh = cia_smdh(tools)
    if not os.path.isfile(wav):
        wav = os.path.join(BUILD, "banner.wav")
        silent_wav(wav)
    run([tools["bannertool"], "makebanner", "-i", os.path.join(ARM, "Logo", "Banner.png"), "-a", wav, "-o", bnr],
        stdout=subprocess.DEVNULL)
    #makerom roda na pasta do projeto: o RootPath do romfs no .rsf é relativo a ela.
    run([tools["makerom"], "-f", "cia", "-o", CIA, "-target", "t", "-exefslogo",
         "-elf", os.path.join(BUILD, NAME + ".elf"), "-rsf", NAME + ".rsf",
         "-icon", smdh, "-banner", bnr] + version_args(), cwd=ARM)


def deploy(files):
    folder = vrpaths.path_setting("deploy")
    if not folder:
        return
    os.makedirs(folder, exist_ok=True)
    for f in files:
        shutil.copy2(f, folder)
    print("Copied to " + folder)


def build(clean):
    check_settings()
    bash = find_bash()
    if clean:
        make(bash, "clean")
        return
    tools = cia_tools() if want_cia() else None
    prepare_data()
    make(bash, "")
    outputs = [OUTPUT]
    print("\nDone: build\\%s.3dsx (copy it to sdmc:/3ds/ and open it from the Homebrew Launcher)" % NAME)
    if tools:
        print("Building the CIA...", flush=True)
        make_cia(tools)
        outputs.append(CIA)
        print("Done: build\\%s.cia (install it with FBI; it then shows up on the HOME Menu)" % NAME)
    deploy(outputs)


def should_pause(double_click):
    mode = (vrpaths.setting("pause") or "auto").lower()
    return mode in ("yes", "true", "1") or (mode == "auto" and double_click)


def main():
    sys.stdout.reconfigure(encoding="utf-8", errors="replace", line_buffering=True)
    double_click = "--double-click" in sys.argv
    code = 0
    try:
        build("clean" in sys.argv[1:])
    except BuildError as e:
        if e.args[0]:
            print(e.args[0])
        print("\nThe build stopped: see the message above.")
        code = 1
    except KeyboardInterrupt:
        code = 1
    if should_pause(double_click):
        try:
            input("Press Enter to close this window.")
        except EOFError:
            pass
    sys.exit(code)


if __name__ == "__main__":
    main()
