#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>

const char* WIFI_SSID     = "Familia_Suarez_PLUS";
const char* WIFI_PASSWORD = "Eris135@";

const char* MQTT_BROKER   = "broker.hivemq.com";
const int   MQTT_PORT     = 1883;
const char* MQTT_TOPIC    = "esp32c3/joystick_01/data";

const int PIN_VRX = 0; 
const int PIN_VRY = 1; 
const int PIN_SW  = 2; 

struct JoystickData {
  int x;
  int y;
  int sw;
};

QueueHandle_t joystickQueue;

WiFiClient espClient;
PubSubClient mqttClient(espClient);

void ensureConnections() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.print("Conectando a Wi-Fi");
    
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);

    while (WiFi.status() != WL_CONNECTED) {
      vTaskDelay(pdMS_TO_TICKS(500));
      Serial.print(".");
    }
    Serial.printf("\nWi-Fi conectado! IP: %s\n", WiFi.localIP().toString().c_str());
  }

  while (!mqttClient.connected()) {
    String clientId = "ESP32C3-Joy-" + String((uint32_t)ESP.getEfuseMac(), HEX) + "-" + String(random(1000, 9999));
    Serial.printf("Conectando al broker MQTT (%s)... ", MQTT_BROKER);

    if (mqttClient.connect(clientId.c_str())) {
      Serial.println("Conectado!");
    } else {
      Serial.printf("Falló (rc=%d), reintentando en 3s...\n", mqttClient.state());
      vTaskDelay(pdMS_TO_TICKS(3000));
    }
  }
}

void tareaJoystick(void *pvParameters) {
  pinMode(PIN_SW, INPUT_PULLUP);
  analogReadResolution(12); // Rango de 0 a 4095

  JoystickData datos;

  for (;;) {
    datos.x  = analogRead(PIN_VRX);
    datos.y  = analogRead(PIN_VRY);
    datos.sw = digitalRead(PIN_SW);

    // Serial.printf("X: %d | Y: %d | SW: %d\n", datos.x, datos.y, datos.sw);

    xQueueOverwrite(joystickQueue, &datos);
    vTaskDelay(pdMS_TO_TICKS(50)); 
  }
}

void tareaMQTT(void *pvParameters) {
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);

  JoystickData datosAEnviar;
  char payload[64];
  TickType_t ultimoEnvio = 0;
  const TickType_t intervaloEnvio = pdMS_TO_TICKS(200);

  for (;;) {
    ensureConnections();
    mqttClient.loop();

    if ((xTaskGetTickCount() - ultimoEnvio) >= intervaloEnvio) {
      if (xQueuePeek(joystickQueue, &datosAEnviar, 0) == pdTRUE) {
        snprintf(payload, sizeof(payload), "{\"x\":%d,\"y\":%d,\"sw\":%d}", 
                 datosAEnviar.x, datosAEnviar.y, datosAEnviar.sw);

        if (mqttClient.publish(MQTT_TOPIC, payload)) {
          Serial.printf("[MQTT] Enviado: %s\n", payload);
        } else {
          Serial.println("[MQTT] Error al publicar");
        }
        ultimoEnvio = xTaskGetTickCount();
      }
    }

    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);

  joystickQueue = xQueueCreate(1, sizeof(JoystickData));

  if (joystickQueue != NULL) {
    xTaskCreate(tareaJoystick, "JoystickTask", 4096, NULL, 2, NULL);
    xTaskCreate(tareaMQTT,     "MQTTTask",     6144, NULL, 1, NULL);
  }
}

void loop() {
  vTaskDelay(portMAX_DELAY);
}