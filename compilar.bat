@echo off
rem Compila Mastermind 2 con Visual Studio (necesita la carga "Desarrollo para el escritorio con C++")
setlocal
cd /d "%~dp0"
set LOG=%~dp0build-log.txt
echo Mastermind 2 - compilacion > "%LOG%"
set VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe
if not exist "%VSWHERE%" goto novs
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VSPATH=%%i
if "%VSPATH%"=="" goto novs
call "%VSPATH%\Common7\Tools\VsDevCmd.bat" -arch=x64 >> "%LOG%" 2>&1
echo === CONFIGURAR === >> "%LOG%"
cmake -B build -A x64 >> "%LOG%" 2>&1
if errorlevel 1 goto fail
echo === COMPILAR === >> "%LOG%"
cmake --build build --config Release --parallel >> "%LOG%" 2>&1
if errorlevel 1 goto fail
if exist dist rmdir /s /q dist
xcopy /e /i /y "build\Mastermind2_artefacts\Release\VST3\Mastermind 2.vst3" "dist\Mastermind 2.vst3" >> "%LOG%" 2>&1
echo LISTO: el plugin esta en la carpeta dist
pause
exit /b 0
:novs
echo No se encontro Visual Studio con "Desarrollo para el escritorio con C++". >> "%LOG%"
echo No se encontro Visual Studio con "Desarrollo para el escritorio con C++".
pause
exit /b 1
:fail
echo Fallo la compilacion. Revisa build-log.txt
pause
exit /b 1
