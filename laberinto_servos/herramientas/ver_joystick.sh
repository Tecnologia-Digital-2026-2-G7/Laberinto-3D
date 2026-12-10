#!/bin/bash
# Muestra en vivo lo que la ESP lee del joystick local (líneas "JOY"), la secuencia de prueba ("SEC") y el centro medido al encender.
P=${1:-/dev/ttyACM0}
echo "Leyendo $P  (Ctrl+C para salir)"
while true; do
  if [ -e "$P" ]; then
    stty -F "$P" 115200 raw -echo -hupcl 2>/dev/null
    grep --line-buffered -a -E "^JOY|^SEC|Joystick local" "$P" 2>/dev/null
  fi
  echo "-- esperando la ESP --"; sleep 1
done
