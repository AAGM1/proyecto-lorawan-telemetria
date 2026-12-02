/*
 * Estación base / gateway (Heltec WiFi LoRa 32 V4)
 * Recibe los paquetes LoRa del carrito, los convierte a JSON y los envía
 * a la API de telemetría mediante HTTPS.
 *
 * La red WiFi se configura con WiFiManager: si no existe una red guardada,
 * se habilita el punto de acceso "Heltec-Base". Mantener presionado el botón
 * PRG durante el arranque elimina la red guardada.
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <SPI.h>
#include <RadioLib.h>
#include "secrets.h"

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

#define BTN_PRG    0      // Botón PRG de la placa

#define PORTAL_SSID     "Heltec-Base"
#define PORTAL_PASS     "12345678"
#define PORTAL_TIMEOUT  180     // Segundos de espera del portal de configuración
#define HTTP_TIMEOUT    8000    // Milisegundos

SX1262 radio = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY);

uint32_t recibidos = 0, enviadosOK = 0, fallos = 0;

// Conexión a la red WiFi mediante WiFiManager
void configurarWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);

  WiFiManager wm;

  pinMode(BTN_PRG, INPUT_PULLUP);
  if (digitalRead(BTN_PRG) == LOW) {
    Serial.println("[WIFI] Boton PRG presionado: se elimina la red guardada");
    wm.resetSettings();
  }

  wm.setConfigPortalTimeout(PORTAL_TIMEOUT);
  Serial.println("[WIFI] Conectando... (portal de configuracion: " PORTAL_SSID ")");

  if (wm.autoConnect(PORTAL_SSID, PORTAL_PASS))
    Serial.printf("[WIFI] Conectado | Red: %s | IP: %s\n",
                  WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  else
    Serial.println("[WIFI] Sin conexion; la recepcion LoRa continua y se reintenta en segundo plano");
}

// Envío de una lectura a la API en formato JSON
void enviarAPI(float t, double lat, double lon, int sat, unsigned long n, float rssi) {
  if (WiFi.status() != WL_CONNECTED) {
    fallos++;
    Serial.println("[API] Sin WiFi, lectura no enviada; reconectando");
    WiFi.reconnect();
    return;
  }

  String json = "{\"temp\":" + String(t, 2) +
                ",\"lat\":"  + String(lat, 6) +
                ",\"lon\":"  + String(lon, 6) +
                ",\"sat\":"  + String(sat) +
                ",\"n\":"    + String(n) +
                ",\"rssi\":" + String(rssi, 0) + "}";

  WiFiClientSecure cliente;
  cliente.setInsecure();   // Cifrado TLS sin validación del certificado del servidor

  HTTPClient http;
  http.begin(cliente, API_URL);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-api-key", API_KEY);
  http.setTimeout(HTTP_TIMEOUT);

  int code = http.POST(json);
  http.end();

  if (code == 200) enviadosOK++; else fallos++;
  Serial.printf("[API] %d (exitosos: %lu, fallidos: %lu) %s\n",
                code, enviadosOK, fallos, json.c_str());
}

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  Serial.println("\n=== HELTEC BASE ===");

  // Amplificador en modo recepción
  pinMode(VFEM_CTRL, OUTPUT); digitalWrite(VFEM_CTRL, HIGH);
  pinMode(FEM_EN, OUTPUT);    digitalWrite(FEM_EN, HIGH);
  pinMode(FEM_PA, OUTPUT);    digitalWrite(FEM_PA, LOW);

  configurarWiFi();

  // Radio LoRa con los mismos parámetros que el nodo del carrito
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);
  int st = radio.begin(915.0, 125.0, 9, 7, 0x12, 10, 8, 1.8);
  if (st == RADIOLIB_ERR_NONE) Serial.println("[OK] LoRa 915 MHz en recepcion");
  else                         Serial.printf("[ERROR] LoRa, codigo %d\n", st);
}

void loop() {
  String msg;
  int st = radio.receive(msg);

  if (st == RADIOLIB_ERR_NONE) {
    recibidos++;
    float t; double lat, lon; int sat; unsigned long n;

    if (sscanf(msg.c_str(), "%f,%lf,%lf,%d,%lu", &t, &lat, &lon, &sat, &n) == 5) {
      float rssi = radio.getRSSI();
      Serial.printf("[RX #%lu] %.2f C | %.6f, %.6f | Satelites: %d | RSSI: %.0f dBm\n",
                    n, t, lat, lon, sat, rssi);
      enviarAPI(t, lat, lon, sat, n, rssi);
    } else {
      Serial.println("[RX] Paquete con formato invalido: " + msg);
    }
  } else if (st != RADIOLIB_ERR_RX_TIMEOUT) {
    Serial.printf("[RX ERROR] codigo %d\n", st);
  }
}