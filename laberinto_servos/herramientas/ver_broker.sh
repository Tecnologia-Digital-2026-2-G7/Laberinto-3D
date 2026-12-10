#!/bin/bash
# Muestra en vivo todo lo que llega al broker en los temas del laberinto (se reconecta solo).
cd "$(dirname "$0")"
while true; do
  python3 -u escuchar_mqtt.py 'tecdigital/g7/#' 86400
  echo "-- reconectando al broker --"; sleep 2
done
