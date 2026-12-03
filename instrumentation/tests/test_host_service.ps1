# Test of the host service over real sockets on the loopback address.
# It makes a small mod folder, starts overrosa_host.exe with each policy, and runs host_probe.exe
# against it. The probe does what a client does: join, ring, answer, offer, downloads with a hash check.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File instrumentation\tests\test_host_service.ps1 [-BinDir build\hook]
param([string]$BinDir = 'build\hook', [int]$Port = 27900)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path))
$bin = Join-Path $root $BinDir
$service = Join-Path $bin 'overrosa_host.exe'
$probe = Join-Path $bin 'host_probe.exe'
foreach ($exe in $service, $probe) { if (-not (Test-Path $exe)) { Write-Host "missing $exe"; exit 2 } }

$temp = Join-Path $env:TEMP ('overrosa_host_test_' + [guid]::NewGuid().ToString('N').Substring(0, 8))
$mods = Join-Path $temp 'mods'

function Write-Mod([string]$id, [string]$ini, [hashtable]$files) {
    $dir = Join-Path $mods $id
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    [IO.File]::WriteAllText((Join-Path $dir 'mod.ini'), $ini, [Text.Encoding]::ASCII)
    foreach ($name in $files.Keys) {
        $path = Join-Path $dir $name
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $path) | Out-Null
        [IO.File]::WriteAllBytes($path, $files[$name])
    }
}

function Pad([byte[]]$head, [int]$size) {
    $bytes = New-Object byte[] $size
    [Array]::Copy($head, $bytes, $head.Length)
    for ($i = $head.Length; $i -lt $size; $i++) { $bytes[$i] = [byte](($i * 31 + 7) % 251) }
    return , $bytes
}

$png = Pad ([byte[]](0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A)) 2000
$wav = Pad ([byte[]](0x52, 0x49, 0x46, 0x46, 0, 0, 0, 0, 0x57, 0x41, 0x56, 0x45)) 5000
$csm = Pad ([byte[]](0x43, 0x53, 0x4D, 0x6F)) 70000
$city = Pad ([byte[]](0x63)) 3000

$failed = 0
try {
    Write-Mod 'test.cosmetic' "id=test.cosmetic`nname=Test Cosmetic`nversion=1.0.0`nmin_api=1`n" @{
        'texture/desert01.png' = $png; 'sound/shot.wav' = $wav; 'model/item_ak47.csm' = $csm }
    Write-Mod 'test.world' "id=test.world`nname=Test World`nversion=0.1.0`nmin_api=1`nrequired=1`n" @{ 'data/city.sbc' = $city }
    Write-Mod 'test.scripted' "id=test.scripted`nname=Scripted`nversion=1`nmin_api=1`n" @{
        'texture/a.png' = $png; 'scripts/main.lua' = [Text.Encoding]::ASCII.GetBytes('print(1)') }

    # policy, expected status, maps flag
    $cases = @(
        @('accept', 'ok', 1),
        @('accept', 'incompatible', 0),
        @('ignore', 'none', 1),
        @('hold', 'none', 1),
        @('refuse', 'incompatible', 1)
    )
    $index = 0
    foreach ($case in $cases) {
        $port = $Port + $index
        $index++
        $log = Join-Path $temp ('service_' + $index + '.log')
        $label = ('policy ' + $case[0] + ', maps ' + $case[2] + ', expect ' + $case[1])
        $process = Start-Process -FilePath $service -ArgumentList ('"' + $mods + '" ' + $port + ' ' + $case[0] + ' 60') `
            -NoNewWindow -PassThru -RedirectStandardOutput $log
        $ready = $false
        for ($i = 0; $i -lt 50 -and -not $ready; $i++) {
            Start-Sleep -Milliseconds 100
            if ((Test-Path $log) -and (Select-String -Path $log -Pattern 'listening' -Quiet)) { $ready = $true }
        }
        if (-not $ready) { Write-Host ('FAIL service did not start: ' + $label); $failed++; try { $process.Kill() } catch { }; continue }
        $probeLog = Join-Path $temp ('probe_' + $index + '.log')
        $probeProcess = Start-Process -FilePath $probe -ArgumentList ($port.ToString() + ' ' + $case[1] + ' ' + $case[2]) `
            -NoNewWindow -PassThru -Wait -RedirectStandardOutput $probeLog
        try { $process.Kill() } catch { }
        if ($probeProcess.ExitCode -eq 0) { Write-Host ('PASS ' + $label) }
        else {
            Write-Host ('FAIL ' + $label)
            Get-Content $probeLog | ForEach-Object { Write-Host ('   ' + $_) }
            $failed++
        }
        if ($index -eq 1) {
            $text = Get-Content $log -Raw
            if ($text -notmatch 'mod test.cosmetic' -or $text -notmatch 'mod test.world' -or $text -notmatch 'left out: mod test.scripted') {
                Write-Host 'FAIL the catalog log is not what was expected'; Write-Host $text; $failed++
            } else { Write-Host 'PASS the catalog lists 2 mods and leaves the scripted mod out' }
        }
    }
} finally {
    # Delete only the folder that this script made.
    if ($temp.StartsWith($env:TEMP) -and (Split-Path -Leaf $temp).StartsWith('overrosa_host_test_') -and (Test-Path $temp)) {
        Remove-Item -Recurse -Force $temp
    }
}
if ($failed -ne 0) { Write-Host ("$failed checks failed"); exit 1 }
Write-Host 'host service test passed'
exit 0
