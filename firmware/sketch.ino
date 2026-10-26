/*
  Invernadero automatizado para fresa · nodo1
  Proyecto integrador IoT (TID-2505)

  Firmware para ESP32. Funciona igual en Wokwi y en la placa física:
  solo cambian el #define del broker (secrets.h) y la calibración del suelo.

  Pines (según la guía del equipo):
    DHT22 DATA ........ GPIO4
    Suelo maceta 1 .... GPIO34 (ADC1)
    Suelo maceta 2 .... GPIO35 (ADC1)
    Nivel de agua ..... GPIO13 (interruptor o flotador a GND; cerrado = hay agua)
    Relé IN1 bomba 1 .. GPIO26 \
    Relé IN2 bomba 2 .. GPIO25  | activos en bajo:
    Relé IN3 extractor  GPIO27  | LOW enciende, HIGH apaga
    Relé IN4 libre .... GPIO14 /

  Temas MQTT:
    invernadero/fresa/nodo1/telemetria          QoS 0
    invernadero/fresa/nodo1/comando/bomba1      QoS 1  (PULSO | OFF | AUTO)
    invernadero/fresa/nodo1/comando/bomba2      QoS 1  (PULSO | OFF | AUTO)
    invernadero/fresa/nodo1/comando/extractor   QoS 1  (ON | OFF | AUTO)
    invernadero/fresa/nodo1/estado              retenido, LWT
    invernadero/fresa/nodo1/alerta              QoS 1
    invernadero/fresa/nodo1/confirmacion        QoS 1  (respuesta a comandos)

  Bibliotecas: DHT sensor library (Adafruit) + Adafruit Unified Sensor, MQTT (256dpi), ArduinoJson.
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <MQTT.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <time.h>
#include <math.h>

// ---------------- Configuración ----------------

// 1 = tiempos cortos para probar en el simulador; 0 = tiempos reales.
#define MODO_DEMO 1

// Wi-Fi y MQTT. Las credenciales están en secrets.h (no se sube al repo).
// Para crearlo: copia secrets.example.h como secrets.h y llena los valores.
#include "secrets.h"

// Dónde está el broker (Mosquitto en la Mac del equipo). Deja solo una opción activa.
//   SIMULACION: Wokwi para VS Code con Private Gateway; "host.wokwi.internal" apunta a la Mac.
//   PLACA_FISICA: la IP LAN de la Mac (ipconfig getifaddr en0). Conviene reservarla en el router.
#define BROKER_SIMULACION
// #define BROKER_PLACA_FISICA

#if defined(BROKER_SIMULACION)
const char *WIFI_SSID = "Wokwi-GUEST";   // red virtual de Wokwi, sin contraseña
const char *WIFI_PASS = "";
const char *MQTT_HOST = "host.wokwi.internal";
#elif defined(BROKER_PLACA_FISICA)
const char *WIFI_SSID = SECRET_WIFI_SSID;
const char *WIFI_PASS = SECRET_WIFI_PASS;
const char *MQTT_HOST = "192.168.199.175"; // IP de la Mac; cámbiala si el router le da otra
#else
#error "Define BROKER_SIMULACION o BROKER_PLACA_FISICA"
#endif

// Red local sin TLS (limitación aceptada; ver README). USAR_TLS 1 requiere configurar TLS en Mosquitto.
#define USAR_TLS 0
const int MQTT_PORT = 1883;
const char *MQTT_USER = SECRET_MQTT_USER;
const char *MQTT_PASS = SECRET_MQTT_PASS;

const char *NODO = "nodo1";
const char *BASE_TEMA = "invernadero/fresa/nodo1/";

// Zona horaria de México (centro, sin horario de verano) para la marca de tiempo.
const char *ZONA_HORARIA = "CST6";
const char *OFFSET_ISO = "-06:00";

// Sensor de nivel del depósito (flotador o, por ahora, un switch). 0 = no conectado.
#define USAR_SENSOR_NIVEL 1

// Pines
const int PIN_DHT = 4;
const int PIN_SUELO1 = 34;
const int PIN_SUELO2 = 35;
const int PIN_NIVEL = 13;
const int PIN_RELE_BOMBA1 = 26;
const int PIN_RELE_BOMBA2 = 25;
const int PIN_RELE_EXTRACTOR = 27;
const int PIN_RELE_LIBRE = 14;

// Extractor con histéresis: enciende arriba del límite y apaga con margen.
const float TEMP_ENCENDER = 25.0;  // °C
const float TEMP_APAGAR = 23.0;    // 2 °C abajo
const float HR_ENCENDER = 75.0;    // %
const float HR_APAGAR = 70.0;      // 5 % abajo

// Alertas de ambiente
const float TEMP_DANO_FLOR = 30.0; // °C
const float HR_HONGO = 80.0;       // % sostenida = riesgo de botrytis

// Calibración del sensor capacitivo (lectura cruda del ADC de 12 bits).
// Medir en físico con la tierra seca y luego saturada, y reemplazar.
const int SUELO_RAW_SECO = 3000;
const int SUELO_RAW_SATURADO = 1300;
// Fuera de este rango la lectura se considera inválida (sensor suelto o en corto).
const int SUELO_RAW_MIN_VALIDO = 100;
const int SUELO_RAW_MAX_VALIDO = 4000;

// Riego
const float SUELO_UMBRAL_RIEGO = 35.0; // % por debajo se riega
const float SUELO_OBJETIVO = 55.0;     // % al llegar aquí termina el ciclo
const float SUELO_ALERTA_SECO = 20.0;  // %
const float SUELO_ENCHARCADO = 90.0;   // %
const uint8_t MAX_PULSOS_CICLO = 4;    // si no sube después de esto, algo falla

const uint32_t PULSO_MS = 5000;        // tiempo máximo de bomba por pulso
#if MODO_DEMO
const uint32_t ESPERA_ABSORCION_MS = 15000;
const uint32_t BLOQUEO_RIEGO_MS = 60000;
const uint32_t PAUSA_MANUAL_MS = 60000;
const uint32_t MANUAL_EXTRACTOR_MS = 60000;
const uint32_t HONGO_SOSTENIDO_MS = 30000;
const uint32_t INTERVALO_TELEMETRIA_MS = 5000;
#else
const uint32_t ESPERA_ABSORCION_MS = 90000;      // 1.5 min para que baje el agua
const uint32_t BLOQUEO_RIEGO_MS = 30UL * 60000;  // 30 min
const uint32_t PAUSA_MANUAL_MS = 30UL * 60000;
const uint32_t MANUAL_EXTRACTOR_MS = 10UL * 60000;
const uint32_t HONGO_SOSTENIDO_MS = 10UL * 60000;
const uint32_t INTERVALO_TELEMETRIA_MS = 30000;
#endif

const uint32_t INTERVALO_DHT_MS = 2500;   // el DHT22 necesita 2 s o más
const uint8_t FALLAS_DHT_PARA_ERROR = 3;  // lecturas seguidas fallidas
const uint32_t INTERVALO_SUELO_MS = 1000;
const uint32_t REINTENTO_MQTT_MS = 5000;

// ---------------- Tipos y estado ----------------

enum EstadoRiego { REPOSO, REGANDO, ESPERANDO, BLOQUEADO, PAUSADO };
const char *NOMBRE_ESTADO[] = {"reposo", "regando", "esperando", "bloqueado", "pausado"};

struct Maceta {
  const char *nombre;
  int pinSuelo;
  int pinRele;
  int raw;
  float pct;
  bool valida;
  EstadoRiego estado;
  uint32_t desde;   // millis() del último cambio de estado
  uint8_t pulsos;
  bool pulsoManual;
  bool bomba;
};

enum ModoExtractor { EXT_AUTO, EXT_MANUAL_ON, EXT_MANUAL_OFF };

struct Alerta {
  const char *id;
  const char *mensaje;
  bool activa;
  bool pendiente;   // cambió y falta publicarla
  uint32_t condicionDesde;
};

Maceta macetas[2] = {
  {"maceta1", PIN_SUELO1, PIN_RELE_BOMBA1, 0, NAN, false, REPOSO, 0, 0, false, false},
  {"maceta2", PIN_SUELO2, PIN_RELE_BOMBA2, 0, NAN, false, REPOSO, 0, 0, false, false},
};

enum IdAlerta {
  AL_HONGO, AL_CALOR, AL_FALLA_DHT,
  AL_SECO1, AL_ENCHARCADO1, AL_FALLA_SUELO1, AL_RIEGO1,
  AL_SECO2, AL_ENCHARCADO2, AL_FALLA_SUELO2, AL_RIEGO2,
  AL_DEPOSITO, NUM_ALERTAS
};

Alerta alertas[NUM_ALERTAS] = {
  {"riesgo_hongo", "Humedad relativa alta sostenida: riesgo de botrytis", false, false, 0},
  {"calor_flor", "Temperatura arriba de 30 C: se dana la floracion", false, false, 0},
  {"falla_dht22", "Sensor de ambiente sin respuesta: extractor encendido por seguridad", false, false, 0},
  {"suelo1_seco", "Maceta 1 con suelo seco", false, false, 0},
  {"suelo1_encharcado", "Maceta 1 encharcada", false, false, 0},
  {"falla_suelo1", "Sensor de suelo 1 invalido: bomba 1 bloqueada", false, false, 0},
  {"riego1_sin_efecto", "Maceta 1 no sube de humedad tras varios pulsos (revisar deposito y manguera): riego bloqueado", false, false, 0},
  {"suelo2_seco", "Maceta 2 con suelo seco", false, false, 0},
  {"suelo2_encharcado", "Maceta 2 encharcada", false, false, 0},
  {"falla_suelo2", "Sensor de suelo 2 invalido: bomba 2 bloqueada", false, false, 0},
  {"riego2_sin_efecto", "Maceta 2 no sube de humedad tras varios pulsos (revisar deposito y manguera): riego bloqueado", false, false, 0},
  {"deposito_vacio", "Deposito sin agua: riego bloqueado", false, false, 0},
};

DHT dht(PIN_DHT, DHT22);
bool hayAgua = true;
float temperatura = NAN;
float humedad = NAN;
uint8_t fallasDht = FALLAS_DHT_PARA_ERROR; // arranca como "sin dato" hasta la primera lectura
bool dhtValido = false;


bool extractor = false;
ModoExtractor modoExtractor = EXT_AUTO;
uint32_t modoExtractorDesde = 0;

#if USAR_TLS
WiFiClientSecure red;
#else
WiFiClient red;
#endif
MQTTClient mqtt(1024);
String clienteId;

// Comandos recibidos: el callback solo los guarda y se ejecutan en loop().
String cmdPendiente[3];
const char *NOMBRE_CMD[3] = {"bomba1", "bomba2", "extractor"};

uint32_t ultimoDht = 0, ultimoSuelo = 0, ultimaTelemetria = 0, ultimoIntentoMqtt = 0;
uint32_t secuencia = 0;

// ---------------- Actuadores ----------------

void escribirRele(int pin, bool encendido) {
  digitalWrite(pin, encendido ? LOW : HIGH); // relevador activo en bajo
}

void ponerBomba(Maceta &m, bool encendida) {
  if (m.bomba != encendida) {
    m.bomba = encendida;
    escribirRele(m.pinRele, encendida);
    Serial.printf("[%s] bomba %s\n", m.nombre, encendida ? "ENCENDIDA" : "apagada");
  }
}

void ponerExtractor(bool encendido) {
  if (extractor != encendido) {
    extractor = encendido;
    escribirRele(PIN_RELE_EXTRACTOR, encendido);
    Serial.printf("[extractor] %s\n", encendido ? "ENCENDIDO" : "apagado");
  }
}

void cambiarEstado(Maceta &m, EstadoRiego nuevo) {
  if (m.estado != nuevo) {
    Serial.printf("[%s] %s -> %s\n", m.nombre, NOMBRE_ESTADO[m.estado], NOMBRE_ESTADO[nuevo]);
    m.estado = nuevo;
    m.desde = millis();
  }
  ponerBomba(m, nuevo == REGANDO);
}

// ---------------- Sensores ----------------

void leerDht() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t) && !isnan(h)) {
    temperatura = t;
    humedad = h;
    fallasDht = 0;
  } else if (fallasDht < 255) {
    fallasDht++;
  }
  dhtValido = fallasDht < FALLAS_DHT_PARA_ERROR;
  if (!dhtValido) {
    temperatura = NAN;
    humedad = NAN;
  }
}

int leerAdcPromedio(int pin) {
  long suma = 0;
  for (int i = 0; i < 8; i++) suma += analogRead(pin);
  return suma / 8;
}

void leerSuelo(Maceta &m) {
  m.raw = leerAdcPromedio(m.pinSuelo);
  m.valida = m.raw >= SUELO_RAW_MIN_VALIDO && m.raw <= SUELO_RAW_MAX_VALIDO;
  if (m.valida) {
    // El capacitivo da más voltaje con la tierra más seca.
    float pct = 100.0 * (SUELO_RAW_SECO - m.raw) / (float)(SUELO_RAW_SECO - SUELO_RAW_SATURADO);
    m.pct = constrain(pct, 0.0f, 100.0f);
  } else {
    m.pct = NAN;
  }
}

void leerNivel() {
#if USAR_SENSOR_NIVEL
  hayAgua = digitalRead(PIN_NIVEL) == LOW;
#else
  hayAgua = true;
#endif
}

// Déficit de presión de vapor en kPa (ecuación de Tetens).
float calcularVpd(float t, float hr) {
  if (isnan(t) || isnan(hr)) return NAN;
  float es = 0.6108 * exp(17.27 * t / (t + 237.3));
  return es * (1.0 - hr / 100.0);
}

// ---------------- Control local ----------------

void controlarMaceta(Maceta &m) {
  uint32_t ahora = millis();
  uint32_t enEstado = ahora - m.desde;

  // Condición segura: sin sensor válido o sin agua, la bomba se queda apagada.
  if (!m.valida || !hayAgua) {
    if (m.estado == REGANDO || m.estado == ESPERANDO) cambiarEstado(m, REPOSO);
    m.pulsos = 0;
    ponerBomba(m, false);
    return;
  }

  switch (m.estado) {
    case REPOSO:
      if (m.pct < SUELO_UMBRAL_RIEGO) {
        m.pulsos = 1;
        m.pulsoManual = false;
        cambiarEstado(m, REGANDO);
      }
      break;

    case REGANDO:
      // Se apaga al cumplir el tiempo máximo del pulso o si ya llegó al objetivo.
      if (enEstado >= PULSO_MS || m.pct >= SUELO_OBJETIVO) {
        if (m.pulsoManual) {
          m.pulsoManual = false;
          m.pulsos = 0;
          cambiarEstado(m, REPOSO);
        } else {
          cambiarEstado(m, ESPERANDO);
        }
      }
      break;

    case ESPERANDO:
      if (enEstado >= ESPERA_ABSORCION_MS) {
        if (m.pct >= SUELO_OBJETIVO) {
          m.pulsos = 0;
          cambiarEstado(m, REPOSO);
        } else if (m.pulsos < MAX_PULSOS_CICLO) {
          m.pulsos++;
          cambiarEstado(m, REGANDO);
        } else if (m.pct >= SUELO_UMBRAL_RIEGO) {
          // Subió del umbral aunque no llegó al objetivo: se da por bueno.
          m.pulsos = 0;
          cambiarEstado(m, REPOSO);
        } else {
          // Varios pulsos sin efecto: depósito vacío, manguera tapada, bomba dañada o sensor fuera de la tierra.
          m.pulsos = 0;
          cambiarEstado(m, BLOQUEADO);
        }
      }
      break;

    case BLOQUEADO:
      if (enEstado >= BLOQUEO_RIEGO_MS) cambiarEstado(m, REPOSO);
      break;

    case PAUSADO:
      if (enEstado >= PAUSA_MANUAL_MS) cambiarEstado(m, REPOSO);
      break;
  }
}

void controlarExtractor() {
  uint32_t ahora = millis();
  if (modoExtractor != EXT_AUTO && ahora - modoExtractorDesde >= MANUAL_EXTRACTOR_MS) {
    modoExtractor = EXT_AUTO;
    Serial.println("[extractor] vuelve a modo automatico");
  }

  // Condición segura: si falla el sensor de ambiente, el extractor queda encendido.
  if (!dhtValido) {
    ponerExtractor(true);
    return;
  }

  if (modoExtractor == EXT_MANUAL_ON) { ponerExtractor(true); return; }
  if (modoExtractor == EXT_MANUAL_OFF) { ponerExtractor(false); return; }

  if (!extractor && (temperatura > TEMP_ENCENDER || humedad > HR_ENCENDER)) {
    ponerExtractor(true);
  } else if (extractor && temperatura < TEMP_APAGAR && humedad < HR_APAGAR) {
    ponerExtractor(false);
  }
}

// ---------------- Alertas ----------------

void evaluarAlerta(int id, bool condicion, uint32_t sostenidoMs) {
  Alerta &a = alertas[id];
  uint32_t ahora = millis();
  if (!condicion) {
    a.condicionDesde = 0;
    if (a.activa) { a.activa = false; a.pendiente = true; }
    return;
  }
  if (a.condicionDesde == 0) a.condicionDesde = ahora ? ahora : 1;
  if (!a.activa && ahora - a.condicionDesde >= sostenidoMs) {
    a.activa = true;
    a.pendiente = true;
    Serial.printf("[ALERTA] %s\n", a.mensaje);
  }
}

void evaluarAlertas() {
  evaluarAlerta(AL_FALLA_DHT, !dhtValido, 0);
  evaluarAlerta(AL_HONGO, dhtValido && humedad > HR_HONGO, HONGO_SOSTENIDO_MS);
  evaluarAlerta(AL_DEPOSITO, !hayAgua, 0);
  evaluarAlerta(AL_CALOR, dhtValido && temperatura > TEMP_DANO_FLOR, 0);

  const int base[2] = {AL_SECO1, AL_SECO2};
  for (int i = 0; i < 2; i++) {
    Maceta &m = macetas[i];
    evaluarAlerta(base[i] + 0, m.valida && m.pct < SUELO_ALERTA_SECO, 0);
    evaluarAlerta(base[i] + 1, m.valida && m.pct > SUELO_ENCHARCADO, 0);
    evaluarAlerta(base[i] + 2, !m.valida, 0);
    evaluarAlerta(base[i] + 3, m.estado == BLOQUEADO, 0);
  }
}

// ---------------- Tiempo ----------------

bool marcaDeTiempo(char *buf, size_t len) {
  struct tm t;
  if (!getLocalTime(&t, 0)) return false;
  size_t n = strftime(buf, len, "%Y-%m-%dT%H:%M:%S", &t);
  snprintf(buf + n, len - n, "%s", OFFSET_ISO);
  return true;
}

// ---------------- MQTT ----------------

String tema(const char *sufijo) { return String(BASE_TEMA) + sufijo; }

void alRecibir(String &topic, String &payload) {
  payload.trim();
  payload.toUpperCase();
  for (int i = 0; i < 3; i++) {
    if (topic == tema("comando/") + NOMBRE_CMD[i]) cmdPendiente[i] = payload;
  }
}

void confirmar(const char *actuador, const String &orden, bool aceptada, const char *detalle) {
  JsonDocument doc;
  doc["v"] = 1;
  doc["nodo"] = NODO;
  char ts[32];
  if (marcaDeTiempo(ts, sizeof(ts))) doc["ts"] = ts; else doc["ts"] = nullptr;
  doc["actuador"] = actuador;
  doc["orden"] = orden;
  doc["aceptada"] = aceptada;
  doc["detalle"] = detalle;
  String s;
  serializeJson(doc, s);
  if (mqtt.connected()) mqtt.publish(tema("confirmacion"), s, false, 1);
  Serial.printf("[comando] %s %s -> %s (%s)\n", actuador, orden.c_str(), aceptada ? "aceptada" : "rechazada", detalle);
}

void ejecutarComandos() {
  for (int i = 0; i < 2; i++) {
    if (cmdPendiente[i].length() == 0) continue;
    String orden = cmdPendiente[i];
    cmdPendiente[i] = "";
    Maceta &m = macetas[i];

    if (orden == "PULSO" || orden == "ON") {
      if (!m.valida) confirmar(NOMBRE_CMD[i], orden, false, "sensor de suelo invalido");
      else if (!hayAgua) confirmar(NOMBRE_CMD[i], orden, false, "deposito sin agua");
      else if (m.pct > SUELO_ENCHARCADO) confirmar(NOMBRE_CMD[i], orden, false, "maceta encharcada");
      else if (m.estado == REGANDO) confirmar(NOMBRE_CMD[i], orden, false, "ya esta regando");
      else {
        m.pulsoManual = true;
        cambiarEstado(m, REGANDO);
        confirmar(NOMBRE_CMD[i], orden, true, "un pulso de riego");
      }
    } else if (orden == "OFF") {
      cambiarEstado(m, PAUSADO);
      m.pulsos = 0;
      confirmar(NOMBRE_CMD[i], orden, true, "bomba apagada y riego automatico en pausa");
    } else if (orden == "AUTO") {
      if (m.estado == PAUSADO || m.estado == BLOQUEADO) cambiarEstado(m, REPOSO);
      confirmar(NOMBRE_CMD[i], orden, true, "riego automatico");
    } else {
      confirmar(NOMBRE_CMD[i], orden, false, "orden desconocida (usa PULSO, OFF o AUTO)");
    }
  }

  if (cmdPendiente[2].length() > 0) {
    String orden = cmdPendiente[2];
    cmdPendiente[2] = "";
    if (orden == "ON" || orden == "OFF") {
      modoExtractor = orden == "ON" ? EXT_MANUAL_ON : EXT_MANUAL_OFF;
      modoExtractorDesde = millis();
      confirmar("extractor", orden, true, !dhtValido && orden == "OFF"
                ? "aceptada, pero sigue encendido por falla del DHT22" : "modo manual temporal");
    } else if (orden == "AUTO") {
      modoExtractor = EXT_AUTO;
      confirmar("extractor", orden, true, "modo automatico");
    } else {
      confirmar("extractor", orden, false, "orden desconocida (usa ON, OFF o AUTO)");
    }
  }
}

bool algunaBombaEncendida() {
  return macetas[0].bomba || macetas[1].bomba;
}

void mantenerConexion() {
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  uint32_t ahora = millis();
  if (ahora - ultimoIntentoMqtt < REINTENTO_MQTT_MS) return;
  // connect() bloquea unos segundos si el broker no responde: no intentarlo con una bomba encendida.
  if (algunaBombaEncendida()) return;
  ultimoIntentoMqtt = ahora;

  Serial.printf("[mqtt] conectando a %s:%d como %s...\n", MQTT_HOST, MQTT_PORT, clienteId.c_str());
  static char temaEstado[96];
  snprintf(temaEstado, sizeof(temaEstado), "%sestado", BASE_TEMA);
  mqtt.setWill(temaEstado, "desconectado", true, 1);
  bool ok = strlen(MQTT_USER) > 0
            ? mqtt.connect(clienteId.c_str(), MQTT_USER, MQTT_PASS)
            : mqtt.connect(clienteId.c_str());
  if (!ok) {
    Serial.printf("[mqtt] fallo (error %d, codigo %d); reintento en %lu s\n",
                  (int)mqtt.lastError(), (int)mqtt.returnCode(), (unsigned long)(REINTENTO_MQTT_MS / 1000));
    return;
  }
  Serial.println("[mqtt] conectado");
  mqtt.publish(tema("estado"), "en_linea", true, 1);
  mqtt.subscribe(tema("comando/+"), 1);
  // Al reconectar se vuelven a mandar las alertas activas.
  for (int i = 0; i < NUM_ALERTAS; i++) if (alertas[i].activa) alertas[i].pendiente = true;
}

void publicarAlertas() {
  if (!mqtt.connected()) return;
  for (int i = 0; i < NUM_ALERTAS; i++) {
    Alerta &a = alertas[i];
    if (!a.pendiente) continue;
    JsonDocument doc;
    doc["v"] = 1;
    doc["nodo"] = NODO;
    char ts[32];
    if (marcaDeTiempo(ts, sizeof(ts))) doc["ts"] = ts; else doc["ts"] = nullptr;
    doc["alerta"] = a.id;
    doc["activa"] = a.activa;
    doc["mensaje"] = a.mensaje;
    String s;
    serializeJson(doc, s);
    if (mqtt.publish(tema("alerta"), s, false, 1)) a.pendiente = false;
  }
}

void agregarNumero(JsonDocument &doc, const char *clave, float valor, int decimales) {
  if (isnan(valor)) doc[clave] = nullptr;
  else doc[clave] = roundf(valor * powf(10, decimales)) / powf(10, decimales);
}

void publicarTelemetria() {
  JsonDocument doc;
  char ts[32];
  bool conHora = marcaDeTiempo(ts, sizeof(ts));

  doc["v"] = 1;
  doc["nodo"] = NODO;
  if (conHora) doc["ts"] = ts; else doc["ts"] = nullptr;
  doc["seq"] = secuencia++;
  agregarNumero(doc, "temp_c", temperatura, 1);
  agregarNumero(doc, "hr_pct", humedad, 1);
  agregarNumero(doc, "vpd_kpa", calcularVpd(temperatura, humedad), 2);
  agregarNumero(doc, "suelo1_pct", macetas[0].pct, 1);
  agregarNumero(doc, "suelo2_pct", macetas[1].pct, 1);
  doc["suelo1_raw"] = macetas[0].raw;
  doc["suelo2_raw"] = macetas[1].raw;
#if USAR_SENSOR_NIVEL
  doc["deposito_con_agua"] = hayAgua;
#endif
  doc["bomba1"] = macetas[0].bomba;
  doc["bomba2"] = macetas[1].bomba;
  doc["extractor"] = extractor;
  doc["riego1"] = NOMBRE_ESTADO[macetas[0].estado];
  doc["riego2"] = NOMBRE_ESTADO[macetas[1].estado];
  doc["modo_extractor"] = modoExtractor == EXT_AUTO ? "auto" : "manual";

  // Calidad del dato: "ok" si todo se leyó bien; si no, se listan las fallas.
  JsonArray fallas = doc["fallas"].to<JsonArray>();
  if (!dhtValido) fallas.add("dht22");
  if (!macetas[0].valida) fallas.add("suelo1");
  if (!macetas[1].valida) fallas.add("suelo2");
  if (!conHora) fallas.add("sin_hora");
  doc["calidad"] = fallas.size() == 0 ? "ok" : "degradada";

  JsonArray activas = doc["alertas"].to<JsonArray>();
  for (int i = 0; i < NUM_ALERTAS; i++) if (alertas[i].activa) activas.add(alertas[i].id);

  String s;
  serializeJson(doc, s);
  Serial.println(s);
  if (mqtt.connected()) mqtt.publish(tema("telemetria"), s, false, 0);
}

// ---------------- setup / loop ----------------

void setup() {
  // Lo primero: todos los relevadores apagados (HIGH) para que nada arranque solo.
  const int reles[] = {PIN_RELE_BOMBA1, PIN_RELE_BOMBA2, PIN_RELE_EXTRACTOR, PIN_RELE_LIBRE};
  for (int pin : reles) {
    digitalWrite(pin, HIGH);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }

  Serial.begin(115200);
  Serial.println("\nInvernadero de fresa - nodo1");

  analogReadResolution(12);
  pinMode(PIN_NIVEL, INPUT_PULLUP);
  dht.begin();

  WiFi.mode(WIFI_STA);
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char sufijo[8];
  snprintf(sufijo, sizeof(sufijo), "%02x%02x%02x", mac[3], mac[4], mac[5]);
  clienteId = String("fresa-") + NODO + "-" + sufijo;

  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS); // no bloquea: el control local arranca de inmediato
  configTzTime(ZONA_HORARIA, "pool.ntp.org", "time.google.com");

#if USAR_TLS
  red.setInsecure(); // solo para pruebas; con TLS real se carga el certificado del broker
#endif
  mqtt.begin(MQTT_HOST, MQTT_PORT, red);
  mqtt.setOptions(15, true, 2000);
  mqtt.onMessage(alRecibir);

  for (Maceta &m : macetas) m.desde = millis();
}

void loop() {
  uint32_t ahora = millis();

  if (ahora - ultimoDht >= INTERVALO_DHT_MS || ultimoDht == 0) {
    ultimoDht = ahora;
    leerDht();
  }
  if (ahora - ultimoSuelo >= INTERVALO_SUELO_MS || ultimoSuelo == 0) {
    ultimoSuelo = ahora;
    for (Maceta &m : macetas) leerSuelo(m);
    leerNivel();
  }

  // El control local corre siempre, haya o no conexión.
  controlarMaceta(macetas[0]);
  controlarMaceta(macetas[1]);
  controlarExtractor();
  evaluarAlertas();

  mantenerConexion();
  mqtt.loop();
  ejecutarComandos();
  publicarAlertas();

  if (ahora - ultimaTelemetria >= INTERVALO_TELEMETRIA_MS) {
    ultimaTelemetria = ahora;
    publicarTelemetria();
  }

  delay(10);
}
