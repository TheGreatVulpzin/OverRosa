# The libraries of OverRosa (the folder "library") for a package. A package gets the built folder of each one, so a mod with
# "requires=overrosa.lib 1.0" works with no more files. The caller gives the folder for the result, and gets the paths of the files in it.
function Build-Libraries([string]$Repo, [string]$Destination) {
    if (Test-Path -LiteralPath $Destination) { Remove-Item -LiteralPath $Destination -Recurse -Force }
    New-Item -ItemType Directory -Path $Destination -Force | Out-Null
    foreach ($library in Get-ChildItem -LiteralPath (Join-Path $Repo 'library') -Directory) {
        $output = @(& python -I (Join-Path $Repo 'tools\pack_mod.py') $library.FullName $Destination --no-check)
        if ($LASTEXITCODE -ne 0) { throw "Cannot build the library $($library.Name): $($output -join ' ')" }
    }
    $root = (Resolve-Path -LiteralPath $Destination).Path
    $files = @(Get-ChildItem -LiteralPath $root -Recurse -File | ForEach-Object { $_.FullName.Substring($root.Length + 1).Replace('\', '/') } | Sort-Object)
    if ($files.Count -eq 0) { throw 'The folder "library" has no library.' }
    return $files
}
