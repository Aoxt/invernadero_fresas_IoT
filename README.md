# Invernadero automatizado para fresa (IoT)

Proyecto integrador de IoT (TID-2505). Una ESP32 mide el ambiente y la humedad del suelo de dos macetas de fresa, riega por pulsos, controla un extractor y manda telemetría por MQTT a un broker local. Node-RED la muestra en un panel web, guarda el historial en CSV y permite mandar órdenes manuales.

Todo corre en red local, sin servicios en la nube: Mosquitto y Node-RED están en la Mac del equipo.

![Panel del invernadero](nodered/capturas/panel-1.jpg)

## Arquitectura

```
 ┌──────────────────────────┐   Wi-Fi / MQTT 1883    ┌─────────────────────┐        ┌──────────────────────────┐
 │ ESP32 (nodo1)            │  usuario nodo1 + ACL   │ Mosquitto (Mac)     │ panel  │ Node-RED (Mac)           │
 │ DHT22, 2 sensores suelo, │ ─────────────────────► │ usuarios + ACL por  │ ◄────► │ Dashboard 2.0            │
 │ nivel de agua, 4 relés   │ ◄───────────────────── │ tema, sin anónimos  │        │ /dashboard               │
 │ control local autónomo   │      comandos          └─────────────────────┘        │ CSV en datos/            │
 └──────────────────────────┘                                                       └──────────────────────────┘
   En simulación: Wokwi para VS Code (Private Gateway → host.wokwi.internal)
```

- **Control local primero:** el riego por pulsos, la histéresis del extractor y las condiciones seguras corren en la ESP32 aunque no haya red.
- **MQTT:** la telemetría va con QoS 0 cada 5 s en demo (30 s real). Comandos, alertas y confirmaciones van con QoS 1. El estado es retenido y tiene última voluntad (LWT).
- **Panel:** medidores, gráficas de 6 h, indicadores, botones de control, alertas y bitácora. Cada lectura se guarda en `datos/telemetria.csv`.

## Estructura

```
invernadero-fresa/
├── firmware/      sketch.ino, diagram.json, wokwi.toml, libraries.txt, secrets.example.h, compilar.sh
├── broker/        mosquitto.conf, acl, crear-usuarios.sh, iniciar-broker.sh
├── nodered/       flujo-invernadero.json, settings.example.js, package.json, iniciar-nodered.sh, capturas/
├── datos/         CSV de ejemplo (los reales se generan aquí y no se versionan)
├── docs/          guia-de-uso.md: instalación, pruebas, lógica y limitaciones
├── LICENSE
└── README.md
```

No se versionan (ver `.gitignore`): `credenciales.txt`, `firmware/secrets.h`, `broker/passwordfile`, `nodered/settings.js`, `nodered/flows_cred.json` ni los CSV reales.

## Cómo reproducirlo

Requisitos: macOS con Homebrew (en Linux funciona igual con sus paquetes), VS Code con la extensión Wokwi Simulator para la simulación.

```sh
# 1. Herramientas
brew install mosquitto arduino-cli node
npm install -g --unsafe-perm node-red
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index && arduino-cli core install esp32:esp32

# 2. Usuarios del broker (genera credenciales.txt)
broker/crear-usuarios.sh

# 3. Secretos
cp firmware/secrets.example.h firmware/secrets.h          # contraseña de nodo1 (y Wi-Fi para la placa)
cd nodered && npm install && cp settings.example.js settings.js && cd ..   # credentialSecret y hash de admin

# 4. Arrancar (cada uno en su terminal)
broker/iniciar-broker.sh
nodered/iniciar-nodered.sh       # editor http://localhost:1880, panel http://localhost:1880/dashboard

# 5. Simulación
firmware/compilar.sh             # y en VS Code: abrir firmware/, F1 → Wokwi: Start Simulator
```

La primera vez hay que importar `nodered/flujo-invernadero.json` en el editor y escribir la contraseña de `panel` en el nodo del broker. Los detalles, la placa física (IP fija de la Mac, `BROKER_PLACA_FISICA`, `MODO_DEMO 0`) y las pruebas sugeridas están en [docs/guia-de-uso.md](docs/guia-de-uso.md).

## Temas MQTT

| Tema | Sentido | QoS | Contenido |
|---|---|---|---|
| `invernadero/fresa/nodo1/telemetria` | nodo → panel | 0 | JSON: temp_c, hr_pct, vpd_kpa, suelo1/2_pct y raw, depósito, bombas, extractor, estados de riego, calidad, alertas activas |
| `invernadero/fresa/nodo1/estado` | nodo → panel | 1, retenido | `en_linea` / `desconectado` (LWT) |
| `invernadero/fresa/nodo1/alerta` | nodo → panel | 1 | JSON: alerta, activa, mensaje |
| `invernadero/fresa/nodo1/confirmacion` | nodo → panel | 1 | JSON: actuador, orden, aceptada, detalle |
| `invernadero/fresa/nodo1/comando/bomba1` y `bomba2` | panel → nodo | 1 | `PULSO` / `OFF` / `AUTO` |
| `invernadero/fresa/nodo1/comando/extractor` | panel → nodo | 1 | `ON` / `OFF` / `AUTO` |

ACL: `nodo1` solo publica sus cuatro temas y lee `comando/#`. `panel` lee `invernadero/fresa/#` y solo publica en `comando/#`.

**Limitación aceptada:** MQTT va sin TLS dentro de la red local. Activar TLS en Mosquitto y en la ESP32 queda como trabajo futuro (ver la guía).

## Equipo

| Integrante | Rol |
|---|---|
| Fabricio | por confirmar |
| Michael | por confirmar |
| Esteban | por confirmar |
| Gustavo Ochoa (Gus) | por confirmar |

## Uso de IA generativa

Para el firmware, la configuración del broker y de Node-RED, los scripts y esta documentación se usó Claude (Anthropic) como asistente. El equipo revisó, probó y es responsable del contenido. Las decisiones de diseño (pines, umbrales del cultivo, lógica de riego) salen de la guía del equipo.

## Créditos

- [Arduino-ESP32](https://github.com/espressif/arduino-esp32) (Espressif, LGPL-2.1)
- [DHT sensor library](https://github.com/adafruit/DHT-sensor-library) (Adafruit, MIT) y [Adafruit Unified Sensor](https://github.com/adafruit/Adafruit_Sensor) (Apache-2.0)
- [MQTT](https://github.com/256dpi/arduino-mqtt) (Joël Gähwiler, MIT)
- [ArduinoJson](https://arduinojson.org) (Benoît Blanchon, MIT)
- [Eclipse Mosquitto](https://mosquitto.org) (EPL-2.0 / EDL-1.0)
- [Node-RED](https://nodered.org) (OpenJS Foundation, Apache-2.0) y [FlowFuse Dashboard](https://dashboard.flowfuse.com) (Apache-2.0)
- [Wokwi](https://wokwi.com) para la simulación

## Licencia

[MIT](LICENSE), con nota de uso académico.
