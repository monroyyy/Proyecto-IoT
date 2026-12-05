<div align="center">

# 🦾 Gemelo Digital IoT — Brazo Robótico de 5 Grados de Libertad (5-DOF)

**Plataforma Edge Computing 100% local de Gemelo Digital para control, simulación 3D interactiva en tiempo real, automatización de rutinas *pick-and-place* y mantenimiento predictivo (odometría angular) de un brazo robótico de 5 grados de libertad.**

[![ESP32](https://img.shields.io/badge/ESP32-Dual%20Wi--Fi%20%2B%20OTA-E7352C?style=for-the-badge&logo=espressif&logoColor=white)](firmware_esp32/brazo_iot/brazo_iot.ino)
[![MQTT](https://img.shields.io/badge/Eclipse%20Mosquitto-MQTT%20Auth-3C5280?style=for-the-badge&logo=eclipsemosquitto&logoColor=white)](mosquitto/config/mosquitto.conf)
[![Node-RED](https://img.shields.io/badge/Node--RED-Dashboard%20%26%20Flows-8F0000?style=for-the-badge&logo=nodered&logoColor=white)](flows.json)
[![Three.js](https://img.shields.io/badge/Three.js-Offline%203D%20Twin-000000?style=for-the-badge&logo=threedotjs&logoColor=white)](three.min.js)
[![Docker](https://img.shields.io/badge/Docker-Compose-2496ED?style=for-the-badge&logo=docker&logoColor=white)](docker-compose.yml)
[![CI](https://img.shields.io/github/actions/workflow/status/monroyyy/Proyecto-IoT/ci.yml?branch=master&style=for-the-badge&label=CI%20Validation)](.github/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg?style=for-the-badge)](LICENSE)

[🎥 Video Demo](#-demostración-en-video) • [🏗️ Arquitectura](#-arquitectura-y-flujo-del-sistema) • [📸 Capturas](#-capturas-del-sistema) • [🔐 Seguridad](#-ciberseguridad-y-resiliencia) • [🚀 Instalación](#-instalación-y-ejecución)

</div>

---

## 📌 Descripción del Proyecto

Este proyecto resuelve la teleoperación, supervisión y validación previa de trayectorias de un **brazo robótico físico 5-DOF** (5 servomotores **MG996R** con driver I2C **PCA9685** de 12 bits a 50 Hz y microcontrolador **ESP32**), mediante una **arquitectura Edge Computing 100% local** sin dependencia de la nube.

Características principales:
- **Gemelo Digital 3D en Tiempo Real (`Three.js`):** Cinemática directa en el navegador con sincronización bidireccional vía WebSocket, cálculo de coordenadas TCP $(X, Y, Z)$ en centímetros, gestos táctiles (órbita 360° con 1 dedo y zoom con 2 dedos) y diseño responsivo para escritorio y móvil (`390×844`).
- **Operación 100% Offline:** El motor `three.min.js` se sirve directamente desde Node-RED (`/three.min.js`), permitiendo operar sin acceso a internet.
- **Conexión Wi-Fi Dual Inteligente + OTA:** El ESP32 escanea redes al iniciar, priorizando el Hotspot local del equipo anfitrión y usando la red LAN como respaldo, con soporte para actualizaciones inalámbricas (**ArduinoOTA**) y detección de caídas (**LWT** en `brazo/lwt`).
- **Mantenimiento Predictivo (Odómetro Angular):** Registro del recorrido acumulado en grados por articulación para estimación de fatiga y vida útil nominal (15,000 ciclos).
- **Rutinas Automatizadas y Teleoperación Física:** Grabación y reproducción de secuencias JSON (*pick-and-place*) desde el Dashboard, además de firmware opcional para un **ESP32 Mando Maestro** con potenciómetros, filtro EMA, *Pose Sync Interlock* y enlace directo **ESP-NOW** (< 3 ms).

> **Autoría:** Desarrollado por **Jorge Monroy Peña** — Ingeniería en Computación (**Universidad Autónoma del Estado de México — Centro Universitario UAEM Atlacomulco**).

---

## 🎥 Demostración en Video

▶️ **[Ver demostración física en YouTube Shorts — Proyecto Gemelo Digital](https://www.youtube.com/shorts/rF8mXb_CjXI)**

En la demostración se observa al brazo robótico físico ejecutando una rutina secuencial de *pick-and-place* (tomando cubos y depositándolos en la estación de destino) mientras el Gemelo Digital 3D en pantalla replica cada articulación y apertura de pinza de forma sincronizada en tiempo real.

---

## 📸 Capturas del Sistema

### 1. Dashboard del Gemelo Digital 3D y Articulación en Vivo
| Vista Principal — Postura Home (`1440×900`) | Brazo Articulado y TCP Actualizado (`1440×900`) |
| :---: | :---: |
| ![Dashboard Gemelo Digital 3D](docs/assets/01_dashboard_gemelo_digital_3d.png) | ![Brazo en Movimiento](docs/assets/02_dashboard_brazo_en_movimiento.png) |

### 2. Diseño Responsivo Móvil y Arquitectura de Flujos
| Vista Móvil Responsiva (`390×844`) | Editor de Flujos Node-RED (`http://localhost:1880/`) |
| :---: | :---: |
| <img src="docs/assets/03_dashboard_vista_movil.png" alt="Dashboard Vista Móvil" width="240"/> | ![Editor de Flujos Node-RED](docs/assets/04_nodered_editor_flujos.png) |

---

## 🏗️ Arquitectura y Flujo del Sistema

```mermaid
flowchart TB
    subgraph UI["🖥️ Capa de Visualización y Control (100% Offline)"]
        WEB["Navegador Web (PC / Móvil 390×844)<br/>Gemelo Digital 3D (Three.js) + Sliders + Odómetro"]
    end

    subgraph DOCKER["🐳 Infraestructura Edge Local (Docker · iot_brazo_net)"]
        NR["Node-RED (:1880)<br/>Orquestador de Flujos, Servidor /three.min.js<br/>y Persistencia JSON / CSV"]
        MQTT["Eclipse Mosquitto (:1883)<br/>Broker MQTT Autenticado (PBKDF2-SHA512)"]
    end

    subgraph HW["🦾 Hardware Físico (Brazo Robótico 5-DOF)"]
        ESP["ESP32 Brazo (brazo_iot.ino)<br/>Wi-Fi Dual + ArduinoOTA + LWT"]
        PCA["Driver PCA9685 (I2C · 50 Hz · 12-bit)"]
        SERVOS["5× Servomotores MG996R<br/>(Base, Hombro, Codo, Muñeca, Pinza)"]
    end

    subgraph CTRL["🎮 Teleoperación Física (Opcional / Contingencia)"]
        MANDO["ESP32 Mando Maestro (mando_maestro.ino)<br/>5× Potenciómetros + Filtro EMA + Pose Sync Interlock"]
    end

    WEB <-->|"HTTP / WebSocket (:1880)"| NR
    NR -->|"Publish: brazo/comando"| MQTT
    MQTT -->|"Subscribe: brazo/estado · brazo/lwt · brazo/metricas"| NR

    MQTT <-->|"Wi-Fi (LAN o Hotspot local)"| ESP
    ESP -->|"Bus I2C (0x40)"| PCA
    PCA -->|"PWM Calibrado"| SERVOS

    MANDO -->|"Vía Normal: Wi-Fi MQTT (brazo/comando)"| MQTT
    MANDO -.->|"Contingencia Offline: ESP-NOW P2P (latencia menor a 3 ms)"| ESP
```

---

## 🔐 Ciberseguridad y Resiliencia

- **Cero acceso anónimo en MQTT:** Broker Mosquitto configurado con `allow_anonymous false` y contraseñas cifradas (PBKDF2-SHA512) mediante `mosquitto_passwd`.
- **Plantilla de credenciales segura:** Las contraseñas reales nunca se almacenan en el repositorio; se utiliza [`mosquitto/config/passwd.example`](mosquitto/config/passwd.example) y `#define` de plantilla en los archivos `.ino`.
- **Segmentación en Docker:** Los servicios corren aislados en la red interna `iot_brazo_net`.
- **Actualizaciones OTA protegidas:** El servicio `ArduinoOTA` exige contraseña antes de aceptar firmware inalámbrico.
- **Last Will and Testament (LWT):** El tópico `brazo/lwt` notifica inmediatamente al Dashboard si el ESP32 pierde alimentación o conexión.

---

## ⚙️ Calibración de Servomotores (`brazo_iot.ino`)

Valores calibrados para los pulsos del driver **PCA9685** a 50 Hz:
- **Límites Mínimos (`servoMinTicks`):** `{ 110, 115, 65, 110, 110 }`
- **Límites Máximos (`servoMaxTicks`):** `{ 540, 580, 600, 540, 540 }`
- **Posición HOME (`servoHomeTicks`):** `{ 382, 120, 264, 402, 239 }`
- **LEDs de Estado:** GPIO 25 (Rojo), GPIO 26 (Verde), GPIO 27 (Azul), GPIO 14 (Auxiliar).

---

## 📁 Estructura del Repositorio

```text
Proyecto-IoT/
├── .github/workflows/ci.yml                # Validación automática de JSON, Docker Compose y secretos
├── .gitattributes                          # Normalización de saltos de línea (LF/CRLF)
├── .gitignore                              # Exclusión de credenciales reales, node_modules y logs
├── LICENSE                                 # Licencia MIT
├── README.md                               # Documentación principal
├── docker-compose.yml                      # Orquestación Docker (Mosquitto + Node-RED)
├── flows.json                              # Flujos de Node-RED, Dashboard y Gemelo Digital 3D
├── three.min.js                            # Motor Three.js servido localmente para modo offline
├── mosquitto/
│   └── config/
│       ├── mosquitto.conf                  # Configuración del broker MQTT (puerto 1883)
│       └── passwd.example                  # Plantilla e instrucciones para generar passwd local
├── firmware_esp32/
│   ├── brazo_iot/
│   │   └── brazo_iot.ino                   # Firmware principal del brazo (MQTT + OTA + PCA9685 + LWT)
│   ├── mando_maestro/
│   │   └── mando_maestro.ino               # Firmware opcional de mando físico (Sync Interlock + EMA + ESP-NOW)
│   └── calibrador_mando/
│       └── calibrador_mando.ino            # Utilidad de lectura ADC para calibrar postura HOME del mando
├── rutinas_json/
│   ├── rutina_ejemplo_5dof.json            # Rutina base en formato JSON
│   ├── demo.json                           # Secuencia de demostración grabada
│   └── ejemplo.json                        # Secuencia adicional de prueba
└── docs/
    ├── assets/                             # Capturas del sistema para documentación
    └── datos/
        └── historico_telemetria_brazo_5dof.csv # Registro exportado de telemetría
```

---

## 🚀 Instalación y Ejecución

### Prerrequisitos
- **Docker Desktop** (o Docker Engine + Docker Compose)
- **Arduino IDE** / `arduino-cli` (solo si deseas compilar y cargar el firmware al ESP32)

### 1. Generar credenciales locales de MQTT
Sigue las instrucciones de [`mosquitto/config/passwd.example`](mosquitto/config/passwd.example):
```powershell
docker compose up -d mosquitto
docker exec -it broker_mqtt_brazo mosquitto_passwd -c /mosquitto/config/passwd esp32_brazo
docker exec -it broker_mqtt_brazo mosquitto_passwd /mosquitto/config/passwd nodered_app
docker exec -it broker_mqtt_brazo mosquitto_passwd /mosquitto/config/passwd mando_maestro
docker compose restart mosquitto
```

### 2. Iniciar la infraestructura completa
```powershell
# Levantar Mosquitto (:1883) y Node-RED (:1880)
docker compose up -d

# Dashboard Web del Gemelo Digital 3D
http://localhost:1880/ui

# Editor de Flujos Node-RED
http://localhost:1880/

# Detener contenedores y liberar puertos al terminar
docker compose stop
```

### 3. Configurar firmware ESP32
Antes de compilar [`firmware_esp32/brazo_iot/brazo_iot.ino`](firmware_esp32/brazo_iot/brazo_iot.ino), reemplaza los `#define` de plantilla (`WIFI_HOME_SSID`, `WIFI_HOME_PASS`, `WIFI_HOME_BROKER_IP`, `WIFI_HOTSPOT_SSID`, `WIFI_HOTSPOT_PASS`, `OTA_PASSWORD` y `MQTT_PASS`) con tus credenciales locales.

---

## 📄 Licencia

Distribuido bajo licencia **MIT**. Consulta [LICENSE](LICENSE) para más detalles.
