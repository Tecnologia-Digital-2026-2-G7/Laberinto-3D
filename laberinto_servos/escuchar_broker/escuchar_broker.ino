// La ESP32-C3 se suscribe a los temas del laberinto e imprime por serial todo lo que le llega.
// No mueve los servos. Sirve para ver qué recibe la ESP (y con cuánto retraso) en una terminal.
//
//   broker.emqx.io:1883   tema "tecdigital/g7/#"
//   Cada mensaje:  [segundos.ms] #n  tema  carga
//   Cada 5 s:      estado del Wi-Fi, señal y mensajes por segundo.

#include <WiFi.h>
#include <PubSubClient.h>
#include <lwip/dns.h>
#include "wifi_clave.h"

const char* BROKER = "broker.emqx.io";
const int   PUERTO = 1883;
const char* TEMAS  = "tecdigital/g7/#";
const int   PIN_LED = 8;                 // LED azul: parpadea con cada mensaje (se enciende con LOW)

WiFiClient red;
PubSubClient mqtt(red);
IPAddress ipBroker;
uint32_t n = 0, nAntes = 0, reconex = 0, tIntento = 0, tInforme = 0, tCaida = 0, tLed = 0;
bool estabaConectado = false;

void usarDnsPublico() { ip_addr_t d; IP_ADDR4(&d, 8, 8, 8, 8); dns_setserver(0, &d); IP_ADDR4(&d, 1, 1, 1, 1); dns_setserver(1, &d); }

void alRecibir(char* tema, byte* datos, unsigned int largo) {
  n++;
  uint32_t t = millis();
  Serial.printf("[%5lu.%03lu] #%-5lu %-32s %.*s\n", t / 1000, t % 1000, n, tema, largo, (const char*)datos);
  digitalWrite(PIN_LED, LOW); tLed = t;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setTxPower(WIFI_POWER_13dBm);
  mqtt.setServer(BROKER, PUERTO);
  mqtt.setCallback(alRecibir);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(5);
  mqtt.setSocketTimeout(2);
  Serial.printf("LISTO escuchar_broker  (red '%s', broker %s, temas %s)\n", WIFI_SSID, BROKER, TEMAS);
}

void loop() {
  static wl_status_t antes = WL_IDLE_STATUS;
  wl_status_t ahora = WiFi.status();
  if (ahora != antes) {
    if (ahora == WL_CONNECTED) Serial.printf("Wi-Fi conectado, señal %d dBm\n", WiFi.RSSI());
    else if (ahora == WL_NO_SSID_AVAIL) Serial.println("Wi-Fi: no encuentra la red (¿2,4 GHz? ¿nombre exacto?)");
    else if (ahora == WL_CONNECT_FAILED) Serial.println("Wi-Fi: falló la conexión (¿clave?)");
    else if (antes == WL_CONNECTED) Serial.println("Wi-Fi desconectado");
    antes = ahora;
  }
  if (tLed && millis() - tLed > 20) { digitalWrite(PIN_LED, HIGH); tLed = 0; }
  if (ahora != WL_CONNECTED) return;

  if (estabaConectado && !mqtt.connected()) { estabaConectado = false; tCaida = millis(); Serial.printf("MQTT: se cayó la conexión (rc=%d)\n", mqtt.state()); }
  if (!mqtt.connected() && millis() - tIntento > 1000) {
    tIntento = millis();
    usarDnsPublico();                                     // el DNS del repetidor no le resuelve a la ESP
    IPAddress ip;
    if (WiFi.hostByName(BROKER, ip) && ip != IPAddress(0, 0, 0, 0)) ipBroker = ip;
    if (ipBroker != IPAddress(0, 0, 0, 0)) mqtt.setServer(ipBroker, PUERTO);
    String id = "escucha-g7-" + String((uint32_t)ESP.getEfuseMac(), HEX) + "-" + String(random(1000, 9999));
    Serial.print("MQTT: conectando... ");
    if (mqtt.connect(id.c_str())) {
      mqtt.subscribe(TEMAS);
      estabaConectado = true;
      if (tCaida) { reconex++; Serial.printf("conectado (estuvo %lu s sin conexión), escuchando %s\n", (millis() - tCaida) / 1000, TEMAS); }
      else Serial.printf("conectado, escuchando %s\n", TEMAS);
    } else Serial.printf("falló (rc=%d)\n", mqtt.state());
  }
  mqtt.loop();

  if (millis() - tInforme >= 5000) {
    tInforme = millis();
    Serial.printf("---- Wi-Fi %d dBm | MQTT %s | %lu mensajes (%.1f/s) | reconexiones %lu\n",
                  WiFi.RSSI(), mqtt.connected() ? "ok" : "NO", n, (n - nAntes) / 5.0, reconex);
    nAntes = n;
  }
}
