#!/bin/bash
# Deja el proyecto listo para probar en macOS. Se puede correr las veces que quieras:
# instala solo lo que falta y no cambia contraseñas que ya existen.
#   ./setup-mac.sh               instalación normal
#   ./setup-mac.sh --regenerar   genera contraseñas nuevas
set -e
cd "$(dirname "$0")"
RAIZ="$PWD"
paso() { printf '\n\033[1;32m==> %s\033[0m\n' "$1"; }

paso "1/6 Homebrew"
if ! command -v brew >/dev/null; then
  echo "No está Homebrew. Instálalo con el comando de https://brew.sh y vuelve a correr este script."
  exit 1
fi
eval "$(brew shellenv)"

paso "2/6 Mosquitto, Node.js y arduino-cli"
for pkg in mosquitto node arduino-cli; do
  if brew list --formula "$pkg" >/dev/null 2>&1; then echo "  $pkg ya está"; else brew install "$pkg"; fi
done

paso "3/6 Node-RED"
if command -v node-red >/dev/null; then echo "  node-red ya está"; else npm install -g --unsafe-perm node-red; fi
(cd nodered && npm install --no-audit --no-fund)

paso "4/6 Core ESP32 y bibliotecas"
URL=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli config init >/dev/null 2>&1 || true
arduino-cli config get board_manager.additional_urls 2>/dev/null | grep -q espressif \
  || arduino-cli config add board_manager.additional_urls "$URL"
arduino-cli core update-index
if arduino-cli core list | grep -q '^esp32:esp32'; then echo "  esp32:esp32 ya está"
else echo "  Descargando el core esp32 (~1 GB, tarda unos minutos)..."; arduino-cli core install esp32:esp32; fi
while IFS= read -r lib; do
  lib="${lib%$'\r'}"; [[ -n "$lib" ]] && arduino-cli lib install "$lib" >/dev/null && echo "  biblioteca $lib"
done < firmware/libraries.txt

paso "5/6 Contraseñas, secrets.h y Node-RED"
node scripts/configurar.js "$@"

paso "6/6 Compilar el firmware"
firmware/compilar.sh

IP=$(ipconfig getifaddr en0 2>/dev/null || echo "?")
cat <<FIN

$(printf '\033[1;32m')Listo.$(printf '\033[0m') Contraseñas en $RAIZ/credenciales.txt

Para probar (cada comando en su propia terminal):
  1. Broker:   ./broker/iniciar-broker.sh
  2. Node-RED: ./nodered/iniciar-nodered.sh
       Panel:  http://localhost:1880/dashboard
       Editor: http://localhost:1880  (usuario admin)
  3. Simulación: abre la carpeta firmware/ en VS Code con la extensión "Wokwi Simulator".
       La primera vez: F1 → "Wokwi: Request a New License".
       Luego: F1 → "Wokwi: Start Simulator". Debe aparecer [mqtt] conectado.
  Si cambias sketch.ino: ./firmware/compilar.sh y reinicia la simulación.

Placa física: la IP de esta Mac es $IP. Ponla en MQTT_HOST de firmware/sketch.ino
y activa BROKER_PLACA_FISICA (detalles en docs/guia-de-uso.md).
FIN
