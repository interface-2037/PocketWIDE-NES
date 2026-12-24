# PocketWIDE NES game package setup, for Windows (the PowerShell that comes with Windows).
# Finds your NES games on the SD card and gives each game package the same name as your ROM, in the same subfolder, in
# \Saves\pocketwide_nes\common, where the core looks for it. It reads ROMs and writes only .pwp files on the card; it
# never moves or changes a ROM, a save or a .resume file, and goes nowhere online.
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$card = Split-Path -Parent $here
$games = Join-Path $card 'Assets/pocketwide_nes/common'
$saves = Join-Path $card 'Saves/pocketwide_nes/common'
$packs = Join-Path $here 'packages'
$list = @(Get-Content -LiteralPath (Join-Path $here 'games.txt') -Encoding UTF8 | Where-Object { $_.Trim() -and -not $_.StartsWith('#') } | ForEach-Object {
    $p = $_.Trim().Split('|'); @{ Name = $p[0]; Size = [long]$p[1]; Hash = $p[2] } })
if (-not (Test-Path -LiteralPath $games)) { Write-Host "No folder $games. Copy the zip's folders to the SD card first, then run this from the card."; exit 1 }
$root = (Get-Item -LiteralPath $games).FullName
$sizes = @($list | ForEach-Object { $_.Size })
$ready = @{}
$sha = [System.Security.Cryptography.SHA256]::Create()
Write-Host "Looking for your NES games. This can take a minute if there are many."
foreach ($f in @(Get-ChildItem -LiteralPath $games -Recurse -File | Where-Object { $_.Extension -eq '.nes' -and -not $_.Name.StartsWith('._') -and $sizes -contains $_.Length })) {
    $b = [System.IO.File]::ReadAllBytes($f.FullName)
    $h = ([System.BitConverter]::ToString($sha.ComputeHash($b, 16, $b.Length - 16)) -replace '-', '').ToLower()
    foreach ($g in $list) {
        if ($g.Hash -eq $h) {
            $sub = $f.DirectoryName.Substring($root.Length).TrimStart('\', '/')
            $to = $saves; if ($sub) { $to = Join-Path $saves $sub }
            [void][System.IO.Directory]::CreateDirectory($to)
            [System.IO.File]::Copy((Join-Path $packs ($g.Name + '.pwp')), (Join-Path $to ($f.BaseName + '.pwp')), $true)
            Write-Host ("OK         " + $g.Name + " is ready: " + $f.BaseName)
            $ready[$g.Name] = $true
        }
    }
}
foreach ($g in $list) {
    if (-not $ready.ContainsKey($g.Name)) { Write-Host ("NOT FOUND  " + $g.Name + ": this exact version isn't in " + $games + ". That game plays with the normal picture.") }
}
Write-Host ("" + $ready.Count + " of " + $list.Count + " games are ready for the wide view.")
exit 0
