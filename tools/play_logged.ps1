# Plays the game with the frame log on, and prints the numbers when the game closes (slice S13).
#   powershell -File tools\play_logged.ps1 [-Exe build\hook\overrosa_client_native.exe] [-Notes "text"]
# The log has only times and counts (and the names of the window events). It goes to work\logs\play_<time>.csv.
# Play as you play every day. Write down the time when you do something special (minimize, share the screen, join a server): the log has a
# column t_ms (seconds since the start) and the window events, and you can read the clock in the file name.
param([string]$Exe = 'build\hook\overrosa_client_native.exe', [string]$Notes = '')
$ErrorActionPreference = 'Stop'
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$exePath = Join-Path $repo $Exe
if (-not (Test-Path -LiteralPath $exePath)) { throw "No executable: $exePath" }
$logs = Join-Path $repo 'work\logs'
New-Item -ItemType Directory -Force $logs | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$csv = Join-Path $logs "play_$stamp.csv"
$env:SR_FRAME_LOG = '1'
$env:SR_FRAME_LOG_FILE = $csv
Write-Host "Start: $(Get-Date -Format 'HH:mm:ss'). Log: $csv"
$process = Start-Process -FilePath $exePath -WorkingDirectory (Split-Path $exePath) -PassThru
$process.WaitForExit()
Write-Host "End: $(Get-Date -Format 'HH:mm:ss'). Exit code $($process.ExitCode)"
if ($Notes) { Set-Content -Path "$csv.txt" -Value $Notes -Encoding utf8 }
if (Test-Path -LiteralPath $csv) {
    & python -I (Join-Path $repo 'tools\frame_stats.py') $csv --worst 12
} else {
    Write-Warning 'No log. The game must run at least 30 frames of play.'
}
