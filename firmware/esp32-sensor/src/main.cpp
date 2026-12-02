/*
 * Nodo sensor de temperatura
 * Lee la temperatura de un sensor DS18B20 y la transmite a la Heltec
 * del carrito mediante el protocolo ESP-NOW.
 */

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#define PIN_SONDA     4       // Línea de datos 1-Wire del DS18B20
#define INTERVALO_MS  2000    // Periodo de muestreo en milisegundos

// Dirección MAC de la Heltec del carrito (receptor ESP-NOW)
uint8_t MAC_HELTEC[] = {0xD4, 0x05, 0x92, 0x55, 0x1D, 0x8C};

// Estructura del paquete; debe coincidir con la del receptor
struct Paquete {
  float temp;
  uint32_t n;
};

OneWire oneWire(PIN_SONDA);
DallasTemperature sensor(&oneWire);
uint32_t contador = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ESP32 SENSOR (ESP-NOW) ===");

  sensor.begin();
  Serial.printf("[OK] Sensores DS18B20 detectados: %d\n", sensor.getDeviceCount());

  // ESP-NOW requiere la interfaz WiFi en modo estación
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ERROR] No se pudo iniciar ESP-NOW");
    return;
  }

  // Registro de la Heltec como destino
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, MAC_HELTEC, 6);
  peer.channel = 0;
  peer.encrypt = false;

  if (esp_now_add_peer(&peer) == ESP_OK) Serial.println("[OK] Heltec registrada");
  else                                   Serial.println("[ERROR] No se pudo registrar la Heltec");
}

void loop() {
  sensor.requestTemperatures();
  float t = sensor.getTempCByIndex(0);

  if (t == DEVICE_DISCONNECTED_C) {
    Serial.println("[ERROR] Sensor desconectado");
  } else {
    Paquete p = { t, ++contador };
    esp_err_t r = esp_now_send(MAC_HELTEC, (uint8_t *)&p, sizeof(p));
    Serial.printf("[ENVIO #%lu] %.2f C -> %s\n", contador, t, r == ESP_OK ? "OK" : "FALLO");
  }

  delay(INTERVALO_MS);
}