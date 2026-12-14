@echo off
rem Compila as ferramentas de PC dos conversores (MSVC de qualquer Visual Studio com C++) em build\tools:
rem   dspadpcm.exe  codificador DSP-ADPCM do tools/convert_sounds.py (Docs/03_Data.md).
rem Quem só monta o jogo não precisa disto: o .exe vem pronto em tools\bin. O convert_sounds.py chama este .bat
rem sozinho só quando o fonte não bate com o pronto. /MT liga o runtime no .exe, para o pronto rodar em qualquer PC. O Visual Studio vem do vswhere
rem (o instalador do VS o põe sempre no mesmo lugar); VR_VCVARS escolhe outro vcvars64.bat.
setlocal
set "VC=%VR_VCVARS%"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
if not "%VC%"=="" goto havevc
if not exist "%VSWHERE%\vswhere.exe" goto novc
rem Roda de dentro da pasta dele: o "(x86)" do caminho quebraria os parênteses do for.
pushd "%VSWHERE%"
for /f "usebackq delims=" %%i in (`.\vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VC=%%i\VC\Auxiliary\Build\vcvars64.bat"
popd
if "%VC%"=="" goto novc
:havevc
echo Visual Studio: %VC%
set A=%~dp0..
set O=%A%\build\tools
if not exist "%O%" mkdir "%O%"
call "%VC%" >nul 2>nul || exit /b 1
rem A saída do cl aparece: sem ela, um erro (por exemplo "float.h" faltando, quando o Windows SDK não foi instalado
rem junto do Visual Studio) passaria calado.
cl /nologo /std:c++17 /O2 /MT /D_CRT_SECURE_NO_WARNINGS /EHsc /utf-8 /W3 /Fo"%O%\\" /Fe"%O%\dspadpcm.exe" "%A%\tools\dspadpcm\dspadpcm.cpp" || goto clfail
echo Compiled: %O%\dspadpcm.exe
exit /b 0
:clfail
echo Compiling dspadpcm failed (Visual Studio needs "Desktop development with C++", with the Windows SDK)
exit /b 1
:novc
echo No Visual Studio with C++ (or set VR_VCVARS)
exit /b 1
