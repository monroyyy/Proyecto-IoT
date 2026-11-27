/*
 * ======================================================================================
 * SKETCH DE CALIBRACIÓN: MANDO DE POTENCIÓMETROS (ESP32 MAESTRO)
 * ======================================================================================
 * Instrucciones:
 * 1. Conecta los 5 potenciómetros a 3.3V, GND y a los pines ADC1 indicados.
 * 2. Carga este sketch al ESP32 del mando.
 * 3. Coloca físicamente la estructura del mando en la posición HOME exacta del brazo.
 * 4. Abre el Monitor Serial a 115200 baudios.
 * 5. Copia la línea con los valores generados para pegarlos en el código final del mando.
 */

#define POT_BASE      34
#define POT_HOMBRO    35
#define POT_CODO      32
#define POT_MUNIECA   33
#define POT_PINZA     36

const int potPins[5] = { POT_BASE, POT_HOMBRO, POT_CODO, POT_MUNIECA, POT_PINZA };
const char* articulaciones[5] = { "Base (s1)", "Hombro (s2)", "Codo (s3)", "Muneca (s4)", "Pinza (s5)" };

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  // Configuración de atenuación para lectura completa de 0 a 3.3V (0 a 4095)
  analogSetAttenuation(ADC_11db);

  Serial.println(F("\n========================================================"));
  Serial.println(F(" CALIBRADOR DE POSICION HOME PARA MANDO FISICO (5-DOF) "));
  Serial.println(F("========================================================"));
  Serial.println(F("Coloca el mando fisico en la misma postura HOME del brazo."));
  Serial.println(F("Los valores se imprimiran continuamente cada segundo.\n"));
}

void loop() {
  int lecturas[5];

  // Tomar 16 muestras para promediar y filtrar ruido
  for (int i = 0; i < 5; i++) {
    long suma = 0;
    for (int m = 0; m < 16; m++) {
      suma += analogRead(potPins[i]);
      delay(2);
    }
    lecturas[i] = suma / 16;
  }

  // Imprimir lecturas individuales
  for (int i = 0; i < 5; i++) {
    Serial.print(articulaciones[i]);
    Serial.print(F(": "));
    Serial.print(lecturas[i]);
    Serial.print(F(" | "));
  }
  Serial.println();

  // Imprimir arreglo listo para copiar y pegar
  Serial.print(F("-> Copiar para tu codigo: int potHomeValues[5] = { "));
  for (int i = 0; i < 5; i++) {
    Serial.print(lecturas[i]);
    if (i < 4) Serial.print(F(", "));
  }
  Serial.println(F(" };\n"));

  delay(1000);
}
