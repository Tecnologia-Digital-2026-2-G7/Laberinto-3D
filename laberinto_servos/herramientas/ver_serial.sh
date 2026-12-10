#!/bin/bash
# Muestra todo lo que la ESP escribe por el puerto serial (oculta líneas con la clave). Espera si la ESP no está.
P=${1:-/dev/ttyACM0}
echo "Leyendo $P  (Ctrl+C para salir)"
while true; do
  if [ -e "$P" ]; then
    stty -F "$P" 115200 raw -echo -hupcl 2>/dev/null
    grep --line-buffered -a -v -i -E "pass|clave" "$P" 2>/dev/null
  fi
  echo "-- esperando la ESP --"; sleep 1
done
