@echo off
rem Builds work\spring_lab\RML.exe, the launcher of RosaModelLab. Run it from any folder. Do not commit the exe.
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0\..\.."
if not exist work\spring_lab mkdir work\spring_lab
cl /nologo /O2 /W4 /utf-8 /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE tools\spring_lab\rml_launcher.c user32.lib /Fo:work\spring_lab\ /Fe:work\spring_lab\RML.exe /link /SUBSYSTEM:WINDOWS
