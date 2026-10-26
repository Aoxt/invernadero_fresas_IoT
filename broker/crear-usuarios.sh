#!/bin/zsh
# Crea passwordfile con los usuarios nodo1 (ESP32) y panel (Node-RED) y contraseñas aleatorias.
# Las contraseñas se guardan en ../credenciales.txt (no se sube al repo).
# Uso: ./crear-usuarios.sh        (no sobrescribe si ya existe)
#      ./crear-usuarios.sh -f     (genera contraseñas nuevas)
set -e
cd "$(dirname "$0")"
CRED=../credenciales.txt
PASSWD=$(command -v mosquitto_passwd || echo /opt/homebrew/opt/mosquitto/bin/mosquitto_passwd)

if [[ -f passwordfile && "$1" != "-f" ]]; then
  echo "Ya existe passwordfile. Usa -f para regenerar las contraseñas."
  exit 1
fi

aleatoria() { openssl rand -base64 24 | tr -d '/+=' | cut -c1-28 }
NODO1=$(aleatoria)
PANEL=$(aleatoria)

rm -f passwordfile
"$PASSWD" -c -b passwordfile nodo1 "$NODO1"
"$PASSWD" -b passwordfile panel "$PANEL"
chmod 600 passwordfile
mkdir -p datos

# Conserva otras líneas (por ejemplo admin= de Node-RED) y reemplaza nodo1/panel.
touch "$CRED"
grep -v -E '^(nodo1|panel)=' "$CRED" > "$CRED.tmp" || true
printf 'nodo1=%s\npanel=%s\n' "$NODO1" "$PANEL" >> "$CRED.tmp"
mv "$CRED.tmp" "$CRED"
chmod 600 "$CRED"

echo "Listo. Contraseñas en $(cd .. && pwd)/credenciales.txt"
echo "Siguiente: pon la de nodo1 en firmware/secrets.h y la de panel en el broker de Node-RED, y reinicia el broker."
