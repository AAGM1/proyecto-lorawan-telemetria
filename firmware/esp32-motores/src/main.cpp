/*
 * Control de motores del carrito (ESP32)
 * Crea un punto de acceso WiFi y una interfaz web para controlar dos motores DC
 * mediante un puente H L298N. Incluye paro automático por pérdida de conexión.
 *
 * Red: "Carrito" | Dirección: http://192.168.4.1
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_arduino_version.h>

// Abstracción de PWM compatible con las versiones 2.x y 3.x del core de ESP32
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  void pwmInit(int pin, int ch)         { ledcAttach(pin, 1000, 8); }
  void pwmWrite(int pin, int ch, int v) { ledcWrite(pin, v); }
#else
  void pwmInit(int pin, int ch)         { ledcSetup(ch, 1000, 8); ledcAttachPin(pin, ch); }
  void pwmWrite(int pin, int ch, int v) { ledcWrite(ch, v); }
#endif

// Pines del L298N (GPIO 25 y 27 no se utilizan)
const int ENA = 32, IN1 = 26, IN2 = 33;   // Motor A
const int ENB = 14, IN3 = 18, IN4 = 19;   // Motor B

// Inversión del sentido de giro de cada motor
const bool INVERTIR_A = false;
const bool INVERTIR_B = true;

// Factor de compensación de velocidad de cada motor (0.0 a 1.0)
const float AJUSTE_A = 1.00;
const float AJUSTE_B = 1.00;

const char *RED  = "Carrito";
const char *PASS = "12345678";

int VEL = 200;                               // Velocidad PWM (100 a 255)
String estado = "S";                         // F, B, L, R o S
unsigned long ultimoPing = 0;
const unsigned long TIMEOUT_SENAL = 5000;    // Paro automático sin comunicación (ms)

WebServer server(80);

// Control individual de cada motor; v en el rango -255 a 255
void motorA(int v) {
  if (INVERTIR_A) v = -v;
  v = constrain((int)(v * AJUSTE_A), -255, 255);
  digitalWrite(IN1, v > 0);
  digitalWrite(IN2, v < 0);
  pwmWrite(ENA, 0, abs(v));
}

void motorB(int v) {
  if (INVERTIR_B) v = -v;
  v = constrain((int)(v * AJUSTE_B), -255, 255);
  digitalWrite(IN3, v > 0);
  digitalWrite(IN4, v < 0);
  pwmWrite(ENB, 1, abs(v));
}

void mover(int a, int b) {
  motorA(a);
  motorB(b);
  Serial.printf("[MOTORES] A=%d  B=%d\n", a, b);
}

// Ejecución de un comando de movimiento
void aplicar(String c) {
  if      (c == "F") mover(VEL, VEL);          // Adelante
  else if (c == "B") mover(-VEL, -VEL);        // Atrás
  else if (c == "L") mover(0, VEL);            // Izquierda
  else if (c == "R") mover(VEL, 0);            // Derecha
  else             { mover(0, 0); c = "S"; }   // Alto
  estado = c;
}

// Interfaz web de control
const char PAGINA[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html><head><meta name="viewport" content="width=device-width,user-scalable=no">
<style>
body{font-family:sans-serif;text-align:center;background:#111;color:#eee;user-select:none;-webkit-user-select:none}
.g{display:grid;grid-template-columns:repeat(3,90px);gap:10px;justify-content:center;margin-top:30px}
button{height:90px;font-size:32px;border:none;border-radius:14px;background:#333;color:#fff;touch-action:manipulation}
button.on{background:#0a7}
button[data-c=S]{background:#a22}
input{width:80%}
#e{font-size:14px;color:#999}
</style></head><body>
<h2>Carrito</h2>
<div class="g">
<div></div><button data-c="F">&#9650;</button><div></div>
<button data-c="L">&#9664;</button><button data-c="S">&#9632;</button><button data-c="R">&#9654;</button>
<div></div><button data-c="B">&#9660;</button><div></div>
</div>
<p>Velocidad: <span id="v">200</span></p>
<input type="range" min="100" max="255" value="200" onchange="v.textContent=this.value;fetch('/vel?v='+this.value)">
<p id="e">Conectado</p>
<script>
let actual='S', ultimoToque=0;
const btns=document.querySelectorAll('button');
function pintar(c){btns.forEach(b=>b.classList.toggle('on',b.dataset.c===c&&c!=='S'));}
btns.forEach(b=>b.addEventListener('pointerdown',e=>{
  e.preventDefault();
  const c=b.dataset.c, ahora=Date.now();
  if(c===actual||ahora-ultimoToque<300)return;
  ultimoToque=ahora; actual=c; pintar(c);
  fetch('/cmd?c='+c).catch(()=>{});
}));
setInterval(()=>fetch('/ping').then(r=>r.text()).then(s=>{
  e.textContent='Conectado';
  if(s!==actual){actual=s;pintar(s);}
}).catch(()=>e.textContent='Sin conexion'),500);
</script></body></html>
)rawliteral";

void handleRoot() {
  Serial.println("[WEB] Cliente conectado a la interfaz");
  ultimoPing = millis();
  server.send_P(200, "text/html", PAGINA);
}

void handleCmd() {
  String c = server.arg("c");
  ultimoPing = millis();
  if (c != estado) {
    aplicar(c);
    Serial.printf("[CMD] %s (velocidad %d)\n", estado.c_str(), VEL);
  }
  server.send(200, "text/plain", estado);
}

void handleVel() {
  VEL = constrain(server.arg("v").toInt(), 100, 255);
  Serial.printf("[VEL] Velocidad = %d\n", VEL);
  aplicar(estado);
  server.send(200, "text/plain", "ok");
}

void handlePing() {
  ultimoPing = millis();
  server.send(200, "text/plain", estado);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== CARRITO ===");

  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT); pinMode(IN4, OUTPUT);
  pwmInit(ENA, 0);
  pwmInit(ENB, 1);
  aplicar("S");
  Serial.println("[OK] Motores inicializados");

  WiFi.softAP(RED, PASS);
  WiFi.setSleep(false);
  Serial.printf("[OK] Punto de acceso: %s\n", RED);
  Serial.print("[OK] Interfaz: http://");
  Serial.println(WiFi.softAPIP());

  server.on("/", handleRoot);
  server.on("/cmd", handleCmd);
  server.on("/vel", handleVel);
  server.on("/ping", handlePing);
  server.begin();
  Serial.println("[OK] Servidor web iniciado");
}

void loop() {
  server.handleClient();

  // Paro de seguridad ante pérdida de comunicación con el cliente
  if (estado != "S" && millis() - ultimoPing > TIMEOUT_SENAL) {
    aplicar("S");
    Serial.println("[SEGURIDAD] Comunicacion perdida, motores detenidos");
  }

  static int antes = 0;
  int ahora = WiFi.softAPgetStationNum();
  if (ahora != antes) {
    Serial.printf("[WIFI] Dispositivos conectados: %d\n", ahora);
    antes = ahora;
  }
}