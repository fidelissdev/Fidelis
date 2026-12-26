@echo off
cd /d "%~dp0"
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSW%" goto novs
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS goto novs
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
del FidelisOptimizer.exe 2>nul
rc /nologo app.rc || goto erro
cl /nologo /O1 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE main.cpp app.res /Fe:FidelisOptimizer.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:NO || goto erro
set "ISCC="
for %%p in ("%ProgramFiles(x86)%\Inno Setup 6" "%ProgramFiles%\Inno Setup 6" "%LOCALAPPDATA%\Programs\Inno Setup 6" "%ProgramFiles%\Inno Setup 7" "%ProgramFiles(x86)%\Inno Setup 7") do if exist "%%~p\ISCC.exe" set "ISCC=%%~p\ISCC.exe"
if not defined ISCC (echo Instale o Inno Setup e rode de novo. & goto fim)
"%ISCC%" setup.iss || goto erro
echo Pronto: FidelisOptimizer_Setup.exe
goto fim
:novs
echo Instale o Visual Studio Build Tools com "Desenvolvimento para desktop com C++".
goto fim
:erro
echo Falhou. Copie a mensagem de erro acima.
:fim
pause
