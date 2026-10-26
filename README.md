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
├── setup-mac.sh       instalador para macOS
├── setup-windows.ps1  instalador para Windows (setup-windows.bat para doble clic)
├── scripts/       configurar.js: contraseñas, secrets.h y Node-RED (lo usan los dos instaladores)
├── firmware/      sketch.ino, diagram.json, wokwi.toml, libraries.txt, secrets.example.h, compilar.sh/.ps1/.bat
├── broker/        mosquitto.conf, acl, iniciar-broker.sh/.ps1/.bat
├── nodered/       flujo-invernadero.json, settings.example.js, package.json, iniciar-nodered.sh/.ps1/.bat, capturas/
├── datos/         CSV de ejemplo (los reales se generan aquí y no se versionan)
├── docs/          guia-de-uso.md: pruebas, lógica, placa física y limitaciones
├── LICENSE
└── README.md
```

No se versionan (ver `.gitignore`): `credenciales.txt`, `firmware/secrets.h`, `broker/passwordfile`, `nodered/settings.js`, `nodered/flows_cred.json` ni los CSV reales.

## Instalación rápida

El instalador deja todo listo: instala las herramientas que falten (Mosquitto, Node.js, Node-RED, arduino-cli, el core ESP32 y las bibliotecas), genera contraseñas propias para tu computadora (`credenciales.txt`, `firmware/secrets.h`, `nodered/settings.js`), importa el panel ya conectado al broker y compila el firmware. Puedes correrlo varias veces: solo instala lo que falta y no cambia las contraseñas que ya existen. La primera vez tarda de 10 a 20 minutos, porque el core ESP32 pesa cerca de 1 GB.

Después de instalar, en cualquier sistema necesitas **VS Code** con la extensión **Wokwi Simulator**. La primera vez hay que activar la licencia: F1 → *Wokwi: Request a New License*.

### Windows 10/11

1. Clona el repo (o descarga el ZIP desde GitHub y descomprímelo):
   ```
   git clone https://github.com/Aoxt/invernadero_fresas_IoT.git
   cd invernadero_fresas_IoT
   ```
2. Dale **doble clic a `setup-windows.bat`**, o en PowerShell:
   ```
   powershell -ExecutionPolicy Bypass -File .\setup-windows.ps1
   ```
   Usa `winget`. Windows puede pedir permiso de administrador al instalar Mosquitto, Node.js o arduino-cli. Si dice que no encuentra un programa recién instalado, cierra la ventana y vuelve a correrlo.
3. Arranca cada uno en su propia ventana (doble clic): `broker\iniciar-broker.bat` y `nodered\iniciar-nodered.bat`.
4. Abre la carpeta `firmware\` en VS Code → F1 → *Wokwi: Start Simulator*.
5. Abre el panel: <http://localhost:1880/dashboard>.

### macOS

1. Clona el repo:
   ```
   git clone https://github.com/Aoxt/invernadero_fresas_IoT.git
   cd invernadero_fresas_IoT
   ```
2. Corre `./setup-mac.sh`. Necesita [Homebrew](https://brew.sh).
3. Arranca cada uno en su propia terminal: `./broker/iniciar-broker.sh` y `./nodered/iniciar-nodered.sh`.
4. Abre la carpeta `firmware/` en VS Code → F1 → *Wokwi: Start Simulator*.
5. Abre el panel: <http://localhost:1880/dashboard>.

### Qué debes ver

- En el monitor serie de Wokwi: `[mqtt] conectado` y cada 5 s una línea JSON con `"calidad":"ok"`.
- En el panel: los medidores con datos y el nodo "En línea". El botón *Bomba 1 · PULSO* prende el LED de la bomba en la simulación.
- El editor de Node-RED está en <http://localhost:1880>, con el usuario `admin` y la contraseña de `credenciales.txt`.
- Si editas `sketch.ino`, vuelve a compilar con `firmware/compilar.sh` (Mac) o `firmware\compilar.bat` (Windows) y reinicia la simulación.

### Problemas comunes

| Síntoma | Causa y solución |
|---|---|
| Windows: "la ejecución de scripts está deshabilitada" | Usa el `.bat` o `powershell -ExecutionPolicy Bypass -File ...` |
| Windows: el broker dice que el puerto 1883 está en uso | El instalador de Mosquitto deja el servicio "Mosquitto Broker". En PowerShell como administrador: `Stop-Service mosquitto; Set-Service mosquitto -StartupType Manual` |
| Mac: el puerto 1883 o 1880 está en uso | Ya hay un broker o Node-RED corriendo (`brew services stop mosquitto`, o cierra la otra terminal) |
| Wokwi: `[mqtt] fallo` | El broker no está corriendo, o en `sketch.ino` no está activo `#define BROKER_SIMULACION` |
| Wokwi pide licencia o falla el Private Gateway | Activa la licencia en la extensión (F1 → *Wokwi: Request a New License*) |
| Wokwi no encuentra el firmware | Falta compilar: `firmware/compilar.sh` o `firmware\compilar.bat` |
| `falla_dht22` en cada lectura | Se compiló con la biblioteca DHTesp vieja. Corre otra vez el instalador, que instala la de Adafruit |
| El panel no muestra datos | Revisa que Node-RED diga `Connected to broker` en su ventana y que la simulación esté corriendo |
| Quiero contraseñas nuevas | `./setup-mac.sh --regenerar` o `setup-windows.bat -Regenerar`, y reinicia el broker y Node-RED |

La placa física (IP de la computadora, `BROKER_PLACA_FISICA`, Firewall de Windows, `MODO_DEMO 0`) y las pruebas sugeridas están en [docs/guia-de-uso.md](docs/guia-de-uso.md).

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
