"""Prepara los drones de la biblioteca (modelos/) para DroneSim y escribe la lista que muestra el simulador.

    python herramientas/preparar_modelos.py [todos | <parte del nombre o del id>...]

Para cada multirrotor de modelos/modelos.json llama a Blender (normalizar_dron.py) y deja Saved/Modelos/<clave>/
normalizado.glb. Después hay que importarlos a Unreal con herramientas/importar_drones.py. Lo que cada dron mide y
cuánto hay que girarlo sale de Datos/ajustes_modelos.json (si no está, de su categoría y su nombre).
Al final escribe Datos/drones.json: la lista de drones que se pueden elegir en el simulador.
"""
import json
import os
import re
import subprocess
import sys

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLENDER = os.environ.get("BLENDER", r"C:\Program Files\Blender Foundation\Blender 4.5\blender.exe")
# categorías que vuelan con el modelo de cuadricóptero
VUELAN = ("05", "11", "12", "13", "14")
TAMANOS = [  # (texto en el nombre, metros de punta a punta); gana el primero que aparece
    ("tello", 0.18), ("neo", 0.17), ("spark", 0.23), ("mini", 0.33), ("e58", 0.30), ("beta85", 0.12), ("avata", 0.25),
    ("mavic air", 0.30), ("air 3", 0.42), ("mavic", 0.45), ("phantom", 0.50), ("inspire", 0.85), ("dji fpv", 0.40),
    ("m350", 0.95), ("matrice", 0.95), ("m100", 0.90), ("s1000", 1.30), ("octocopter", 1.30), ("hexacopter", 1.20),
    ("agricultur", 2.20), ("dronecoria", 1.60), ("delivery", 1.40), ("epdd", 1.20), ("babayaga", 2.00), ("vampire", 2.00),
    ("octopus", 1.20), ("metis", 0.60), ("sting", 0.45), ("moz7", 0.42), ("racing", 0.30), ("fpv", 0.35),
]
POR_CATEGORIA = {"05": 0.40, "11": 0.40, "12": 0.30, "13": 1.10, "14": 0.40}


def clave_de(m):
    return "d_" + m["id"][:10]


def tamano_de(m):
    n = m["nombre"].lower()
    for texto, t in TAMANOS:
        if texto in n:
            return t
    return POR_CATEGORIA.get(m["categoria"][:2], 0.5)


def main():
    filtros = [a.lower() for a in sys.argv[1:] if a != "todos"]
    with open(os.path.join(RAIZ, "modelos", "modelos.json"), encoding="utf-8") as f:
        modelos = json.load(f)
    ruta_aj = os.path.join(RAIZ, "Datos", "ajustes_modelos.json")
    ajustes = {}
    if os.path.exists(ruta_aj):
        with open(ruta_aj, encoding="utf-8") as f:
            ajustes = json.load(f)
    lista = []
    for m in modelos:
        cat = m["categoria"][:2]
        if cat not in VUELAN:
            continue
        clave = clave_de(m)
        aj = ajustes.get(clave, {})
        if aj.get("omitir"):
            continue
        tam = float(aj.get("tamano_m", tamano_de(m)))
        giro = float(aj.get("giro", 0.0))
        carpeta = os.path.join(RAIZ, "Saved", "Modelos", clave)
        salida = os.path.join(carpeta, "normalizado.glb")
        info = os.path.join(carpeta, "info.json")
        hacer = not filtros or any(x in m["nombre"].lower() or x in m["id"] for x in filtros)
        previo = None
        if os.path.exists(info):
            with open(info, encoding="utf-8") as f:
                previo = json.load(f)
        if hacer and (sys.argv[1:] or previo is None or previo.get("tamano_m") != tam or previo.get("giro") != giro):
            os.makedirs(carpeta, exist_ok=True)
            r = subprocess.run([BLENDER, "-b", "--factory-startup", "-P", os.path.join(RAIZ, "herramientas", "normalizar_dron.py"),
                                "--", os.path.join(RAIZ, m["archivo"]), salida, str(tam), str(giro)],
                               capture_output=True, text=True, encoding="utf-8", errors="replace")
            ok = re.search(r"NORMALIZADO OK largo ([\d.]+) ancho ([\d.]+) alto ([\d.]+) tris (\d+)", r.stdout)
            if not ok or not os.path.exists(salida):
                print("FALLO", clave, m["nombre"].encode("ascii", "replace").decode(), (r.stdout + r.stderr)[-300:].replace("\n", " | "))
                if os.path.exists(info):
                    os.remove(info)
                continue
            previo = {"tamano_m": tam, "giro": giro, "largo": float(ok.group(1)), "ancho": float(ok.group(2)),
                      "alto": float(ok.group(3)), "tris": int(ok.group(4))}
            with open(info, "w", encoding="utf-8") as f:
                json.dump(previo, f)
            print("ok", clave, m["nombre"].encode("ascii", "replace").decode(), previo)
        if previo is None:
            continue
        lista.append({"clave": clave, "nombre": aj.get("nombre", m["nombre"].strip("\u200b ").strip()), "categoria": m["categoria"][3:],
                      "autor": m["autor"], "licencia": m["licencia"], "malla": f"/Game/Drones/{clave}/SM_{clave}",
                      "largo_m": previo["largo"], "ancho_m": previo["ancho"], "alto_m": previo["alto"]})
    os.makedirs(os.path.join(RAIZ, "Datos"), exist_ok=True)
    with open(os.path.join(RAIZ, "Datos", "drones.json"), "w", encoding="utf-8") as f:
        json.dump(lista, f, ensure_ascii=False, indent=1)
    print(f"Datos/drones.json: {len(lista)} drones")


main()
