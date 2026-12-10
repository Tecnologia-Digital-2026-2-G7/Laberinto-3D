#!/bin/bash
# Pide la red y la clave del Wi-Fi (la clave no se ve ni queda en el historial) y las guarda en .env.
cd "$(dirname "$0")"
read -rp  "Red Wi-Fi (2,4 GHz): " SSID
[ -n "$SSID" ] || { echo "Falta el nombre de la red"; exit 1; }
read -rsp "Clave del Wi-Fi: " PASS; echo
[ -n "$PASS" ] || { echo "Clave vacía: no se guardó nada"; exit 1; }
umask 077
printf 'WIFI_SSID=%s\nWIFI_PASSWORD=%s\n' "$SSID" "$PASS" > .env
unset PASS
echo "Guardado en .env ($(wc -c < .env) bytes) para la red '$SSID'"
