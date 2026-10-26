#!/bin/zsh
# Arranca Mosquitto con la configuración del invernadero (Ctrl+C para detenerlo).
cd "$(dirname "$0")"
exec /opt/homebrew/opt/mosquitto/sbin/mosquitto -c "$PWD/mosquitto.conf"
