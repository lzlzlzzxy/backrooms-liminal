# Regenerate the 8 documentation screenshots from the live renderer.
# Usage (from anywhere): powershell -ExecutionPolicy Bypass -File scripts\run_showcase_shots.ps1
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Exe = Join-Path $Root 'dist\BackroomsLiminal.exe'
if (-not (Test-Path -LiteralPath $Exe)) { $Exe = Join-Path $Root 'build\Release\BackroomsLiminal.exe' }
if (-not (Test-Path -LiteralPath $Exe)) { throw 'Executable not found. Run build.bat first.' }
$PpmDir = Join-Path $Root 'shots_ppm'
$PoseFile = Join-Path $PSScriptRoot 'screenshot_poses.txt'
& $Exe --seed 20261229 --shot-script $PoseFile --shot-dir $PpmDir --width 1600 --height 900
if ($LASTEXITCODE -ne 0) { throw "Capture failed with exit code $LASTEXITCODE" }

$py = Get-Command python -ErrorAction SilentlyContinue
if ($py) {
    & $py.Source (Join-Path $PSScriptRoot 'ppm_to_png.py') $PpmDir (Join-Path $Root 'docs\screenshots')
    if ($LASTEXITCODE -ne 0) { throw 'PPM to PNG conversion failed. Is Pillow installed? pip install pillow' }
} else {
    Write-Host "Raw frames written to $PpmDir"
    Write-Host 'Python/Pillow not found; convert the .ppm files to PNG with scripts\ppm_to_png.py or any image editor.'
}
