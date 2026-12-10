"""Hace de operador sin teclado: manda palancas y ordenes al modelo de vuelo del dron (127.0.0.1:49022).

    python Pendiente/dron/operador_prueba.py "5:orden=despegar;20:cabeceo=1;28:cabeceo=0;40:orden=casa"

Cada parte es "segundo:eje=valor" u "orden=nombre"; los ejes se quedan hasta que se cambian. Para probar y grabar videos
sin tocar el teclado (la vista de Unreal manda a la vez sus palancas en el centro: por eso aqui se envia 120 veces/s).
"""
import json
import socket
import sys
import time

guion = []
for parte in sys.argv[1].split(";"):
    t, resto = parte.split(":", 1)
    guion.append((float(t), dict(x.split("=") for x in resto.split(","))))
guion.sort(key=lambda x: x[0])
fin = float(sys.argv[2]) if len(sys.argv) > 2 else guion[-1][0] + 2.0
ejes = {"gases": 0.0, "guinada": 0.0, "cabeceo": 0.0, "alabeo": 0.0, "camara": 0.0}
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
t0 = time.perf_counter()
while True:
    t = time.perf_counter() - t0
    if t > fin:
        break
    orden = ""
    while guion and guion[0][0] <= t:
        for k, v in guion.pop(0)[1].items():
            if k == "orden":
                orden = v
            else:
                ejes[k] = float(v)
    s.sendto(json.dumps({**ejes, "orden": orden}).encode("utf-8"), ("127.0.0.1", 49022))
    time.sleep(1 / 120)
