"""Estación del instructor en su propia ventana (no en el navegador).

    pythonw simulador/consola_instructor.py [--mostrar]

Abre la página que sirve el modelo de vuelo (instructor.py, http://127.0.0.1:8770) dentro de una ventana de Windows con
pywebview (usa el motor WebView2 de Windows). Mientras el simulador no responde, muestra "esperando al simulador";
si el simulador se cierra, la ventana se cierra sola. Necesita: pip install pywebview.
"""
import os
import sys
import threading
import time
import urllib.request

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)

import webview  # noqa: E402

from instructor import PUERTO  # noqa: E402

URL = f"http://127.0.0.1:{PUERTO}"
TITULO = "Estación del instructor · DroneSim"
ICONO = os.path.join(os.path.dirname(AQUI), "godot", "iconos", "instructor.ico")
ESPERA = """<!doctype html><html><head><meta charset="utf-8"><style>
body{margin:0;height:100vh;display:flex;align-items:center;justify-content:center;background:#0e141b;color:#8b9bab;
font:16px "Segoe UI",system-ui,sans-serif}b{color:#e6edf3;display:block;font-size:20px;margin-bottom:6px;letter-spacing:.04em}
</style></head><body><div><b>ESTACIÓN DEL INSTRUCTOR · SIMULADOR DE DRONES</b>Esperando al simulador…</div></body></html>"""


def responde():
    try:
        with urllib.request.urlopen(URL + "/estado", timeout=1.5) as r:
            return r.status == 200
    except OSError:
        return False


def poner_icono(titulo):
    """El icono de la ventana y de la barra de tareas (en Windows; si no, se queda el de Python)."""
    if os.name != "nt" or not os.path.exists(ICONO):
        return
    import ctypes
    u = ctypes.windll.user32
    u.FindWindowW.restype = ctypes.c_void_p
    u.LoadImageW.restype = ctypes.c_void_p
    u.SendMessageW.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_void_p]
    for _ in range(50):
        hwnd = u.FindWindowW(None, titulo)
        if hwnd:
            for tipo, lado in ((1, 256), (0, 32)):      # WM_SETICON: ICON_BIG, ICON_SMALL
                icono = u.LoadImageW(None, ICONO, 1, lado, lado, 0x10)     # IMAGE_ICON, LR_LOADFROMFILE
                u.SendMessageW(hwnd, 0x80, tipo, icono)
            return
        time.sleep(0.1)


def vigilar(ventana):
    poner_icono(TITULO)
    # espera a que arranque el modelo de vuelo; despues, si deja de responder 10 s seguidos, cierra la ventana
    while not responde():
        time.sleep(1.0)
    ventana.load_url(URL)
    sin_respuesta = 0.0
    while True:
        time.sleep(2.0)
        sin_respuesta = 0.0 if responde() else sin_respuesta + 2.0
        if sin_respuesta >= 10.0:
            ventana.destroy()
            return


def main():
    # Con dos monitores, en el segundo y maximizada (el primero es del alumno). Con uno, minimizada para no tapar el
    # simulador ni quitarle el teclado; "--mostrar" (la tecla I del simulador) la abre a la vista.
    pantallas = webview.screens
    opciones = {"width": 1280, "height": 800, "min_size": (1000, 650), "background_color": "#0e141b"}
    if len(pantallas) > 1:
        p = pantallas[1]
        opciones.update(screen=p, x=p.x, y=p.y, maximized=True)
    elif "--mostrar" not in sys.argv:
        opciones.update(minimized=True, focus=False)
    else:
        p = pantallas[0]
        opciones.update(width=min(1280, p.width - 80), height=min(800, p.height - 80))
    if os.name == "nt":
        # (un nombre propio en la barra de tareas: si no, Windows la agrupa con Python y pone su icono)
        import ctypes
        ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID("DroneSim.EstacionInstructor")
    ventana = webview.create_window(TITULO, html=ESPERA, **opciones)
    webview.start(vigilar, ventana)


if __name__ == "__main__":
    main()
