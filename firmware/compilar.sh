#!/bin/bash
# Compila sketch.ino para ESP32 con arduino-cli y deja el firmware en build/ (lo usa wokwi.toml).
# arduino-cli exige que la carpeta se llame igual que el .ino, así que se copia a build/sketch/.
set -e
cd "$(dirname "$0")"
[[ -f secrets.h ]] || { echo "Falta secrets.h: copia secrets.example.h como secrets.h y llénalo."; exit 1; }
# Instala las bibliotecas de libraries.txt que falten (no hace nada si ya están).
while IFS= read -r lib; do
  [[ -n "$lib" ]] && arduino-cli lib install "$lib" >/dev/null
done < libraries.txt
mkdir -p build/sketch
cp sketch.ino secrets.h build/sketch/
arduino-cli compile --fqbn esp32:esp32:esp32 --output-dir build build/sketch "$@"
