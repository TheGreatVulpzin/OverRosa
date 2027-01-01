# OverFuzz: a console front end for the fuzzers of OverRosa, in the style of an old mainframe monitor.
# It builds the fuzzer (libFuzzer and AddressSanitizer of MSVC x86) only when a source changed, runs it
# at a low priority so that the PC stays free for other work, and shows the numbers on a green screen.
#
# Usage:  powershell -NoProfile -ExecutionPolicy Bypass -File tools\overfuzz.ps1
#           With no argument the program shows the start menu. With any argument it starts at once:
#           [-Minutes 30] [-Target all|offer|request|head|host|media|wire] [-Priority Idle|BelowNormal|Normal]
#           [-MemoryMB 1024] [-Rebuild] [-NoIntro]
# Keys:   Q = stop the job and keep the corpus.
# A crash leaves a file crash-* in build\fuzz_<target>. The corpus is in build\fuzz_<target>\corpus.
# The text of this file is plain ASCII on purpose. The block letters are made at run time.
param(
    [int]$Minutes = 30,
    [ValidateSet('all', 'offer', 'request', 'head', 'host', 'media', 'wire')][string]$Target = 'all',
    [ValidateSet('Idle', 'BelowNormal', 'Normal')][string]$Priority = 'BelowNormal',
    [int]$MemoryMB = 1024,
    [switch]$Rebuild,
    [switch]$NoIntro
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$width = 78
$showMenu = ($PSBoundParameters.Count -eq 0)

$targets = @{
    offer   = @{ Title = 'OFFER READER';             Harness = 'fuzz_offer.c';
                 Sources = 'src\common\name_rules.c src\common\asset_slots.c src\common\offer.c src\common\json_read.c' }
    request = @{ Title = 'REQUEST AND WIRE READERS'; Harness = 'fuzz_request.c';
                 Sources = 'src\host\host_request.c src\common\json_read.c src\common\wire.c src\common\utf8.c' }
    head    = @{ Title = 'HTTP HEAD READER';         Harness = 'fuzz_head.c';
                 Sources = 'src\host\host_head.c' }
    media   = @{ Title = 'MODEL, SOUND, PICTURE, COMPRESSED PICTURE RULES'; Harness = 'fuzz_media.c';
                 Sources = 'src\common\media_check.c src\common\skin_pose.c src\common\dds_decode.c src\common\mod_names.c src\common\mod_keys.c src\common\mod_records.c src\common\mod_lines.c src\common\mod_package.c src\common\mod_options.c src\common\mod_resolve.c src\common\mod_build.c src\common\game_records.c src\common\mod_parts.c src\common\mod_condition.c src\common\mod_types.c src\common\entity_look.c src\common\mod_states.c src\common\item_records.c src\common\bullet_records.c src\common\vehicle_records.c src\common\prop_records.c src\common\status_records.c src\common\shop_records.c src\common\team_records.c src\common\mission_records.c src\common\map_place.c src\common\map_records.c src\common\body_records.c src\common\effect_records.c src\common\sound_records.c src\common\ui_records.c src\common\combat_records.c src\common\sky_records.c src\common\key_codes.c src\common\input_records.c src\common\mod_inputs.c src\common\action_records.c src\common\mod_message.c src\common\item_catalog.c src\common\bullet_catalog.c src\common\vehicle_catalog.c src\common\prop_catalog.c src\common\status_catalog.c src\common\shop_catalog.c src\common\body_catalog.c src\common\effect_catalog.c src\common\sound_catalog.c src\common\name_rules.c src\common\map_check.c src\common\building_chunks.c src\common\city_chunks.c src\common\block_chunks.c src\common\chunk_file.c' }
    host    = @{ Title = 'HOST MODULE';              Harness = 'fuzz_host.c';
                 Sources = 'src\host\host.c src\host\host_request.c src\host\host_catalog.c src\host\host_offer.c src\host\host_bodies.c src\host\host_refs.c src\host\host_records.c src\common\wire.c src\common\utf8.c src\common\offer.c src\common\json_read.c src\common\sha256.c src\common\asset_registry.c src\common\asset_slots.c src\common\name_rules.c src\common\mod_manifest.c src\common\media_check.c src\common\mod_names.c src\common\mod_keys.c src\common\mod_records.c src\common\mod_lines.c src\common\mod_package.c src\common\mod_options.c src\common\mod_resolve.c src\common\mod_build.c src\common\game_records.c src\common\mod_parts.c src\common\mod_condition.c src\common\mod_types.c src\common\entity_look.c src\common\mod_states.c src\common\item_records.c src\common\bullet_records.c src\common\vehicle_records.c src\common\prop_records.c src\common\status_records.c src\common\shop_records.c src\common\team_records.c src\common\mission_records.c src\common\map_place.c src\common\map_records.c src\common\body_records.c src\common\effect_records.c src\common\sound_records.c src\common\ui_records.c src\common\combat_records.c src\common\sky_records.c src\common\key_codes.c src\common\input_records.c src\common\mod_inputs.c src\common\action_records.c src\common\mod_message.c src\common\item_catalog.c src\common\bullet_catalog.c src\common\vehicle_catalog.c src\common\prop_catalog.c src\common\status_catalog.c src\common\shop_catalog.c src\common\body_catalog.c src\common\effect_catalog.c src\common\sound_catalog.c src\common\map_check.c src\common\building_chunks.c src\common\city_chunks.c src\common\block_chunks.c src\common\chunk_file.c' }
    wire    = @{ Title = 'GAME PACKET READERS';      Harness = 'fuzz_wire.c';
                 Sources = 'src\common\wire.c src\common\utf8.c' }
}

function Get-Order { if ($Target -eq 'all') { return @('offer', 'request', 'head', 'media', 'host', 'wire') } else { return @($Target) } }

# ---- screen ----

$script:lines = New-Object System.Collections.ArrayList
$script:fast = [bool]$NoIntro
$green = 'Green'; $dim = 'DarkGreen'; $alert = 'Red'; $bright = 'White'
$block = [string][char]0x2588

function Add-Line([object[]]$segments) { [void]$script:lines.Add($segments) }
function Seg([string]$text, [string]$color) { return , @($text, $color) }
function Rule { Add-Line @(, (Seg ('+' + ('-' * ($width - 2)) + '+') $dim)) }
function ScanRule([int]$tick) {
    # A bright piece moves along the rule, like the beam of an old terminal.
    $inner = $width - 2
    $length = 8
    $at = $tick % ($inner - $length)
    Add-Line @((Seg '+' $dim), (Seg ('-' * $at) $dim), (Seg ('=' * $length) $green), (Seg ('-' * ($inner - $at - $length)) $dim), (Seg '+' $dim))
}
function Box([string]$left, [string]$color) {
    $text = $left
    if ($text.Length -gt ($width - 4)) { $text = $text.Substring(0, $width - 4) }
    Add-Line @((Seg '| ' $dim), (Seg $text.PadRight($width - 4) $color), (Seg ' |' $dim))
}
function Box2([string]$label1, [string]$value1, [string]$label2, [string]$value2, [string]$valueColor) {
    $a = ($label1 + ' ').PadRight(17, '.') + ' ' + $value1.PadLeft(12)
    $b = ($label2 + ' ').PadRight(17, '.') + ' ' + $value2.PadLeft(12)
    Add-Line @((Seg '| ' $dim), (Seg $a.PadRight(36) $valueColor), (Seg $b.PadRight($width - 4 - 36) $valueColor), (Seg ' |' $dim))
}

function Show-Frame {
    [Console]::SetCursorPosition(0, 0)
    foreach ($line in $script:lines) {
        $used = 0
        foreach ($segment in $line) {
            [Console]::ForegroundColor = $segment[1]
            [Console]::Write($segment[0])
            $used += $segment[0].Length
        }
        [Console]::ForegroundColor = $dim
        [Console]::WriteLine((' ' * [Math]::Max(0, $Host.UI.RawUI.WindowSize.Width - $used - 1)))
    }
    $script:lines.Clear()
}

function Format-Time([double]$seconds) {
    $span = [TimeSpan]::FromSeconds([Math]::Max(0, $seconds))
    return ('{0:00}:{1:00}:{2:00}' -f [int][Math]::Floor($span.TotalHours), $span.Minutes, $span.Seconds)
}

function Format-Number($value) { return ([int64]$value).ToString('N0', [Globalization.CultureInfo]::InvariantCulture) }

# Wait, unless the operator pressed a key: then the intro runs fast.
function Pause-Ms([int]$ms) {
    if ($script:fast) { return }
    if ([Console]::KeyAvailable) { [void][Console]::ReadKey($true); $script:fast = $true; return }
    Start-Sleep -Milliseconds $ms
}

function Slowly([string]$text, [int]$delay, [string]$color) {
    [Console]::ForegroundColor = $color
    if ($script:fast) { [Console]::WriteLine($text); return }
    foreach ($c in $text.ToCharArray()) { [Console]::Write($c); Start-Sleep -Milliseconds $delay }
    [Console]::WriteLine()
}

# ---- intro ----

$letters = @{
    O = @(' ####  ', '#    # ', '#    # ', '#    # ', ' ####  ')
    V = @('#    # ', '#    # ', '#    # ', ' #  #  ', '  ##   ')
    E = @('###### ', '#      ', '#####  ', '#      ', '###### ')
    R = @('#####  ', '#    # ', '#####  ', '#   #  ', '#    # ')
    F = @('###### ', '#      ', '#####  ', '#      ', '#      ')
    U = @('#    # ', '#    # ', '#    # ', '#    # ', ' ####  ')
    Z = @('###### ', '    #  ', '   #   ', '  #    ', '###### ')
}

function Get-BannerRows {
    $rows = @()
    for ($r = 0; $r -lt 5; $r++) {
        $row = ''
        foreach ($c in 'O', 'V', 'E', 'R', 'F', 'U', 'Z', 'Z') { $row += $letters[$c][$r] + ' ' }
        $rows += $row.Replace('#', $block)
    }
    return $rows
}

function Count-Files([string]$path) {
    if (-not (Test-Path $path)) { return 0 }
    return (Get-ChildItem $path -File -ErrorAction SilentlyContinue | Measure-Object).Count
}

function Show-Boot {
    [Console]::Clear()
    [Console]::SetCursorPosition(0, 0)
    [Console]::WriteLine()
    $banner = Get-BannerRows
    foreach ($row in $banner) {
        [Console]::ForegroundColor = $green
        [Console]::WriteLine('   ' + $row)
        Pause-Ms 70
    }
    [Console]::WriteLine()
    Slowly '   S E C U R I T Y   T E S T   F A C I L I T Y      O V E R R O S A   P R O J E C T' 3 $dim
    [Console]::WriteLine()
    Slowly ('   SYSTEM DATE ' + (Get-Date -Format 'yyyy-MM-dd HH:mm') + '    NODE ' + $env:COMPUTERNAME.ToUpper() + '    USER ' + $env:USERNAME.ToUpper()) 2 $dim
    [Console]::WriteLine()

    $vcvars = if ($env:VCVARS) { $env:VCVARS } else { 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat' }
    $checks = @(
        @('COMPILER TOOLCHAIN', (Test-Path $vcvars)),
        @('SOURCE TREE', (Test-Path (Join-Path $root 'src\host'))),
        @('FUZZ HARNESSES', (Test-Path (Join-Path $root 'instrumentation\tests\fuzz_host.c'))),
        @('JOB QUEUE', $true)
    )
    foreach ($check in $checks) {
        $label = ('   ' + $check[0] + ' ').PadRight(40, '.')
        [Console]::ForegroundColor = $dim
        [Console]::Write($label + ' ')
        Pause-Ms 120
        if ($check[1]) { [Console]::ForegroundColor = $green; [Console]::WriteLine('[ OK ]') }
        else { [Console]::ForegroundColor = $alert; [Console]::WriteLine('[FAIL]') }
    }
    [Console]::WriteLine()
    $crashes = 0
    foreach ($name in 'offer', 'request', 'head', 'media', 'host', 'wire') {
        $dir = Join-Path $root ('build\fuzz_' + $name)
        $files = Count-Files (Join-Path $dir 'corpus')
        $found = (Get-ChildItem $dir -Filter 'crash-*' -ErrorAction SilentlyContinue | Measure-Object).Count
        $crashes += $found
        Slowly (('   CORPUS ' + $name.ToUpper().PadRight(8)) + (Format-Number $files).PadLeft(8) + ' FILES    CRASH FILES ON RECORD: ' + $found) 2 $dim
    }
    if ($crashes -gt 0) { Slowly '   *** THERE ARE OLD CRASH FILES. LOOK AT THEM BEFORE YOU DELETE THEM. ***' 3 $alert }
    [Console]::WriteLine()
    [Console]::ForegroundColor = $green
    [Console]::Write('   LOADING ')
    for ($i = 0; $i -lt 40; $i++) { [Console]::Write($block); Pause-Ms 14 }
    [Console]::WriteLine(' READY')
    Pause-Ms 350
}

# ---- start menu ----

function Show-Menu {
    $targetList = @('all', 'offer', 'request', 'head', 'media', 'host', 'wire')
    $minuteList = @(10, 30, 60, 120, 480)
    $priorityList = @('Idle', 'BelowNormal', 'Normal')
    $memoryList = @(512, 1024, 2048)
    $script:message = 'TYPE A NUMBER TO CHANGE A VALUE. S OR ENTER STARTS THE JOB.'
    [Console]::Clear()
    [Console]::CursorVisible = $false
    $tick = 0
    while ($true) {
        $names = (Get-Order | ForEach-Object { $_.ToUpper() }) -join ', '
        $total = Format-Time ($Minutes * 60)
        Rule
        Add-Line @((Seg '| ' $dim), (Seg 'O V E R F U Z Z' $green), (Seg '  V1.0'.PadRight(14) $dim),
                   (Seg 'JOB ENTRY MENU'.PadLeft(31) $green), (Seg ((Get-Date -Format 'HH:mm:ss').PadLeft($width - 4 - 15 - 14 - 31)) $dim), (Seg ' |' $dim))
        ScanRule $tick
        Box '' $green
        Box ('  1  TARGET .......... ' + $(if ($Target -eq 'all') { 'ALL  (' + $names + ')' } else { $Target.ToUpper() })) $green
        Box ('  2  DURATION ........ ' + $Minutes + ' MINUTES   (' + $total + ')') $green
        Box ('  3  PRIORITY ........ ' + $Priority.ToUpper() + $(if ($Priority -eq 'Idle') { '   (SLOW WHEN THE PC IS BUSY)' } else { '' })) $green
        Box ('  4  MEMORY CEILING .. ' + $MemoryMB + ' MB') $green
        Box ('  5  FORCE REBUILD ... ' + $(if ($Rebuild) { 'YES' } else { 'NO  (BUILDS ONLY WHEN A SOURCE CHANGED)' })) $green
        Box '' $green
        Box '  S  START JOB STREAM        Q  QUIT' $bright
        Box '' $green
        Rule
        Box ('  ' + $script:message) $dim
        Rule
        $cursor = if (([int]($tick / 3)) % 2 -eq 0) { $block } else { ' ' }
        Add-Line @((Seg '| ' $dim), (Seg ('COMMAND ===> ' + $cursor).PadRight($width - 4) $green), (Seg ' |' $dim))
        Rule
        Show-Frame
        $tick++
        $deadline = [DateTime]::Now.AddMilliseconds(120)
        while ([DateTime]::Now -lt $deadline) {
            if ([Console]::KeyAvailable) {
                $key = [Console]::ReadKey($true)
                switch ($key.KeyChar) {
                    '1' { $Script:Target = $targetList[(([Array]::IndexOf($targetList, $Target)) + 1) % $targetList.Count] }
                    '2' { $Script:Minutes = $minuteList[(([Array]::IndexOf($minuteList, $Minutes)) + 1) % $minuteList.Count] }
                    '3' { $Script:Priority = $priorityList[(([Array]::IndexOf($priorityList, $Priority)) + 1) % $priorityList.Count] }
                    '4' { $Script:MemoryMB = $memoryList[(([Array]::IndexOf($memoryList, $MemoryMB)) + 1) % $memoryList.Count] }
                    '5' { $Script:Rebuild = [switch](-not $Rebuild) }
                    { $_ -eq 's' -or $_ -eq 'S' } { [Console]::CursorVisible = $true; return $true }
                    { $_ -eq 'q' -or $_ -eq 'Q' } { [Console]::CursorVisible = $true; return $false }
                }
                if ($key.Key -eq 'Enter') { [Console]::CursorVisible = $true; return $true }
                if ($key.Key -eq 'Escape') { [Console]::CursorVisible = $true; return $false }
            }
            Start-Sleep -Milliseconds 20
        }
    }
}

# ---- build ----

function Test-NeedsBuild([string]$name) {
    $info = $targets[$name]
    $exe = Join-Path $root ('build\fuzz_' + $name + '\fuzz_' + $name + '.exe')
    if ($Rebuild -or -not (Test-Path $exe)) { return $true }
    $built = (Get-Item $exe).LastWriteTime
    $files = New-Object System.Collections.ArrayList
    [void]$files.Add((Join-Path $root ('instrumentation\tests\' + $info.Harness)))
    foreach ($s in $info.Sources.Split(' ')) { [void]$files.Add((Join-Path $root $s)) }
    foreach ($folder in 'src\common', 'src\host') {
        foreach ($h in Get-ChildItem (Join-Path $root $folder) -Filter '*.h') { [void]$files.Add($h.FullName) }
    }
    foreach ($f in $files) {
        if ((Test-Path $f) -and (Get-Item $f).LastWriteTime -gt $built) { return $true }
    }
    return $false
}

function Build-Target([string]$name) {
    $info = $targets[$name]
    $dir = Join-Path $root ('build\fuzz_' + $name)
    New-Item -ItemType Directory -Force -Path (Join-Path $dir 'corpus') | Out-Null
    if (-not (Test-NeedsBuild $name)) { return @{ Ok = $true; Skipped = $true; Dir = $dir } }
    $vcvars = if ($env:VCVARS) { $env:VCVARS } else { 'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat' }
    $bat = Join-Path $env:TEMP ('overfuzz_build_' + $name + '.bat')
    $cl = 'cl /nologo /W4 /WX /utf-8 /MD /Zi /fsanitize=address /fsanitize=fuzzer /D_CRT_SECURE_NO_WARNINGS /Isrc/common /Isrc/host ' +
          'instrumentation\tests\' + $info.Harness + ' ' + $info.Sources +
          ' /Fobuild\fuzz_' + $name + '\ /Febuild\fuzz_' + $name + '\fuzz_' + $name + '.exe /Fdbuild\fuzz_' + $name + '\ /link /LIBPATH:build\fuzz_' + $name
    $text = @(
        '@echo off',
        'where cl >nul 2>nul && goto have_cl',
        ('call "' + $vcvars + '" >nul 2>nul || (echo vcvars32.bat not found & exit /b 1)'),
        ':have_cl',
        ('cd /d "' + $root + '"'),
        ('if exist "%VCToolsInstallDir%lib\x86\libsancov.lib" copy /y "%VCToolsInstallDir%lib\x86\libsancov.lib" build\fuzz_' + $name + '\sancov.lib >nul'),
        ('if exist "%VCToolsInstallDir%bin\Hostx86\x86\clang_rt.asan_dynamic-i386.dll" copy /y "%VCToolsInstallDir%bin\Hostx86\x86\clang_rt.asan_dynamic-i386.dll" build\fuzz_' + $name + '\ >nul'),
        $cl,
        'exit /b %errorlevel%'
    )
    Set-Content -Path $bat -Value $text -Encoding ASCII
    $logFile = Join-Path $dir 'build.log'
    # No -Wait: cl starts mspdbsrv.exe, which keeps the log handle open for a long time, and -Wait
    # would wait for it too. WaitForExit waits only for cmd.
    $process = Start-Process -FilePath 'cmd.exe' -ArgumentList ('/c "' + $bat + '"') -NoNewWindow -PassThru -RedirectStandardOutput $logFile
    # Reading Handle keeps the exit code available after the process ends.
    $null = $process.Handle
    $process.WaitForExit()
    return @{ Ok = ($process.ExitCode -eq 0); Skipped = $false; Log = $logFile; Dir = $dir }
}

function Add-Seeds([string]$name, [string]$dir) {
    $corpus = Join-Path $dir 'corpus'
    if ((Get-ChildItem $corpus -ErrorAction SilentlyContinue | Measure-Object).Count -gt 0) { return }
    if ($name -eq 'offer') {
        $json = '{"api":1,"status":"none","mods":[]}'
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_none'), [byte[]](, 0 + [Text.Encoding]::ASCII.GetBytes($json)))
    } elseif ($name -eq 'request') {
        $json = '{"api":1,"limits":{"file":1000,"mod":2000,"total":3000},"kinds":{"texture":["png"]},"maps":true}'
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_request'), [byte[]](, 1 + [Text.Encoding]::ASCII.GetBytes($json)))
        $ring = [byte[]](0, 0x37, 0x44, 0x46, 0x50, 0x40, 1, 1, 1, 2, 3, 4, 1, 2, 3, 4, 5, 6, 7, 8, 0x92, 0x10)
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_ring'), $ring)
    } elseif ($name -eq 'head') {
        $head = "POST /overrosa/v1/offer HTTP/1.1`r`nHost: a`r`nX-OverRosa-Session: 0123456789abcdef`r`nContent-Length: 12`r`n`r`n"
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_head'), [Text.Encoding]::ASCII.GetBytes($head))
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_get'), [Text.Encoding]::ASCII.GetBytes("GET /overrosa/v1/asset/abc HTTP/1.0`r`n`r`n"))
    } elseif ($name -eq 'media') {
        # Real files from the test client folder start the search: the first byte picks the rule (0 model, 1 sound, 2 picture).
        $kinds = @(@('model', '*.csm', 0), @('sound', '*.wav', 1), @('texture', '*.png', 2), @('texture', '*.dds', 6))
        foreach ($kind in $kinds) {
            $folder = Join-Path $root ('build\client_test\' + $kind[0])
            Get-ChildItem $folder -Filter $kind[1] -ErrorAction SilentlyContinue | Where-Object { $_.Length -lt 60000 } | Select-Object -First 40 | ForEach-Object {
                $bytes = [IO.File]::ReadAllBytes($_.FullName)
                [IO.File]::WriteAllBytes((Join-Path $corpus ('seed_' + $kind[0] + '_' + $_.Name)), [byte[]](@([byte]$kind[2]) + $bytes))
            }
        }
        # Small made files of compressed pictures (rule 6): the header of the tool and bytes for the blocks of every level.
        $seed = 0
        foreach ($spec in @(@(8, 8, 1, 'DXT1'), @(16, 16, 5, 'DXT5'), @(64, 32, 7, 'DXT5'), @(1, 1, 1, 'DXT5'), @(4, 4, 1, 'DXT1'), @(2, 1, 2, 'DXT1'))) {
            $w = $spec[0]; $h = $spec[1]; $levels = $spec[2]; $four = $spec[3]
            $head = New-Object byte[] 128
            [Array]::Copy([Text.Encoding]::ASCII.GetBytes('DDS '), 0, $head, 0, 4)
            $flags = 0x1007 -bor 0x80000
            $caps = 0x1000
            if ($levels -gt 1) { $flags = $flags -bor 0x20000; $caps = $caps -bor 0x400008 }
            foreach ($pair in @(@(4, 124), @(8, $flags), @(12, $h), @(16, $w), @(28, $levels), @(76, 32), @(80, 4), @(108, $caps))) {
                [Array]::Copy([BitConverter]::GetBytes([int]$pair[1]), 0, $head, $pair[0], 4)
            }
            [Array]::Copy([Text.Encoding]::ASCII.GetBytes($four), 0, $head, 84, 4)
            $blockSize = if ($four -eq 'DXT1') { 8 } else { 16 }
            $total = 0; $lw = $w; $lh = $h
            for ($i = 0; $i -lt $levels; $i++) {
                $total += [Math]::Floor(($lw + 3) / 4) * [Math]::Floor(($lh + 3) / 4) * $blockSize
                $lw = [Math]::Max(1, [Math]::Floor($lw / 2)); $lh = [Math]::Max(1, [Math]::Floor($lh / 2))
            }
            $body = New-Object byte[] $total
            for ($i = 0; $i -lt $total; $i++) { $body[$i] = (($i * 73) + 19) -band 255 }
            [IO.File]::WriteAllBytes((Join-Path $corpus ('seed_dds_made_' + $seed)), [byte[]](@([byte]6) + $head + $body))
            $seed++
        }
    } elseif ($name -eq 'wire') {
        # One good packet of each type: a sound at the listener, a sound at a place (an item) and a message widget.
        $magic = [byte[]](0x37, 0x44, 0x46, 0x50)
        $one = [byte[]](0, 0, 0x80, 0x3f)
        $to = $magic + [byte[]](0x50, 47, 0) + $one + $one
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_sound_to'), [byte[]]$to)
        $at = $to + [byte[]](1, 12) + [byte[]](0) * 12
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_sound_at'), [byte[]]$at)
        $widget = $magic + [byte[]](0x52, 1, 0, 50, 0, 0, 0) + [Text.Encoding]::ASCII.GetBytes('Hello') + [byte[]](0) * 43
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_widget'), [byte[]]$widget)
        # The scene packets of S2b: an effect, an appearance, a camera hold, a tint, a fog and a marker.
        $effect = $magic + [byte[]](0x53, 0, 1, 0, 0) + $one + [byte[]](0) * 24
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_effect'), [byte[]]$effect)
        $look = $magic + [byte[]](0x70, 1, 5, 0, 2, 0)
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_appearance'), [byte[]]$look)
        $camera = $magic + [byte[]](0x54, 3, 0, 0, 0, 0, 10, 0, 0, 0, 0) + [byte[]](0) * 24
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_camera'), [byte[]]$camera)
        $tint = $magic + [byte[]](0x71, 4, 10, 0, 1, 4, 255, 0, 0, 100)
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_tint'), [byte[]]$tint)
        $sky = $magic + [byte[]](0x71, 1, 10, 0, 1, 5, 0x2c, 1, 128, 128, 128)
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_fog'), [byte[]]$sky)
        $marker = $magic + [byte[]](0x72, 1, 0, 10, 0) + [byte[]](0) * 12 + [byte[]](255, 255, 0) + [Text.Encoding]::ASCII.GetBytes('Here') + [byte[]](0) * 12
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_marker'), [byte[]]$marker)
        $tag = $magic + [byte[]](0x73, 4, 0, 0, 0, 0, 10, 0) + [byte[]](0) * 12 + [byte[]](255, 255, 255) + [byte[]](0, 16, 0, 0, 255, 0) + [byte[]](0, 0, 0, 0, 0) + [Text.Encoding]::ASCII.GetBytes('Shop') + [byte[]](0) * 28
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_tag'), [byte[]]$tag)
        $show = $magic + [byte[]](0x56, 0, 0, 4, 0, 1)
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_tag_show'), [byte[]]$show)
        $text = $magic + [byte[]](0x55, 1, 30, 0, 255, 255, 255, 0, 16, 0, 0, 255, 0) + [Text.Encoding]::ASCII.GetBytes('Hello') + [byte[]](0) * 91
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_text'), [byte[]]$text)
    } else {
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_a'), [byte[]](0, 0, 1, 1, 1, 9, 1, 0, 0x11, 3, 0x1b, 1, 2, 3))
        [IO.File]::WriteAllBytes((Join-Path $corpus 'seed_b'), [byte[]](4, 0, 1, 1, 0, 2, 0, 3, 5, 0x1b, 1, 1, 123, 125))
    }
}

# ---- one job ----

function Show-Compiling([string]$job, [string]$title, [bool]$needed) {
    [Console]::Clear()
    [Console]::SetCursorPosition(0, 0)
    [Console]::ForegroundColor = $green
    [Console]::WriteLine('OVERFUZZ  JOB ' + $job + '  ' + $title)
    [Console]::ForegroundColor = $dim
    if ($needed) { [Console]::WriteLine('COMPILING (A SOURCE CHANGED OR THERE IS NO PROGRAM YET. ABOUT HALF A MINUTE) ...') }
    else { [Console]::WriteLine('PROGRAM IS UP TO DATE. COMPILE SKIPPED.') }
}

function Run-Job([string]$name, [int]$index, [int]$count, [int]$seconds) {
    $info = $targets[$name]
    $job = ('FUZZ-' + $name.ToUpper() + '-' + ('{0:00}' -f $index))

    Show-Compiling $job $info.Title (Test-NeedsBuild $name)
    $built = Build-Target $name
    if (-not $built.Ok) {
        [Console]::Clear()
        [Console]::ForegroundColor = $alert
        [Console]::WriteLine('*** JOB ' + $job + ' ABEND: BUILD FAILED. RC=0008 ***')
        [Console]::ForegroundColor = $dim
        Get-Content $built.Log -Tail 12 | ForEach-Object { [Console]::WriteLine($_) }
        return @{ Crashed = $true; Artifact = $null; Execs = 0; Cov = 0; Corpus = 0; Failed = $true }
    }
    Add-Seeds $name $built.Dir

    $errFile = Join-Path $built.Dir 'run.err'
    $outFile = Join-Path $built.Dir 'run.out'
    Remove-Item $errFile, $outFile -ErrorAction SilentlyContinue
    $maxLength = if ($name -eq 'media') { 65536 } else { 4096 }
    $arguments = 'corpus -max_len=' + $maxLength + ' -max_total_time=' + $seconds + ' -rss_limit_mb=' + $MemoryMB + ' -print_final_stats=1 -artifact_prefix=.\'
    $process = Start-Process -FilePath (Join-Path $built.Dir ('fuzz_' + $name + '.exe')) -ArgumentList $arguments `
        -WorkingDirectory $built.Dir -NoNewWindow -PassThru -RedirectStandardError $errFile -RedirectStandardOutput $outFile
    try { $process.PriorityClass = [Diagnostics.ProcessPriorityClass]$Priority } catch { }

    $stats = @{ Execs = 0; Cov = 0; Ft = 0; Corpus = 0; Bytes = ''; Rate = 0; Rss = 0; LastNew = 0 }
    $history = New-Object System.Collections.ArrayList
    $log = New-Object System.Collections.ArrayList
    $logTime = New-Object System.Collections.ArrayList
    $crash = $null
    $stopped = $false
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $nextSample = 0
    $reader = $null
    $pattern = '^#(\d+)\s+(\w+)\s+(?:cov: (\d+) )?ft: (\d+) corp: (\d+)/(\S+)(?:.*?exec/s: (\d+))?(?:.*?rss: (\d+)Mb)?'
    $spark = ' .:-=+*#%@'
    $spinner = '|/-\'
    $tick = 0
    $lastLogged = @{}

    [Console]::Clear()
    [Console]::CursorVisible = $false
    try {
        while ($true) {
            if ($reader -eq $null -and (Test-Path $errFile)) {
                $stream = New-Object IO.FileStream($errFile, 'Open', 'Read', 'ReadWrite')
                $reader = New-Object IO.StreamReader($stream)
            }
            if ($reader -ne $null) {
                while (($line = $reader.ReadLine()) -ne $null) {
                    if ($line -match $pattern) {
                        $kind = $Matches[2]
                        $stats.Execs = [int64]$Matches[1]
                        $stats.Ft = [int]$Matches[4]
                        # This libFuzzer prints only the features, so they stand for the coverage.
                        $stats.Cov = if ($Matches[3]) { [int]$Matches[3] } else { $stats.Ft }
                        $stats.Corpus = [int]$Matches[5]
                        $stats.Bytes = $Matches[6]
                        if ($Matches[7]) { $stats.Rate = [int]$Matches[7] }
                        if ($Matches[8]) { $stats.Rss = [int]$Matches[8] }
                        $stamp = Get-Date -Format 'HH:mm:ss'
                        $entry = $null
                        if ($kind -eq 'NEW') {
                            $stats.LastNew = $clock.Elapsed.TotalSeconds
                            $entry = $stamp + ' NEW PATH FOUND    FEATURES=' + $stats.Ft + ' CORPUS=' + $stats.Corpus
                        } elseif ($kind -eq 'INITED') {
                            $entry = $stamp + ' CORPUS LOADED     FILES=' + $stats.Corpus
                        } elseif ($kind -eq 'REDUCE') {
                            $entry = $stamp + ' PATH SHORTENED    CORPUS=' + $stats.Corpus
                        }
                        # One line for each second at most, so that a busy start does not fill the log.
                        if ($entry -ne $null -and $lastLogged[$kind] -ne $stamp) {
                            $lastLogged[$kind] = $stamp
                            [void]$log.Add($entry)
                            [void]$logTime.Add($clock.Elapsed.TotalSeconds)
                        }
                    } elseif ($line -match 'ERROR: (AddressSanitizer|libFuzzer)[^\r\n]*') {
                        $crash = ($Matches[0]).ToUpper()
                        [void]$log.Add((Get-Date -Format 'HH:mm:ss') + ' *** ' + $crash)
                        [void]$logTime.Add($clock.Elapsed.TotalSeconds)
                    } elseif ($line -match 'Test unit written to (\S+)') {
                        $crash = 'CRASH FILE ' + $Matches[1]
                        [void]$log.Add((Get-Date -Format 'HH:mm:ss') + ' *** CRASH INPUT SAVED')
                        [void]$logTime.Add($clock.Elapsed.TotalSeconds)
                    }
                }
            }
            while ($log.Count -gt 200) { $log.RemoveAt(0); $logTime.RemoveAt(0) }

            $elapsed = $clock.Elapsed.TotalSeconds
            if ($elapsed -ge $nextSample) {
                [void]$history.Add($stats.Rate)
                while ($history.Count -gt ($width - 18)) { $history.RemoveAt(0) }
                $nextSample = $elapsed + 2
            }
            $finished = $process.HasExited
            $fresh = ($stats.LastNew -gt 0 -and ($elapsed - $stats.LastNew) -lt 1.5)

            $state = if ($crash) { 'ABEND' } elseif ($finished) { 'ENDED' } else { 'RUNNING ' + $spinner[$tick % 4] }
            if ($fresh -and -not $crash -and -not $finished) { $state = 'NEW PATH! ' + $spinner[$tick % 4] }
            $stateColor = if ($crash) { $alert } elseif ($fresh) { $bright } else { $green }
            Rule
            Add-Line @((Seg '| ' $dim), (Seg 'O V E R F U Z Z' $green), (Seg '  V1.0'.PadRight(14) $dim),
                       (Seg 'OVERROSA SECURITY TEST FACILITY'.PadLeft(31) $green),
                       (Seg ((Get-Date -Format 'HH:mm:ss').PadLeft($width - 4 - 15 - 14 - 31)) $dim), (Seg ' |' $dim))
            ScanRule $tick
            Add-Line @((Seg '| ' $dim), (Seg ('JOB    : ' + $job).PadRight(34) $green), (Seg 'STATUS : ' $green), (Seg $state.PadRight($width - 4 - 34 - 9) $stateColor), (Seg ' |' $dim))
            Box ('TARGET : ' + $info.Title + '   (JOB ' + $index + ' OF ' + $count + ')') $green
            Box ('CLASS  : ' + $Priority.ToUpper() + ' (BACKGROUND)   LIMIT ' + $MemoryMB + ' MB') $green
            Box ('ELAPSED ' + (Format-Time $elapsed) + '   OF ' + (Format-Time $seconds) + '   LEFT ' + (Format-Time ($seconds - $elapsed))) $green
            $fraction = [Math]::Min(1.0, $elapsed / [Math]::Max(1, $seconds))
            $barWidth = $width - 14
            $filled = [int][Math]::Floor($fraction * $barWidth)
            Add-Line @((Seg '| [' $dim), (Seg ($block * $filled) $green), (Seg ('.' * ($barWidth - $filled)) $dim),
                       (Seg ('] ' + ('{0,3}' -f [int]($fraction * 100)) + '% ') $green), (Seg '|' $dim))
            Rule
            $sinceNew = if ($stats.LastNew -gt 0) { Format-Time ($elapsed - $stats.LastNew) } else { '--:--:--' }
            Box2 'EXECUTIONS' (Format-Number $stats.Execs) 'EXEC PER SEC' (Format-Number $stats.Rate) $green
            Box2 'COVERAGE' (Format-Number $stats.Cov) 'FEATURES' (Format-Number $stats.Ft) $green
            Box2 'CORPUS FILES' (Format-Number $stats.Corpus) 'MEMORY MB' (Format-Number $stats.Rss) $green
            Box2 'CRASHES' $(if ($crash) { '1' } else { '0' }) 'SINCE NEW PATH' $sinceNew $(if ($crash) { $alert } else { $green })
            Rule
            $peak = [Math]::Max(1, ($history | Measure-Object -Maximum).Maximum)
            $sparkText = -join ($history | ForEach-Object { $spark[[int][Math]::Floor(($_ / $peak) * ($spark.Length - 1))] })
            Add-Line @((Seg '| ' $dim), (Seg 'THROUGHPUT ' $green), (Seg $sparkText.PadRight($width - 4 - 11) $green), (Seg ' |' $dim))
            Rule
            Box 'SYSTEM LOG' $green
            $count = $log.Count
            for ($i = 0; $i -lt 8; $i++) {
                $at = $count - 8 + $i
                if ($at -lt 0) { Box '' $dim; continue }
                $text = $log[$at]
                $color = $dim
                if ($text -like '*`*`*`**') { $color = $alert }
                elseif (($elapsed - $logTime[$at]) -lt 2.5) { $color = $bright }
                elseif (($elapsed - $logTime[$at]) -lt 8) { $color = $green }
                Box $text $color
            }
            Rule
            Box 'Q = STOP JOB AND KEEP CORPUS' $dim
            Rule
            Show-Frame
            $tick++

            if ($finished -or $crash) { Start-Sleep -Milliseconds 800; break }
            if ([Console]::KeyAvailable) {
                $key = [Console]::ReadKey($true)
                if ($key.Key -eq 'Q') { $stopped = $true; break }
            }
            Start-Sleep -Milliseconds 250
        }
    } finally {
        if (-not $process.HasExited) { try { $process.Kill() } catch { } }
        if ($reader -ne $null) { $reader.Dispose() }
        [Console]::CursorVisible = $true
    }
    $artifact = Get-ChildItem $built.Dir -Filter 'crash-*' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    $crashed = ($crash -ne $null) -or ($artifact -ne $null -and $artifact.LastWriteTime -gt (Get-Date).AddSeconds(-($clock.Elapsed.TotalSeconds + 5)))
    return @{ Crashed = $crashed; Artifact = $artifact; Execs = $stats.Execs; Cov = $stats.Cov; Corpus = $stats.Corpus; Stopped = $stopped; Failed = $false; Title = $info.Title }
}

# ---- main ----

if ($Host.UI.RawUI.WindowSize.Width -lt $width + 1 -or $Host.UI.RawUI.WindowSize.Height -lt 30) {
    Write-Host ('The window is too small. OverFuzz needs at least ' + ($width + 1) + ' columns and 30 rows.')
    exit 2
}

$previousBackground = [Console]::BackgroundColor
$previousEncoding = [Console]::OutputEncoding
$results = @()
$start = $true
try {
    [Console]::OutputEncoding = New-Object Text.UTF8Encoding($false)
    [Console]::BackgroundColor = 'Black'
    if (-not $NoIntro) { Show-Boot }
    if ($showMenu) { $start = Show-Menu }
    if ($start) {
        $order = Get-Order
        $slice = [Math]::Max(60, [int](($Minutes * 60) / $order.Count))
        $index = 0
        foreach ($name in $order) {
            $index++
            $result = Run-Job $name $index $order.Count $slice
            $results += , @($name, $result)
            if ($result.Failed -or $result.Crashed -or $result.Stopped) { break }
        }
    }
} finally {
    [Console]::CursorVisible = $true
    [Console]::ResetColor()
    [Console]::BackgroundColor = $previousBackground
    [Console]::OutputEncoding = $previousEncoding
}

# ---- report ----

[Console]::Clear()
[Console]::SetCursorPosition(0, 0)
if (-not $start) { [Console]::WriteLine('JOB CANCELED BY THE OPERATOR. RC=0000'); exit 0 }
$code = 0
[Console]::ForegroundColor = $green
[Console]::WriteLine('OVERFUZZ  JOB REPORT')
[Console]::ForegroundColor = $dim
[Console]::WriteLine('-' * 72)
foreach ($pair in $results) {
    $r = $pair[1]
    if ($r.Failed) { $code = 8; [Console]::ForegroundColor = $alert; [Console]::WriteLine(($pair[0].ToUpper().PadRight(10)) + ' BUILD FAILED'); continue }
    $status = if ($r.Crashed) { 'ABEND  RC=0012' } elseif ($r.Stopped) { 'STOPPED BY OPERATOR  RC=0004' } else { 'NORMAL END  RC=0000' }
    if ($r.Crashed) { $code = 12; [Console]::ForegroundColor = $alert } else { [Console]::ForegroundColor = $green }
    [Console]::WriteLine(($pair[0].ToUpper().PadRight(10)) + ' ' + $status.PadRight(30) + ' EXECS ' + (Format-Number $r.Execs) + '  FT ' + $r.Cov + '  CORPUS ' + $r.Corpus)
    if ($r.Crashed -and $r.Artifact) { [Console]::WriteLine('           CRASH INPUT: ' + $r.Artifact.FullName) }
}
[Console]::ForegroundColor = $dim
[Console]::WriteLine('-' * 72)
if ($code -eq 12) { [Console]::ForegroundColor = $alert; [Console]::WriteLine('A FUZZER FOUND A CRASH. KEEP THE CRASH FILE AND TELL CLAUDE.') }
elseif ($code -eq 0) { [Console]::ForegroundColor = $green; [Console]::WriteLine('NO CRASH FOUND. END OF JOB STREAM.') }
[Console]::ResetColor()
exit $code
