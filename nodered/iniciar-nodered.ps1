# Arranca Node-RED con la configuración del invernadero (Ctrl+C para detenerlo).
Set-Location $PSScriptRoot
if (-not (Test-Path 'settings.js')) { Write-Host 'Falta nodered\settings.js. Corre setup-windows.bat.' -ForegroundColor Red; exit 1 }
# Carpeta donde el panel guarda telemetria.csv y alertas.csv
if (-not $env:DATOS_DIR) { $env:DATOS_DIR = Join-Path (Split-Path $PSScriptRoot -Parent) 'datos' }
node-red.cmd --userDir $PSScriptRoot --settings (Join-Path $PSScriptRoot 'settings.js')
