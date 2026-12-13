"""Comprueba que la emisora o el mando USB llegan a Windows y deja su reparto en Saved/Dron/mando.json.

    python herramientas/probar_mando.py          # reparto guiado (ejes y botones)
    python herramientas/probar_mando.py --ver    # solo mirar: valores de ejes y botones en vivo

Lo que hace el simulador con esto: simulador/dronesim.py (abrir_mando) lee ese mismo archivo.
"""
import json
import os
import sys
import time

PROYECTO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATOS = os.path.join(PROYECTO, "Saved", "Dron")
RUTA = os.path.join(DATOS, "mando.json")

# (clave en mando.json, cómo se le pide al usuario)
CANALES = [
    ("gases",   "el stick de GASES hasta arriba (a tope)"),
    ("guinada", "el stick de GUINADA todo a la derecha"),
    ("cabeceo", "el stick de CABECEO todo hacia adelante"),
    ("alabeo",  "el stick de ALABEO todo a la derecha"),
    ("camara",  "la rueda de camara (si no tiene, pulsa Intro sin mover nada)"),
]
BOTONES = [
    ("despegar", "el boton de despegar"),
    ("aterrizar", "el boton de aterrizar"),
    ("casa", "el boton de volver a casa"),
    ("modo", "el boton de cambio de modo"),
]


def abrir():
    os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
    os.environ.setdefault("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1")
    os.environ.setdefault("PYGAME_HIDE_SUPPORT_PROMPT", "1")
    import pygame
    pygame.init()
    pygame.joystick.init()
    return pygame


def elegir(pygame):
    n = pygame.joystick.get_count()
    if n == 0:
        print("No hay ningun mando conectado. Conecta la emisora por USB (o su dongle) y vuelve a ejecutar.")
        sys.exit(1)
    print("Mandos que ve Windows:")
    for i in range(n):
        j = pygame.joystick.Joystick(i)
        print(f"  [{i}] {j.get_name()}  ({j.get_numaxes()} ejes, {j.get_numbuttons()} botones)")
    if n == 1:
        i = 0
    else:
        i = int(input("Cual usas? [0]: ").strip() or 0)
    j = pygame.joystick.Joystick(i)
    j.init()
    print(f"\nUsando: {j.get_name()}\n")
    return j


def eje_maximo(pygame, j, segundos=1.2):
    """Devuelve (indice del eje, valor) del eje que mas se movio en los ultimos segundos."""
    base = [j.get_axis(i) for i in range(j.get_numaxes())]
    fin = time.time() + segundos
    mejor = (None, 0.0)
    while time.time() < fin:
        pygame.event.pump()
        for i in range(j.get_numaxes()):
            d = abs(j.get_axis(i) - base[i])
            if d > abs(mejor[1]):
                mejor = (i, j.get_axis(i) - base[i])
        time.sleep(0.02)
    return mejor


def boton_pulsado(pygame, j, segundos=15.0):
    fin = time.time() + segundos
    while time.time() < fin:
        pygame.event.pump()
        for i in range(j.get_numbuttons()):
            if j.get_button(i):
                while j.get_button(i):
                    pygame.event.pump()
                    time.sleep(0.05)
                return i
        time.sleep(0.02)
    return None


def reparto(pygame, j):
    mapa = {"ejes": {}, "invertir": {}, "botones": {}, "zona_muerta": 0.06}
    print("Mueve cada mando cuando lo diga; hay 1,2 s para moverlo. Intro sin mover nada lo deja sin asignar.")
    for clave, texto in CANALES:
        input(f"\n> {texto} ... ")
        eje, delta = eje_maximo(pygame, j)
        if eje is None or abs(delta) < 0.3:
            mapa["ejes"][clave] = None
            mapa["invertir"][clave] = False
            print(f"  {clave}: sin asignar")
            continue
        mapa["ejes"][clave] = eje
        mapa["invertir"][clave] = delta < 0      # si al moverlo "positivo" el eje baja, hay que invertirlo
        print(f"  {clave}: eje {eje} ({'invertido' if mapa['invertir'][clave] else 'normal'}, delta {delta:+.2f})")
    print("\nAhora los botones. Pulsa el indicado (15 s de margen; Intro lo deja sin asignar).")
    for clave, texto in BOTONES:
        print(f"\n> pulsa {texto} ...")
        b = boton_pulsado(pygame, j)
        mapa["botones"][clave] = b
        print(f"  {clave}: boton {b}" if b is not None else f"  {clave}: sin asignar")
    os.makedirs(DATOS, exist_ok=True)
    with open(RUTA, "w", encoding="utf-8") as f:
        json.dump(mapa, f, indent=2, ensure_ascii=False)
    print(f"\nGuardado en {RUTA}")
    print("Cierra y vuelve a abrir el simulador para que lo coja.")


def ver(pygame, j):
    print("Mueve los sticks y pulsa botones. Ctrl+C para salir.")
    previo = set()
    while True:
        pygame.event.pump()
        ejes = [j.get_axis(i) for i in range(j.get_numaxes())]
        abajo = {i for i in range(j.get_numbuttons()) if j.get_button(i)}
        nuevos = abajo - previo
        previo = abajo
        print("\r  " + "  ".join(f"e{i}:{v:+.2f}" for i, v in enumerate(ejes)), end="")
        if nuevos:
            print(f"  botones nuevos: {sorted(nuevos)}", end="")
        time.sleep(0.05)


def main():
    pygame = abrir()
    j = elegir(pygame)
    if "--ver" in sys.argv:
        ver(pygame, j)
    else:
        reparto(pygame, j)


main()
