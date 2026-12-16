# Plays the game with the frame log on, and prints the numbers when the game closes (slice S13).
#   powershell -File tools\play_logged.ps1 [-GameDir <folder with data, shader, sound, texture and the DLL files>] [-Notes "text"]
# The client needs its DLL files next to the exe and the folders of the game data. This script makes a run folder (work\play) with the new exe, copies of the
# DLL files and links to the data folders of GameDir, so the data is not copied. GameDir is the demo client folder of build\package by default. Use your own
# game folder with -GameDir if you want the game files of your install.
# The log has only times and counts (and the names of the window events). It goes to work\logs\play_<time>.csv.
# Play as you play every day. Write down the time when you do something special (minimize, share the screen, join a server): the log has a
# column t_ms (seconds since the start) and the window events, and the file name has the clock.
param([string]$GameDir = 'build\package\OverRosa-demo-client-20261203', [string]$Notes = '')
$ErrorActionPreference = 'Stop'
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$exeSource = Join-Path $repo 'build\hook\overrosa_client_native.exe'
if (-not (Test-Path -LiteralPath $exeSource)) { throw "No executable: $exeSource. Build it first." }
$game = if ([IO.Path]::IsPathRooted($GameDir)) { $GameDir } else { Join-Path $repo $GameDir }
$dlls = 'SDL2.dll', 'OpenAL32.dll', 'wrap_oal.dll', 'libspeex.dll', 'libspeexdsp.dll'
$dirs = 'data', 'shader', 'sound', 'texture'
foreach ($name in $dlls + $dirs) {
    if (-not (Test-Path -LiteralPath (Join-Path $game $name))) { throw "GameDir has no $name : $game" }
}
$run = Join-Path $repo 'work\play'
New-Item -ItemType Directory -Force $run | Out-Null
foreach ($name in $dlls) { Copy-Item -LiteralPath (Join-Path $game $name) -Destination $run -Force }
foreach ($name in $dirs) {
    $link = Join-Path $run $name
    if (Test-Path -LiteralPath $link) { (Get-Item -LiteralPath $link -Force).Delete() }
    New-Item -ItemType Junction -Path $link -Target (Join-Path $game $name) | Out-Null
}
$exe = Join-Path $run 'overrosa_client_native.exe'
Copy-Item -LiteralPath $exeSource -Destination $exe -Force
$logs = Join-Path $repo 'work\logs'
New-Item -ItemType Directory -Force $logs | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$csv = Join-Path $logs "play_$stamp.csv"
$env:SR_FRAME_LOG = '1'
$env:SR_FRAME_LOG_FILE = $csv
Write-Host "Start: $(Get-Date -Format 'HH:mm:ss'). Log: $csv"
$process = Start-Process -FilePath $exe -WorkingDirectory $run -PassThru
$process.WaitForExit()
Write-Host "End: $(Get-Date -Format 'HH:mm:ss'). Exit code $($process.ExitCode)"
if ($Notes) { Set-Content -Path "$csv.txt" -Value $Notes -Encoding utf8 }
if (Test-Path -LiteralPath $csv) {
    & python -I (Join-Path $repo 'tools\frame_stats.py') $csv --worst 12
} else {
    Write-Warning 'No log. The game must run at least 30 frames of play.'
}
