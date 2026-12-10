"""Prepara los drones de la biblioteca (modelos/) para DroneSim y escribe la lista que muestra el simulador.

    python herramientas/preparar_modelos.py [todos | <parte del nombre o del id>...]

Para cada dron de modelos/modelos.json (multirrotores, ala fija, a reacción, merodeadores y helicópteros) llama a Blender (normalizar_dron.py) y deja Saved/Modelos/<clave>/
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
# categorías que vuelan y con qué modelo de vuelo (simulador/ala_fija.py para todo lo que no es multirrotor)
TIPOS = {"01": "male", "02": "ala", "03": "reaccion", "04": "merodeador", "05": "multirrotor", "06": "multirrotor",
         "11": "multirrotor", "12": "multirrotor", "13": "multirrotor", "14": "multirrotor"}
VUELAN = tuple(TIPOS)
# (texto en el nombre, tipo): los que no vuelan como el resto de su categoría
TIPOS_POR_NOMBRE = [("metis", "ala"), ("octopus", "ala"), ("jindivik", "reaccion"), ("banshee", "ala"), ("shahed 238", "merodeador")]
TAMANOS = [  # (texto en el nombre, metros del lado horizontal más largo); gana el primero que aparece
    # ala fija: envergadura (o el largo, si es mayor)
    ("akinci", 20.0), ("bairaktar", 12.0), ("bayraktar tb2", 12.0), ("mq-1b", 16.8), ("mq-1", 14.8), ("mq-9", 20.0),
    ("global hawk", 39.9), ("global_hawk", 39.9), ("orion", 16.0), ("mohajer", 10.0),
    ("hammer shark", 3.0), ("pioneer", 5.2), ("t-23", 2.1), ("sivrisinek", 2.0), ("leleka", 1.98), ("granat", 3.2),
    ("orlan", 3.1), ("raven", 1.4), ("super cam", 3.2), ("sokil", 2.2), ("zala", 1.8),
    ("anka", 12.5), ("kizilelma", 14.7), ("mius", 14.7), ("mq-25", 22.9), ("jindivik", 8.15), ("fq-42", 10.0),
    ("neuron", 12.5), ("x-47", 18.9), ("banshee", 2.9), ("s-70", 19.0),
    ("zouari", 2.2), ("an-196", 6.7), ("baykar k2", 10.0), ("fp-1", 6.0), ("geranium", 3.5), ("harop", 3.0), ("harpy", 2.7),
    ("lancet", 1.65), ("ram uav", 2.3), ("shahed", 3.5), ("switchblade", 0.69), ("lastvika", 2.2),
    ("camcopter", 3.4), ("v-bat", 2.7), ("fire scout", 8.4), ("black hornet", 0.17),
    # multirrotores: de punta a punta de hélices
    ("tello", 0.18), ("neo", 0.17), ("spark", 0.23), ("mini", 0.33), ("e58", 0.30), ("beta85", 0.12), ("avata", 0.25),
    ("mavic air", 0.30), ("air 3", 0.42), ("mavic", 0.45), ("phantom", 0.50), ("inspire", 0.85), ("dji fpv", 0.40),
    ("m350", 0.95), ("matrice", 0.95), ("m100", 0.90), ("s1000", 1.30), ("octocopter", 1.30), ("hexacopter", 1.20),
    ("agricultur", 2.20), ("dronecoria", 1.60), ("delivery", 1.40), ("epdd", 1.20), ("babayaga", 2.00), ("vampire", 2.00),
    ("octopus", 1.20), ("metis", 0.60), ("sting", 0.45), ("moz7", 0.42), ("racing", 0.30), ("fpv", 0.35),
]
# Cómo sale cada ala fija (texto en el nombre, lanzamiento); el resto, según su tipo: los tácticos pequeños y los
# merodeadores por catapulta, los grandes y los de reacción por la pista. "cohete": rampa con cohete de arranque que
# se desprende; "carro": rueda por la pista sobre un carro que se queda atrás; "mano": lanzado a mano.
LANZAMIENTOS = [("shahed", "cohete"), ("geranium", "cohete"), ("harop", "cohete"), ("harpy", "cohete"), ("fp-1", "cohete"),
                ("jindivik", "carro"), ("raven", "mano"), ("pioneer", "pista"), ("baykar k2", "pista"), ("an-196", "pista")]


def lanzamiento_de(m, tipo):
    n = m["nombre"].lower()
    for texto, l in LANZAMIENTOS:
        if texto in n:
            return l
    return {"ala": "catapulta", "merodeador": "catapulta", "male": "pista", "reaccion": "pista"}.get(tipo, "")


POR_CATEGORIA = {"01": 15.0, "02": 2.5, "03": 12.0, "04": 2.5, "05": 0.40, "06": 3.0, "11": 0.40, "12": 0.30, "13": 1.10, "14": 0.40}


def tipo_de(m):
    n = m["nombre"].lower()
    for texto, t in TIPOS_POR_NOMBRE:
        if texto in n:
            return t
    return TIPOS[m["categoria"][:2]]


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
        # lo que no es del dron y viene en el archivo (rampa de lanzamiento, carro de despegue...): se quita
        limpiar = json.dumps(aj.get("limpiar", {}), sort_keys=True)
        carpeta = os.path.join(RAIZ, "Saved", "Modelos", clave)
        salida = os.path.join(carpeta, "normalizado.glb")
        info = os.path.join(carpeta, "info.json")
        hacer = not filtros or any(x in m["nombre"].lower() or x in m["id"] for x in filtros)
        previo = None
        if os.path.exists(info):
            with open(info, encoding="utf-8") as f:
                previo = json.load(f)
        if hacer and (sys.argv[1:] or previo is None or previo.get("tamano_m") != tam or previo.get("giro") != giro
                      or previo.get("limpiar", "{}") != limpiar):
            os.makedirs(carpeta, exist_ok=True)
            r = subprocess.run([BLENDER, "-b", "--factory-startup", "-P", os.path.join(RAIZ, "herramientas", "normalizar_dron.py"),
                                "--", os.path.join(RAIZ, m["archivo"]), salida, str(tam), str(giro), limpiar],
                               capture_output=True, text=True, encoding="utf-8", errors="replace")
            ok = re.search(r"NORMALIZADO OK largo ([\d.]+) ancho ([\d.]+) alto ([\d.]+) tris (\d+)", r.stdout)
            if not ok or not os.path.exists(salida):
                print("FALLO", clave, m["nombre"].encode("ascii", "replace").decode(), (r.stdout + r.stderr)[-300:].replace("\n", " | "))
                if os.path.exists(info):
                    os.remove(info)
                continue
            previo = {"tamano_m": tam, "giro": giro, "limpiar": limpiar, "largo": float(ok.group(1)), "ancho": float(ok.group(2)),
                      "alto": float(ok.group(3)), "tris": int(ok.group(4))}
            with open(info, "w", encoding="utf-8") as f:
                json.dump(previo, f)
            print("ok", clave, m["nombre"].encode("ascii", "replace").decode(), previo)
        if previo is None:
            continue
        lista.append({"clave": clave, "nombre": aj.get("nombre", m["nombre"].strip("\u200b ").strip()), "categoria": m["categoria"][3:],
                      "tipo": aj.get("tipo", tipo_de(m)),
                      "lanzamiento": aj.get("lanzamiento", lanzamiento_de(m, aj.get("tipo", tipo_de(m)))),
                      "autor": m["autor"], "licencia": m["licencia"], "malla": f"/Game/Drones/{clave}/SM_{clave}",
                      "largo_m": previo["largo"], "ancho_m": previo["ancho"], "alto_m": previo["alto"]})
    os.makedirs(os.path.join(RAIZ, "Datos"), exist_ok=True)
    with open(os.path.join(RAIZ, "Datos", "drones.json"), "w", encoding="utf-8") as f:
        json.dump(lista, f, ensure_ascii=False, indent=1)
    print(f"Datos/drones.json: {len(lista)} drones")


main()
