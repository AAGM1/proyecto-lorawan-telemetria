# Prototipo de telemetría vehicular con ESP32 y LoRa

Sistema de monitoreo en tiempo real de temperatura y ubicación de una unidad vehicular a escala, orientado a la detección temprana de sobrecalentamiento.

Proyecto de la materia Arquitectura de Computadoras — Instituto Tecnológico de Zacatepec (TecNM).
Autor: Axel Adrián Guzmán Moreno.

## Arquitectura

ESP32 + DS18B20 → (ESP-NOW) → Heltec del carrito + GPS → (LoRa 915 MHz) → Heltec base → (WiFi / HTTPS) → Servidor

## Estructura del repositorio

| Carpeta | Descripción |
|---|---|
| `firmware/esp32-sensor` | Lectura del sensor DS18B20 y envío por ESP-NOW |
| `firmware/heltec-carrito` | Recepción de temperatura, lectura de GPS y transmisión LoRa |
| `firmware/heltec-base` | Gateway LoRa → WiFi; envío de telemetría a la API |
| `firmware/esp32-motores` | Control de motores por WiFi mediante puente H L298N |

## Tecnologías

ESP32, Heltec WiFi LoRa 32 V4 (SX1262), RadioLib, TinyGPSPlus, ESP-NOW, WiFiManager, PlatformIO.

## Licencia

Todos los derechos reservados. No se permite la copia, modificación ni redistribución de este código sin autorización expresa del autor.