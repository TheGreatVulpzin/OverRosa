@echo off
rem Builds work\spring_lab\spring_sim.dll (64 bit) from the sources of the game. Run it from any folder.
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0\..\.."
if not exist work\spring_lab mkdir work\spring_lab
cl /nologo /O2 /W4 /LD /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc/common tools\spring_lab\spring_sim.c src\common\skin_spring.c src\common\skin_clip.c src\common\skin_pose.c src\common\media_check.c src\common\dds_decode.c /Fo:work\spring_lab\ /Fe:work\spring_lab\spring_sim.dll
