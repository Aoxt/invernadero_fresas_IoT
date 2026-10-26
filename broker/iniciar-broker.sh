#!/bin/bash
# Arranca Mosquitto con la configuración del invernadero (Ctrl+C para detenerlo).
cd "$(dirname "$0")"
MOSQ=$(command -v mosquitto || true)
for c in /opt/homebrew/opt/mosquitto/sbin/mosquitto /usr/local/opt/mosquitto/sbin/mosquitto /usr/sbin/mosquitto; do
  [[ -z "$MOSQ" && -x "$c" ]] && MOSQ="$c"
done
[[ -n "$MOSQ" ]] || { echo "No encontré mosquitto. Corre ./setup-mac.sh"; exit 1; }
[[ -f passwordfile ]] || { echo "Falta broker/passwordfile. Corre ./setup-mac.sh"; exit 1; }
exec "$MOSQ" -c "$PWD/mosquitto.conf"
