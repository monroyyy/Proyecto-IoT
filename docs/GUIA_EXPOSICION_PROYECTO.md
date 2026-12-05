# 🎓 GUÍA MAESTRA DE DEFENSA: GEMELO DIGITAL E INDUSTRIAL IOT 5-DOF
**Proyecto:** Brazo Robótico de 5 Grados de Libertad con Gemelo Digital 3D, Telemetría y Ciberseguridad  
**Autor:** Jorge | **Arquitectura:** Edge Computing Industrial (ESP32 + Docker + Mosquitto + Node-RED + Three.js)

---

## 🧭 1. El Guion de Exposición (Pitch Técnico de 3 a 5 Minutos)

### Paso 1: Introducción y Planteamiento del Problema (45 segundos)
*"Buenos días / tardes, profesores y jurado. Hoy les presento el desarrollo de un **Gemelo Digital (Digital Twin) y Sistema Ciberfísico Industrial** para un manipulador robótico de 5 grados de libertad.*  
*En la industria actual, mover un brazo robótico a ciegas representa un riesgo crítico de colisión, daño mecánico y fatiga de componentes. Nuestra solución implementa una **arquitectura Edge Computing 100% local**, que no depende de la nube, permitiendo simular virtualmente en 3D cualquier trayectoria antes de enviarla a la planta física, auditar el desgaste de los actuadores en tiempo real mediante algoritmos predictivos y resistir cortes totales de internet sin interrumpir la operación."*

### Paso 2: La Cadena de Arquitectura de 4 Capas (1 minuto)
*"El sistema está estructurado bajo las 4 capas de la norma IoT industrial:*
1. ***Capa Física (Percepción y Actuación):*** *5 servomotores MG996R de alto torque controlados por un microcontrolador ESP32 de 32 bits a través de un driver I2C PCA9685 de 16 canales PWM con resolución de 12 bits a 50 Hz.*
2. ***Capa de Comunicaciones (Edge Networking):*** *Protocolo MQTT autenticado con usuario y contraseña, complementado con el mecanismo LWT (Last Will and Testament) para detección instantánea de caídas, y enlace de contingencia por radiofrecuencia directa punto a punto mediante ESP-NOW.*
3. ***Capa de Middleware y Orquestación:*** *Desplegada en contenedores Docker independientes: un broker Eclipse Mosquitto endurecido y un motor Node-RED que procesa flujos de estado, persistencia de series de tiempo y sincronización de datos.*
4. ***Capa de Aplicación y Gemelo Digital:*** *Una interfaz WebGL en Three.js con renderizado fotorealista en tiempo real, responsive para teléfonos móviles, con un módulo 'Teach & Playback' de rutinas en formato JSON y un panel de analítica de mantenimiento predictivo."*

### Paso 3: Demostración en Vivo (1.5 minutos)
1. ***Modo Simulación:*** Mueve los sliders. *"Observen cómo el Gemelo Digital 3D se mueve en la pantalla en tiempo real sin que el brazo físico reciba energía. Esto permite al operador validar posturas seguras sin riesgo de colisión."*
2. ***Modo Tiempo Real:*** Cambia al modo físico y presiona *"Conectar y Mandar a HOME"*. *"Al energizar, el firmware activa una interpolación suave por software en el ESP32, eliminando cualquier latigazo o sobrecorriente brusca."*
3. ***Mantenimiento Predictivo:*** Muestra la tabla de odometría. *"Cada movimiento es contabilizado por un odómetro angular en el microcontrolador. Aquí registramos grados acumulados e inversiones de ciclo para compararlos con la vida útil de 15,000 ciclos del servo y predecir cuándo programar su cambio preventivo."*
4. ***Modo Celular / Autónomo:*** Muestra el celular conectado a la IP local. *"El sistema opera 100% desconectado de la nube pública; toda la inteligencia corre en el Edge."*

---

## ⚙️ 2. ¿Cómo Funciona Todo? (Flujo de Datos de Extremo a Extremo)

```mermaid
sequenceDiagram
    autonumber
    actor Operador as Operador (PC / Celular)
    participant UI as Dashboard WebGL (Three.js)
    participant NR as Node-RED (Docker :1880)
    participant MQTT as Broker Mosquitto (:1883)
    participant ESP as ESP32 (brazo_iot)
    participant PCA as Driver PCA9685 (I2C 0x40)
    participant Servos as 5x MG996R Físicos

    Operador->>UI: Mueve Slider Base (ej. 90° -> 120°)
    UI->>UI: Three.js calcula cinemática directa y actualiza malla 3D
    alt Modo Simulación Virtual
        UI-->>Operador: Visualización previa (PWM apagado)
    else Modo Tiempo Real
        UI->>NR: WebSocket: msg.payload = {s1:120, s2:45...}
        NR->>MQTT: Publish 'brazo/comando' (u: nodered_app)
        MQTT->>ESP: MQTT Delivery (QoS 0/1)
        ESP->>ESP: Parser JSON + Mapeo seguro a Ticks (110 a 600)
        loop Interpolación cada 15ms (Anti-latigazo)
            ESP->>PCA: I2C Wire: setPWM(canal, 0, ticks)
            PCA->>Servos: Señal PWM 50Hz (Pulsos de 0.5ms a 2.5ms)
            ESP->>ESP: Odómetro: gradosAcumulados += abs(step)
        end
        ESP->>MQTT: Publish 'brazo/estado' ("En posición") + 'brazo/metricas'
        MQTT->>NR: Telemetría (Heap, RSSI, Odometría, Ping)
        NR->>UI: Actualiza Odómetro, Salud % y LWT Online
    end
```

---

## 🧠 3. Conceptos Clave que Debes Explicar con Solvencia

| Concepto Técnico | ¿Cómo explicarlo con palabras sencillas? | ¿Por qué es importante en tu proyecto? |
| :--- | :--- | :--- |
| **Gemelo Digital (Digital Twin)** | Es una réplica virtual exacta de un activo físico que refleja su estado en tiempo real y permite predecir su comportamiento futuro. | Permite planificar rutas de movimiento en 3D antes de ordenar el movimiento físico, evitando colisiones en el taller o fábrica. |
| **Edge Computing (Computación en el Borde)** | Procesar los datos y la lógica en el mismo lugar donde se generan (en la PC y el ESP32) en lugar de mandar todo a internet (la nube). | Da latencia instantánea (<15 ms), ahorra ancho de banda y permite que el sistema opere sin internet en cualquier planta o salón. |
| **Broker MQTT + LWT** | Un servidor de mensajería ligera pub/sub. LWT (*Last Will and Testament*) es un 'testamento' que el broker publica si el ESP32 muere. | Si alguien desconecta el ESP32, el broker inmediatamente notifica a Node-RED `offline` y la interfaz alerta al operador en rojo. |
| **Driver PCA9685 (PWM I2C)** | Un chip especializado que genera 16 señales PWM independientes liberando al procesador del ESP32 de contar pulsos por software. | El ESP32 solo envía un comando I2C de 2 bytes y el PCA9685 mantiene la frecuencia y ciclo de trabajo perfecto a 50 Hz sin fluctuaciones. |
| **Interpolación Suave (Anti-latigazo)** | Mover el servomotor grado por grado cada 15 milisegundos usando `millis()` sin bloquear el procesador con `delay()`. | Los MG996R son potentes: si se mueven de 0° a 180° de golpe, la inercia rompe los engranajes o causa caídas de voltaje en la fuente. |
| **Odometría y Mantenimiento Predictivo** | Un odómetro acumulativo que suma cada grado girado y cada inversión de giro de cada servomotor. | Permite pasar del mantenimiento reactivo (reparar cuando se rompa) al mantenimiento predictivo (cambiar antes de que falle a los 15,000 ciclos). |

---

## 🎯 4. Banco de Preguntas Trampa del Jurado y Respuestas Maestras

### Pregunta 1: "¿Por qué utilizaste MQTT y no peticiones HTTP REST normales?"
> **Tu respuesta ganadora:**  
> *"HTTP tiene un encabezado pesado (headers de cientos de bytes), opera sobre un modelo síncrono 'petición-respuesta' y exige que el cliente esté sondeando (polling) continuamente al servidor, saturando la red Wi-Fi.  
> **MQTT**, en cambio, está diseñado para IoT industrial: sus paquetes pesan tan solo 2 bytes, opera bajo una arquitectura dirigida por eventos (Publicador/Suscriptor) y mantiene una conexión TCP persistente, lo que reduce la latencia a menos de 10 milisegundos y ahorra memoria en el ESP32."*

---

### Pregunta 2: "¿Qué pasa si se pierde la conexión Wi-Fi a mitad de un movimiento?"
> **Tu respuesta ganadora:**  
> *"El sistema tiene dos salvaguardas independientes:  
> 1. **En el hardware:** El microcontrolador ESP32 almacena la variable `targetTicks`. Si el Wi-Fi se corta a la mitad de una interpolación, el ESP32 continúa localmente ejecutando su máquina de estados hasta terminar suavemente el movimiento en la postura segura indicada; nunca se queda 'a medias' ni descontrolado.  
> 2. **En la red:** Gracias al mecanismo **LWT (Last Will and Testament)** en el tópico `brazo/lwt`, el broker detecta la pérdida de paquetes de 'Keep-Alive' y publica de inmediato el estado `offline` en el dashboard, alertando al operador en pantalla."*

---

### Pregunta 3: "¿Por qué conectas los servos al PCA9685 y no directamente a los pines GPIO del ESP32?"
> **Tu respuesta ganadora:**  
> *"Por tres razones críticas de ingeniería:  
> 1. **Resolución y Precisión de Reloj:** El PCA9685 tiene un oscilador interno y 12 bits de resolución (4096 pasos por ciclo de 20 ms), lo que da un control milimétrico del ancho de pulso, mientras que el generador PWM por software del ESP32 sufre de jitter (vibración) cuando la antena Wi-Fi está transmitiendo.  
> 2. **Liberación de la CPU:** El ESP32 solo envía un mensaje por el bus I2C y el PCA9685 mantiene la modulación de ancho de pulso de forma autónoma.  
> 3. **Aislamiento Eléctrico:** Los servos demandan picos de corriente inductiva de hasta 1.5A cada uno. Conectar las bobinas directamente a los pines del ESP32 quemaría las salidas GPIO por retorno inductivo o reiniciaría el microcontrolador por caídas de tensión (brownout)."*

---

### Pregunta 4: "Si se cae internet, ¿su proyecto se vuelve inservible?"
> **Tu respuesta ganadora:**  
> *"En lo absoluto, y esa es la principal ventaja de nuestra arquitectura **Edge Computing**.  
> El broker Mosquitto y el servidor Node-RED se ejecutan dentro de contenedores Docker en la computadora local; ningún dato viaja a la nube. Incluso la librería 3D Three.js está alojada localmente en `/three.min.js`.  
> Además, implementamos **Dual-WiFi Fallback**: si no hay módem en el lugar, la laptop emite su propio Hotspot local, el ESP32 detecta automáticamente la IP del Gateway y el celular se conecta a la misma red para operarlo. Y si la laptop se apagara por completo, el Mando Maestro puede comunicarse punto a punto con el brazo mediante **ESP-NOW** a 2.4 GHz sin ningún tipo de router ni computadora."*

---

### Pregunta 5: "¿Cómo garantizan la ciberseguridad en el entorno IoT?"
> **Tu respuesta ganadora:**  
> *"Implementamos una estrategia de defensa en profundidad:  
> 1. **Cero acceso anónimo:** El broker Mosquitto tiene `allow_anonymous false` y contraseñas cifradas en SHA-512 mediante `mosquitto_passwd`. Cada agente (ESP32, Node-RED, Mando) tiene credenciales independientes.  
> 2. **Segmentación de Red:** La base de datos y la orquestación corren en una red aislada de Docker (`iot_brazo_net`).  
> 3. **Actualización Segura:** El servicio de programación remota inalámbrica (ArduinoOTA) está protegido con contraseña criptográfica para evitar que intrusos inyecten firmware malicioso."*

---

### Pregunta 6: "¿Qué significa el número de grados en la tabla de salud que supera los 180°?"
> **Tu respuesta ganadora:**  
> *"Esa columna representa el **Odómetro de Desgaste Mecánico Acumulado**, análogo al odómetro de un automóvil que cuenta los kilómetros totales recorridos a lo largo de los meses.  
> No es el ángulo instantáneo del motor, sino la integral de todos los desplazamientos angulares que ha ejecutado el actuador desde que se encendió. Al contrastar estos grados y las inversiones de ciclo contra la vida útil nominal de 15,000 ciclos del servomotor MG996R, el algoritmo predice el porcentaje de salud restante para programar mantenimientos preventivos antes de que ocurra una holgura mecánica catastrófica."*

---

### Pregunta 7: "¿Cómo está calculada la cinemática del gemelo 3D?"
> **Tu respuesta ganadora:**  
> *"Está modelada mediante una **cadena cinemática directa jerárquica** en Three.js con WebGL.  
> Cada eslabón del brazo es un `Object3D` hijo del anterior:  
> $\text{Base} \rightarrow \text{Hombro} \rightarrow \text{Codo} \rightarrow \text{Muñeca} \rightarrow \text{Efector Final (Gripper)}$.  
> Las rotaciones se aplican en sus ejes locales de Euler correspondientes ($Y$ para azimut, $Z$ para elevación/pitch y $X$ para roll). Al rotar el hombro, la matriz de transformación homogénea arrastra automáticamente al codo, muñeca y pinza, garantizando que la postura virtual coincida milímetro a milímetro con la geometría del manipulador físico."*
