@echo off
setlocal
set "Project=%~dp0.."
set "BuildDir=%~1"
if not defined BuildDir set "BuildDir=%Project%\Saved\Verification\Event"
for %%I in ("%BuildDir%") do set "BuildDir=%%~fI"
for %%I in ("%Project%") do set "Project=%%~fI"
for /f "usebackq tokens=*" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDir=%%I"
if not defined VSDir exit /b 2
call "%VSDir%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -no_logo
if errorlevel 1 exit /b 2
if not exist "%BuildDir%" mkdir "%BuildDir%"
pushd "%BuildDir%" || exit /b 3
set "Core=%Project%\Source\OddDerby\Core"
cl /nologo /std:c++17 /utf-8 /O2 /W4 /WX /EHsc /MT /I"%Core%" "%Project%\Tests\EventRaceChecks.cpp" "%Core%\EventRace.cpp" "%Core%\DerbyCore.cpp" "%Core%\DerbyRules.cpp" "%Core%\DerbySave.cpp" /Fe:EventRaceChecks.exe
if errorlevel 1 exit /b 4
EventRaceChecks.exe "%BuildDir%" "%~2" "%~3"
set "TestResult=%errorlevel%"
popd
exit /b %TestResult%
