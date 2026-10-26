#!/bin/bash
# Arranca Node-RED con la configuración del invernadero (Ctrl+C para detenerlo).
cd "$(dirname "$0")"
# Carpeta donde el panel guarda telemetria.csv y alertas.csv
export DATOS_DIR="${DATOS_DIR:-$(cd .. && pwd)/datos}"
exec node-red --userDir "$PWD" --settings "$PWD/settings.js"
