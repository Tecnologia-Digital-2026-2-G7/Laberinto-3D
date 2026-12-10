"""Suscriptor MQTT 3.1.1 mínimo (sin librerías): escucha un tema unos segundos e imprime lo que llega."""
import os
import socket
import sys
import time

# BROKER=broker.hivemq.com python3 escuchar_mqtt.py ...  para escuchar HiveMQ
HOST, TEMA = os.environ.get("BROKER", "broker.emqx.io"), (sys.argv[1] if len(sys.argv) > 1 else "esp32c3/#")
SEG = float(sys.argv[2]) if len(sys.argv) > 2 else 1e9   # sin segundos: escucha hasta Ctrl+C


def largo(n):
    out = b""
    while True:
        d, n = n % 128, n // 128
        out += bytes([d | (0x80 if n else 0)])
        if not n:
            return out


def cad(s):
    b = s.encode()
    return len(b).to_bytes(2, "big") + b


s = socket.create_connection((HOST, 1883), timeout=5)
cuerpo = cad("MQTT") + bytes([4, 2]) + (60).to_bytes(2, "big") + cad("escucha-prueba-%d" % (time.time() % 100000))
s.sendall(bytes([0x10]) + largo(len(cuerpo)) + cuerpo)
cuerpo = (1).to_bytes(2, "big") + cad(TEMA) + b"\x00"
s.sendall(bytes([0x82]) + largo(len(cuerpo)) + cuerpo)

fin, buf, n = time.time() + SEG, b"", 0
s.settimeout(0.5)
while time.time() < fin:
    try:
        d = s.recv(4096)
        if not d:
            break
        buf += d
    except socket.timeout:
        continue
    while len(buf) >= 2:
        mult, val, i = 1, 0, 1
        while True:
            if i >= len(buf):
                break
            b = buf[i]; val += (b & 127) * mult; mult *= 128; i += 1
            if not b & 128:
                break
        if len(buf) < i + val:
            break
        tipo, pkt = buf[0] >> 4, buf[i:i + val]
        buf = buf[i + val:]
        if tipo == 3:
            lt = int.from_bytes(pkt[:2], "big")
            n += 1
            print(time.strftime("%H:%M:%S"), pkt[2:2 + lt].decode(), "  ", pkt[2 + lt:].decode(errors="replace"), flush=True)
print("mensajes recibidos:", n)
