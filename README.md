# Gemelo Digital (Digital Twin) — Brazo Robótico de 5 Grados de Libertad (5-DOF)

Arquitectura completa de **Gemelo Digital IoT** para el control, simulación 3D interactiva en tiempo real, grabación de rutinas y mantenimiento predictivo (odometría angular) de un brazo robótico de 5 grados de libertad (5 servomotores **MG996R** controlados mediante driver **PCA9685** I2C de 12 bits y **ESP32**), con operación 100% local/offline y soporte responsivo para dispositivos móviles.

---

## 1. Arquitectura del Sistema

```text
[ Navegador Web (PC / Móvil) ]
       │  HTTP / WebSocket (puerto 1880) — Three.js servido localmente (100% Offline)
       ▼
[ Docker: Node-RED (nodered_brazo) ] ◄──► Persistencia de rutinas JSON y telemetría CSV
       │  MQTT autenticado (puerto 1883)
       ▼
[ Docker: Eclipse Mosquitto (broker_mqtt_brazo) ]
       │  Wi-Fi (Hotspot local o LAN) — Tópicos: brazo/comando, brazo/estado, brazo/lwt
       ▼
[ ESP32 Brazo (brazo_iot.ino) ] ──► I2C (PCA9685 50 Hz) ──► 5x Servomotores MG996R
       ▲
       └──► (Opcional / Contingencia) [ ESP32 Mando Maestro (mando_maestro.ino) ]
            Teleoperación física por potenciómetros vía MQTT o ESP-NOW P2P (< 3 ms)
```

---

## 2. Características Principales Implementadas

- **Gemelo Digital 3D en Tiempo Real (Three.js):** Cinemática directa en el navegador con sincronización bidireccional, cálculo de coordenadas TCP $(X, Y, Z)$, control táctil (órbita 360° con 1 dedo y zoom con 2 dedos) y diseño responsivo para móvil y escritorio.
- **Operación 100% Offline:** La librería `three.min.js` se sirve directamente desde Node-RED (`/three.min.js`), eliminando la dependencia de internet durante demostraciones.
- **Conexión Wi-Fi Dual Inteligente + OTA:** El firmware del brazo escanea redes al arrancar, priorizando el Hotspot local de la laptop y usando la red doméstica como respaldo; soporta actualizaciones inalámbricas (**ArduinoOTA**) y **Last Will and Testament (LWT)** en `brazo/lwt`.
- **Seguridad MQTT:** Broker Mosquitto configurado con autenticación por usuario y contraseña (`allow_anonymous false`). Ver [`mosquitto/config/passwd.example`](mosquitto/config/passwd.example) para generar las credenciales locales.
- **Mantenimiento Predictivo (Odómetro):** Seguimiento del recorrido angular acumulado por articulación para estimación de fatiga y vida útil nominal (15,000 ciclos).
- **Rutinas Automatizadas:** Grabación, sincronización y reproducción rápida de secuencias de movimiento en formato JSON.

---

## 3. Estructura del Proyecto

```text
proyecto-iot/
├── docker-compose.yml                              # Orquestación Docker (Mosquitto + Node-RED)
├── flows.json                                      # Flujos de Node-RED, Dashboard y Gemelo Digital 3D
├── three.min.js                                    # Motor Three.js servido localmente para modo offline
├── mosquitto/
│   └── config/
│       ├── mosquitto.conf                          # Configuración del broker MQTT (puerto 1883)
│       └── passwd.example                          # Plantilla e instrucciones para generar credenciales MQTT
├── firmware_esp32/
│   ├── brazo_iot/
│   │   └── brazo_iot.ino                           # Firmware principal del brazo (MQTT + OTA + PCA9685 + LWT)
│   ├── mando_maestro/
│   │   └── mando_maestro.ino                       # Firmware opcional de mando físico (Sync Interlock + EMA + ESP-NOW)
│   └── calibrador_mando/
│       └── calibrador_mando.ino                    # Utilidad de lectura ADC para calibrar postura HOME del mando
├── rutinas_json/
│   └── rutina_ejemplo_5dof.json                    # Rutina de ejemplo en formato JSON
├── demo.json                                       # Secuencia de demostración grabada
├── ejemplo.json                                    # Secuencia adicional de prueba
├── historico_telemetria_brazo_5dof_1794198010087.csv # Registro exportado de telemetría
├── GUIA_EXPOSICION_PROYECTO.md                     # Guía técnica y guion de exposición del proyecto
└── README.md                                       # Documentación principal
```

---

## 4. Calibración Real de Servos en el Brazo (`brazo_iot.ino`)

Calibración de pulsos del driver **PCA9685** a 50 Hz integrada en el firmware:
- **Límites Mínimos (`servoMinTicks`):** `{ 150, 80, 150, 150, 150 }`
- **Límites Máximos (`servoMaxTicks`):** `{ 500, 500, 500, 500, 500 }`
- **Posición HOME Calibrada (`servoHomeTicks`):** `{ 382, 94, 264, 402, 239 }`
- **LEDs de Estado:** GPIO 25 (Rojo), GPIO 26 (Verde), GPIO 27 (Azul), GPIO 14 (Auxiliar).

---

## 5. Encendido de la Infraestructura Docker

```powershell
# Iniciar servicios (Mosquitto :1883 y Node-RED :1880)
docker compose up -d

# Dashboard Web del Gemelo Digital 3D
http://localhost:1880/ui

# Editor de Flujos Node-RED
http://localhost:1880/

# Detener contenedores y liberar puertos al terminar
docker compose stop
```
