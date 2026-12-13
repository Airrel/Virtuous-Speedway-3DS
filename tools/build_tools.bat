@echo off
rem Compila as ferramentas de PC dos conversores (MSVC de qualquer Visual Studio com C++) em build\tools:
rem   dspadpcm.exe  codificador DSP-ADPCM do tools/convert_sounds.py (Docs/03_Data.md).
rem O convert_sounds.py chama este .bat sozinho quando o .exe falta ou o fonte mudou. O Visual Studio vem do vswhere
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
cl /nologo /std:c++17 /O2 /EHsc /utf-8 /W3 /Fo"%O%\\" /Fe"%O%\dspadpcm.exe" "%A%\tools\dspadpcm\dspadpcm.cpp" >nul || exit /b 1
echo Compilado: %O%\dspadpcm.exe
exit /b 0
:novc
echo Sem Visual Studio com C++ (ou defina VR_VCVARS)
exit /b 1
