# build-3.0.ps1: one command to check, test, build and package PocketWIDE NES 3.0 on Windows.
# Installs nothing. Reports what is missing and stops before the step that needs it.
#   powershell -ExecutionPolicy Bypass -File scripts\build-3.0.ps1 -Version 3.0.0-beta3 [-Quartus C:\intelFPGA_lite\25.1std\quartus\bin64] [-SkipCompile]
param(
  [Parameter(Mandatory = $true)][string]$Version,   # e.g. 3.0.0-beta3 (no default: an old default mislabelled builds)
  [string]$Quartus = "",
  [switch]$SkipCompile
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root
$missing = @()
function Have($cmd) { return [bool](Get-Command $cmd -ErrorAction SilentlyContinue) }

Write-Host "== 1. tools"
$py = if (Have "python") { "python" } elseif (Have "py") { "py" } else { $null }
if (-not $py) { $missing += "Python 3 (python or py on PATH)" } else { & $py --version }
if (-not $Quartus) {
  foreach ($c in @("C:\intelFPGA_lite\21.1\quartus\bin64", "C:\intelFPGA_lite\25.1std\quartus\bin64", "C:\intelFPGA_lite\18.1\quartus\bin64", "C:\altera_lite\25.1std\quartus\bin64")) {
    if (Test-Path "$c\quartus_sh.exe") { $Quartus = $c; break }
  }
}
$qsh = if ($Quartus) { Join-Path $Quartus "quartus_sh.exe" } else { "" }
if (-not $SkipCompile) {
  if (-not $qsh -or -not (Test-Path $qsh)) { $missing += "Quartus Prime Lite with Cyclone V (pass -Quartus <...\quartus\bin64>)" }
  else {
    $v = (& $qsh --version) -join " "
    Write-Host "Quartus: $Quartus"
    if ($v -notmatch "Lite") { $missing += "Quartus reports no Lite Edition (Standard asks for a licence): $v" }
    if ($v -notmatch "21\.1") { Write-Host "note: the 2.0.0 and 3.0 cloud builds used Quartus 21.1; 25.1 uses more of the chip for the same design, so a 25.1 fit may fail where 21.1 fits" }
  }
}
$gcc = Have "riscv64-unknown-elf-gcc"
if (-not $gcc) { Write-Host "note: riscv64-unknown-elf-gcc not found: using the map program already in target/pocket (built in the cloud); package SDK builds also need it" }
if ($missing.Count) { Write-Host "MISSING:"; $missing | ForEach-Object { Write-Host "  - $_" }; exit 2 }

Write-Host "== 2. verification (host tools, no ROMs needed)"
& $py tests\host\test_pwnes.py
if ($LASTEXITCODE) { Write-Host "host tool tests failed"; exit 3 }
foreach ($d in @(".github\workflows")) { if (Test-Path $d) { Write-Host "STOP: $d exists (project rule: no workflow files)"; exit 3 } }

if ($gcc) {
  Write-Host "== 3. map program"
  if (Have "bash") { bash src/fw/build.sh } else { Write-Host "note: no bash; skipping firmware rebuild" }
}

if ($SkipCompile) { Write-Host "compile skipped"; exit 0 }
Write-Host "== 4. compile (20-40 min)"
Get-ChildItem projects -Recurse -Directory -Force | ForEach-Object { $_.Attributes = $_.Attributes -band -bnot [IO.FileAttributes]::ReadOnly }
Remove-Item -ErrorAction SilentlyContinue projects\output_files\nes_pocket.sta.summary, projects\output_files\nes_pocket.fit.summary
Push-Location projects
& $qsh --flow compile nes_pocket
$rc = $LASTEXITCODE
Pop-Location
if ($rc) { Write-Host "compile failed (exit $rc): see projects\output_files\nes_pocket.flow.rpt"; exit 4 }

Write-Host "== 5. fit and timing"
Get-Content projects\output_files\nes_pocket.fit.summary
$sta = Get-Content projects\output_files\nes_pocket.sta.summary -Raw
Write-Host $sta
if ($sta -match "Slack\s*:\s*-") { Write-Host "STOP: negative slack; no zip made (try quartus_fit --seed=N, then quartus_asm and quartus_sta)"; exit 5 }

Write-Host "== 6. package"
& $py tools\package_core.py projects\output_files\nes_pocket.rbf $Version dist
Write-Host "done: dist\ (ROM-free). Not uploaded anywhere."
