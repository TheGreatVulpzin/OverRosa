# Makes OverRosa-SDK-<version>.zip: the tools that make and check a mod.
# overrosa_pack.exe (the rules that the host and the client use), pack_mod.py, the model tools and the docs.
[CmdletBinding()]
param([string]$Version)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))

if (-not $Version) {
    if ($env:GITHUB_REF_TYPE -eq 'tag') { $Version = $env:GITHUB_REF_NAME }
    else { $Version = (& git -C $repo describe --tags --exact-match HEAD) -join '' }
}
if ($Version -notmatch '^v?\d+\.\d+\.\d+(?:-[0-9A-Za-z]+(?:[.-][0-9A-Za-z]+)*)?$') {
    throw 'Use a version such as v0.1.0 or v0.1.0-rc1.'
}
if (-not $Version.StartsWith('v')) { $Version = 'v' + $Version }
$name = "OverRosa-SDK-$Version"
$output = Join-Path $repo 'build\package'
$package = Join-Path $output $name
$zip = Join-Path $output "$name.zip"
$checksum = "$zip.sha256"

$sources = [ordered]@{
    'overrosa_pack.exe' = 'build\hook\overrosa_pack.exe'
    'overrosa_drop.exe' = 'build\hook\overrosa_drop.exe'
    'overrosa_map.exe' = 'build\hook\overrosa_map.exe'
    'pack_mod.py' = 'tools\pack_mod.py'
    'model_convert.py' = 'tools\model_convert.py'
    'model_split.py' = 'tools\model_split.py'
    'mesh_simplify.py' = 'tools\mesh_simplify.py'
    'dds_encode.py' = 'tools\dds_encode.py'
    'pack.md' = 'docs\pack.md'
    'mod-keys-built.md' = 'docs\mod-keys-built.md'
    'model-convert.md' = 'docs\model-convert.md'
    'mod-manager.md' = 'docs\mod-manager.md'
}
# pack_mod.py builds a library for a mod that needs it, so the SDK has the source of each one.
$libraryRoot = Join-Path $repo 'library'
foreach ($file in Get-ChildItem -LiteralPath $libraryRoot -Recurse -File) {
    $relative = 'library/' + $file.FullName.Substring($libraryRoot.Length + 1).Replace('\', '/')
    $sources[$relative] = $relative
}
foreach ($source in $sources.Values) {
    if (-not (Test-Path -LiteralPath (Join-Path $repo $source) -PathType Leaf)) { throw "Build or source file is missing: $source" }
}
if (Test-Path -LiteralPath $package) { Remove-Item -LiteralPath $package -Recurse -Force }
New-Item -ItemType Directory -Path $package -Force | Out-Null
foreach ($entry in $sources.GetEnumerator()) {
    $target = Join-Path $package $entry.Key
    New-Item -ItemType Directory -Path ([IO.Path]::GetDirectoryName($target)) -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $repo $entry.Value) -Destination $target
}
$readme = @'
OverRosa SDK

pack_mod.py <source folder> <mods folder>   builds the folder of a mod and checks it (needs Python 3).
overrosa_pack.exe <mods folder>             checks every mod in a folder with the rules of the host and the client.
overrosa_drop.exe <folder>                  drops each vehicle of the mods with the physics of the game and refuses a body that folds (the folder holds overrosa\mods\<id>).
overrosa_map.exe <game folder> [<mod>]     lists the names of the buildings of a map, for the key location of a mod.
model_convert.py                            turns a .glb or .obj model into a .csm file.
model_split.py                              turns a rigged .glb or .vrm model into one part for each material (needs mesh_simplify.py and model_convert.py; --dds needs dds_encode.py and numpy).

library/overrosa.lib                        effects and shapes for your mod. Write requires=overrosa.lib 1.0 in mod.ini, and pack_mod.py adds it.

Read pack.md first. mod-keys-built.md lists every key of a mod. The mod folder goes into overrosa/mods of a server.
'@
[IO.File]::WriteAllText((Join-Path $package 'README.txt'), $readme + "`n", [Text.UTF8Encoding]::new($false))
[IO.File]::WriteAllText((Join-Path $package 'version.txt'), "$Version`n", [Text.UTF8Encoding]::new($false))
$allowed = @($sources.Keys) + @('README.txt', 'version.txt')

$bytes = [IO.File]::ReadAllBytes((Join-Path $package 'overrosa_pack.exe'))
$offset = [BitConverter]::ToInt32($bytes, 0x3c)
if ($bytes[0] -ne 0x4d -or $bytes[1] -ne 0x5a -or [BitConverter]::ToUInt32($bytes, $offset) -ne 0x4550) {
    throw 'overrosa_pack.exe is not a PE executable.'
}
$actual = @(Get-ChildItem -LiteralPath $package -Force -Recurse -File | ForEach-Object { $_.FullName.Substring($package.Length + 1).Replace('\', '/') })
if (Compare-Object ($allowed | Sort-Object) ($actual | Sort-Object)) { throw 'The package files are not the expected files.' }

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
foreach ($path in @($zip, $checksum)) { if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path } }
$archive = [IO.Compression.ZipFile]::Open($zip, [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($file in $allowed) {
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, (Join-Path $package $file),
            "$name/$file", [IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
} finally { $archive.Dispose() }
$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText($checksum, "$hash  $name.zip`n", [Text.Encoding]::ASCII)
Write-Host "Package: $package"
Write-Host "SHA256: $hash"
[pscustomobject]@{ Version = $Version; Package = $package; Zip = $zip; Checksum = $checksum }
