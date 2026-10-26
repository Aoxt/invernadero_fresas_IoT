# Compila sketch.ino para ESP32 con arduino-cli y deja el firmware en build\ (lo usa wokwi.toml).
# arduino-cli exige que la carpeta se llame igual que el .ino, así que se copia a build\sketch\.
# Los argumentos extra pasan a arduino-cli, por ejemplo: .\compilar.ps1 --upload -p COM3
Set-Location $PSScriptRoot
if (-not (Test-Path 'secrets.h')) { Write-Host 'Falta secrets.h: corre setup-windows.bat o copia secrets.example.h como secrets.h.' -ForegroundColor Red; exit 1 }
foreach ($lib in Get-Content 'libraries.txt') {
    $lib = $lib.Trim()
    if ($lib) { arduino-cli lib install $lib | Out-Null }
}
New-Item -ItemType Directory -Force -Path 'build\sketch' | Out-Null
Copy-Item 'sketch.ino', 'secrets.h' 'build\sketch\' -Force
arduino-cli compile --fqbn esp32:esp32:esp32 --output-dir build build\sketch @args
exit $LASTEXITCODE
