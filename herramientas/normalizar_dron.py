"""Deja un modelo de dron (.glb de la biblioteca) listo para DroneSim: una sola malla, a su tamaño real, con el frente
hacia +X, centrado y posado en el suelo (z = 0).

    blender -b --factory-startup -P herramientas/normalizar_dron.py -- entrada.glb salida.glb tamano_m giro_grados

tamano_m es el lado horizontal más largo del dron (de punta a punta de hélices). giro_grados gira el modelo alrededor
de la vertical por si su frente no quedó hacia adelante. Los modelos muy pesados se aligeran (250 000 triángulos y
texturas de 2048 como mucho).
"""
import json
import math
import sys

import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index("--") + 1:]
entrada, salida = args[0], args[1]
tamano, giro = float(args[2]), float(args[3])
# Lo que viene en el archivo y no es del dron (rampa, riel, carro de despegue): {"nombre": [...], "material": [...]
# (texto en el nombre de la pieza o del material), "caja": [[x0, x1, y0, y1, z0, z1], ...] e "islas_bajo": z (partes
# sueltas dentro de la caja o enteras por debajo de z, en las unidades del archivo), "nivelar": true (deja plano un
# dron que viene inclinado sobre su rampa)}.
limpiar = json.loads(args[4]) if len(args) > 4 else {}
MAX_TRIS = 250000
MAX_TEXTURA = 2048

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=entrada)
# sin animación: el modelo se queda en la pose del primer cuadro
bpy.context.scene.frame_set(0)
mallas = [o for o in bpy.context.scene.objects if o.type == "MESH" and len(o.data.polygons) > 0]
if not mallas:
    print("NORMALIZADO ERROR sin mallas")
    sys.exit(3)
# (los nombres de las piezas suelen estar en el nodo padre)
nombres = {o: (o.name + " " + (o.parent.name if o.parent else "")).lower() for o in mallas}
dg = bpy.context.evaluated_depsgraph_get()
for o in mallas:
    # la forma que se ve (con esqueleto y claves de forma aplicados) pasa a ser la malla
    if o.modifiers or o.data.shape_keys:
        nueva = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        o.modifiers.clear()
        o.data = nueva
    if o.data.users > 1:
        o.data = o.data.copy()
bpy.ops.object.select_all(action="DESELECT")
for o in mallas:
    o.select_set(True)
bpy.context.view_layer.objects.active = mallas[0]
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
if limpiar:
    import bmesh
    fuera = [x.lower() for x in limpiar.get("nombre", [])]
    mats = [x.lower() for x in limpiar.get("material", [])]
    cajas = limpiar.get("caja", [])
    bajo = limpiar.get("islas_bajo")
    quedan = []
    for o in mallas:
        if any(x in nombres[o] for x in fuera):
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        bm = bmesh.new()
        bm.from_mesh(o.data)
        borrar = set()
        if mats:
            malos = {i for i, m in enumerate(o.data.materials) if m is not None and any(x in m.name.lower() for x in mats)}
            borrar.update(f for f in bm.faces if f.material_index in malos)
        if cajas or bajo is not None:
            vistos = set()
            for f0 in bm.faces:
                if f0 in vistos:
                    continue
                isla, cola = [], [f0]
                vistos.add(f0)
                while cola:
                    f = cola.pop()
                    isla.append(f)
                    for e in f.edges:
                        for g in e.link_faces:
                            if g not in vistos:
                                vistos.add(g)
                                cola.append(g)
                cs = [v.co for f in isla for v in f.verts]
                mn = [min(c[i] for c in cs) for i in range(3)]
                mx = [max(c[i] for c in cs) for i in range(3)]
                dentro = any(all(c[2 * i] <= mn[i] and mx[i] <= c[2 * i + 1] for i in range(3)) for c in cajas)
                if dentro or (bajo is not None and mx[2] < bajo):
                    borrar.update(isla)
        if len(borrar) == len(bm.faces):
            bm.free()
            bpy.data.objects.remove(o, do_unlink=True)
            continue
        if borrar:
            bmesh.ops.delete(bm, geom=list(borrar), context="FACES")
            bm.to_mesh(o.data)
        bm.free()
        quedan.append(o)
    mallas = quedan
    if not mallas:
        print("NORMALIZADO ERROR la limpieza no dejó nada")
        sys.exit(3)
    bpy.ops.object.select_all(action="DESELECT")
    for o in mallas:
        o.select_set(True)
    bpy.context.view_layer.objects.active = mallas[0]
if len(mallas) > 1:
    bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
for o in list(bpy.context.scene.objects):
    if o != ob:
        bpy.data.objects.remove(o, do_unlink=True)
me = ob.data
tris = sum(len(p.vertices) - 2 for p in me.polygons)
if tris > MAX_TRIS:
    m = ob.modifiers.new("aligerar", "DECIMATE")
    m.ratio = MAX_TRIS / tris
    bpy.ops.object.modifier_apply(modifier=m.name)
    me = ob.data


def caja():
    xs = [v.co.x for v in me.vertices]
    ys = [v.co.y for v in me.vertices]
    zs = [v.co.z for v in me.vertices]
    return (min(xs), max(xs)), (min(ys), max(ys)), (min(zs), max(zs))


if limpiar.get("nivelar"):
    # el dron viene inclinado (sobre su rampa): la dirección en que es más delgado pasa a ser la vertical
    import numpy as np
    pts = np.array([v.co[:] for v in me.vertices])
    w, vecs = np.linalg.eigh(np.cov((pts - pts.mean(0)).T))
    n = Vector(vecs[:, 0])
    if n.z < 0:
        n = -n
    me.transform(n.rotation_difference(Vector((0, 0, 1))).to_matrix().to_4x4())

# glTF mira hacia +Z, que Blender importa como -Y: un cuarto de vuelta lo deja mirando a +X
me.transform(Matrix.Rotation(math.radians(90.0 + giro), 4, "Z"))
(x0, x1), (y0, y1), (z0, z1) = caja()
k = tamano / max(x1 - x0, y1 - y0, 1e-6)
me.transform(Matrix.Scale(k, 4))
(x0, x1), (y0, y1), (z0, z1) = caja()
me.transform(Matrix.Translation(Vector((-(x0 + x1) / 2, -(y0 + y1) / 2, -z0))))
(x0, x1), (y0, y1), (z0, z1) = caja()
for img in bpy.data.images:
    if img.size[0] > MAX_TEXTURA or img.size[1] > MAX_TEXTURA:
        f = MAX_TEXTURA / max(img.size)
        img.scale(max(1, int(img.size[0] * f)), max(1, int(img.size[1] * f)))
tris2 = sum(len(p.vertices) - 2 for p in me.polygons)
bpy.ops.export_scene.gltf(filepath=salida, export_format="GLB", use_selection=False, export_animations=False, export_skins=False,
                          export_morph=False)
print(f"NORMALIZADO OK largo {x1 - x0:.3f} ancho {y1 - y0:.3f} alto {z1 - z0:.3f} tris {tris2} de {tris} materiales {len(me.materials)}")
