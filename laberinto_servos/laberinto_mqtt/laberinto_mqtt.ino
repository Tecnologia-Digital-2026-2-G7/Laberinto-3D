// Laberinto: recibe el joystick del control por MQTT y mueve los dos servos del cardán (ESP32-C3).
//
// El control (recibir_joystick.ino, del repo del grupo) publica cada 200 ms en
//   broker.hivemq.com:1883   tema "esp32c3/joystick_01/data"   {"x":0-4095,"y":0-4095,"sw":0|1}
//
//   joystick Y (adelante/atrás)  -> S1 (GPIO0) inclina el MARCO     -> la canica rueda adelante/atrás
//   joystick X (izq./der.)       -> S2 (GPIO1) inclina el LABERINTO -> la canica rueda a los lados
//   botón (sw = 0)               -> centra el laberinto mientras esté apretado
//   sin datos por más de 1,5 s   -> vuelve solo al centro (si el control se apaga o se cae el Wi-Fi)
//
// Comandos por el monitor serial (115200):
//   j 0.5 -1 1  joystick por cable (lo manda la página en modo USB): x, y de -1 a 1 y botón (0 = apretado)
//   cal       tomar la posición actual del joystick como centro (con la palanca suelta)
//   ix  iy    invertir el eje X / Y del joystick (si la canica va al revés)
//   tx2 ty-3  ajustar el centro mecánico de S1 / S2
//   l10       límite de inclinación (1-12°)        v120   velocidad en °/s
//   p         estado
//
// La clave del Wi-Fi va en secrets.h (no se sube al repositorio).

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <lwip/dns.h>
#include "wifi_clave.h"      // lo genera subir.sh desde .env (no se sube al repositorio)

const char* MQTT_BROKER = "broker.emqx.io";      // EMQX: 10/10 conexiones; hivemq.com fallaba 4 de 10 (2026-12-06)
const int   MQTT_PORT   = 1883;
const char* MQTT_TOPIC  = "esp32c3/joystick_01/data";          // joystick de la compañera (ADC 0-4095): ÚNICO tema que se escucha
const char* TEMA_WEB    = "tecdigital/g7/laberinto/control";   // página web (WASD): x, y de -1 a 1

const int PIN_S1 = 0;               // servo S1 (marco); en la PCB será GPIO5
const int PIN_S2 = 1;               // servo S2 (laberinto); en la PCB será GPIO6
// PRUEBA con joystick conectado directo a la ESP (3V3, GND, VRx->GPIO3, VRy->GPIO4). Mientras esté en true se ignora el broker.
const bool JOY_LOCAL = false;
// PRUEBA: secuencia automática de posiciones (ignora joystick y broker mientras esté en true)
const bool SECUENCIA = false;
const bool SERVOS_SUELTOS = true;   // servos sin atornillar: recorrido ±85° y 300°/s (poner false al montarlos en el cardán: ±12°)
const int JOY_X = 3, JOY_Y = 4;
int joyLocalCentro[2] = {2048, 2048};   // se mide al encender (no tocar la palanca al prender)
const int PIN_META = 21;           // sensor de la meta (S del módulo); en la PCB será GPIO10
const int PIN_LED = 8;             // LED azul de la SuperMini: se enciende con LOW
const char* TEMA_ESTADO = "tecdigital/g7/laberinto/estado";   // aviso para el control
const int FREQ = 50, RES = 14;
const int ZONA_MUERTA = 150;        // cuentas del ADC alrededor del centro que no mueven nada
const uint32_t SIN_DATOS_MS = 1500;

float limite = 12;                  // ° máximos de inclinación (el cardán choca más allá de 12)
float velocidad = 90;               // °/s
float centro[2] = {90, 90};         // centro mecánico de S1, S2
float actual[2] = {0, 0}, destino[2] = {0, 0};
const int PINES[2] = {PIN_S1, PIN_S2};
int joyCentro[2] = {3260, 3310};    // centro medido del joystick de la compañera (a 5 V); con 3V3 sería ~2048. "cal" lo reajusta
bool invertir[2] = {false, false};  // x, y
bool desdeWeb = false;              // el último dato vino de la página (valores -1..1)
float webX = 0, webY = 0;
int ultimoX = 2048, ultimoY = 2048, ultimoSw = 1;
int meta = -1;                      // última lectura del sensor (para avisar solo cuando cambia)
int metaActivo = LOW;               // valor del sensor cuando detecta la canica ("im" lo invierte)
bool gano = false;                  // ya llegó a la meta (se reinicia con el botón o "r")
uint32_t tMetaCambio = 0;
uint32_t tSerial = 0;               // último dato de joystick que llegó por el cable USB
uint32_t ultimoDato = 0, nDatos = 0, tPrev = 0, tReconexion = 0, tInforme = 0;

WiFiClient red;
IPAddress ipBroker;            // última IP buena del broker (si el DNS falla al reconectar, se usa esta)
PubSubClient mqtt(red);

// ---------- servos ----------
uint32_t duty(float ang) {
  float us = 500 + constrain(ang, 0, 180) * (2400 - 500) / 180.0;
  return (uint32_t)(us * ((1 << RES) - 1) / 20000);
}

void mover(float dt) {
  float paso = velocidad * dt;
  for (int i = 0; i < 2; i++) {
    if (isnan(destino[i])) destino[i] = 0;
    if (isnan(actual[i])) actual[i] = 0;
    actual[i] += constrain(destino[i] - actual[i], -paso, paso);
    ledcWrite(PINES[i], duty(centro[i] + actual[i]));
  }
}

// Lectura del ADC (0-4095) -> inclinación en grados, con zona muerta y centro calibrado.
float aInclinacion(int raw, int eje) {
  int d = raw - joyCentro[eje];
  if (abs(d) < ZONA_MUERTA) return 0;
  float rango = d > 0 ? 4095 - joyCentro[eje] - ZONA_MUERTA : joyCentro[eje] - ZONA_MUERTA;
  float f = (d > 0 ? d - ZONA_MUERTA : d + ZONA_MUERTA) / max(rango, 1.0f);
  f = constrain(f, -1.0f, 1.0f);
  return (invertir[eje] ? -f : f) * limite;
}

void aplicarJoystick() {
  if (ultimoSw == 0) { destino[0] = destino[1] = 0; if (gano) reiniciar(); return; }   // botón: centrar y nueva partida
  if (desdeWeb) {                                               // la página ya manda -1..1
    destino[0] = (invertir[1] ? -webY : webY) * limite;
    destino[1] = (invertir[0] ? -webX : webX) * limite;
    return;
  }
  destino[0] = aInclinacion(ultimoY, 1);                        // Y del joystick -> S1 (marco)
  destino[1] = aInclinacion(ultimoX, 0);                        // X del joystick -> S2 (laberinto)
}

// ---------- meta ----------
void publicarEstado(const char* estado) {
  if (mqtt.connected()) mqtt.publish(TEMA_ESTADO, (String("{\"estado\":\"") + estado + "\"}").c_str());
}

void reiniciar() {
  gano = false;
  digitalWrite(PIN_LED, HIGH);
  Serial.println(">>> Nueva partida");
  publicarEstado("jugando");
}

// La canica tiene que quedarse 150 ms frente al sensor (evita falsos disparos por ruido o un rebote).
const bool USAR_META = true;    // sensor de meta activo: al detectar la canica publica {"estado":"meta"} (la página muestra la victoria)
void revisarMeta() {
  int m = digitalRead(PIN_META);
  if (m != meta) { meta = m; tMetaCambio = millis(); Serial.printf(">>> sensor meta: %d (%s)\n", m, m == metaActivo ? "detecta" : "libre"); }
  if (!gano && meta == metaActivo && millis() - tMetaCambio > 150) {
    gano = true;
    digitalWrite(PIN_LED, LOW);     // LED interno encendido
    destino[0] = destino[1] = 0;
    Serial.println(">>> ¡GANASTE! (botón del joystick o \"r\" para jugar otra vez)");
    publicarEstado("meta");
  }
  static uint32_t tRepetir = 0;                                 // mientras siga ganado, se repite cada 5 s
  if (gano && millis() - tRepetir > 5000) { tRepetir = millis(); publicarEstado("meta"); }   // (para celulares que se conectan tarde)
}

// ---------- MQTT ----------
void alRecibir(char* tema, byte* datos, unsigned int largo) {
  if (JOY_LOCAL || SECUENCIA) return;                           // pruebas locales: se ignora el broker
  JsonDocument doc;
  if (deserializeJson(doc, datos, largo)) return;               // mensaje malformado: ignorar
  if (doc["x"].isNull() || doc["y"].isNull()) return;           // enteros o decimales: los dos sirven
  desdeWeb = strcmp(tema, TEMA_WEB) == 0;
  if (desdeWeb) {
    webX = constrain(doc["x"].as<float>(), -1.0f, 1.0f);
    webY = constrain(doc["y"].as<float>(), -1.0f, 1.0f);
  } else {
    ultimoX = doc["x"]; ultimoY = doc["y"];
  }
  ultimoSw = doc["sw"] | 1;
  ultimoDato = millis();
  nDatos++;
  aplicarJoystick();
  Serial.printf("[%5lu.%03lu] rx %s x=%.2f y=%.2f sw=%d -> S1 %+.1f S2 %+.1f\n", millis() / 1000, millis() % 1000, tema,
                                      desdeWeb ? webX : (float)ultimoX, desdeWeb ? webY : (float)ultimoY, ultimoSw, destino[0], destino[1]);
}

void conectar() {
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  if (millis() - tReconexion < 1000) return;                    // reintento cada 1 s
  tReconexion = millis();
  { ip_addr_t d; IP_ADDR4(&d, 8, 8, 8, 8); dns_setserver(0, &d); IP_ADDR4(&d, 1, 1, 1, 1); dns_setserver(1, &d); }   // DNS de Google/Cloudflare (el del extensor fallaba)
  IPAddress ip;
  if (WiFi.hostByName(MQTT_BROKER, ip) && ip != IPAddress(0, 0, 0, 0)) ipBroker = ip;
  if (ipBroker != IPAddress(0, 0, 0, 0)) mqtt.setServer(ipBroker, MQTT_PORT);
  String id = "Laberinto-G7-" + String((uint32_t)ESP.getEfuseMac(), HEX) + "-" + String(random(1000, 9999));
  Serial.printf("MQTT: conectando a %s... ", MQTT_BROKER);
  if (mqtt.connect(id.c_str())) {
    mqtt.subscribe(MQTT_TOPIC);        // SOLO el joystick de la compañera (x, y crudos 0-4095); la página web no se escucha
    Serial.printf("conectado, escuchando solo %s\n", MQTT_TOPIC);
  } else {
    Serial.printf("falló (rc=%d)\n", mqtt.state());
  }
}

// ---------- serial ----------
bool numero(const String& s, float& v) {
  if (s.length() == 0 || s.length() > 6) return false;
  int ini = (s[0] == '-' || s[0] == '+') ? 1 : 0;
  if (ini == (int)s.length()) return false;
  for (int k = ini; k < (int)s.length(); k++) if (!isDigit(s[k]) && s[k] != '.') return false;
  v = s.toFloat();
  return true;
}

void estado() {
  Serial.printf("META %d%s | WiFi %s (%d dBm) | MQTT %s | joy x=%d y=%d sw=%d (%s) | S1 %+.1f° S2 %+.1f° | lim ±%.0f° vel %.0f°/s | centro joy %d,%d inv %d%d\n",
                digitalRead(PIN_META), gano ? " GANO" : "", WiFi.status() == WL_CONNECTED ? "ok" : (WiFi.status() == WL_NO_SSID_AVAIL ? "NO (no encuentra la red)" : WiFi.status() == WL_CONNECT_FAILED ? "NO (clave incorrecta?)" : "NO (conectando)"), WiFi.RSSI(), mqtt.connected() ? "ok" : "NO",
                ultimoX, ultimoY, ultimoSw, millis() - ultimoDato < SIN_DATOS_MS ? "llegando" : "SIN DATOS",
                destino[0], destino[1], limite, velocidad, joyCentro[0], joyCentro[1], invertir[0], invertir[1]);
}

void comandos() {
  if (!Serial.available()) return;
  String c = Serial.readStringUntil('\n');
  c.trim(); c.toLowerCase();
  if (c.length() == 0) return;
  float jx, jy; int jsw;
  if (c[0] == 'j' && sscanf(c.c_str(), "j %f %f %d", &jx, &jy, &jsw) == 3) {   // joystick por USB (página web)
    desdeWeb = true;
    webX = constrain(jx, -1.0f, 1.0f); webY = constrain(jy, -1.0f, 1.0f);
    ultimoSw = jsw; ultimoDato = tSerial = millis(); nDatos++;
    aplicarJoystick();
    return;                                                     // sin respuesta: llegan 20 por segundo
  }
  float v;
  if (c == "p") {
  } else if (c == "im") {
    metaActivo = !metaActivo; meta = -1;
  } else if (c == "r") {
    reiniciar();
  } else if (c == "cal") {
    joyCentro[0] = ultimoX; joyCentro[1] = ultimoY;
    Serial.printf("Centro del joystick: x=%d y=%d\n", ultimoX, ultimoY);
  } else if (c == "ix" || c == "iy") {
    int e = c[1] == 'x' ? 0 : 1; invertir[e] = !invertir[e];
  } else if (c[0] == 't' && c.length() > 2 && (c[1] == 'x' || c[1] == 'y') && numero(c.substring(2), v)) {
    centro[c[1] == 'x' ? 0 : 1] = constrain(90 + v, 60, 120);
  } else if (c[0] == 'l' && numero(c.substring(1), v)) {
    limite = constrain(v, 1, 12);
  } else if (c[0] == 'v' && numero(c.substring(1), v)) {
    velocidad = constrain(v, 5, 300);
  } else {
    Serial.printf("IGNORADO: '%s'\n", c.c_str());
    return;
  }
  aplicarJoystick();
  estado();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  for (int i = 0; i < 2; i++) { ledcAttach(PINES[i], FREQ, RES); ledcWrite(PINES[i], duty(centro[i])); }
  if (SECUENCIA) { limite = 85; velocidad = 120; }
  if (SERVOS_SUELTOS) { limite = 85; velocidad = 300; }
  if (JOY_LOCAL) {                                          // servos sueltos: recorrido y velocidad al máximo
    limite = 85; velocidad = 300;
    long sx = 0, sy = 0;
    for (int k = 0; k < 32; k++) { sx += analogRead(JOY_X); sy += analogRead(JOY_Y); delay(2); }
    joyLocalCentro[0] = sx / 32; joyLocalCentro[1] = sy / 32;
    for (int e = 0; e < 2; e++) if (joyLocalCentro[e] < 1000 || joyLocalCentro[e] > 3100) joyLocalCentro[e] = 2048;   // centro absurdo: usar el teórico
    Serial.printf("Joystick local en GPIO%d/%d, centro %d/%d\n", JOY_X, JOY_Y, joyLocalCentro[0], joyLocalCentro[1]);
  }
  pinMode(PIN_META, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);      // apagado
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setTxPower(WIFI_POWER_13dBm);    // probado en esta placa: 8,5 y 11 no conectan; 13 va bien (junto al router: 120/120 pings)
  WiFi.setSleep(false);                 // sin ahorro de energía: menos latencia y menos cortes
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setKeepAlive(5);                 // detecta rápido una conexión muerta
  mqtt.setSocketTimeout(2);
  mqtt.setCallback(alRecibir);
  Serial.printf("LISTO laberinto_mqtt  (Wi-Fi '%s')\n", WIFI_SSID);
  tPrev = millis();
}

// Joystick local: ADC -> -1..1 con zona muerta del 8 %, y se usa igual que los datos de la página.
float normalizar(int raw, int c) {
  c = constrain(c, 1000, 3100);                                 // evita dividir por cero
  float f = raw >= c ? (float)(raw - c) / (4095 - c) : (float)(raw - c) / c;
  if (fabs(f) < 0.08) return 0;
  return constrain(f, -1.0f, 1.0f);
}
void leerJoyLocal() {
  int rx = 0, ry = 0;
  for (int k = 0; k < 4; k++) { rx += analogRead(JOY_X); ry += analogRead(JOY_Y); }
  ultimoX = rx / 4; ultimoY = ry / 4;
  webX = normalizar(ultimoX, joyLocalCentro[0]);
  webY = normalizar(ultimoY, joyLocalCentro[1]);
  desdeWeb = true; ultimoSw = 1; ultimoDato = millis(); nDatos++;
  aplicarJoystick();
  static uint32_t tLog = 0;
  if (millis() - tLog >= 250) { tLog = millis(); Serial.printf("JOY  x=%4d y=%4d  ->  %+.2f %+.2f  ->  S1 %+5.1f°  S2 %+5.1f°\n", ultimoX, ultimoY, webX, webY, destino[0], destino[1]); }
}

// Secuencia de prueba: cada paso dura 2 s (S1, S2 en grados). Se repite sin fin.
const float PASOS[][2] = {{0,0},{85,0},{-85,0},{0,0},{0,85},{0,-85},{0,0},{45,45},{-45,-45},{45,-45},{-45,45},{0,0}};
const char* NOMBRES[] = {"centro","S1 al máximo +","S1 al máximo -","centro","S2 al máximo +","S2 al máximo -","centro","ambos +45","ambos -45","S1 +45 / S2 -45","S1 -45 / S2 +45","centro"};
void secuencia() {
  static uint32_t t = 0; static int i = -1;
  const int N = sizeof(PASOS) / sizeof(PASOS[0]);
  if (i < 0 || millis() - t >= 2000) {
    t = millis(); i = (i + 1) % N;
    destino[0] = PASOS[i][0]; destino[1] = PASOS[i][1];
    Serial.printf("SEC  paso %2d/%d: %-18s S1 %+5.1f°  S2 %+5.1f°\n", i + 1, N, NOMBRES[i], destino[0], destino[1]);
  }
  ultimoDato = millis();                                        // que no lo centre por "sin datos"
}

void loop() {
  static bool wifiAntes = false;
  bool wifiAhora = WiFi.status() == WL_CONNECTED;
  if (wifiAhora != wifiAntes) {
    Serial.println(wifiAhora ? "Wi-Fi conectado, IP " + WiFi.localIP().toString() : String("Wi-Fi desconectado"));
    wifiAntes = wifiAhora;
  }
  if (USAR_META) revisarMeta();
  if (millis() - tSerial > 3000) conectar();   // mientras manden por USB no se intenta el broker (conectar puede trabar varios segundos)
  mqtt.loop();
  comandos();

  uint32_t ahora = millis();
  if (ahora - ultimoDato > SIN_DATOS_MS) destino[0] = destino[1] = 0;   // sin control: al centro
  if (JOY_LOCAL && ahora - tPrev >= 20) leerJoyLocal();
  if (SECUENCIA) secuencia();
  if (ahora - tPrev >= 20) { mover((ahora - tPrev) / 1000.0); tPrev = ahora; }
  if (ahora - tInforme >= 2000) {                                       // informe cada 2 s
    tInforme = ahora;
    if (nDatos) Serial.printf("[%lu datos] ", nDatos);
    estado();
  }
}
