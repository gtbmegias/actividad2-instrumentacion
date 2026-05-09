#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <Servo.h>
#include <IRremote.hpp>

// Definición de pines
#define DHTPIN 2
#define DHTTYPE DHT22
#define IR_PIN 3
#define LED_LUZ_PIN 5
#define SERVO_PIN 6
#define LED_CALOR_PIN 7
#define LED_FRIO_PIN 8
#define TRIG_PIN 9
#define ECHO_PIN 10
#define LDR_PIN A0

// Objetos
DHT dht(DHTPIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);
Servo servoAscensor;

// Variables del ascensor
int plantaActual = 1;
int plantaDestino = 1;
int anguloActual = 0;
int anguloDestino = 0;
bool ascensorMoviendo = false;
bool usuarioPresente = false;
const bool REQUIERE_USUARIO_PARA_MOVER = true;

// Variables de sensores
float ultimaTemperatura = 0.0;
float ultimaHumedad = 0.0;
int ultimaLuzPct = 0;
float ultimaDistancia = -1.0;
float tempSetpoint = 25.0;
float zonaMuertaTemp = 2.0;
int luzSetpoint = 80;
int margenLuz = 5;
bool accionCalor = false;
bool accionFrio = false;
bool luzArtificialActiva = false;
int potenciaLuz = 0;
String estadoTemp = "OK";
String estadoLuz = "OK";

// Temporización
unsigned long tiempoAnteriorSensores = 0;
unsigned long tiempoAnteriorLCD = 0;
unsigned long tiempoAnteriorServo = 0;
unsigned long tiempoAnteriorLog = 0;
const unsigned long INTERVALO_SENSORES = 1500;
const unsigned long INTERVALO_LCD = 1800;
const unsigned long INTERVALO_SERVO = 20;
const unsigned long INTERVALO_LOG = 3000;

int pantallaLCD = 0;

// Función: medir distancia
float medirDistanciaCM() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);

  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duracion = pulseIn(ECHO_PIN, HIGH, 30000);

  if (duracion == 0) {
    return -1;
  }

  float distancia = duracion * 0.0343 / 2.0;
  return distancia;
}

// Función: convertir planta en ángulo
int anguloDePlanta(int planta) {
  switch (planta) {
    case 1: return 0;
    case 2: return 45;
    case 3: return 90;
    case 4: return 135;
    case 5: return 180;
    default: return 0;
  }
}

// Función: seleccionar planta
void seleccionarPlanta(int nuevaPlanta) {
  if (nuevaPlanta < 1 || nuevaPlanta > 5) {
    return;
  }

  if (REQUIERE_USUARIO_PARA_MOVER && !usuarioPresente) {
    Serial.println("Orden rechazada: no hay usuario en cabina.");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Sin usuario");
    lcd.setCursor(0, 1);
    lcd.print("Orden ignorada");
    delay(1000);
    return;
  }

  plantaDestino = nuevaPlanta;
  anguloDestino = anguloDePlanta(plantaDestino);

  if (plantaDestino == plantaActual) {
    ascensorMoviendo = false;
    Serial.print("Ascensor ya esta en planta ");
    Serial.println(plantaActual);
  } else {
    ascensorMoviendo = true;

    Serial.print("Nueva orden: mover de planta ");
    Serial.print(plantaActual);
    Serial.print(" a planta ");
    Serial.println(plantaDestino);
  }
}

// Función: procesar mando IR
void procesarIR() {
  if (IrReceiver.decode()) {
    int comando = IrReceiver.decodedIRData.command;

    Serial.print("Comando IR recibido: ");
    Serial.println(comando);

    switch (comando) {
      case 48:
        seleccionarPlanta(1);
        break;

      case 24:
        seleccionarPlanta(2);
        break;

      case 122:
        seleccionarPlanta(3);
        break;

      case 16:
        seleccionarPlanta(4);
        break;

      case 56:
        seleccionarPlanta(5);
        break;

      default:
        Serial.println("Boton no asignado a ninguna planta.");
        break;
    }

    IrReceiver.resume();
  }
}

// Función: mover servo
void moverAscensor() {
  if (!ascensorMoviendo) {
    return;
  }

  unsigned long ahora = millis();

  if (ahora - tiempoAnteriorServo >= INTERVALO_SERVO) {
    tiempoAnteriorServo = ahora;

    if (anguloActual < anguloDestino) {
      anguloActual++;
      servoAscensor.write(anguloActual);
    } 
    else if (anguloActual > anguloDestino) {
      anguloActual--;
      servoAscensor.write(anguloActual);
    } 
    else {
      ascensorMoviendo = false;
      plantaActual = plantaDestino;

      Serial.print("Ascensor llegado a planta ");
      Serial.println(plantaActual);
    }
  }
}

// Función: leer sensores
void leerSensores() {
  unsigned long ahora = millis();

  if (ahora - tiempoAnteriorSensores >= INTERVALO_SENSORES) {
    tiempoAnteriorSensores = ahora;

    ultimaDistancia = medirDistanciaCM();

    if (ultimaDistancia >= 2.0 && ultimaDistancia <= 80.0) {
      usuarioPresente = true;
    } else {
      usuarioPresente = false;
    }

    float temp = dht.readTemperature();
    float hum = dht.readHumidity();

    if (!isnan(temp)) {
      ultimaTemperatura = temp;
    }

    if (!isnan(hum)) {
      ultimaHumedad = hum;
    }

    int valorLDR = analogRead(LDR_PIN);
    ultimaLuzPct = map(valorLDR, 0, 1023, 0, 100);
    ultimaLuzPct = constrain(ultimaLuzPct, 0, 100);
  }
}

// Función: control ambiental
void aplicarControlAmbiental() {
  if (ultimaTemperatura > tempSetpoint + zonaMuertaTemp) {
    accionFrio = true;
    accionCalor = false;
    estadoTemp = "FRIO";
  } 
  else if (ultimaTemperatura < tempSetpoint - zonaMuertaTemp) {
    accionCalor = true;
    accionFrio = false;
    estadoTemp = "CALOR";
  } 
  else {
    accionCalor = false;
    accionFrio = false;
    estadoTemp = "OK";
  }

  digitalWrite(LED_CALOR_PIN, accionCalor ? HIGH : LOW);
  digitalWrite(LED_FRIO_PIN, accionFrio ? HIGH : LOW);

  if (ultimaLuzPct < luzSetpoint - margenLuz) {
    luzArtificialActiva = true;
  } 
  else if (ultimaLuzPct > luzSetpoint + margenLuz) {
    luzArtificialActiva = false;
  }

  if (luzArtificialActiva) {
    int errorLuz = luzSetpoint - ultimaLuzPct;
    potenciaLuz = map(errorLuz, 0, luzSetpoint, 80, 255);
    potenciaLuz = constrain(potenciaLuz, 80, 255);
    estadoLuz = "ART ON";
  } 
  else {
    potenciaLuz = 0;
    estadoLuz = "OK";
  }

  analogWrite(LED_LUZ_PIN, potenciaLuz);
}

// Función: mostrar LCD
void actualizarLCD() {
  unsigned long ahora = millis();

  if (ahora - tiempoAnteriorLCD >= INTERVALO_LCD) {
    tiempoAnteriorLCD = ahora;

    lcd.clear();

    if (pantallaLCD == 0) {
      lcd.setCursor(0, 0);
      lcd.print("P:");
      lcd.print(plantaActual);
      lcd.print(" -> D:");
      lcd.print(plantaDestino);

      lcd.setCursor(0, 1);
      if (ascensorMoviendo) {
        lcd.print("Moviendo...");
      } else {
        lcd.print("Parado ");
      }

      lcd.print(usuarioPresente ? " U:SI" : " U:NO");
    }

    else if (pantallaLCD == 1) {
      lcd.setCursor(0, 0);
      lcd.print("T:");
      lcd.print(ultimaTemperatura, 1);
      lcd.print(" H:");
      lcd.print(ultimaHumedad, 0);
      lcd.print("%");

      lcd.setCursor(0, 1);
      lcd.print("Luz:");
      lcd.print(ultimaLuzPct);
      lcd.print("%");
    }

    else if (pantallaLCD == 2) {
      lcd.setCursor(0, 0);
      lcd.print("Ctrl T:");
      lcd.print(estadoTemp);

      lcd.setCursor(0, 1);
      lcd.print("Ctrl L:");
      lcd.print(estadoLuz);
    }

    pantallaLCD++;

    if (pantallaLCD > 2) {
      pantallaLCD = 0;
    }
  }
}

// Función: log serie
void registrarLog() {
  unsigned long ahora = millis();

  if (ahora - tiempoAnteriorLog >= INTERVALO_LOG) {
    tiempoAnteriorLog = ahora;

    Serial.print("Planta actual: ");
    Serial.print(plantaActual);

    Serial.print(" | Destino: ");
    Serial.print(plantaDestino);

    Serial.print(" | Movimiento: ");
    Serial.print(ascensorMoviendo ? "SI" : "NO");

    Serial.print(" | Usuario: ");
    Serial.print(usuarioPresente ? "SI" : "NO");

    Serial.print(" | Distancia: ");
    Serial.print(ultimaDistancia, 1);
    Serial.print(" cm");

    Serial.print(" | Temp: ");
    Serial.print(ultimaTemperatura, 1);
    Serial.print(" C");

    Serial.print(" | Hum: ");
    Serial.print(ultimaHumedad, 1);
    Serial.print(" %");

    Serial.print(" | Luz: ");
    Serial.print(ultimaLuzPct);
    Serial.print(" %");

    Serial.print(" | CtrlTemp: ");
    Serial.print(estadoTemp);

    Serial.print(" | CtrlLuz: ");
    Serial.print(estadoLuz);

    Serial.print(" | PWM Luz: ");
    Serial.println(potenciaLuz);
  }
}

// setup()
void setup() {
  Serial.begin(9600);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  pinMode(LED_LUZ_PIN, OUTPUT);
  pinMode(LED_CALOR_PIN, OUTPUT);
  pinMode(LED_FRIO_PIN, OUTPUT);
  pinMode(LDR_PIN, INPUT);

  dht.begin();

  IrReceiver.begin(IR_PIN, ENABLE_LED_FEEDBACK);

  servoAscensor.attach(SERVO_PIN);
  anguloActual = anguloDePlanta(plantaActual);
  anguloDestino = anguloActual;
  servoAscensor.write(anguloActual);

  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("Ascensor ACME");
  lcd.setCursor(0, 1);
  lcd.print("Iniciando...");
  delay(2000);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Sistema listo");
  lcd.setCursor(0, 1);
  lcd.print("Pulse 1-5 IR");

  Serial.println("Sistema de ascensor inteligente ACME iniciado.");
  Serial.println("Use el mando IR: botones 1, 2, 3, 4 o 5 para seleccionar planta.");
}

// loop()
void loop() {
  procesarIR();
  moverAscensor();
  leerSensores();
  aplicarControlAmbiental();
  actualizarLCD();
  registrarLog();
}
