/*
 * ======================================================================================
 * PROYECTO: MANDO MAESTRO CON POTENCIÓMETROS (ESP32 MAESTRO)
 * HARDWARE: ESP32 + 5x Potenciómetros + 1x Botón Modo Manual + 2x LEDs de Estado
 * ======================================================================================
 * FUNCIONALIDADES:
 * 1. "Pose Sync Interlock": El modo manual NO se activa hasta que coloques el control
 *    físico alineado con la postura HOME del brazo robótico (evita latigazos de arranque).
 * 2. Filtro EMA (Media Móvil Exponencial) + Deadband: Elimina ruido eléctrico del ADC
 *    y evita que los servos zumben o vibren en reposo.
 * 3. Transmisión Híbrida:
 *    - Transmite por Wi-Fi / MQTT hacia Node-RED (para actualizar el Gemelo 3D).
 *    - Transmite por ESP-NOW directo al ESP32 del brazo (contingencia sin router).
 *    - Envía por Serial USB a la PC.
 */

#include <WiFi.h>
#include <esp_now.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ======================================================================================
// 1. ASIGNACIÓN DE PINES (SOLO CANALES ADC1 COMPATIBLES CON WI-FI)
// ======================================================================================
#define POT_BASE          34    // Potenciómetro 1: Base (s1)
#define POT_HOMBRO        35    // Potenciómetro 2: Hombro (s2)
#define POT_CODO          32    // Potenciómetro 3: Codo (s3)
#define POT_MUNIECA       33    // Potenciómetro 4: Muñeca (s4)
#define POT_PINZA         36    // Potenciómetro 5: Pinza (s5)

#define PIN_BTN_MANUAL    18    // Botón pulsador con INPUT_PULLUP (Activar Modo Manual)
#define LED_SYNC_VERDE    19    // LED Verde: Mando Sincronizado / Modo Manual Activo
#define LED_WARN_AMARILLO 23    // LED Amarillo: Parpadea pidiendo alinear mando a HOME

// ======================================================================================
// 2. CONFIGURACIÓN REDES WIFI AUTORIZADAS, MQTT Y ESP-NOW
// ======================================================================================
#define WIFI_HOME_SSID       "TU_RED_CASA_SSID"
#define WIFI_HOME_PASS       "TU_RED_CASA_PASSWORD"
#define WIFI_HOME_BROKER_IP  "192.168.X.X"

#define WIFI_HOTSPOT_SSID    "TU_HOTSPOT_LAPTOP_SSID"
#define WIFI_HOTSPOT_PASS    "TU_HOTSPOT_LAPTOP_PASSWORD"

#define WIFI_BACKUP_SSID     "TU_HOTSPOT_RESPALDO_SSID"
#define WIFI_BACKUP_PASS     "TU_HOTSPOT_RESPALDO_PASSWORD"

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

const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "mando_maestro";
const char* MQTT_PASS     = "CAMBIA_ESTA_CLAVE_MQTT";
const char* TOPIC_COMANDO = "brazo/comando";
char activeMqttServer[64] = WIFI_HOME_BROKER_IP;

// Dirección MAC real del ESP32 Receptor (Brazo Robótico: 08:D1:F9:E2:AA:1C)
uint8_t macReceptor[] = { 0x08, 0xD1, 0xF9, 0xE2, 0xAA, 0x1C };

// ======================================================================================
// 3. CALIBRACIÓN DE POSTURA HOME EN POTENCIÓMETROS (OBTENIDOS CON EL CALIBRADOR)
// ======================================================================================
// Copia aquí los valores que te arroje el sketch 'calibrador_mando.ino':
int potHomeValues[5] = { 2048, 2048, 2048, 2048, 2048 };

// Rango de tolerancia de alineación ADC para desbloquear el modo manual (±150 de 4095)
const int TOLERANCIA_HOME = 150;

// Pines agrupados
const int potPins[5] = { POT_BASE, POT_HOMBRO, POT_CODO, POT_MUNIECA, POT_PINZA };

// ======================================================================================
// 4. VARIABLES DE ESTADO Y FILTRADO
// ======================================================================================
WiFiClient espClient;
PubSubClient mqttClient(espClient);

// Estructura de envío ESP-NOW
typedef struct struct_message {
  char msg[32];
} struct_message;

struct_message myData;
esp_now_peer_info_t peerInfo;

// Estados del sistema
enum EstadoMando {
  REPOSO,
  ESPERANDO_ALINEACION,
  MANUAL_ACTIVO
};

EstadoMando estadoActual = REPOSO;

// Filtro EMA de lectura analógica (suavizado rápido sin retraso)
float emaValues[5] = { 2048, 2048, 2048, 2048, 2048 };
const float EMA_ALPHA = 0.65; // Ponderación de nueva muestra

// Últimos ángulos transmitidos (para aplicar deadband y no saturar)
int lastSentAngles[5] = { 90, 90, 90, 90, 90 };
unsigned long lastSendTime = 0;
const unsigned long SEND_INTERVAL_MS = 25; // 40 Hz de tasa de refresco

// ======================================================================================
// 5. FUNCIONES DE TRANSMISIÓN (DUAL: MQTT + ESP-NOW + SERIAL)
// ======================================================================================

void enviarAnguloIndividual(int servoIdx, int angulo) {
  // 1. Envío por ESP-NOW (Formato: "0,90")
  snprintf(myData.msg, sizeof(myData.msg), "%d,%d", servoIdx, angulo);
  esp_now_send(macReceptor, (uint8_t *)&myData, sizeof(myData));

  // 2. Envío por Serial
  Serial.printf("[MANDO] S%d -> %d°\n", servoIdx, angulo);
}

void enviarPosturaCompletaMQTT(int s1, int s2, int s3, int s4, int s5) {
  if (mqttClient.connected()) {
    char jsonBuffer[128];
    snprintf(jsonBuffer, sizeof(jsonBuffer),
             "{\"s1\":%d,\"s2\":%d,\"s3\":%d,\"s4\":%d,\"s5\":%d}",
             s1, s2, s3, s4, s5);
    mqttClient.publish(TOPIC_COMANDO, jsonBuffer);
  }
}

// ======================================================================================
// 6. SETUP
// ======================================================================================

void setup() {
  Serial.begin(115200);
  Serial.println(F("\n=== INICIANDO MANDO MAESTRO DE POTENCIÓMETROS ==="));

  // Configuración de botón y LEDs
  pinMode(PIN_BTN_MANUAL, INPUT_PULLUP);
  pinMode(LED_SYNC_VERDE, OUTPUT);
  pinMode(LED_WARN_AMARILLO, OUTPUT);

  digitalWrite(LED_SYNC_VERDE, LOW);
  digitalWrite(LED_WARN_AMARILLO, LOW);

  // Configurar resolución de 12 bits (0 a 4095) en ADC1
  analogSetAttenuation(ADC_11db);

  // Iniciar Wi-Fi en modo STA con auto-escaneo multi-red
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  Serial.println(F("\n[WiFi] Escaneando redes autorizadas para el Mando Maestro..."));
  for (int i = 0; i < NUM_NETWORKS; i++) {
    Serial.print(F("[WiFi] Probando conexión a: "));
    Serial.println(KNOWN_NETWORKS[i].ssid);
    WiFi.begin(KNOWN_NETWORKS[i].ssid, KNOWN_NETWORKS[i].password);

    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 4500) {
      delay(250);
      Serial.print(F("."));
    }

    if (WiFi.status() == WL_CONNECTED) {
      String connectedSSID = WiFi.SSID();
      Serial.print(F("\n[WiFi] ¡Mando Conectado a "));
      Serial.print(connectedSSID);
      Serial.print(F("! IP: "));
      Serial.println(WiFi.localIP());

      if (connectedSSID != WIFI_HOME_SSID) {
        IPAddress gw = WiFi.gatewayIP();
        snprintf(activeMqttServer, sizeof(activeMqttServer), "%d.%d.%d.%d", gw[0], gw[1], gw[2], gw[3]);
      } else {
        strncpy(activeMqttServer, KNOWN_NETWORKS[0].defaultBroker, sizeof(activeMqttServer) - 1);
      }
      break;
    }
    Serial.println(F(" (no disponible)"));
  }

  // Iniciar MQTT si hay Wi-Fi autenticado
  if (WiFi.status() == WL_CONNECTED) {
    mqttClient.setServer(activeMqttServer, MQTT_PORT);
    String cId = "ESP32_Mando_" + String(random(0xffff), HEX);
    mqttClient.connect(cId.c_str(), MQTT_USER, MQTT_PASS);
  }

  // Iniciar ESP-NOW
  if (esp_now_init() == ESP_OK) {
    memcpy(peerInfo.peer_addr, macReceptor, 6);
    peerInfo.channel = 0;
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
    Serial.println(F("[ESP-NOW] Transmisor listo (Broadcast)"));
  }

  // Inicializar lecturas EMA
  for (int i = 0; i < 5; i++) {
    emaValues[i] = analogRead(potPins[i]);
  }

  Serial.println(F("[SISTEMA] Pulsa el botón en GPIO 18 para entrar en Modo Manual."));
}

// ======================================================================================
// 7. LOOP PRINCIPAL
// ======================================================================================

void loop() {
  if (WiFi.status() == WL_CONNECTED && mqttClient.connected()) {
    mqttClient.loop();
  }

  // 1. Lectura del botón con antirrebote (Toggle Modo Manual)
  static bool lastBtnState = HIGH;
  bool btnState = digitalRead(PIN_BTN_MANUAL);
  if (lastBtnState == HIGH && btnState == LOW) {
    delay(40); // Antirrebote simple
    if (estadoActual == MANUAL_ACTIVO) {
      estadoActual = REPOSO;
      digitalWrite(LED_SYNC_VERDE, LOW);
      digitalWrite(LED_WARN_AMARILLO, LOW);
      Serial.println(F("[MODO] Desactivado -> Regresando a REPOSO"));
      // Enviar comando HOME al brazo
      snprintf(myData.msg, sizeof(myData.msg), "home");
      esp_now_send(macReceptor, (uint8_t *)&myData, sizeof(myData));
    } else {
      estadoActual = ESPERANDO_ALINEACION;
      Serial.println(F("[MODO] Solicitud de Modo Manual -> ALINEA EL MANDO A LA POSTURA HOME"));
    }
  }
  lastBtnState = btnState;

  // 2. Filtrado analógico continuo de los 5 potenciómetros
  for (int i = 0; i < 5; i++) {
    int raw = analogRead(potPins[i]);
    emaValues[i] = (EMA_ALPHA * raw) + ((1.0 - EMA_ALPHA) * emaValues[i]);
  }

  // 3. Máquina de Estados de Sincronización
  if (estadoActual == ESPERANDO_ALINEACION) {
    // Parpadeo de LED Amarillo (pidiendo alinear a HOME)
    digitalWrite(LED_WARN_AMARILLO, (millis() / 250) % 2);

    // Verificar si todos los potenciómetros coinciden con potHomeValues
    bool alineado = true;
    for (int i = 0; i < 5; i++) {
      if (abs((int)emaValues[i] - potHomeValues[i]) > TOLERANCIA_HOME) {
        alineado = false;
        break;
      }
    }

    if (alineado) {
      estadoActual = MANUAL_ACTIVO;
      digitalWrite(LED_WARN_AMARILLO, LOW);
      digitalWrite(LED_SYNC_VERDE, HIGH); // Verde fijo = sincronizado
      Serial.println(F("[¡SINCRONIZADO!] Control manual habilitado."));
    }
  }

  // 4. Operación en Modo Manual Activo
  if (estadoActual == MANUAL_ACTIVO) {
    unsigned long now = millis();
    if (now - lastSendTime >= SEND_INTERVAL_MS) {
      lastSendTime = now;

      int currentAngles[5];
      bool hayCambio = false;

      for (int i = 0; i < 5; i++) {
        // Mapear lectura analógica (0 a 4095) a grados del servo (10° a 170°)
        int angulo = map((int)emaValues[i], 0, 4095, 10, 170);
        angulo = constrain(angulo, 10, 170);
        currentAngles[i] = angulo;

        // Banda muerta de 2 grados para evitar saturar y eliminar zumbidos
        if (abs(angulo - lastSentAngles[i]) >= 2) {
          hayCambio = true;
          enviarAnguloIndividual(i, angulo);
          lastSentAngles[i] = angulo;
        }
      }

      // Si hubo cambios y hay conexión MQTT, enviar la postura completa para el Gemelo 3D
      if (hayCambio) {
        enviarPosturaCompletaMQTT(currentAngles[0], currentAngles[1],
                                 currentAngles[2], currentAngles[3],
                                 currentAngles[4]);
      }
    }
  }
}
