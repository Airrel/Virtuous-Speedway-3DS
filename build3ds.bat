@echo off
rem Build do VirtuousSpeedway3D para o 3DS (README.md, Docs/02_Build.md). Saída: build\VirtuousSpeedway3D.3dsx.
rem Este .bat só acha o Python e chama o tools\build.py, que faz o resto. As configurações (opcionais) ficam no
rem build.ini; o modelo comentado é o build.example.ini. Pode ser aberto com dois cliques.
rem Uso: build3ds.bat [clean]
setlocal
set "A=%~dp0"
rem Dois cliques: o cmd foi aberto com /c só para este .bat (o build.py, com pause = auto, espera uma tecla no fim).
set "DC="
echo %cmdcmdline% | findstr /i /c:"%~nx0" >nul && echo %cmdcmdline% | findstr /i /c:" /c " >nul && set "DC=--double-click"
rem O Python: VR_PYTHON, a chave python do build.ini, o py (instalador do python.org) ou o python do PATH. Os dois
rem últimos são testados rodando, porque o "python" que o Windows traz sem Python instalado só abre a Microsoft Store.
set "PY=%VR_PYTHON%"
if "%PY%"=="" if exist "%A%build.ini" for /f "usebackq eol=; tokens=1,* delims== " %%a in ("%A%build.ini") do if /i "%%a"=="python" set "PY="%%b""
if "%PY%"=="" py -3 -c "import sys" >nul 2>nul && set "PY=py -3"
if "%PY%"=="" python -c "import sys" >nul 2>nul && set "PY=python"
if "%PY%"=="" goto nopy
%PY% -I "%A%tools\build.py" %1 %DC%
exit /b %errorlevel%
:nopy
echo Python 3 was not found. Install it from https://www.python.org (keep the "py launcher" option), or set its
echo path in build.ini:  [paths]  python = C:\...\python.exe  (copy build.example.ini to build.ini to start).
if defined DC pause
exit /b 1
