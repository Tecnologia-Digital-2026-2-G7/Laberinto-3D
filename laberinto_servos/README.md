# Laberinto con servos (receptor)

ESP32-C3 SuperMini que inclina el laberinto con dos servos SG90 sobre un cardán, controlada por MQTT.

## Conexión

| | |
|---|---|
| Broker | `broker.emqx.io`, puerto 1883 (navegador: `wss://broker.emqx.io:8084/mqtt`) |
| Tema que escucha la ESP | `esp32c3/joystick_01/data` — `{"x":0-4095,"y":0-4095,"sw":0|1}` (el joystick de `recibir_joystick`) |
| Tema que publica la ESP | `tecdigital/g7/laberinto/estado` — `{"estado":"meta"}` al llegar a la meta, `{"estado":"jugando"}` al reiniciar |
| Tema de la página web | `tecdigital/g7/laberinto/control` — `{"x":-1..1,"y":-1..1,"sw":0|1}` (hoy la ESP no lo escucha) |

Pines (protoboard): servo S1 = GPIO0, servo S2 = GPIO1, sensor de meta = GPIO21 (0 = detecta), LED interno = GPIO8.
En la PCB final: servos GPIO5/GPIO6, sensor GPIO10.

## Carpetas

- `laberinto_mqtt/`: firmware principal. Opciones al inicio del archivo: `SERVOS_SUELTOS` (±85° para pruebas; `false` = ±12° montado en el cardán), `USAR_META`, `JOY_LOCAL`, `SECUENCIA`.
- `control_movil/`: control web para celular (palanca, botón y pantalla de victoria con música).
- `control_web/`: control web para computador (WASD) o por cable USB (Web Serial).
- `cardan_test/`: prueba de los servos por serial.
- `wifi_ping/`, `escuchar_broker/`: pruebas de conexión Wi-Fi y MQTT.
- `herramientas/`: escuchar el broker, simular el joystick, ver el serial.

## Subir el firmware

La clave del Wi-Fi no va en el código: `./poner_wifi.sh` la guarda en `.env`, y `./subir.sh` genera `wifi_clave.h`, compila y sube
(`arduino-cli`, placa `esp32:esp32:esp32c3:CDCOnBoot=cdc`, librerías PubSubClient y ArduinoJson). `.env` y `wifi_clave.h` no se suben al repositorio.
