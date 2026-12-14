"""O build do VirtuousSpeedway3D (Docs/02_Build.md), chamado pelo build3ds.bat. Saída: build/VirtuousSpeedway3D.3dsx.
  1. confere o build.ini (avisa de chaves desconhecidas) e o devkitPro;
  2. sem a extração da ROM, roda o tools/extractor.py (acha as ROMs pelo MD5);
  3. monta build/romfs (tools/make_romfs.py: sons, modelos, texturas, tabelas);
  4. chama o make no msys2 do devkitPro e, com a chave deploy, copia o .3dsx.
As mensagens são em inglês: é o que quem monta o jogo lê. A lógica fica aqui, e não no .bat, porque o batch não
lê .ini direito nem dá mensagens de erro claras.

Uso: python -I build.py [clean] [--double-click]
  clean           apaga a saída do make (não toca em extracted/ nem em build/romfs)
  --double-click  o build3ds.bat foi aberto com dois cliques (com pause = auto, espera uma tecla no fim)
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)   #com python -I a pasta do script não entra no caminho
import vrpaths  # noqa: E402
from vrpaths import ARM, EXTRACTED, ROM_DIR, ROM_USA_MD5  # noqa: E402

OUTPUT = os.path.join(ARM, "build", "VirtuousSpeedway3D.3dsx")
DEVKITPRO_URL = "https://github.com/devkitPro/installer/releases"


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


def deploy():
    folder = vrpaths.path_setting("deploy")
    if not folder:
        return
    os.makedirs(folder, exist_ok=True)
    shutil.copy2(OUTPUT, folder)
    print("Copied to " + folder)


def build(clean):
    check_settings()
    bash = find_bash()
    if clean:
        make(bash, "clean")
        return
    prepare_data()
    make(bash, "")
    print("\nDone: build\\VirtuousSpeedway3D.3dsx (copy it to sdmc:/3ds/ and open it from the Homebrew Launcher)")
    deploy()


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
