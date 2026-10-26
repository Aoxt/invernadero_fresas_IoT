# Arranca Mosquitto con la configuración del invernadero (Ctrl+C para detenerlo).
Set-Location $PSScriptRoot
$mosq = Join-Path $env:ProgramFiles 'mosquitto\mosquitto.exe'
if (-not (Test-Path $mosq)) { Write-Host 'No encontré Mosquitto. Corre setup-windows.bat.' -ForegroundColor Red; exit 1 }
if (-not (Test-Path 'passwordfile')) { Write-Host 'Falta broker\passwordfile. Corre setup-windows.bat.' -ForegroundColor Red; exit 1 }
$svc = Get-Service -Name 'mosquitto' -ErrorAction SilentlyContinue
if ($svc -and $svc.Status -eq 'Running') {
    Write-Host 'El servicio "Mosquitto Broker" de Windows ocupa el puerto 1883.' -ForegroundColor Yellow
    Write-Host 'Detenlo como administrador: Stop-Service mosquitto; Set-Service mosquitto -StartupType Manual' -ForegroundColor Yellow
    exit 1
}
& $mosq -c (Join-Path $PSScriptRoot 'mosquitto.conf')
