@echo off
rem Builds the benchmark program into build\bench: one folder that holds everything the program needs.
rem The folder needs no install. Put the folder "game" next to the program (a copy of the game data), or use --game.
setlocal
cd /d "%~dp0..\.."
set NET=%WINDIR%\Microsoft.NET\Framework\v4.0.30319
if not exist build\bench mkdir build\bench
"%NET%\csc.exe" /nologo /target:winexe /optimize+ /out:build\bench\overrosa_bench.exe /platform:x86 ^
    /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Core.dll tools\bench\Bench.cs
if errorlevel 1 exit /b 1
copy /y src\common\content_limits.h build\bench\content_limits.h >nul
rem The real server and the real client (the build with the benchmark scenario). The client needs its DLLs from the game folder.
if exist build\native\opensubrosa_server.exe copy /y build\native\opensubrosa_server.exe build\bench\opensubrosa_server.exe >nul
if exist build\hook\overrosa_client_native_smoke.exe copy /y build\hook\overrosa_client_native_smoke.exe build\bench\overrosa_client_native_smoke.exe >nul
echo OK: build\bench\overrosa_bench.exe
