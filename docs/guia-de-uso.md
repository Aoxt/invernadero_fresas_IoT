# Guía de uso: invernadero de fresa (nodo1)

Guía detallada para poner a funcionar el sistema y probarlo. El resumen del proyecto está en el [README](../README.md). Todas las rutas son relativas a la raíz del repositorio.

## 0. Primera vez en una computadora nueva

Corre el instalador de tu sistema: `setup-mac.sh` o `setup-windows.bat`. Los pasos están en la sección "Instalación rápida" del [README](../README.md). Lo que hace por dentro:

1. Instala Mosquitto, Node.js, Node-RED y arduino-cli (con Homebrew en Mac, con winget en Windows).
2. Instala el core `esp32:esp32` y las bibliotecas de `firmware/libraries.txt`.
3. Corre `node scripts/configurar.js`, que genera:
   - `credenciales.txt`: contraseñas aleatorias de `nodo1`, `panel` y `admin`.
   - `broker/passwordfile`.
   - `firmware/secrets.h`, con la contraseña de `nodo1`.
   - `nodered/settings.js`, con su `credentialSecret` y el hash de admin.
   - `nodered/flows.json` y `flows_cred.json`: el panel con la contraseña de `panel` ya cifrada.
4. Compila el firmware.

Cada computadora tiene sus propias contraseñas: no se comparten ni se suben al repo.

## 1. Arrancar el broker (Mosquitto)

```sh
broker/iniciar-broker.sh
```

Queda escuchando en el puerto 1883 de todas las interfaces, para que la placa física lo alcance por Wi-Fi. Se detiene con Ctrl+C. No está instalado como servicio global; si algún día lo quieren así, es `brew services`, pero apuntando a este `mosquitto.conf`.

- Sin usuario no se puede conectar (`allow_anonymous false`).
- `nodo1` (la ESP32) solo puede publicar en `telemetria`, `estado`, `alerta` y `confirmacion`, y solo puede leer `comando/#`.
- `panel` (Node-RED) puede leer todo `invernadero/fresa/#` y publicar solo en `invernadero/fresa/nodo1/comando/#`.

Las contraseñas están en `credenciales.txt` (raíz del repo, no se sube). El instalador con `--regenerar` (Mac) o `-Regenerar` (Windows) genera contraseñas nuevas para todo. Para cambiar solo una: `mosquitto_passwd -b broker/passwordfile nodo1 NUEVA`, y luego actualízala a mano en `firmware/secrets.h` o en Node-RED. En los dos casos hay que reiniciar el broker.

## 2. Arrancar Node-RED y el panel

```sh
nodered/iniciar-nodered.sh
```

- **Panel:** <http://localhost:1880/dashboard>. No pide contraseña y es la página que se presenta.
- **Editor de flujos:** <http://localhost:1880>, usuario `admin` (contraseña en `credenciales.txt`). Solo se abre desde la Mac.

Qué muestra el panel (flujo "Panel invernadero"):

| Sección | Contenido |
|---|---|
| Estado del nodo | En línea/desconectado (del tema retenido `estado`), "Sin datos" si no llega telemetría en 30 s, calidad del dato, depósito, bombas, estado de riego, extractor y su modo, hora y número de la última lectura |
| Control manual | Botones PULSO/OFF/AUTO de cada bomba y ON/OFF/AUTO del extractor (QoS 1), y la última confirmación del nodo |
| Ambiente | Medidores de temperatura (verde 18–25 °C, rojo arriba de 30), humedad relativa (verde 60–75 %, rojo arriba de 80) y VPD (verde 0.8–1.2 kPa) |
| Suelo | Maceta 1 y 2: rojo abajo de 20 %, ámbar abajo de 35 % (umbral de riego), verde hasta 90 %, azul encharcado |
| Historial | Gráficas de las últimas 6 h: temperatura/HR, suelo y VPD |
| Alertas | Tabla de alertas activas, bitácora con hora (últimos 50 eventos) y aviso emergente al activarse una alerta |

Además, cada telemetría se agrega a `datos/telemetria.csv` y cada alerta a `datos/alertas.csv` (con encabezado; se abren en Excel). Las columnas están en `datos/ejemplo-telemetria.csv` y `datos/ejemplo-alertas.csv`. La carpeta la fija `iniciar-nodered.sh` con la variable `DATOS_DIR`. Los CSV no tienen datos personales, pero `telemetria.csv` y `alertas.csv` cambian cada 5 s, así que no se versionan. En el repo solo van los ejemplos. Para una entrega, copien una muestra a `datos/` con otro nombre.

El historial de las gráficas y la bitácora se guardan en memoria: se vacían al reiniciar Node-RED. Lo permanente está en los CSV.

**En otra computadora:** el instalador deja el flujo importado y conectado. Si cambian el flujo en el editor, expórtenlo (menú ☰ → Export → All flows) y guárdenlo como `nodered/flujo-invernadero.json` para subirlo al repo. Ese archivo no lleva contraseñas.

## 3. Correr la simulación en Wokwi para VS Code

Los archivos están en `firmware/`, y los comandos de esta sección se corren desde ahí.

La simulación tiene que correr en la extensión de VS Code, no en wokwi.com. La extensión trae el **Private Gateway**, que deja a la ESP32 simulada llegar a la Mac con el nombre `host.wokwi.internal`. El simulador del navegador no puede ver el Mosquitto local.

1. En VS Code instala la extensión **Wokwi Simulator**. La primera vez pide activar una licencia. Ese paso lo haces tú desde la extensión (F1 → *Wokwi: Request a New License*).
2. Crea `secrets.h`: `cp secrets.example.h secrets.h` y pon la contraseña de `nodo1`. En esta Mac ya existe.
3. En `sketch.ino` deja activo `#define BROKER_SIMULACION`.
4. Compila: `./compilar.sh` (Windows: `compilar.bat`). Usa `arduino-cli` con el core `esp32:esp32`, instala las bibliotecas de `libraries.txt` que falten y deja el firmware en `build/`.
5. Con el broker corriendo, abre `diagram.json` en VS Code y presiona F1 → *Wokwi: Start Simulator*. `wokwi.toml` le dice a la extensión dónde está el firmware.

En el monitor serie debe salir `[mqtt] conectado`, y en el log del broker `New client connected ... u'nodo1'`.

Si después de editar el sketch no cambia nada, vuelve a correr `./compilar.sh`: la extensión no compila sola.

Si prefieren PlatformIO, también sirve. Hay que poner `src_dir = .` y las mismas `lib_deps` en `platformio.ini`, y luego ajustar las rutas de `wokwi.toml` a `.pio/build/<env>/firmware.bin` y `firmware.elf`.

## 4. Placa física

Todo en `firmware/`.


1. En `sketch.ino` comenta `BROKER_SIMULACION` y activa `#define BROKER_PLACA_FISICA`.
2. En `secrets.h` llena `SECRET_WIFI_SSID` y `SECRET_WIFI_PASS` con la red donde está la Mac.
3. `MQTT_HOST` es la IP LAN de la Mac (`ipconfig getifaddr en0`). Hoy es `192.168.199.175`. **Reserven esa IP en el router (DHCP estático)**, porque si cambia, la placa ya no encuentra el broker.
4. El firewall de macOS debe dejar entrar conexiones a `mosquitto` en el puerto 1883.
5. Cambia `MODO_DEMO` a `0` y sube con `./compilar.sh --upload -p /dev/cu.usbserial-XXXX` (Windows: `compilar.bat --upload -p COM3`), o desde el IDE de Arduino.

> Se usa la biblioteca DHT de Adafruit y no DHTesp (*DHT sensor library for ESPx*): con el core ESP32 3.x, DHTesp da timeout en cada lectura y el firmware marca `falla_dht22` aunque el sensor esté bien.

## Qué representa cada pieza

| En Wokwi | En físico | Pin |
|---|---|---|
| DHT22 (clic para cambiar temperatura y humedad) | DHT22 | GPIO4 |
| Potenciómetro izquierdo | Sensor capacitivo, maceta 1 | GPIO34 |
| Potenciómetro derecho | Sensor capacitivo, maceta 2 | GPIO35 |
| Interruptor deslizable: izquierda = hay agua, derecha = depósito vacío | Switch por ahora; después flotador de nivel | GPIO13 |
| Relé 1 + LED azul "Bomba 1" | Canal 1 → bomba 1 | GPIO26 |
| Relé 2 + LED azul "Bomba 2" | Canal 2 → bomba 2 | GPIO25 |
| Relé 3 + LED verde "Extractor" | Canal 3 → ventilador de 12 V | GPIO27 |
| (no dibujado) | Canal 4 libre | GPIO14 |

Los relevadores están configurados como activos en bajo (`transistor: pnp`), igual que el módulo que compraron. Por eso, al arrancar, el código pone los cuatro pines en HIGH antes de cualquier otra cosa.

**Potenciómetros de suelo.** Si giras a la derecha, la tierra queda más seca. Con la calibración de ejemplo (3000 = seco, 1300 = saturado) arrancan en unos 45 a 50 %. Si los llevas hasta un extremo, la lectura sale del rango válido: así se simula un sensor desconectado o en corto.

## Lógica que se puede probar

- **Riego por pulsos, uno por maceta.** Debajo de 35 % se enciende la bomba 5 s como máximo. Luego espera a que el agua baje y vuelve a leer, y solo repite si sigue debajo de 55 %. Si después de 4 pulsos no subió del umbral, bloquea el riego y manda la alerta `riegoN_sin_efecto` (depósito vacío, manguera tapada, bomba dañada o sensor fuera de la tierra).
- **Extractor con histéresis.** Enciende arriba de 25 °C o de 75 % de humedad relativa. Apaga cuando baja de 23 °C y de 70 %.
- **Condiciones seguras.** Si un sensor de suelo es inválido o el depósito está vacío, su bomba queda apagada. Si el sensor de nivel fallara, el bloqueo tras 4 pulsos sin efecto limita la bomba en seco a 20 s. Si el DHT22 deja de responder 3 veces seguidas, el extractor queda encendido.
- **Alertas** (tema `alerta`, QoS 1): riesgo de hongo (HR > 80 % sostenida), calor que daña la flor (> 30 °C), suelo seco (< 20 %) o encharcado (> 90 %), fallas de sensor, depósito vacío y riego sin efecto. Se publican al activarse y al despejarse, y se reenvían al reconectar.
- **VPD** calculado con la ecuación de Tetens, incluido en la telemetría.
- **Sin Internet** el control local sigue igual: Wi-Fi y MQTT reconectan solos y no detienen el riego. Mientras una bomba está encendida no intenta reconectar, para que una conexión lenta no alargue el riego.

`MODO_DEMO 1` acorta los tiempos para probar rápido: espera de 15 s entre pulsos, 30 s para la alerta de hongo y telemetría cada 5 s. Para la placa real, cambiar a `0`: 90 s, 10 min y 30 s.

## Ver los mensajes MQTT y mandar comandos

Desde una terminal en la Mac, con el usuario `panel` (contraseña en `credenciales.txt`):

```sh
# Escuchar todo lo que publica el nodo
mosquitto_sub -h localhost -u panel -P 'CONTRASEÑA_PANEL' -t 'invernadero/fresa/nodo1/#' -v

# Mandar una orden (QoS 1)
mosquitto_pub -h localhost -u panel -P 'CONTRASEÑA_PANEL' -q 1 -t invernadero/fresa/nodo1/comando/bomba2 -m PULSO
```

Temas: `estado` (retenido: `en_linea`, y `desconectado` por la última voluntad al detener la simulación), `telemetria`, `alerta` y `confirmacion`.

Órdenes (QoS 1):
- `invernadero/fresa/nodo1/comando/bomba1` (o `bomba2`): `PULSO` da un riego de 5 s, `OFF` apaga y pausa el riego automático, `AUTO` lo reanuda.
- `invernadero/fresa/nodo1/comando/extractor`: `ON` / `OFF` para modo manual temporal, `AUTO` para volver a automático.

Cada orden recibe respuesta en `confirmacion`, aceptada o rechazada y con el motivo. Por ejemplo, rechaza un pulso si el depósito está vacío o la maceta encharcada. Lo mismo se ve en el panel (http://localhost:1880/dashboard).

Para comprobar el ACL: `mosquitto_pub` sin `-u` debe fallar con `not authorised`, y si `nodo1` publica en `comando/...` el mensaje no le llega a nadie.

### Seguridad: limitación aceptada

La conexión MQTT va **sin TLS** (`USAR_TLS 0`, puerto 1883). Usuario y contraseña viajan en claro por la red local. Se acepta porque todo queda dentro de la LAN del equipo y el broker exige usuario, contraseña y ACL por tema. **Trabajo futuro:** activar TLS en Mosquitto (listener 8883 con `certfile`/`keyfile` de una CA propia), cargar el certificado de la CA en la ESP32 en lugar de `setInsecure()` y poner `USAR_TLS 1`.

## Pruebas sugeridas para la bitácora

| # | Acción en Wokwi | Resultado esperado |
|---|---|---|
| 1 | Arrancar sin tocar nada | Relés apagados, `estado = en_linea`, telemetría con `calidad: "ok"` (las primeras líneas pueden decir `sin_hora` mientras sincroniza NTP) |
| 2 | Girar el potenciómetro izquierdo a la derecha (suelo1 < 35 %) | LED Bomba 1 enciende ≤ 5 s, se apaga, espera 15 s y repite hasta 4 veces; alerta `suelo1_seco` si baja de 20 % |
| 3 | Regresarlo a la izquierda durante la espera (> 55 %) | El ciclo termina y vuelve a `reposo` |
| 4 | Dejarlo seco durante los 4 pulsos | Riego `bloqueado` y alerta `riego1_sin_efecto`; se libera a los 60 s |
| 5 | DHT22 a 27 °C, luego 24 °C, luego 22 °C | Extractor enciende a 27, sigue en 24 (histéresis) y apaga en 22 |
| 6 | DHT22 a 85 % HR por más de 30 s | Extractor encendido y alerta `riesgo_hongo` |
| 7 | Potenciómetro derecho al tope (sensor inválido) | Alerta `falla_suelo2`, bomba 2 no enciende aunque se mande `PULSO` |
| 8 | Interruptor a la derecha (sin agua) con suelo seco | Ninguna bomba enciende, alerta `deposito_vacio` |
| 9 | Publicar `PULSO` en `comando/bomba2` | Un pulso de 5 s y `confirmacion` con `aceptada: true` |
| 10 | Detener la simulación | El broker publica `estado = desconectado` (última voluntad) |

Para probar la falla del DHT22, desconecta su cable de datos en el diagrama: el extractor queda encendido y aparece la alerta `falla_dht22`.

## Lo que la simulación no cubre

- La calibración real del sensor capacitivo. Hay que medir la lectura cruda (`suelo1_raw`) con la tierra seca y con la tierra saturada, y poner esos valores en `SUELO_RAW_SECO` y `SUELO_RAW_SATURADO`.
- El consumo eléctrico, el LM2596 (ajustarlo a 5.0 V antes de conectar) y el arranque de las bombas reales.
- El ruido del ADC y del DHT22 en el ambiente real.

Según la guía, una simulación parcial solo cuenta como evidencia con permiso del profe. Úsenla para llegar al armado físico con el firmware ya probado.
