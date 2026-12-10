// Prueba de conexión: la ESP32-C3 se conecta al Wi-Fi y al broker y publica un "ping" cada segundo.
//
//   broker.emqx.io:1883   tema "tecdigital/g7/laberinto/ping"
//   {"n":12,"rssi":-45,"seg":13,"reconex":0}
//     n       = número de ping (si salta números, se perdieron mensajes)
//     rssi    = señal Wi-Fi en dBm (-30 excelente, -60 bien, -70 débil, -80 malo)
//     seg     = segundos desde que se encendió
//     reconex = cuántas veces tuvo que reconectarse al broker
//
// El LED azul de la placa parpadea en cada ping enviado. La clave del Wi-Fi la pone subir.sh (desde .env).

#include <WiFi.h>
#include <PubSubClient.h>
#include <esp_wifi.h>
#include <lwip/dns.h>
#include "wifi_clave.h"

const char* BROKER = "broker.emqx.io";
const int   PUERTO = 1883;
const char* TEMA   = "tecdigital/g7/laberinto/ping";
const int   PIN_LED = 8;                 // LED azul de la SuperMini (se enciende con LOW)

WiFiClient red;
PubSubClient mqtt(red);
uint32_t n = 0, reconex = 0, tPing = 0, tIntento = 0, tCaida = 0;
IPAddress ipBroker;             // se guarda la IP del broker: si el DNS falla al reconectar, se usa la última buena
bool estabaConectado = false;

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  WiFi.mode(WIFI_STA);
  // esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G);   // sin 802.11n: algunos routers dan cortes con la C3
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setTxPower(WIFI_POWER_13dBm);
  mqtt.setServer(BROKER, PUERTO);
  mqtt.setKeepAlive(5);        // detecta en ~5 s una conexión muerta (antes 30)
  mqtt.setSocketTimeout(2);
  red.setTimeout(2);           // la ESP no se queda esperando más de 2 s un envío trabado
  Serial.printf("LISTO wifi_ping  (red '%s', broker %s)\n", WIFI_SSID, BROKER);
}

void loop() {
  static wl_status_t antes = WL_IDLE_STATUS;
  wl_status_t ahora = WiFi.status();
  if (ahora != antes) {
    if (ahora == WL_CONNECTED) { ip_addr_t d; IP_ADDR4(&d, 8, 8, 8, 8); dns_setserver(0, &d); IP_ADDR4(&d, 1, 1, 1, 1); dns_setserver(1, &d); }   // DNS de Google/Cloudflare: el del extensor no le resuelve a la ESP
    if (ahora == WL_CONNECTED) Serial.printf("Wi-Fi conectado, IP %s, señal %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    else if (ahora == WL_NO_SSID_AVAIL) Serial.println("Wi-Fi: no encuentra la red (¿2,4 GHz? ¿nombre exacto?)");
    else if (ahora == WL_CONNECT_FAILED) Serial.println("Wi-Fi: falló la conexión (¿clave?)");
    else if (antes == WL_CONNECTED) Serial.println("Wi-Fi desconectado");
    antes = ahora;
  }
  if (ahora != WL_CONNECTED) return;

  if (estabaConectado && !mqtt.connected()) { estabaConectado = false; tCaida = millis(); Serial.printf("MQTT: se cayó la conexión (rc=%d)\n", mqtt.state()); }
  if (!mqtt.connected() && millis() - tIntento > 1000) {
    tIntento = millis();
    { ip_addr_t d; IP_ADDR4(&d, 8, 8, 8, 8); dns_setserver(0, &d); IP_ADDR4(&d, 1, 1, 1, 1); dns_setserver(1, &d); }   // el extensor vuelve a poner su DNS al renovar
    String id = "ping-g7-" + String((uint32_t)ESP.getEfuseMac(), HEX) + "-" + String(random(1000, 9999));
    IPAddress ip;
    if (WiFi.hostByName(BROKER, ip) && ip != IPAddress(0, 0, 0, 0)) ipBroker = ip;
    if (ipBroker != IPAddress(0, 0, 0, 0)) mqtt.setServer(ipBroker, PUERTO);
    Serial.printf("MQTT: conectando a %s (%s)... ", BROKER, ipBroker.toString().c_str());
    if (mqtt.connect(id.c_str())) {
      estabaConectado = true;
      if (n) { reconex++; Serial.printf("conectado (estuvo %lu s sin conexión)\n", (millis() - tCaida) / 1000); }
      else Serial.println("conectado");
    }
    else Serial.printf("falló (rc=%d)\n", mqtt.state());
  }
  mqtt.loop();

  if (mqtt.connected() && millis() - tPing >= 1000) {
    tPing = millis();
    n++;
    char msg[96];
    snprintf(msg, sizeof msg, "{\"n\":%lu,\"rssi\":%d,\"seg\":%lu,\"reconex\":%lu}", n, WiFi.RSSI(), millis() / 1000, reconex);
    bool ok = mqtt.publish(TEMA, msg);
    Serial.printf("%s %s\n", ok ? "ping" : "ERROR al publicar", msg);
    digitalWrite(PIN_LED, LOW); delay(30); digitalWrite(PIN_LED, HIGH);
  }
}
