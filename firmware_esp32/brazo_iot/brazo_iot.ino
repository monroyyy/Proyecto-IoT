/*
 * ======================================================================================
 * PROYECTO: Gemelo Digital (Digital Twin) - Brazo Robótico de 5 Grados de Libertad (5-DOF)
 * HARDWARE: ESP32 + Driver I2C PCA9685 (16 canales PWM) + 5x Servomotores MG996R
 * ARQUITECTURA: MODO HÍBRIDO INDUSTRIAL
 *   1. CIBERSEGURIDAD: Autenticación MQTT obligatoria + LWT (Last Will and Testament).
 *   2. GESTIÓN INALÁMBRICA: mDNS (brazo-iot.local) + ArduinoOTA (Actualización remota sin cables).
 *   3. TELEMETRÍA Y ANALÍTICA: Métricas de salud en tiempo real (RSSI, Heap, Uptime, Odometría/Ciclos, Ping/Pong RTT).
 *   4. SEGURIDAD FÍSICA: Arranque suave desarmado (PWM=0) + Protección de torque MG996R.
 * ======================================================================================
 */

#include <WiFi.h>
#include <esp_now.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>

// ======================================================================================
// 1. CONFIGURACIÓN DE REDES WIFI AUTORIZADAS, BROKERS Y CIBERSEGURIDAD
// ======================================================================================
// Lista de redes autorizadas con conmutación automática (Failover/Multi-Network):
// Reemplaza los valores de ejemplo con tus credenciales locales antes de compilar.
// 1. Red de Casa / Taller (Escenario 1)
// 2. Hotspot de tu Laptop (Escenario 2 Offline)
// 3. Hotspot genérico de respaldo (Escenario 2 Alternativo)
#define WIFI_HOME_SSID       "TU_RED_CASA_SSID"
#define WIFI_HOME_PASS       "TU_RED_CASA_PASSWORD"
#define WIFI_HOME_BROKER_IP  "192.168.X.X"

#define WIFI_HOTSPOT_SSID    "TU_HOTSPOT_LAPTOP_SSID"
#define WIFI_HOTSPOT_PASS    "TU_HOTSPOT_LAPTOP_PASSWORD"

#define WIFI_BACKUP_SSID     "TU_HOTSPOT_RESPALDO_SSID"
#define WIFI_BACKUP_PASS     "TU_HOTSPOT_RESPALDO_PASSWORD"

#define OTA_PASSWORD         "CAMBIA_ESTA_CLAVE_OTA"

struct WiFiCredential {
  const char* ssid;
  const char* password;
  const char* defaultBroker;
};

const WiFiCredential KNOWN_NETWORKS[] = {
  { WIFI_HOME_SSID,    WIFI_HOME_PASS,    WIFI_HOME_BROKER_IP },
  { WIFI_HOTSPOT_SSID, WIFI_HOTSPOT_PASS, "192.168.137.1" },
  { WIFI_BACKUP_SSID,  WIFI_BACKUP_PASS,  "192.168.137.1" }
};
const int NUM_NETWORKS = sizeof(KNOWN_NETWORKS) / sizeof(KNOWN_NETWORKS[0]);

const int   MQTT_PORT       = 1883;
char activeMqttServer[64]   = WIFI_HOME_BROKER_IP;

// Credenciales de Autenticación MQTT (Cero acceso anónimo)
const char* MQTT_USER     = "esp32_brazo";
const char* MQTT_PASS     = "CAMBIA_ESTA_CLAVE_MQTT";

// Tópicos MQTT de Operación, Telemetría y Diagnóstico
const char* TOPIC_COMANDO = "brazo/comando";      // Recibe órdenes JSON desde Node-RED
const char* TOPIC_ESTADO  = "brazo/estado";       // Publica telemetría de servos y PWM
const char* TOPIC_LWT     = "brazo/lwt";          // Last Will and Testament ("online" / "offline")
const char* TOPIC_METRICS = "brazo/metricas";     // Métricas de salud, RSSI, heap y odometría
const char* TOPIC_PING    = "brazo/ping";         // Ping para medición de latencia RTT de red
const char* TOPIC_PONG    = "brazo/pong";         // Respuesta de Pong

// ======================================================================================
// 2. HARDWARE: PINES DE LED Y PCA9685
// ======================================================================================
#define NUM_SERVOS      5
#define SERVO_FREQ_HZ   50

#define LED_PIN_ROJO    25
#define LED_PIN_VERDE   26
#define LED_PIN_AZUL    27
#define LED_PIN_OTROS   14

Adafruit_PWMServoDriver pca = Adafruit_PWMServoDriver(0x40);
WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ======================================================================================
// 3. TABLA DE CALIBRACIÓN DE PULSOS PWM (TICKS PCA9685 A 50 HZ)
// ======================================================================================
// S2 protegido en piso electrónico de 115 ticks (560 us) para evitar pérdida de torque
// S3 abierto de 65 a 600 ticks para rango completo
int servoMinTicks[NUM_SERVOS]  = { 110, 115,  65, 110, 110 };
int servoMaxTicks[NUM_SERVOS]  = { 540, 580, 600, 540, 540 };
int servoHomeTicks[NUM_SERVOS] = { 382, 120, 264, 402, 239 };

int servoHomeAngles[NUM_SERVOS] = { 90, 90, 90, 90, 90 };

int currentTicks[NUM_SERVOS]   = { 382, 120, 264, 402, 239 };
int targetTicks[NUM_SERVOS]    = { 382, 120, 264, 402, 239 };

bool brazoArmado = false;
bool isMoving    = false;

// ======================================================================================
// 4. MÉTRICAS DE SALUD, ODOMETRÍA Y MANTENIMIENTO PREDICTIVO
// ======================================================================================
unsigned long gradosAcumulados[NUM_SERVOS] = {0, 0, 0, 0, 0};
unsigned long ciclosAcumulados[NUM_SERVOS] = {0, 0, 0, 0, 0};
int lastDirection[NUM_SERVOS] = {0, 0, 0, 0, 0};

unsigned long reconexionesWiFi = 0;
unsigned long reconexionesMQTT = 0;
unsigned long lastStepTime      = 0;
unsigned long lastTelemetryTime = 0;
unsigned long lastMetricsTime   = 0;

const unsigned long STEP_INTERVAL_MS      = 15;   // Interpolación suave cada 15 ms
const unsigned long TELEMETRY_INTERVAL_MS = 1200; // Telemetría PWM cada 1.2 s
const unsigned long METRICS_INTERVAL_MS   = 2500; // Métricas operacionales cada 2.5 s

// Estructura ESP-NOW
typedef struct struct_message {
  char msg[32];
} struct_message;

struct_message myData;

// ======================================================================================
// 5. FUNCIONES DE HARDWARE Y CONVERSIÓN
// ======================================================================================

int angleToTicks(int i, int angleDeg) {
  angleDeg = constrain(angleDeg, 0, 180);
  return map(angleDeg, 0, 180, servoMinTicks[i], servoMaxTicks[i]);
}

int ticksToLinearAngle(int i, int ticks) {
  ticks = constrain(ticks, servoMinTicks[i], servoMaxTicks[i]);
  return map(ticks, servoMinTicks[i], servoMaxTicks[i], 0, 180);
}

void publicarTelemetriaPWM(const char* descripcionEstado) {
  if (!mqttClient.connected()) return;

  StaticJsonDocument<384> doc;
  doc["tipo"]   = "telemetria_pwm";
  doc["armado"] = brazoArmado;
  doc["estado"] = descripcionEstado;

  JsonArray pwmArr  = doc.createNestedArray("pwm_actual");
  JsonArray homeArr = doc.createNestedArray("pwm_home");
  JsonArray minArr  = doc.createNestedArray("pwm_min");
  JsonArray maxArr  = doc.createNestedArray("pwm_max");
  JsonArray angLin  = doc.createNestedArray("ang_lineal");

  for (int i = 0; i < NUM_SERVOS; i++) {
    pwmArr.add(brazoArmado ? currentTicks[i] : 0);
    homeArr.add(servoHomeTicks[i]);
    minArr.add(servoMinTicks[i]);
    maxArr.add(servoMaxTicks[i]);
    angLin.add(ticksToLinearAngle(i, currentTicks[i]));
  }

  char buffer[384];
  serializeJson(doc, buffer);
  mqttClient.publish(TOPIC_ESTADO, buffer);
}

void publicarMetricasDeSalud() {
  if (!mqttClient.connected()) return;

  StaticJsonDocument<512> doc;
  doc["tipo"]         = "metricas_salud";
  doc["rssi_dbm"]     = WiFi.RSSI();
  doc["calidad_wifi"] = (WiFi.RSSI() > -60) ? "Excelente" : ((WiFi.RSSI() > -75) ? "Buena" : "Débil");
  doc["uptime_seg"]   = millis() / 1000;
  doc["free_heap"]    = ESP.getFreeHeap();
  doc["reconex_wifi"] = reconexionesWiFi;
  doc["reconex_mqtt"] = reconexionesMQTT;
  doc["ip"]           = WiFi.localIP().toString();

  JsonArray ciclos = doc.createNestedArray("ciclos");
  JsonArray grados = doc.createNestedArray("grados_totales");
  for (int i = 0; i < NUM_SERVOS; i++) {
    ciclos.add(ciclosAcumulados[i]);
    grados.add((unsigned long)(gradosAcumulados[i] / 2.3));
  }

  char buffer[512];
  serializeJson(doc, buffer);
  mqttClient.publish(TOPIC_METRICS, buffer);
}

void liberarServos() {
  for (int i = 0; i < NUM_SERVOS; i++) {
    pca.setPWM(i, 0, 0);
  }
  brazoArmado = false;
  isMoving    = false;
  digitalWrite(LED_PIN_VERDE, LOW);
  digitalWrite(LED_PIN_AZUL, LOW);
  digitalWrite(LED_PIN_ROJO, HIGH);
  Serial.println(F("[SEGURIDAD] Servos LIBRES (PWM = 0)."));
  publicarTelemetriaPWM("En espera (Servos Libres)");
}

void conectarYMandarAHome() {
  Serial.println(F("[CONECTAR] Activando PCA9685 en postura HOME..."));
  digitalWrite(LED_PIN_ROJO, LOW);
  digitalWrite(LED_PIN_AZUL, HIGH);

  if (!brazoArmado) {
    for (int i = 0; i < NUM_SERVOS; i++) {
      currentTicks[i] = servoHomeTicks[i];
      targetTicks[i]  = servoHomeTicks[i];
      pca.setPWM(i, 0, currentTicks[i]);
      delay(120);
    }
    brazoArmado = true;
    isMoving    = false;
    digitalWrite(LED_PIN_AZUL, LOW);
    digitalWrite(LED_PIN_VERDE, HIGH);
    Serial.println(F("[HOME] Brazo conectado y energizado en HOME"));
    publicarTelemetriaPWM("Conectado en HOME");
  } else {
    for (int i = 0; i < NUM_SERVOS; i++) {
      targetTicks[i] = servoHomeTicks[i];
    }
    isMoving = true;
    publicarTelemetriaPWM("Moviendo suavemente a HOME...");
  }
}

void updateSmoothMotion() {
  if (!brazoArmado) return;
  if (millis() - lastStepTime < STEP_INTERVAL_MS) return;
  lastStepTime = millis();

  bool anyServoMoving = false;

  for (int i = 0; i < NUM_SERVOS; i++) {
    if (currentTicks[i] != targetTicks[i]) {
      anyServoMoving = true;
      int diff = targetTicks[i] - currentTicks[i];
      int step = constrain(diff, -2, 2);
      currentTicks[i] += step;
      pca.setPWM(i, 0, currentTicks[i]);

      int dir = (step > 0) ? 1 : -1;
      if (lastDirection[i] != 0 && dir != lastDirection[i]) {
        ciclosAcumulados[i]++;
      }
      lastDirection[i] = dir;
      gradosAcumulados[i] += abs(step);
    }
  }

  if (isMoving && !anyServoMoving) {
    isMoving = false;
    digitalWrite(LED_PIN_AZUL, LOW);
    digitalWrite(LED_PIN_VERDE, HIGH);
    Serial.println(F("[ESTADO] Movimiento completado."));
    publicarTelemetriaPWM("En posición");
  }
}

// ======================================================================================
// 6. PROCESAMIENTO DE COMANDOS (MQTT, PING, SERIAL, ESP-NOW)
// ======================================================================================

void procesarComandoTexto(String command) {
  command.trim();
  if (command.length() == 0) return;

  if (command.equalsIgnoreCase("home") || command.equalsIgnoreCase("conectar")) {
    conectarYMandarAHome();
    return;
  }

  if (command.equalsIgnoreCase("liberar") || command.equalsIgnoreCase("off")) {
    liberarServos();
    return;
  }

  int commaIndex = command.indexOf(',');
  if (commaIndex != -1) {
    int sIdx = command.substring(0, commaIndex).toInt();
    int ang  = command.substring(commaIndex + 1).toInt();
    if (sIdx >= 0 && sIdx < NUM_SERVOS) {
      if (!brazoArmado) conectarYMandarAHome();
      targetTicks[sIdx] = constrain(angleToTicks(sIdx, ang), servoMinTicks[sIdx], servoMaxTicks[sIdx]);
      isMoving = true;
    }
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  // 1. Responder a PING de medición de latencia RTT de red
  if (strcmp(topic, TOPIC_PING) == 0) {
    StaticJsonDocument<128> pingDoc;
    if (deserializeJson(pingDoc, payload, length) == DeserializationError::Ok) {
      pingDoc["esp_ts"] = millis();
      char pongBuf[128];
      serializeJson(pingDoc, pongBuf);
      mqttClient.publish(TOPIC_PONG, pongBuf);
    }
    return;
  }

  char jsonBuffer[384];
  unsigned int copyLen = (length < sizeof(jsonBuffer) - 1) ? length : (sizeof(jsonBuffer) - 1);
  memcpy(jsonBuffer, payload, copyLen);
  jsonBuffer[copyLen] = '\0';

  StaticJsonDocument<384> doc;
  DeserializationError err = deserializeJson(doc, jsonBuffer);
  if (err) {
    Serial.print(F("[MQTT] Error JSON: "));
    Serial.println(err.c_str());
    return;
  }

  if (doc.containsKey("cmd")) {
    String cmd = doc["cmd"].as<String>();
    if (cmd == "conectar_home") {
      conectarYMandarAHome();
      return;
    }
    if (cmd == "liberar") {
      liberarServos();
      return;
    }
    if (cmd == "solicitar_pwm") {
      publicarTelemetriaPWM(brazoArmado ? "Conectado (PWM Activo)" : "En espera (Servos Libres)");
      publicarMetricasDeSalud();
      return;
    }
    if (cmd == "calibrar_home" && doc.containsKey("home_angles")) {
      JsonArray arr = doc["home_angles"].as<JsonArray>();
      for (int i = 0; i < NUM_SERVOS && i < arr.size(); i++) {
        servoHomeAngles[i] = constrain(arr[i].as<int>(), 0, 180);
      }
      Serial.printf("[CALIBRACIÓN] Nuevos ángulos HOME fijados: {%d, %d, %d, %d, %d}\n",
                    servoHomeAngles[0], servoHomeAngles[1], servoHomeAngles[2], servoHomeAngles[3], servoHomeAngles[4]);
      publicarTelemetriaPWM("Calibración sincronizada con Gemelo 3D");
      return;
    }
  }

  if (!brazoArmado) {
    Serial.println(F("[AVISO] Comando ignorado: Presiona primero 'CONECTAR Y MANDAR A HOME'"));
    publicarTelemetriaPWM("Bloqueado: Presiona 'Conectar y Mandar a HOME'");
    return;
  }

  if (doc.containsKey("ticks")) {
    JsonArray tArr = doc["ticks"].as<JsonArray>();
    for (int i = 0; i < NUM_SERVOS && i < tArr.size(); i++) {
      int tk = tArr[i].as<int>();
      if (i == 1) tk = constrain(tk, 115, 580);
      else tk = constrain(tk, 60, 620);
      targetTicks[i] = tk;
    }
  } else {
    const char* keys[5] = {"s1", "s2", "s3", "s4", "s5"};
    for (int i = 0; i < NUM_SERVOS; i++) {
      if (doc.containsKey(keys[i])) {
        int ang = doc[keys[i]].as<int>();
        targetTicks[i] = constrain(angleToTicks(i, ang), servoMinTicks[i], servoMaxTicks[i]);
      }
    }
  }

  isMoving = true;
  digitalWrite(LED_PIN_VERDE, LOW);
  digitalWrite(LED_PIN_AZUL, HIGH);
  publicarTelemetriaPWM("Moviendo...");
}

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
void onEspNowDataRecv(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len) {
#else
void onEspNowDataRecv(const uint8_t *mac, const uint8_t *incomingData, int len) {
#endif
  memcpy(&myData, incomingData, sizeof(myData));
  String cmd = String(myData.msg);
  procesarComandoTexto(cmd);
}

// ======================================================================================
// 7. GESTIÓN DE CONECTIVIDAD WI-FI, MQTT Y SERVICIOS DE RED
// ======================================================================================

void setupWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  Serial.println(F("\n[WiFi] Escaneando el espectro Wi-Fi..."));
  int n = WiFi.scanNetworks();
  Serial.print(F("[WiFi] Redes detectadas en el aire: "));
  Serial.println(n);

  String selectedSSID = "";
  String selectedPass = "";

  // Prioridad 1: Si el Hotspot de la laptop está encendido en el aire, conectar a él primero
  for (int i = 0; i < n; i++) {
    String found = WiFi.SSID(i);
    if (found == WIFI_HOTSPOT_SSID) {
      selectedSSID = WIFI_HOTSPOT_SSID;
      selectedPass = WIFI_HOTSPOT_PASS;
      Serial.println(F("[WiFi] Detectado Hotspot de Laptop (Prioridad 1)"));
      break;
    } else if (found == WIFI_BACKUP_SSID) {
      selectedSSID = WIFI_BACKUP_SSID;
      selectedPass = WIFI_BACKUP_PASS;
      Serial.println(F("[WiFi] Detectado Hotspot de Respaldo"));
      break;
    }
  }

  // Prioridad 2: Si el Hotspot de la laptop está apagado, conectar al módem de casa
  if (selectedSSID == "") {
    for (int i = 0; i < n; i++) {
      if (WiFi.SSID(i) == WIFI_HOME_SSID) {
        selectedSSID = WIFI_HOME_SSID;
        selectedPass = WIFI_HOME_PASS;
        Serial.println(F("[WiFi] Detectada Red Principal de Casa"));
        break;
      }
    }
  }

  // Conectar a la red seleccionada
  if (selectedSSID != "") {
    Serial.print(F("[WiFi] Conectando a: "));
    Serial.println(selectedSSID);
    WiFi.begin(selectedSSID.c_str(), selectedPass.c_str());

    unsigned long startAttempt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 7000) {
      delay(250);
      Serial.print(F("."));
    }
  } else {
    // Si el escaneo falló, probar conexión directa secuencial
    Serial.println(F("[WiFi] Escaneo no devolvió SSIDs. Intentando Hotspot de Laptop..."));
    WiFi.begin(WIFI_HOTSPOT_SSID, WIFI_HOTSPOT_PASS);
    unsigned long startAttempt = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 4000) {
      delay(200);
      Serial.print(F("."));
    }
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println(F("\n[WiFi] Intentando red principal de casa..."));
      WiFi.begin(WIFI_HOME_SSID, WIFI_HOME_PASS);
      startAttempt = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 5000) {
        delay(200);
        Serial.print(F("."));
      }
    }
  }

  if (WiFi.status() == WL_CONNECTED) {
    reconexionesWiFi++;
    String connectedSSID = WiFi.SSID();
    Serial.print(F("\n[WiFi] ¡Conectado exitosamente a "));
    Serial.print(connectedSSID);
    Serial.print(F("! | IP asignada: "));
    Serial.println(WiFi.localIP());
    Serial.print(F("[WiFi] Señal RSSI: "));
    Serial.print(WiFi.RSSI());
    Serial.println(F(" dBm"));

    // Configurar dinámicamente el Broker MQTT:
    if (connectedSSID != WIFI_HOME_SSID) {
      // En modo Hotspot, el broker es la laptop (Gateway automático)
      IPAddress gw = WiFi.gatewayIP();
      snprintf(activeMqttServer, sizeof(activeMqttServer), "%d.%d.%d.%d", gw[0], gw[1], gw[2], gw[3]);
      Serial.print(F("[MQTT] Modo Hotspot/Offline activo. Broker en Gateway: "));
      Serial.println(activeMqttServer);
    } else {
      strncpy(activeMqttServer, WIFI_HOME_BROKER_IP, sizeof(activeMqttServer) - 1);
      Serial.print(F("[MQTT] Modo LAN Normal activo. Broker en: "));
      Serial.println(activeMqttServer);
    }
    mqttClient.setServer(activeMqttServer, MQTT_PORT);
  } else {
    Serial.println(F("\n[WiFi] Advertencia: No se detectaron redes. (Modo contingencia ESP-NOW activo)"));
  }
}

void reconnectMQTT() {
  if (WiFi.status() != WL_CONNECTED) return;
  static unsigned long lastReconnectAttempt = 0;
  if (millis() - lastReconnectAttempt < 4000) return;
  lastReconnectAttempt = millis();

  if (!mqttClient.connected()) {
    String clientId = "ESP32_Brazo5DOF_" + String(random(0xffff), HEX);
    // CONEXIÓN AUTENTICADA CON LWT (Last Will and Testament):
    // Si el ESP32 pierde la energía o se desconecta abruptamente, el broker publica inmediatamente "offline"
    if (mqttClient.connect(clientId.c_str(), MQTT_USER, MQTT_PASS, TOPIC_LWT, 1, true, "offline")) {
      reconexionesMQTT++;
      Serial.println(F("[MQTT] Autenticación exitosa en broker Mosquitto"));
      // Publicar estado LWT en línea
      mqttClient.publish(TOPIC_LWT, "online", true);
      mqttClient.subscribe(TOPIC_COMANDO);
      mqttClient.subscribe(TOPIC_PING);
      publicarTelemetriaPWM(brazoArmado ? "Conectado en HOME" : "En espera (Servos Libres)");
      publicarMetricasDeSalud();
    } else {
      Serial.print(F("[MQTT] Error al autenticar. Código rc="));
      Serial.println(mqttClient.state());
    }
  }
}

// ======================================================================================
// 8. SETUP Y LOOP PRINCIPAL
// ======================================================================================

void setup() {
  Serial.begin(115200);
  Serial.println(F("\n=== CONTROLADOR INDUSTRIAL BRAZO 5-DOF (CIBERSEGURIDAD + OTA + TELEMETRÍA) ==="));

  pinMode(LED_PIN_ROJO, OUTPUT);
  pinMode(LED_PIN_VERDE, OUTPUT);
  pinMode(LED_PIN_AZUL, OUTPUT);
  pinMode(LED_PIN_OTROS, OUTPUT);

  Wire.begin();
  pca.begin();
  pca.setOscillatorFrequency(27000000);
  pca.setPWMFreq(SERVO_FREQ_HZ);

  // Arranque seguro desarmado (PWM = 0)
  for (int i = 0; i < NUM_SERVOS; i++) {
    pca.setPWM(i, 0, 0);
    currentTicks[i] = servoHomeTicks[i];
    targetTicks[i]  = servoHomeTicks[i];
  }
  brazoArmado = false;
  digitalWrite(LED_PIN_ROJO, HIGH);

  setupWiFi();

  // 1. Iniciar mDNS (Descubrimiento por nombre de host local)
  if (MDNS.begin("brazo-iot")) {
    Serial.println(F("[mDNS] Respondedor activo en http://brazo-iot.local"));
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("mqtt", "tcp", 1883);
  }

  // 2. Iniciar OTA (Actualización de Firmware remota por Wi-Fi sin cables)
  ArduinoOTA.setHostname("brazo-iot-5dof");
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart([]() {
    Serial.println(F("[OTA] Iniciando actualización inalámbrica de firmware..."));
    digitalWrite(LED_PIN_ROJO, HIGH);
  });
  ArduinoOTA.onEnd([]() {
    Serial.println(F("\n[OTA] Actualización completada con éxito. Reiniciando..."));
  });
  ArduinoOTA.begin();
  Serial.println(F("[OTA] Servicio activo (Host: brazo-iot-5dof)"));

  // 3. Configurar cliente MQTT
  mqttClient.setServer(activeMqttServer, MQTT_PORT);
  mqttClient.setBufferSize(512);
  mqttClient.setCallback(mqttCallback);

  // 4. Iniciar enlace ESP-NOW
  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onEspNowDataRecv);
    Serial.println(F("[ESP-NOW] Enlace de contingencia directo activo"));
  }

  Serial.println(F("--- SISTEMA LISTO Y PROTEGIDO ---"));
}

void loop() {
  // Manejo de actualizaciones OTA por Wi-Fi
  ArduinoOTA.handle();

  if (WiFi.status() == WL_CONNECTED) {
    if (!mqttClient.connected()) {
      reconnectMQTT();
    } else {
      mqttClient.loop();

      if (millis() - lastTelemetryTime >= TELEMETRY_INTERVAL_MS) {
        lastTelemetryTime = millis();
        publicarTelemetriaPWM(brazoArmado ? (isMoving ? "Moviendo..." : "Conectado (PWM Activo)") : "En espera (Servos Libres)");
      }

      if (millis() - lastMetricsTime >= METRICS_INTERVAL_MS) {
        lastMetricsTime = millis();
        publicarMetricasDeSalud();
      }
    }
  }

  if (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n');
    procesarComandoTexto(cmd);
  }

  updateSmoothMotion();
}
