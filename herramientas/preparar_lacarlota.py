"""Prepara el escenario de La Carlota (Caracas) para la vista de Godot, a partir del repositorio escenarios-3d-venezuela.

    python herramientas/preparar_lacarlota.py [ruta del repositorio escenarios-3d-venezuela]

Antes, en ese repositorio: git lfs pull -I "datos/caracas/lacarlota/export/*,datos/caracas/lacarlota/terreno/*"

Deja en godot/escenarios/lacarlota/:
  celdas/*.fbx    edificios, calles, pista y areas (celdas de 250 m; Godot las importa)
  altura.bin      relieve de la zona: float32, filas de norte a sur, columnas de oeste a este, metros sobre el centro
                  de la pista (sale de heightmap_ue.png)
  fondo.bin       relieve de 28 x 28 km alrededor (El Avila, el valle) a 50 m: mosaicos Terrarium de AWS
  satelite.jpg    imagen Sentinel-2 de los 28 km
  arboles.bin     arboles: float32 (este, norte, altura del suelo, escala, rumbo) por arbol
  zona.json       medidas de todo lo anterior, luces de pista, mangas de viento y creditos
"""
import io
import json
import math
import shutil
import struct
import sys
import urllib.request
from pathlib import Path

import numpy as np
from PIL import Image

RAIZ = Path(__file__).resolve().parent.parent
ORIGEN = Path(sys.argv[1]) if len(sys.argv) > 1 else RAIZ.parent / "escenarios-3d-venezuela"
ZONA = ORIGEN / "datos" / "caracas" / "lacarlota"
DESTINO = RAIZ / "godot" / "escenarios" / "lacarlota"
FONDO_RADIO = 14000.0
FONDO_RES = 50.0
TERRARIUM = "https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png"


def leer_json(ruta):
    with open(ruta, encoding="utf-8") as f:
        return json.load(f)


def relieve_zona(meta):
    ue = meta["unreal_landscape"]
    v = np.asarray(Image.open(ZONA / "terreno" / ue["archivo"]), dtype=np.float64)
    # (asi lo escribe 02_descargar_dem.py: v = 32768 + rel * 128 * 100 / escala_z, y el Landscape va a ubicacion_z)
    h = ue["ubicacion_cm"][2] / 100.0 + (v - 32768.0) * ue["escala"][2] / 12800.0
    h.astype("<f4").tofile(DESTINO / "altura.bin")
    print(f"relieve: {h.shape[1]} x {h.shape[0]} a {meta['resolucion_m']} m, de {h.min():.1f} a {h.max():.1f} m")
    return {"n": int(h.shape[0]), "res": meta["resolucion_m"], "extension": meta["extension_local"]}


def mosaico(z, x, y):
    with urllib.request.urlopen(TERRARIUM.format(z=z, x=x, y=y), timeout=60) as r:
        a = np.asarray(Image.open(io.BytesIO(r.read())).convert("RGB"), dtype=np.float64)
    return a[:, :, 0] * 256.0 + a[:, :, 1] + a[:, :, 2] / 256.0 - 32768.0


def relieve_fondo(lat0, lon0, z_origen):
    z = 12
    n = int(round(2 * FONDO_RADIO / FONDO_RES)) + 1
    s = np.linspace(-FONDO_RADIO, FONDO_RADIO, n)
    este, norte = np.meshgrid(s, s[::-1])      # filas de norte a sur
    lat = lat0 + norte / 111320.0
    lon = lon0 + este / (111320.0 * math.cos(math.radians(lat0)))
    # a coordenadas de pixel del mosaico (Web Mercator)
    escala = 256 * 2 ** z
    px = (lon + 180.0) / 360.0 * escala
    py = (1.0 - np.log(np.tan(np.radians(lat)) + 1.0 / np.cos(np.radians(lat))) / math.pi) / 2.0 * escala
    tx0, tx1 = int(px.min() // 256), int(px.max() // 256)
    ty0, ty1 = int(py.min() // 256), int(py.max() // 256)
    grande = np.zeros(((ty1 - ty0 + 1) * 256, (tx1 - tx0 + 1) * 256))
    for ty in range(ty0, ty1 + 1):
        for tx in range(tx0, tx1 + 1):
            grande[(ty - ty0) * 256:(ty - ty0 + 1) * 256, (tx - tx0) * 256:(tx - tx0 + 1) * 256] = mosaico(z, tx, ty)
    fx = px - tx0 * 256 - 0.5
    fy = py - ty0 * 256 - 0.5
    x0 = np.clip(np.floor(fx).astype(int), 0, grande.shape[1] - 2)
    y0 = np.clip(np.floor(fy).astype(int), 0, grande.shape[0] - 2)
    dx = np.clip(fx - x0, 0, 1)
    dy = np.clip(fy - y0, 0, 1)
    h = (grande[y0, x0] * (1 - dx) * (1 - dy) + grande[y0, x0 + 1] * dx * (1 - dy)
         + grande[y0 + 1, x0] * (1 - dx) * dy + grande[y0 + 1, x0 + 1] * dx * dy)
    # el mar (Terrarium da la batimetria): a nivel del mar
    h = np.maximum(h, 0.0) - z_origen
    h.astype("<f4").tofile(DESTINO / "fondo.bin")
    print(f"fondo: {n} x {n} a {FONDO_RES:.0f} m, de {h.min():.0f} a {h.max():.0f} m sobre la pista "
          f"({(tx1 - tx0 + 1) * (ty1 - ty0 + 1)} mosaicos)")
    return {"n": n, "res": FONDO_RES, "extension": [-FONDO_RADIO, -FONDO_RADIO, FONDO_RADIO, FONDO_RADIO]}


def arboles(props):
    lista = leer_json(ZONA / "terreno" / "arboles_satelite.json")
    lista += [p for p in props if p["tipo"] == "arbol"]
    a = np.array([[p["x"], p["y"], p["z"], p.get("escala") or 1.0, p.get("rumbo") or 0.0] for p in lista], dtype="<f4")
    a.tofile(DESTINO / "arboles.bin")
    print(f"arboles: {len(a)}")
    return len(a)


def main():
    if not (ZONA / "export" / "meta_zona.json").exists():
        sys.exit(f"No esta {ZONA}/export: clona escenarios-3d-venezuela y baja sus datos con git lfs (ver arriba)")
    DESTINO.mkdir(parents=True, exist_ok=True)
    meta = leer_json(ZONA / "export" / "meta_zona.json")
    terreno = leer_json(ZONA / "terreno" / "meta.json")
    satelite = leer_json(ZONA / "terreno" / "satelite_meta.json")
    props = leer_json(ZONA / "export" / "props.json")
    celdas = DESTINO / "celdas"
    celdas.mkdir(exist_ok=True)
    for nombre in meta["celdas"]:
        origen = ZONA / "export" / nombre
        if not (celdas / nombre).exists() or (celdas / nombre).stat().st_size != origen.stat().st_size:
            shutil.copy2(origen, celdas / nombre)
    print(f"celdas: {len(meta['celdas'])}")
    shutil.copy2(ZONA / "terreno" / "satelite_fondo.jpg", DESTINO / "satelite.jpg")
    centro = meta["centro"]
    zona = {
        "nombre": "Base Aérea Generalísimo Francisco de Miranda (La Carlota), Caracas",
        "centro": centro,
        "z_origen_msnm": terreno["z_origen_msnm"],
        "relieve": relieve_zona(terreno),
        "fondo": relieve_fondo(centro["lat"], centro["lon"], terreno["z_origen_msnm"]),
        "satelite": {"archivo": "satelite.jpg", "extension": satelite["fondo_extension"]},
        "arboles": arboles(props),
        "celdas": meta["celdas"],
        "luces": [[p["tipo"], p["x"], p["y"], p["z"]] for p in props if p["tipo"] in ("luz_pista", "luz_rodaje", "luz_umbral")],
        "mangas": [[p["x"], p["y"], p["z"], p["rumbo"]] for p in props if p["tipo"] == "manga"],
        "creditos": [
            "Edificios, calles y areas: © OpenStreetMap contributors (ODbL) y Microsoft Global ML Building Footprints",
            terreno["fuente"],
            satelite["atribucion"],
            "Relieve de fondo: Mapzen Terrarium (AWS Open Data), con datos de SRTM, GMTED y ETOPO1",
        ],
    }
    with open(DESTINO / "zona.json", "w", encoding="utf-8") as f:
        json.dump(zona, f, ensure_ascii=False, indent=1)
    print(f"listo en {DESTINO}")


main()
