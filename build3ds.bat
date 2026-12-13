@echo off
rem Build do VirtuousSpeedway3D para o 3DS (Docs/02_Build.md). Saída: build\VirtuousSpeedway3D.3dsx.
rem Precisa só do devkitPro (com "3DS Development") e do Python 3, mais a sua ROM em rom\ (README.md).
rem   1. sem a pasta extracted\, roda o tools\extractor.py (acha as ROMs pelo MD5);
rem   2. monta build\romfs (tools\make_romfs.py) e chama o make do msys2 do devkitPro.
rem Uso: build3ds.bat [clean]
rem Caminhos desta máquina vão no build3ds.local.bat (fora do git), se existir: DEVKITPRO_WIN (o devkitPro, padrão
rem C:\devkitPro), VR_DEPLOY (pasta para onde copiar o .3dsx), VR_FFMPEG, VR_PYTHON, VR_SOUND, VR_ROM_DIR, VR_EXTRACTED.
setlocal
set "A=%~dp0"
if exist "%A%build3ds.local.bat" call "%A%build3ds.local.bat"
set "DKP=%DEVKITPRO_WIN%"
if "%DKP%"=="" set "DKP=C:\devkitPro"
if not exist "%DKP%\msys2\usr\bin\bash.exe" goto nodkp
set "PY=%VR_PYTHON%"
if "%PY%"=="" where py >nul 2>nul && set "PY=py -3"
if "%PY%"=="" where python >nul 2>nul && set "PY=python"
if "%PY%"=="" goto nopy
set "EX=%VR_EXTRACTED%"
if "%EX%"=="" set "EX=%A%extracted"
if "%1"=="clean" goto make
if exist "%EX%\Tables\Physics.json" goto romfs
echo Extraindo os dados da ROM (so na primeira vez)...
%PY% -I "%A%tools\extractor.py" || exit /b 1
:romfs
%PY% -I "%A%tools\make_romfs.py" "%A%build\romfs" || exit /b 1
:make
set "U=%A:\=/%"
set "U=/%U::=%"
"%DKP%\msys2\usr\bin\bash.exe" -lc "export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM; cd \"%U%\" && make %1" || exit /b 1
if "%1"=="clean" exit /b 0
if "%VR_DEPLOY%"=="" exit /b 0
if not exist "%VR_DEPLOY%" mkdir "%VR_DEPLOY%"
copy /y "%A%build\VirtuousSpeedway3D.3dsx" "%VR_DEPLOY%\" >nul || exit /b 1
echo copiado para %VR_DEPLOY%
exit /b 0
:nodkp
echo Falta o devkitPro em %DKP% (instale com "3DS Development" ou defina DEVKITPRO_WIN no build3ds.local.bat)
exit /b 1
:nopy
echo Falta o Python 3 (python.org; ou defina VR_PYTHON no build3ds.local.bat)
exit /b 1
