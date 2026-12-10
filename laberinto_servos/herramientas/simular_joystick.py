"""Simula el control: publica {"x","y","sw"} cada 200 ms en el tema del joystick (MQTT 3.1.1 sin librerías)."""
import math
import socket
import time

HOST, TEMA = "broker.emqx.io", "esp32c3/joystick_01/data"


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
c = cad("MQTT") + bytes([4, 2]) + (60).to_bytes(2, "big") + cad("simulador-joy-%d" % (time.time() % 100000))
s.sendall(bytes([0x10]) + largo(len(c)) + c)
s.recv(4)


def pub(x, y, sw=1, seg=1.0):
    fin = time.time() + seg
    while time.time() < fin:
        m = cad(TEMA) + ('{"x":%d,"y":%d,"sw":%d}' % (x, y, sw)).encode()
        s.sendall(bytes([0x30]) + largo(len(m)) + m)
        time.sleep(0.2)


pasos = [("centro", 2048, 2048, 1, 1.5), ("Y arriba", 2048, 4095, 1, 2), ("Y abajo", 2048, 0, 1, 2),
         ("centro", 2048, 2048, 1, 1.5), ("X derecha", 4095, 2048, 1, 2), ("X izquierda", 0, 2048, 1, 2),
         ("diagonal", 4095, 4095, 1, 2), ("botón", 4095, 4095, 0, 1.5)]
for nombre, x, y, sw, seg in pasos:
    print(nombre, flush=True)
    pub(x, y, sw, seg)
print("círculo", flush=True)
t0 = time.time()
while time.time() - t0 < 8:
    a = (time.time() - t0) / 4 * 2 * math.pi
    pub(int(2048 + 2047 * math.sin(a)), int(2048 + 2047 * math.cos(a)), 1, 0.2)
print("deja de enviar (debe volver solo al centro)", flush=True)
s.close()
