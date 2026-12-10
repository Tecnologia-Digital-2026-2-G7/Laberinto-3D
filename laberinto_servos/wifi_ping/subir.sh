#!/bin/bash
# Genera wifi_clave.h a partir de .env, compila y sube a la ESP32-C3. No imprime la clave.
# Uso:  ./subir.sh [puerto]        (por defecto /dev/ttyACM0)
set -e
cd "$(dirname "$0")"
ENV=../laberinto_mqtt/.env   # misma red que el laberinto
[ -f $ENV ] || { echo "Falta .env (WIFI_SSID=... y WIFI_PASSWORD=...)"; exit 1; }

valor() { grep -m1 "^$1=" $ENV | cut -d= -f2-; }
esc() { printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g'; }   # escapar \ y " para C
SSID=$(valor WIFI_SSID)
PASS=$(valor WIFI_PASSWORD)
[ -n "$SSID" ] && [ -n "$PASS" ] || { echo ".env incompleto"; exit 1; }

umask 077
cat > wifi_clave.h <<EOF
// Generado por subir.sh desde .env: NO subir al repositorio.
#pragma once
const char* WIFI_SSID     = "$(esc "$SSID")";
const char* WIFI_PASSWORD = "$(esc "$PASS")";
EOF
unset PASS
echo "wifi_clave.h generado para la red '$SSID'"

FQBN=esp32:esp32:esp32c3:CDCOnBoot=cdc
arduino-cli compile --fqbn $FQBN . | grep -E "Sketch uses|error" || true
arduino-cli upload -p "${1:-/dev/ttyACM0}" --fqbn $FQBN . | tail -1
