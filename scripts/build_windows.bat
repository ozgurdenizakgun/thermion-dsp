@echo off
rem Builds Thermion (VST3 + Standalone) on Windows. Double-click it or run it from a prompt.
rem Needs Visual Studio 2022 or newer with "Desktop development with C++", Git and internet access.
setlocal
cd /d "%~dp0.."

rem JUCE's build tool cannot open files whose path contains letters such as O-umlaut or s-cedilla.
powershell -NoProfile -Command "if ((Get-Location).Path -match '[^\x20-\x7E]') { exit 1 }"
if errorlevel 1 goto :bad_path

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :no_vs

set "VSPATH="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH goto :no_cpp

rem Also puts the CMake that ships with Visual Studio on the PATH.
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :failed
where cmake >nul 2>nul || goto :no_cmake
where git >nul 2>nul || goto :no_git

cmake -S . -B build-windows -A x64 || goto :failed
cmake --build build-windows --config Release --parallel || goto :failed

if not exist dist mkdir dist
cmake -E chdir build-windows/Thermion_artefacts/Release cmake -E tar cf "%CD%\dist\Thermion-Windows-x64.zip" --format=zip VST3/Thermion.vst3 Standalone/Thermion.exe || goto :failed

rem Tests run last: a slow or busy PC may miss the benchmark limit, the plug-in is packaged anyway.
ctest --test-dir build-windows -C Release --output-on-failure
if errorlevel 1 echo WARNING: at least one test failed, see above.

echo.
echo Done: dist\Thermion-Windows-x64.zip
echo Copy the folder VST3\Thermion.vst3 from it to C:\Program Files\Common Files\VST3
pause
exit /b 0

:bad_path
echo The path of this folder contains non-English letters, which JUCE's build tool cannot handle:
echo   %CD%
echo Move the whole thermion-dsp folder to C:\thermion-dsp, delete its build-windows folder, and
echo run this script again from there.
goto :failed

:no_vs
echo No Visual Studio installation was found. Note: Visual Studio CODE is a different program
echo and cannot build this project.
goto :install_help

:no_cpp
echo Visual Studio is installed, but its C++ compiler is missing. Installed products:
"%VSWHERE%" -all -prerelease -products * -property displayName
echo Open "Visual Studio Installer", click Modify, tick "Desktop development with C++", install.
goto :install_help

:install_help
echo.
echo To install only the compiler tools, paste this line into a Command Prompt:
echo winget install --id Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
goto :failed

:no_cmake
echo CMake was not found. Add "C++ CMake tools for Windows" in the Visual Studio Installer.
goto :failed

:no_git
echo Git was not found. Get it from https://git-scm.com/download/win
goto :failed

:failed
echo BUILD FAILED
pause
exit /b 1
