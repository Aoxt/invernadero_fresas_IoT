# Deja el proyecto listo para probar en Windows 10/11 (PowerShell 5.1 o 7).
# Se puede correr las veces que quieras: instala solo lo que falta y no cambia contraseñas que ya existen.
#
#   powershell -ExecutionPolicy Bypass -File .\setup-windows.ps1
#   powershell -ExecutionPolicy Bypass -File .\setup-windows.ps1 -Regenerar   (contraseñas nuevas)
#
# O doble clic en setup-windows.bat.
param([switch]$Regenerar)

$ErrorActionPreference = 'Continue'   # los programas externos se revisan con $LASTEXITCODE
Set-Location $PSScriptRoot
$Raiz = $PSScriptRoot
$MosqDir = Join-Path $env:ProgramFiles 'mosquitto'

function Paso([string]$t) { Write-Host ''; Write-Host "==> $t" -ForegroundColor Green }
function Tiene([string]$c) { return [bool](Get-Command $c -ErrorAction SilentlyContinue) }
function Falla([string]$t) { Write-Host ''; Write-Host "ERROR: $t" -ForegroundColor Red; exit 1 }
function Refrescar-Path {
    $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' +
                [Environment]::GetEnvironmentVariable('Path', 'User')
    if (Test-Path $MosqDir) { $env:Path += ";$MosqDir" }
}
function Instalar([string]$id, [bool]$yaEsta) {
    if ($yaEsta) { Write-Host "  $id ya está"; return }
    Write-Host "  Instalando $id (puede pedir permiso de administrador)..."
    winget install --id $id -e --silent --accept-source-agreements --accept-package-agreements
    # -1978335189 = ya instalado / sin actualización
    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne -1978335189) { Falla "winget no pudo instalar $id (código $LASTEXITCODE)" }
}

Paso '1/7 winget'
if (-not (Tiene 'winget')) {
    Falla 'No está winget. Instala "App Installer" desde Microsoft Store y vuelve a correr este script.'
}

Paso '2/7 Git, Node.js, Mosquitto y arduino-cli'
Refrescar-Path
Instalar 'Git.Git' (Tiene 'git')
Instalar 'OpenJS.NodeJS.LTS' (Tiene 'node')
Instalar 'EclipseFoundation.Mosquitto' (Test-Path (Join-Path $MosqDir 'mosquitto.exe'))
Instalar 'ArduinoSA.CLI' (Tiene 'arduino-cli')
Refrescar-Path
foreach ($c in 'node', 'npm.cmd', 'arduino-cli') {
    if (-not (Tiene $c)) { Falla "No encuentro $c después de instalarlo. Cierra esta ventana, abre una nueva y vuelve a correr el script." }
}

# El instalador de Mosquitto deja un servicio de Windows que ocupa el puerto 1883.
$svc = Get-Service -Name 'mosquitto' -ErrorAction SilentlyContinue
if ($svc) {
    if ($svc.Status -eq 'Running' -or $svc.StartType -eq 'Automatic') {
        try {
            Stop-Service -Name 'mosquitto' -ErrorAction Stop
            Set-Service -Name 'mosquitto' -StartupType Manual -ErrorAction Stop
            Write-Host '  Servicio "Mosquitto Broker" detenido y en inicio manual (usamos nuestra propia configuración).'
        } catch {
            Write-Host '  AVISO: el servicio "Mosquitto Broker" de Windows está activo y choca con el puerto 1883.' -ForegroundColor Yellow
            Write-Host '  En una PowerShell como administrador corre:' -ForegroundColor Yellow
            Write-Host '    Stop-Service mosquitto; Set-Service mosquitto -StartupType Manual' -ForegroundColor Yellow
        }
    } else { Write-Host '  Servicio "Mosquitto Broker" ya está detenido.' }
}

Paso '3/7 Node-RED'
if (Tiene 'node-red') { Write-Host '  node-red ya está' }
else {
    npm.cmd install -g --unsafe-perm node-red
    if ($LASTEXITCODE -ne 0) { Falla 'No se pudo instalar Node-RED.' }
    Refrescar-Path
}
Push-Location (Join-Path $Raiz 'nodered')
npm.cmd install --no-audit --no-fund
$codigo = $LASTEXITCODE
Pop-Location
if ($codigo -ne 0) { Falla 'npm install falló en nodered/.' }

Paso '4/7 Core ESP32 y bibliotecas'
$url = 'https://espressif.github.io/arduino-esp32/package_esp32_index.json'
arduino-cli config init 2>$null | Out-Null
$urls = (arduino-cli config get board_manager.additional_urls 2>$null) -join ' '
if ($urls -notmatch 'espressif') { arduino-cli config add board_manager.additional_urls $url }
arduino-cli core update-index
if ((arduino-cli core list) -match '^esp32:esp32') { Write-Host '  esp32:esp32 ya está' }
else {
    Write-Host '  Descargando el core esp32 (~1 GB, tarda unos minutos)...'
    arduino-cli core install esp32:esp32
    if ($LASTEXITCODE -ne 0) { Falla 'No se pudo instalar el core esp32.' }
}
foreach ($lib in Get-Content (Join-Path $Raiz 'firmware\libraries.txt')) {
    $lib = $lib.Trim()
    if ($lib) {
        arduino-cli lib install $lib | Out-Null
        if ($LASTEXITCODE -ne 0) { Falla "No se pudo instalar la biblioteca $lib." }
        Write-Host "  biblioteca $lib"
    }
}

Paso '5/7 Contraseñas, secrets.h y Node-RED'
$argsConf = @(Join-Path $Raiz 'scripts\configurar.js')
if ($Regenerar) { $argsConf += '--regenerar' }
node @argsConf
if ($LASTEXITCODE -ne 0) { Falla 'Falló scripts\configurar.js.' }

Paso '6/7 Compilar el firmware'
& (Join-Path $Raiz 'firmware\compilar.ps1')
if ($LASTEXITCODE -ne 0) { Falla 'No compiló el firmware.' }

Paso '7/7 Listo'
$ips = Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue |
    Where-Object { $_.IPAddress -notlike '127.*' -and $_.IPAddress -notlike '169.254.*' -and $_.InterfaceAlias -notmatch 'vEthernet|Loopback' } |
    Select-Object -ExpandProperty IPAddress
Write-Host @"

Contraseñas en $Raiz\credenciales.txt

Para probar (cada uno en su propia ventana; también puedes dar doble clic al .bat):
  1. Broker:   broker\iniciar-broker.bat
  2. Node-RED: nodered\iniciar-nodered.bat
       Panel:  http://localhost:1880/dashboard
       Editor: http://localhost:1880  (usuario admin)
  3. Simulación: abre la carpeta firmware\ en VS Code con la extensión "Wokwi Simulator".
       La primera vez: F1 -> "Wokwi: Request a New License".
       Luego: F1 -> "Wokwi: Start Simulator". Debe aparecer [mqtt] conectado.
  Si cambias sketch.ino: firmware\compilar.bat y reinicia la simulación.

Placa física (no hace falta para la simulación):
  - IP de esta PC: $($ips -join ', '). Ponla en MQTT_HOST de firmware\sketch.ino y activa BROKER_PLACA_FISICA.
  - Abre el puerto 1883 en el Firewall de Windows (PowerShell como administrador):
      New-NetFirewallRule -DisplayName "Mosquitto 1883" -Direction Inbound -Protocol TCP -LocalPort 1883 -Action Allow -Profile Private
  - La red Wi-Fi debe estar como "Privada" en Configuración de Windows.
"@
