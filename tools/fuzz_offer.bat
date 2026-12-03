@echo off
rem Build the fuzzer of the offer reader (libFuzzer and AddressSanitizer of MSVC x86) and run it.
rem Usage: tools\fuzz_offer.bat [seconds]     (default 120)
rem The corpus is in build\fuzz_offer\corpus. A crash leaves a file crash-* in build\fuzz_offer.
rem When cl is already in PATH, vcvars32.bat is not called. Set VCVARS to use another Visual Studio.
setlocal
set SECONDS_TO_RUN=%1
if "%SECONDS_TO_RUN%"=="" set SECONDS_TO_RUN=120
where cl >nul 2>nul && goto have_cl
if not defined VCVARS set VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat
call "%VCVARS%" >nul 2>nul || (echo ERROR: vcvars32.bat not found & exit /b 1)
:have_cl
cd /d "%~dp0.."
if not exist build\fuzz_offer\corpus mkdir build\fuzz_offer\corpus
rem Some versions of MSVC name the coverage library libsancov.lib but ask for sancov.lib.
if exist "%VCToolsInstallDir%lib\x86\libsancov.lib" copy /y "%VCToolsInstallDir%lib\x86\libsancov.lib" build\fuzz_offer\sancov.lib >nul
cl /nologo /W4 /WX /utf-8 /MD /Zi /fsanitize=address /fsanitize=fuzzer /D_CRT_SECURE_NO_WARNINGS /Isrc/common instrumentation\tests\fuzz_offer.c src\common\name_rules.c src\common\asset_slots.c src\common\offer.c src\common\json_read.c /Fobuild\fuzz_offer\ /Febuild\fuzz_offer\fuzz_offer.exe /Fdbuild\fuzz_offer\ /link /LIBPATH:build\fuzz_offer || exit /b 1
cd build\fuzz_offer
.\fuzz_offer.exe corpus -max_len=4096 -max_total_time=%SECONDS_TO_RUN%
exit /b %errorlevel%
