/*
 * Nodo de telemetría del carrito (Heltec WiFi LoRa 32 V4)
 * Recibe la temperatura del nodo sensor por ESP-NOW, obtiene la posición
 * del módulo GPS L76K y transmite ambos datos por LoRa a la estación base.
 *
 * Formato del paquete LoRa: temperatura,latitud,longitud,satelites,contador
 */

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <SPI.h>
#include <RadioLib.h>
#include <TinyGPSPlus.h>

// Radio LoRa SX1262
#define LORA_NSS   8
#define LORA_SCK   9
#define LORA_MOSI  10
#define LORA_MISO  11
#define LORA_RST   12
#define LORA_BUSY  13
#define LORA_DIO1  14

// Control del módulo de radiofrecuencia (FEM) de la Heltec V4
#define VFEM_CTRL  7
#define FEM_EN     2
#define FEM_PA     46

// Módulo GPS L76K (conector GNSS)
#define GPS_RX_PIN  39
#define GPS_TX_PIN  38
#define VGNSS_CTRL  34   // Alimentación del GPS (activo en bajo)
#define GNSS_RST    42
#define GNSS_WAKE   40

#define INTERVALO_TX_MS   5000    // Periodo de transmisión LoRa
#define VIGENCIA_TEMP_MS  10000   // Tiempo máximo de validez de la temperatura
#define VIGENCIA_GPS_MS   5000    // Tiempo máximo de validez de la posición
#define VALOR_SIN_DATO    -999.0  // Valor enviado cuando no hay lectura válida

SX1262 radio = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY);
TinyGPSPlus gps;
HardwareSerial GPSSerial(1);

// Estructura del paquete ESP-NOW; debe coincidir con la del nodo sensor
struct Paquete {
  float temp;
  uint32_t n;
};

volatile float ultimaTemp = NAN;
volatile unsigned long tTemp = 0;
uint32_t enviados = 0;

// Callback de recepción ESP-NOW
void alRecibir(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(Paquete)) return;
  Paquete p;
  memcpy(&p, data, sizeof(p));
  ultimaTemp = p.temp;
  tTemp = millis();
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  Serial.println("\n=== HELTEC CARRITO ===");

  // Habilitación del amplificador en modo transmisión
  pinMode(VFEM_CTRL, OUTPUT); digitalWrite(VFEM_CTRL, HIGH);
  pinMode(FEM_EN, OUTPUT);    digitalWrite(FEM_EN, HIGH);
  pinMode(FEM_PA, OUTPUT);    digitalWrite(FEM_PA, HIGH);

  // Encendido e inicialización del GPS
  pinMode(VGNSS_CTRL, OUTPUT); digitalWrite(VGNSS_CTRL, LOW);
  pinMode(GNSS_RST, OUTPUT);   digitalWrite(GNSS_RST, HIGH);
  pinMode(GNSS_WAKE, OUTPUT);  digitalWrite(GNSS_WAKE, HIGH);
  delay(100);
  GPSSerial.begin(9600, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
  Serial.println("[OK] GPS iniciado (9600 baudios)");

  // Recepción ESP-NOW
  WiFi.mode(WIFI_STA);
  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(alRecibir);
    Serial.println("[OK] ESP-NOW listo");
  } else {
    Serial.println("[ERROR] No se pudo iniciar ESP-NOW");
  }

  // Radio LoRa: 915 MHz, BW 125 kHz, SF9, CR 4/7, sync 0x12, 10 dBm
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);
  int st = radio.begin(915.0, 125.0, 9, 7, 0x12, 10, 8, 1.8);
  if (st == RADIOLIB_ERR_NONE) Serial.println("[OK] LoRa 915 MHz listo");
  else                         Serial.printf("[ERROR] LoRa, codigo %d\n", st);
}

void loop() {
  // Procesamiento continuo de las tramas NMEA del GPS
  while (GPSSerial.available()) gps.encode(GPSSerial.read());

  static unsigned long ultimoTx = 0;
  if (millis() - ultimoTx < INTERVALO_TX_MS) return;
  ultimoTx = millis();

  bool tempOk = !isnan(ultimaTemp) && millis() - tTemp < VIGENCIA_TEMP_MS;
  bool gpsOk  = gps.location.isValid() && gps.location.age() < VIGENCIA_GPS_MS;
  int  sat    = gps.satellites.isValid() ? gps.satellites.value() : 0;

  String msg = String(tempOk ? ultimaTemp : VALOR_SIN_DATO, 2) + "," +
               String(gpsOk ? gps.location.lat() : 0.0, 6) + "," +
               String(gpsOk ? gps.location.lng() : 0.0, 6) + "," +
               String(sat) + "," +
               String(++enviados);

  Serial.printf("[ESTADO] Temp: %s | GPS: %s | Satelites: %d | Caracteres GPS: %lu\n",
                tempOk ? "OK" : "SIN DATO", gpsOk ? "FIX" : "SIN FIX",
                sat, gps.charsProcessed());

  int st = radio.transmit(msg);
  if (st == RADIOLIB_ERR_NONE) Serial.println("[TX OK] " + msg);
  else                         Serial.printf("[TX ERROR] codigo %d\n", st);
}