# OVERROSA BENCHMARK: a console program that measures the speed of the game on this PC, in the style of an old mainframe monitor (the same look as
# tools\overfuzz.ps1). It asks the name of the person, explains what it does, reads the hardware, shows the time that the test needs, and runs the
# game by itself in a set of scenes and modes. At the end it opens the folder with the data and the charts.
#
# Usage:  powershell -NoProfile -ExecutionPolicy Bypass -File benchmark.ps1
#           To see the plans and their times without a run: -PlanOnly [-FakeThreads N] (N pretends this CPU has N threads).
#           For a test of the program itself: [-Name TEXT] [-Yes] [-Quick] [-NoIntro]
# The text of this file is plain ASCII on purpose. The block letters are made at run time.
param(
    [string]$Name = '',
    [switch]$Yes,
    [string]$Profile = '',
    [switch]$PlanOnly,
    [switch]$ScreenTest,
    [int]$FakeThreads = 0,
    [switch]$Quick,
    [switch]$Accurate,
    [switch]$NoIntro,
    [switch]$Video,
    [switch]$NoVideo
)

$ErrorActionPreference = 'Stop'
# A point as the decimal mark in every file, whatever the language of Windows (a comma would break the CSV files).
[System.Threading.Thread]::CurrentThread.CurrentCulture = [System.Globalization.CultureInfo]::InvariantCulture
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$width = 78
$green = 'Green'; $dim = 'DarkGreen'; $alert = 'Red'; $bright = 'White'
$block = [string][char]0x2588
$script:fast = [bool]$NoIntro

# ---- layout of the package ----
# runlist.txt                           what to run (scenes, modes, profiles): the only file to change for a new plan
# bin\overrosa_client_native_smoke.exe  the game, built for the test
# game\                                 the folder of the game (data, model, texture, sound, shader and the DLLs)
# scenes\walk.txt, stress.txt           what the game does in each run
# tools\report.py and the chart code    the report (python\python.exe, or a python on the PATH)
$exe = Join-Path $root 'bin\overrosa_client_native_smoke.exe'
$gameDir = Join-Path $root 'game'
# The game refuses an output folder with a long path (more than about 89 characters), so the work folder must be short. First choice: inside the
# package. Then TEMP, then the root of the drive.
$work = $null
foreach ($candidate in (Join-Path $root 'work'), (Join-Path $env:TEMP 'ORB'), (Join-Path ([System.IO.Path]::GetPathRoot($root)) 'ORB_work')) {
    if (($candidate + '\out').Length -le 80) { $work = $candidate; break }
}
if (-not $work) { Write-Host 'No short folder for the work files. Unzip the package in a folder with a shorter path.'; exit 1 }

# ---- small screen helpers ----

# With no real console (output sent to a file) the screen commands do nothing.
function Clear-Screen { try { [Console]::Clear() } catch { } }

function Say([string]$text, [string]$color) { [Console]::ForegroundColor = $color; [Console]::WriteLine($text) }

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

function Rule { Say ('+' + ('-' * ($width - 2)) + '+') $dim }

function Box([string]$text, [string]$color) {
    if ($text.Length -gt ($width - 4)) { $text = $text.Substring(0, $width - 4) }
    [Console]::ForegroundColor = $dim; [Console]::Write('| ')
    [Console]::ForegroundColor = $color; [Console]::Write($text.PadRight($width - 4))
    [Console]::ForegroundColor = $dim; [Console]::WriteLine(' |')
}

function Format-Time([double]$seconds) {
    $span = [TimeSpan]::FromSeconds([Math]::Max(0, $seconds))
    return ('{0:00}:{1:00}:{2:00}' -f [int][Math]::Floor($span.TotalHours), $span.Minutes, $span.Seconds)
}

$letters = @{
    O = @(' ####  ', '#    # ', '#    # ', '#    # ', ' ####  ')
    V = @('#    # ', '#    # ', '#    # ', ' #  #  ', '  ##   ')
    E = @('###### ', '#      ', '#####  ', '#      ', '###### ')
    R = @('#####  ', '#    # ', '#####  ', '#   #  ', '#    # ')
    S = @(' ##### ', '#      ', ' ####  ', '     # ', '#####  ')
    A = @(' ####  ', '#    # ', '###### ', '#    # ', '#    # ')
    B = @('#####  ', '#    # ', '#####  ', '#    # ', '#####  ')
    N = @('#    # ', '##   # ', '# #  # ', '#  # # ', '#   ## ')
    C = @(' ##### ', '#      ', '#      ', '#      ', ' ##### ')
    H = @('#    # ', '#    # ', '###### ', '#    # ', '#    # ')
    M = @('#    # ', '##  ## ', '# ## # ', '#    # ', '#    # ')
    K = @('#   #  ', '#  #   ', '###    ', '#  #   ', '#   #  ')
}

function Show-Banner {
    foreach ($word in 'OVERROSA', 'BENCHMARK') {
        for ($r = 0; $r -lt 5; $r++) {
            $row = ''
            foreach ($c in $word.ToCharArray()) { $row += $letters[[string]$c][$r] + ' ' }
            Say ('   ' + $row.Replace('#', $block)) $green
            Pause-Ms 40
        }
        [Console]::WriteLine()
    }
}

function Show-Header([string]$page) {
    Clear-Screen
    [Console]::WriteLine()
    Show-Banner
    Slowly ('   P R O J E C T   O V E R R O S A      ' + $page) 2 $dim
    [Console]::WriteLine()
}

# ---- hardware ----

function Get-Hardware {
    $cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
    $cores = (Get-CimInstance Win32_Processor | Measure-Object -Property NumberOfCores -Sum).Sum
    $threads = (Get-CimInstance Win32_Processor | Measure-Object -Property NumberOfLogicalProcessors -Sum).Sum
    $ram = (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB
    $gpu = (Get-CimInstance Win32_VideoController | Where-Object { $_.Name -and $_.CurrentHorizontalResolution } | Select-Object -First 1).Name
    if (-not $gpu) { $gpu = (Get-CimInstance Win32_VideoController | Select-Object -First 1).Name }
    $battery = $null -ne (Get-CimInstance Win32_Battery -ErrorAction SilentlyContinue)
    return @{
        cpu = ($cpu.Name -replace '\s+', ' ').Trim(); cores = [int]$cores; threads = [int]$threads; ram_gb = [Math]::Round($ram, 1)
        gpu = $gpu; os = (Get-CimInstance Win32_OperatingSystem).Caption; clock_mhz = [int]$cpu.MaxClockSpeed; laptop = $battery
    }
}

# ---- the plan: everything comes from runlist.txt ----
# A job is one run of the game: a scene, a mode, the number of solver workers, and whether the run keeps the hash of the physics.

function Get-AutoWorkers([int]$threads) { return [Math]::Max(0, [Math]::Min(15, $threads - 2)) }

function Read-Runlist([string]$path) {
    if (-not (Test-Path $path)) { Write-Host ('The list of runs is missing: ' + $path); exit 1 }
    $list = @{ name = 'OverRosa Benchmark'; env = @{}; modes = [ordered]@{}; scenes = [ordered]@{}; profiles = New-Object System.Collections.ArrayList }
    $profile = $null
    $number = 0
    foreach ($raw in Get-Content $path) {
        $number++
        $line = $raw.Trim()
        if ($line -eq '' -or $line.StartsWith('#')) { continue }
        $words = $line -split '\s+'
        switch ($words[0]) {
            'runlist' { $list.name = ($words | Select-Object -Skip 1) -join ' ' }
            'env' { foreach ($pair in ($words | Select-Object -Skip 2)) { $kv = $pair -split '=', 2; $list.env[$kv[0]] = $kv[1] } }
            'mode' {
                $parts = ($line.Substring(4) -split '\|').Trim()
                $env_ = @{}; $auto = $false
                foreach ($t in ($parts[2] -split '\s+')) { if ($t -eq 'autoworkers') { $auto = $true } elseif ($t -match '=') { $kv = $t -split '=', 2; $env_[$kv[0]] = $kv[1] } }
                $list.modes[$parts[0]] = @{ label = $parts[1]; env = $env_; auto = $auto; info = $(if ($parts.Count -gt 3) { $parts[3] } else { '' }) }
            }
            'scene' {
                $parts = ($line.Substring(5) -split '\|').Trim()
                $sc = @{ label = $parts[1]; file = $parts[2]; guess = 60.0; hashguess = 90.0; stats = 'all' }
                foreach ($kv in ($parts | Select-Object -Skip 3)) {
                    $pair = $kv -split '=', 2
                    if ($pair[0] -eq 'guess') { $sc.guess = [double]$pair[1] } elseif ($pair[0] -eq 'hashguess') { $sc.hashguess = [double]$pair[1] } elseif ($pair[0] -eq 'stats') { $sc.stats = $pair[1] }
                }
                $list.scenes[$parts[0]] = $sc
            }
            'profile' {
                $parts = ($line.Substring(7) -split '\|').Trim()
                $profile = @{ id = $parts[0]; label = $parts[1]; hidden = ($parts.Count -gt 2 -and $parts[2] -eq 'hidden'); steps = New-Object System.Collections.ArrayList }
                [void]$list.profiles.Add($profile)
            }
            { $_ -in 'run', 'sweep', 'check' } {
                if (-not $profile) { Write-Host ('runlist line ' + $number + ': a step before any profile'); exit 1 }
                $opts = @{}
                foreach ($t in ($words | Select-Object -Skip 3)) { $kv = $t -split '=', 2; if ($kv.Count -eq 2) { $opts[$kv[0]] = $kv[1] } }
                [void]$profile.steps.Add(@{ kind = $words[0]; scene = $words[1]; modes = ($words[2] -split ','); opts = $opts; line = $number })
            }
            default { Write-Host ('runlist line ' + $number + ': unknown word ' + $words[0]); exit 1 }
        }
    }
    foreach ($p in $list.profiles) {
        foreach ($st in $p.steps) {
            if (-not $list.scenes.Contains($st.scene)) { Write-Host ('runlist line ' + $st.line + ': unknown scene ' + $st.scene); exit 1 }
            foreach ($m in $st.modes) { if (-not $list.modes.Contains($m)) { Write-Host ('runlist line ' + $st.line + ': unknown mode ' + $m); exit 1 } }
        }
    }
    return $list
}

function New-Job([string]$scene, [string]$mode, [int]$workers, [int]$hash) {
    return [pscustomobject]@{ Scene = $scene; Mode = $mode; Workers = $workers; Hash = $hash; Seconds = 0.0; Ok = 0; Id = '' }
}

function Set-JobIds($jobs) {
    $index = @{}
    foreach ($j in $jobs) {
        $key = $j.Scene + '_' + $j.Mode + '_' + $j.Workers + '_h' + $j.Hash
        $index[$key] = 1 + [int]$index[$key]
        $j.Id = $key + '_' + $index[$key]
    }
}

# The jobs of one profile for this CPU. A mode with autoworkers is skipped when the CPU has no thread to spare.
function New-Plan($hw, $profile) {
    $jobs = New-Object System.Collections.ArrayList
    $free = Get-AutoWorkers $hw.threads
    foreach ($st in $profile.steps) {
        $rounds = if ($st.opts.ContainsKey('rounds')) { [int]$st.opts['rounds'] } else { 1 }
        switch ($st.kind) {
            'sweep' {
                $steps = @($st.opts['steps'] -split ',' | ForEach-Object { [int]$_ } | Where-Object { $_ -le $free })
                foreach ($r in 1..$rounds) { foreach ($n in $steps) { [void]$jobs.Add((New-Job $st.scene $st.modes[0] $n 0)) } }
            }
            default {
                $hash = if ($st.kind -eq 'check') { 1 } else { 0 }
                foreach ($r in 1..$rounds) {
                    foreach ($m in $st.modes) {
                        $workers = 0
                        if ($list.modes[$m].auto) { if ($free -lt 1) { continue }; $workers = $free }
                        [void]$jobs.Add((New-Job $st.scene $m $workers $hash))
                    }
                }
            }
        }
    }
    Set-JobIds $jobs
    return $jobs
}

# The tool that makes the MP4. The video zip adds tools\ffmpeg\ffmpeg.exe (with its DLLs); otherwise the one on the PATH is used. No tool, no video option.
function Get-Ffmpeg {
    foreach ($c in (Join-Path $root 'tools\ffmpeg\ffmpeg.exe'), (Join-Path $root 'tools\ffmpeg.exe')) { if (Test-Path $c) { return $c } }
    $found = Get-Command ffmpeg -ErrorAction SilentlyContinue
    if ($found) { return $found.Source }
    return ''
}

# The environment of a run: the common variables, the variables of the mode, and the worker count of a sweep step.
function Get-JobEnv($job) {
    $e = @{}
    foreach ($k in $list.env.Keys) { $e[$k] = $list.env[$k] }
    $mode = $list.modes[$job.Mode]
    foreach ($k in $mode.env.Keys) { $e[$k] = $mode.env[$k] }
    if ($job.Workers -gt 0 -and -not $mode.auto) { $e['SR_SOLVER_THREADS'] = [string]$job.Workers }
    if ($job.Hash -eq 1) { $e['SR_PHYS_HASH'] = '1' }
    if ($job.Hash -eq 2) { $e['SR_SMOKE_VIDEO'] = (Join-Path $work 'out\video.mp4'); $e['SR_SMOKE_FFMPEG'] = $script:ffmpeg; $e['SR_SMOKE_VIDEO_FPS'] = '20' }
    return $e
}

# ---- one run of the game ----

function Invoke-Job($job, $resultDir, [scriptblock]$draw) {
    if (Test-Path $work) { Remove-Item -Recurse -Force $work }
    New-Item -ItemType Directory -Path $work | Out-Null
    & robocopy $gameDir $work /E /NFL /NDL /NJH /NJS /NP | Out-Null
    $out = Join-Path $work 'out'
    New-Item -ItemType Directory -Path (Join-Path $out 'shots') -Force | Out-Null
    $env_ = Get-JobEnv $job
    $env_['SR_SMOKE'] = 'script'
    $env_['SR_SMOKE_SCRIPT'] = Join-Path $root ($list.scenes[$job.Scene].file -replace '/', '\')
    $env_['SR_SMOKE_OUTPUT'] = $out
    $saved = @{}
    foreach ($k in $env_.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $env_[$k]) }
    $log = Join-Path $work 'run.log'
    $started = Get-Date
    try {
        $p = Start-Process -FilePath $exe -WorkingDirectory $work -RedirectStandardOutput $log -RedirectStandardError (Join-Path $work 'run_err.log') -PassThru
    } finally {
        foreach ($k in $env_.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    $limit = 1800
    # A physics check must not be disturbed: the screen is drawn rarely and the log is not read, so the PC stays as quiet as for a plain run.
    $quiet = ($job.Hash -eq 1)
    $lastDraw = -100.0
    while (-not $p.HasExited) {
        $t = ((Get-Date) - $started).TotalSeconds
        if (-not $quiet -or ($t - $lastDraw) -ge 10) { & $draw $t; $lastDraw = $t }
        Start-Sleep -Milliseconds $(if ($quiet) { 1500 } else { 500 })
        if (((Get-Date) - $started).TotalSeconds -gt $limit) { $p.Kill(); break }
    }
    $job.Seconds = ((Get-Date) - $started).TotalSeconds
    $errLog = Join-Path $work 'run_err.log'
    $text = ''
    foreach ($f in $log, $errLog) { if (Test-Path $f) { $text += [string](Get-Content $f -Raw) } }
    $job.Ok = if ($text -match 'SMOKE PASS script') { 1 } else { 0 }
    $frameLog = Join-Path $work 'frame_log.csv'
    if (Test-Path $frameLog) { Copy-Item $frameLog (Join-Path $resultDir ($job.Id + '.csv')) -Force }
    Set-Content -Encoding ASCII (Join-Path $resultDir ($job.Id + '.log')) $text
    $video = Join-Path $out 'video.mp4'
    if ($job.Hash -eq 2 -and (Test-Path $video)) { Copy-Item $video (Join-Path $resultDir 'overrosa_scene.mp4') -Force }
}

# ---- pages ----

function Read-Name {
    while ($true) {
        Show-Header 'PAGE 1 OF 3     OPERATOR'
        Box '' $green
        Say '   WHAT IS YOUR NAME?  THE NAME GOES INTO THE REPORT AND THE FOLDER.' $dim
        [Console]::WriteLine()
        [Console]::ForegroundColor = $green
        try { [Console]::CursorVisible = $true } catch { }
        [Console]::Write('   NAME ===> ')
        $text = [Console]::ReadLine()
        if ($text -and $text.Trim().Length -gt 0) { return $text.Trim() }
    }
}

function Show-Explain {
    Show-Header 'PAGE 2 OF 3     WHAT HAPPENS'
    $lines = @(
        'THIS PROGRAM RUNS THE GAME BY ITSELF, AGAIN AND AGAIN, IN TWO SCENES:',
        '   WALK    A PERSON IN THE DEMO. LIGHT PHYSICS.',
        '   STRESS  A ROUND WITH 24 CARS AND 24 HUMANS. HEAVY PHYSICS.',
        '',
        'EACH SCENE RUNS WITH THE ORIGINAL GAME AND WITH EACH SPEED-UP, SO THE',
        'REPORT SHOWS WHAT EACH ONE GAINS ON YOUR CPU. IT ALSO CHECKS THAT THE',
        'PHYSICS IS THE SAME, FRAME BY FRAME. IT USES NO NETWORK AND KEEPS NO',
        'FILE OUTSIDE THIS FOLDER.',
        '',
        'PLEASE DO NOT USE THE PC WHILE IT RUNS: CLOSE THE BROWSER, VIDEOS AND',
        'GAMES. A BUSY PC SPOILS THE NUMBERS. WINDOWS OF THE GAME OPEN AND CLOSE',
        'BY THEMSELVES. DO NOT CLICK THEM.'
    )
    foreach ($l in $lines) { Slowly ('   ' + $l) 1 $green }
    [Console]::WriteLine()
    [Console]::ForegroundColor = $bright
    [Console]::Write('   PRESS ENTER ===> ')
    [void][Console]::ReadLine()
}

# The seconds of a run, from the guess of the scene in runlist.txt (a slow PC) and 8 seconds to copy the game and to start it.
function Get-Guess($job) {
    $scene = $list.scenes[$job.Scene]
    return $(if ($job.Hash -eq 1) { $scene.hashguess } elseif ($job.Hash -eq 2) { $scene.hashguess * 1.3 } else { $scene.guess }) + 8
}

function Get-Estimate($jobs) {
    $total = 0.0
    foreach ($j in $jobs) { $total += Get-Guess $j }
    return $total
}

# $choices: one {profile, jobs} for each profile the person can pick. Returns the number of the choice, or 0 to stop.
function Show-Plan($hw, $choices) {
    Show-Header 'PAGE 3 OF 3     YOUR PC AND THE PLAN'
    Rule
    Box ('CPU     ' + $hw.cpu) $green
    Box ('CORES   ' + $hw.cores + '   THREADS ' + $hw.threads + '   MEMORY ' + $hw.ram_gb + ' GB') $green
    Box ('GRAPHICS ' + $hw.gpu) $green
    Box ('SYSTEM  ' + $hw.os) $green
    Rule
    $free = Get-AutoWorkers $hw.threads
    if ($free -ge 1) { Box ('THE GAME USES UP TO ' + $free + ' WORKER THREADS FOR THE SOLVER ON THIS CPU (THE REST STAYS FREE).') $green }
    else { Box 'THIS CPU HAS NO THREADS TO SPARE FOR THE SOLVER, SO THOSE TESTS ARE SKIPPED.' $dim }
    for ($n = 0; $n -lt $choices.Count; $n++) {
        $c = $choices[$n]
        Box (([string]($n + 1)) + '  ' + $c.profile.label.PadRight(10) + ' ABOUT ' + (Format-Time (Get-Estimate $c.jobs)) + '   ' + $c.jobs.Count + ' RUNS') $bright
    }
    Box 'THE TIMES (HH:MM:SS) ARE A GUESS AND ARE CORRECTED AS THE TEST RUNS.' $dim
    if ($hw.laptop) { Box 'THIS IS A LAPTOP: PLUG IT IN AND USE THE BEST POWER MODE.' $alert }
    Rule
    [Console]::WriteLine()
    if ($Yes) {
        $want = if ($Profile) { $Profile } elseif ($Quick) { 'quick' } elseif ($Accurate) { 'accurate' } else { $choices[0].profile.id }
        for ($n = 0; $n -lt $choices.Count; $n++) { if ($choices[$n].profile.id -eq $want) { return $n + 1 } }
        Write-Host ('There is no profile named ' + $want); exit 1
    }
    [Console]::ForegroundColor = $bright
    [Console]::Write('   WHICH TEST? 1 TO ' + $choices.Count + ', OR N TO STOP ===> ')
    $answer = [Console]::ReadLine().Trim()
    if ($answer -match '^\d+$' -and [int]$answer -ge 1 -and [int]$answer -le $choices.Count) { return [int]$answer }
    if ($answer -match '^[yYsS]') { return 1 }
    return 0
}

# ---- the run screen: what runs now, bars, a live frame rate, and a log ----

$script:log = New-Object System.Collections.ArrayList
$script:logFile = $null
$script:beam = 0
$script:liveCache = @{ at = [DateTime]::MinValue; frames = 0; fps = 0.0; history = @() }

function Add-Log([string]$text) {
    $line = (Get-Date -Format 'HH:mm:ss') + '  ' + $text
    [void]$script:log.Add($line)
    if ($script:logFile) { Add-Content -Encoding ASCII -Path $script:logFile -Value $line }
}

# One line of the screen, padded to the width, so the next draw overwrites the last one with no clear (no flicker).
function Put-Line([string]$text, [string]$color) {
    if ($text.Length -gt $width) { $text = $text.Substring(0, $width) }
    [Console]::ForegroundColor = $color
    [Console]::WriteLine($text.PadRight($width))
}

function Put-Box([string]$text, [string]$color) {
    $inner = $width - 4
    if ($text.Length -gt $inner) { $text = $text.Substring(0, $inner) }
    [Console]::ForegroundColor = $dim; [Console]::Write('| ')
    [Console]::ForegroundColor = $color; [Console]::Write($text.PadRight($inner))
    [Console]::ForegroundColor = $dim; [Console]::WriteLine(' |')
}

# The bright "=" of the beam moves along the top rule, as in tools\overfuzz.ps1.
function Put-ScanRule {
    $length = $width - 2
    $at = $script:beam % $length
    [Console]::ForegroundColor = $dim; [Console]::Write('+')
    for ($i = 0; $i -lt $length; $i++) {
        $d = [Math]::Abs($i - $at)
        if ($d -le 2) { [Console]::ForegroundColor = $bright; [Console]::Write('=') } elseif ($d -le 5) { [Console]::ForegroundColor = $green; [Console]::Write('-') } else { [Console]::ForegroundColor = $dim; [Console]::Write('-') }
    }
    [Console]::ForegroundColor = $dim; [Console]::WriteLine('+')
}

function Get-Bar([double]$fraction, [int]$length) {
    $fraction = [Math]::Max(0.0, [Math]::Min(1.0, $fraction))
    $filled = [int]($length * $fraction)
    return '[' + ($block * $filled) + ('.' * ($length - $filled)) + ']'
}

# The last frames of the log of the game that runs now: the frame rate of the last second, shown as a live meter. It reads the end of the file once a second.
function Get-LiveFrames {
    if (((Get-Date) - $script:liveCache.at).TotalSeconds -lt 1.0) { return $script:liveCache }
    $script:liveCache.at = Get-Date
    $file = Join-Path $work 'frame_log.csv'
    if (Test-Path $file) {
        try {
            $stream = [System.IO.File]::Open($file, 'Open', 'Read', 'ReadWrite')
            $take = [Math]::Min($stream.Length, 6000)
            [void]$stream.Seek(-$take, 'End')
            $reader = New-Object System.IO.StreamReader($stream)
            $rows = $reader.ReadToEnd() -split "`n" | Where-Object { $_ -match '^\d' }
            $reader.Close()
            $periods = @($rows | Select-Object -Last 20 | ForEach-Object { [double](($_ -split ',')[0]) } | Where-Object { $_ -gt 0 })
            if ($periods.Count -gt 3) {
                $script:liveCache.fps = 1000.0 / (($periods | Measure-Object -Average).Average)
                $script:liveCache.history = @($script:liveCache.history + $script:liveCache.fps | Select-Object -Last 40)
            }
        } catch { }
    }
    return $script:liveCache
}

function Get-Spark($values, [double]$top) {
    $marks = ' .:-=+*#' + $block
    $text = ''
    foreach ($v in $values) { $text += $marks[[Math]::Min($marks.Length - 1, [int]([Math]::Max(0, $v) / [Math]::Max(1.0, $top) * ($marks.Length - 1)))] }
    return $text
}

# The mean frame rate of a finished run, from its frame log (the frames after the load of the game).
function Get-RunFps([string]$csv) {
    if (-not (Test-Path $csv)) { return 0.0 }
    $rows = @(Import-Csv $csv | Select-Object -Skip 40)
    if ($rows.Count -lt 10) { return 0.0 }
    $mean = ($rows | ForEach-Object { [double]$_.period_ms } | Where-Object { $_ -lt 1000 } | Measure-Object -Average).Average
    return $(if ($mean -gt 0) { 1000.0 / $mean } else { 0.0 })
}

function Get-SceneInfo($id) {
    $file = Join-Path $root ($list.scenes[$id].file -replace '/', '\')
    if (Test-Path $file) {
        # A scene names itself with one line: "# info: text".
        foreach ($l in (Get-Content $file -TotalCount 12)) { if ($l -match '^#\s*info:\s*(.+)$') { return $Matches[1].Trim() } }
    }
    return ''
}

function Get-Wrapped([string]$text, [int]$length, [int]$lines) {
    $out = @(); $words = $text -split '\s+'; $current = ''
    foreach ($w in $words) {
        if (($current + ' ' + $w).Trim().Length -gt $length) { $out += $current.Trim(); $current = $w } else { $current = ($current + ' ' + $w) }
        if ($out.Count -ge $lines) { break }
    }
    if ($out.Count -lt $lines -and $current.Trim() -ne '') { $out += $current.Trim() }
    while ($out.Count -lt $lines) { $out += '' }
    return $out | Select-Object -First $lines
}

# $state: jobs, index, elapsed (seconds of this run), expected (seconds of this run), left (seconds of the test), started (time of the test)
function Show-Run($state) {
    try { [Console]::SetCursorPosition(0, 0) } catch { }
    $script:beam += 3
    $jobs = $state.jobs; $job = $jobs[$state.index]
    $scene = $list.scenes[$job.Scene]; $mode = $list.modes[$job.Mode]
    $live = Get-LiveFrames
    Put-ScanRule
    Put-Box ('O V E R R O S A   B E N C H M A R K        ' + $list.name.ToUpper()) $green
    Put-Box ($hw.cpu + '   ' + $hw.threads + ' THREADS   ' + $hw.ram_gb + ' GB') $dim
    Rule
    $what = $scene.label + '   /   ' + $mode.label + $(if ($job.Workers -gt 0) { '  (+' + $job.Workers + ' WORKERS)' } else { '' }) + $(if ($job.Hash -eq 1) { '   [PHYSICS CHECK]' } else { '' })
    Put-Box ('RUN ' + ($state.index + 1) + ' OF ' + $jobs.Count + '     ' + $what) $bright
    $info = Get-Wrapped (Get-SceneInfo $job.Scene) ($width - 14) 4
    for ($n = 0; $n -lt 4; $n++) { Put-Box ($(if ($n -eq 0) { 'SCENE  ' } else { '       ' }) + $info[$n]) $green }
    $modeInfo = Get-Wrapped $mode.info ($width - 14) 2
    for ($n = 0; $n -lt 2; $n++) { Put-Box ($(if ($n -eq 0) { 'MODE   ' } else { '       ' }) + $modeInfo[$n]) $green }
    Rule
    $barLength = $width - 36
    $thisFraction = $state.elapsed / [Math]::Max(1.0, $state.expected)
    Put-Box ('THIS RUN ' + (Get-Bar $thisFraction $barLength) + ' ' + (Format-Time $state.elapsed) + ' / ' + (Format-Time $state.expected)) $green
    $total = ($state.index + [Math]::Min(0.99, $thisFraction)) / [Math]::Max(1, $jobs.Count)
    Put-Box ('TEST     ' + (Get-Bar $total $barLength) + ' ' + ('{0,3}%' -f [int](100 * $total)) + '   LEFT ' + (Format-Time $state.left)) $bright
    Put-Box ('ENDS AT  ' + (Get-Date).AddSeconds($state.left).ToString('HH:mm') + '     STARTED ' + $state.started.ToString('HH:mm')) $dim
    Rule
    $fpsText = if ($live.fps -gt 0) { '{0,6:N1} FPS' -f $live.fps } else { '   ... FPS' }
    Put-Box ('LIVE  ' + $fpsText + '   ' + (Get-Spark $live.history 120)) $bright
    Rule
    Put-Box 'LOG' $bright
    $rows = @($script:log | Select-Object -Last 9)
    for ($n = 0; $n -lt 9; $n++) { Put-Box ($(if ($n -lt $rows.Count) { $rows[$n] } else { '' })) $dim }
    Rule
    Put-Box 'DO NOT USE THE PC. THE GAME WINDOW OPENS AND CLOSES BY ITSELF.' $alert
    Put-ScanRule
}

# ---- main ----

$runlistPath = Join-Path $root 'runlist.txt'
$list = Read-Runlist $runlistPath
if (-not $PlanOnly -and -not $ScreenTest -and -not (Test-Path $exe)) { Say ('The game for the test is missing: ' + $exe) $alert; exit 1 }
if (-not $PlanOnly -and -not $ScreenTest -and -not (Test-Path $gameDir)) { Say ('The folder of the game is missing: ' + $gameDir) $alert; exit 1 }

try { [Console]::BackgroundColor = 'Black' } catch { }
# The run screen is 38 lines high: ask for a taller window (a console that cannot grow keeps its size).
try { if ([Console]::WindowHeight -lt 40) { [Console]::SetWindowSize([Math]::Max(82, [Console]::WindowWidth), 40) } } catch { try { [Console]::BufferHeight = 60; [Console]::SetWindowSize([Math]::Max(82, [Console]::WindowWidth), 40) } catch { } }
Clear-Screen
if ($Name -eq '') { $Name = Read-Name } else { Show-Header 'OPERATOR' }
if (-not $Yes) { Show-Explain }
$hw = Get-Hardware
if ($FakeThreads -gt 0) { $hw.threads = $FakeThreads }
$choices = @()
foreach ($p in $list.profiles) {
    if ($p.hidden -and $p.id -ne $Profile -and -not ($Quick -and $p.id -eq 'quick')) { continue }
    $choices += , @{ profile = $p; jobs = (New-Plan $hw $p) }
}
if ($ScreenTest) {
    # Draw the run screen once with made up numbers, to see the layout (and to test it in a script).
    $jobs = $choices[0].jobs
    Add-Log 'TEST STARTED. 26 RUNS, PROFILE STANDARD'; Add-Log 'DONE   demo1 / vanilla  41.2 FPS  in 33 s'; Add-Log 'START  2/26  demo1 / plus'
    $script:liveCache.fps = 37.5; $script:liveCache.history = @(30, 33, 40, 38, 25, 18, 22, 36, 41, 39)
    Show-Run @{ jobs = $jobs; index = 5; elapsed = 31.0; expected = 70.0; left = 812.0; started = (Get-Date).AddMinutes(-4) }
    exit 0
}
if ($PlanOnly) {
    foreach ($c in $choices) { Say ('{0,-10} {1,3} runs, about {2}' -f $c.profile.id, $c.jobs.Count, (Format-Time (Get-Estimate $c.jobs))) $green }
    exit 0
}
$pick = Show-Plan $hw $choices
if ($pick -eq 0) { Say '   STOPPED. NOTHING WAS RUN.' $dim; exit 0 }
$jobs = $choices[$pick - 1].jobs
$profileId = $choices[$pick - 1].profile.id
$script:ffmpeg = Get-Ffmpeg
$wantVideo = $false
if ($Video -and $script:ffmpeg -ne '') { $wantVideo = $true }
elseif (-not $NoVideo -and -not $Yes -and $script:ffmpeg -ne '') {
    [Console]::WriteLine()
    Say '   RECORD A VIDEO (MP4) OF THE SCENE?' $bright
    Say '   IT IS ONE EXTRA RUN AT THE END, NOT PART OF THE NUMBERS. IT TAKES ABOUT 1.3 TIMES A NORMAL RUN.' $dim
    Say '   TYPE Y TO RECORD, OR PRESS ENTER TO SKIP: ' $green
    $wantVideo = ([Console]::ReadLine().Trim().ToUpper() -eq 'Y')
} elseif ($Video) { Say '   NO FFMPEG FOUND, SO NO VIDEO.' $alert }
if ($wantVideo) {
    $last = $jobs | Where-Object { $_.Hash -eq 0 } | Select-Object -Last 1
    if ($last) {
        $all = New-Object System.Collections.ArrayList; foreach ($j in $jobs) { [void]$all.Add($j) }
        [void]$all.Add((New-Job $last.Scene $last.Mode $last.Workers 2))
        Set-JobIds $all
        $jobs = $all
    }
}

$safe = ($Name -replace '[^A-Za-z0-9_-]', '_')
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$resultDir = Join-Path $root ('results\' + $safe + '_' + $stamp)
New-Item -ItemType Directory -Path $resultDir -Force | Out-Null
# The labels and the order of the modes go to the report, so a mode that a new runlist adds gets its bar with no change in the report code.
$modeList = @(); foreach ($k in $list.modes.Keys) { $modeList += , @{ id = $k; label = $list.modes[$k].label } }
$sceneList = @(); foreach ($k in $list.scenes.Keys) { $sceneList += , @{ id = $k; label = $list.scenes[$k].label; stats = $list.scenes[$k].stats } }
$phaseList = @(); $sceneFile = Join-Path $root ($list.scenes[@($list.scenes.Keys)[0]].file -replace '/', '\')
if (Test-Path $sceneFile) { foreach ($l in (Get-Content $sceneFile)) { if ($l -match '^mark\s+(\S+)') { $phaseList += $Matches[1] } } }
$meta = @{ phases = $phaseList; name = $Name; date = (Get-Date -Format 'yyyy-MM-dd HH:mm'); hardware = $hw; runlist = $list.name; profile = $profileId; modes = $modeList; scenes = $sceneList }
$meta | ConvertTo-Json -Depth 5 | Set-Content -Encoding ASCII (Join-Path $resultDir 'meta.json')
Copy-Item $runlistPath (Join-Path $resultDir 'runlist.txt')
Clear-Screen

Clear-Screen
try { [Console]::CursorVisible = $false } catch { }
$done = @{}
$script:logFile = Join-Path $resultDir 'benchmark.log'
$testStarted = Get-Date
Add-Log ('TEST STARTED. ' + $jobs.Count + ' RUNS, PROFILE ' + $profileId.ToUpper() + ', NAME ' + $Name)
Add-Log ('CPU ' + $hw.cpu + ', ' + $hw.threads + ' THREADS, ' + $hw.ram_gb + ' GB')
for ($i = 0; $i -lt $jobs.Count; $i++) {
    $job = $jobs[$i]
    $remaining = 0.0
    for ($k = $i; $k -lt $jobs.Count; $k++) {
        $s = $jobs[$k].Scene + $jobs[$k].Hash
        $remaining += $(if ($done.ContainsKey($s) -and $done[$s].Count -gt 0) { ($done[$s] | Measure-Object -Average).Average + 8 } else { Get-Guess $jobs[$k] })
    }
    $key0 = $job.Scene + $job.Hash
    $expected = $(if ($done.ContainsKey($key0) -and $done[$key0].Count -gt 0) { ($done[$key0] | Measure-Object -Average).Average } else { Get-Guess $job })
    $script:liveCache.history = @(); $script:liveCache.fps = 0.0
    Add-Log ('START  ' + ($i + 1) + '/' + $jobs.Count + '  ' + $job.Scene + ' / ' + $job.Mode + $(if ($job.Workers -gt 0) { ' +' + $job.Workers } else { '' }) + $(if ($job.Hash -eq 1) { '  (physics check)' } elseif ($job.Hash -eq 2) { '  (VIDEO RECORDING)' } else { '' }))
    $state = @{ jobs = $jobs; index = $i; elapsed = 0.0; expected = $expected; left = $remaining; started = $testStarted }
    $drawer = { param($t) $state.elapsed = $t; $state.left = [Math]::Max(0, $remaining - $t); Show-Run $state }
    Invoke-Job $job $resultDir $drawer
    if ($job.Ok -eq 1) {
        $key = $job.Scene + $job.Hash
        if (-not $done.ContainsKey($key)) { $done[$key] = New-Object System.Collections.ArrayList }
        [void]$done[$key].Add($job.Seconds)
        $fps = Get-RunFps (Join-Path $resultDir ($job.Id + '.csv'))
        Add-Log ('DONE   ' + $job.Scene + ' / ' + $job.Mode + '  ' + $(if ($fps -gt 0) { ('{0:N1} FPS' -f $fps) } else { '' }) + '  in ' + [int]$job.Seconds + ' s')
    } else {
        Add-Log ('FAILED ' + $job.Scene + ' / ' + $job.Mode + ' (the game did not finish the script)')
    }
}
Add-Log 'ALL RUNS ENDED. MAKING THE REPORT.'
try { [Console]::CursorVisible = $true } catch { }

$jobs | Select-Object @{n = 'id'; e = { $_.Id } }, @{n = 'scene'; e = { $_.Scene } }, @{n = 'mode'; e = { $_.Mode } }, @{n = 'workers'; e = { $_.Workers } },
    @{n = 'seconds'; e = { [Math]::Round($_.Seconds, 1) } }, @{n = 'ok'; e = { $_.Ok } }, @{n = 'hash'; e = { $_.Hash } } |
    Export-Csv -NoTypeInformation -Encoding ASCII (Join-Path $resultDir 'jobs.csv')

if (Test-Path $work) { Remove-Item -Recurse -Force $work }
Clear-Screen
Show-Header 'FINISHED'
$python = Join-Path $root 'python\python.exe'
if (-not (Test-Path $python)) { $python = 'python' }
Say '   MAKING THE REPORT AND THE CHARTS...' $green
& $python -I (Join-Path $root 'tools\report.py') $resultDir | ForEach-Object { Say ('   ' + $_) $dim }
$failed = ($jobs | Where-Object { $_.Ok -eq 0 }).Count
if ($failed -gt 0) { Say ('   ' + $failed + ' RUN(S) DID NOT FINISH. THE REPORT USES THE OTHERS.') $alert }
[Console]::WriteLine()
Say ('   THE FOLDER WITH THE DATA AND THE CHARTS: ' + $resultDir) $bright
Say '   SEND THIS FOLDER (ZIPPED) BACK. IT HOLDS ONLY NUMBERS AND PICTURES.' $green
if (-not $Yes) { Start-Process explorer.exe $resultDir }
