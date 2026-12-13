"""Deja solo el edificio de la DIDA (con sus palmas y bananos) del modelo del repositorio simulador-igla.

    blender -b --factory-startup -P herramientas/recortar_dida.py -- dida_edificio.glb salida.glb

En el modelo original las piezas van agrupadas por material y mezclan el edificio con su entorno (calle, hangares,
postes): se borran las caras que caen fuera de la planta del edificio y todo DIDA_Entorno salvo palmas y bananos.
"""
import sys

import bmesh
import bpy

args = sys.argv[sys.argv.index("--") + 1:]
entrada, salida = args[0], args[1]
# planta del edificio, la habitacion anexa y el porche (glTF: x este, z hacia el frente; en Blender z -> -y)
X0, X1, Z0, Z1 = -29.0, 15.0, -9.0, 12.0

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=entrada)
quedan = 0
for o in list(bpy.context.scene.objects):
    raiz = o
    while raiz.parent is not None:
        raiz = raiz.parent
    if raiz.name.startswith("DIDA_Entorno") and o != raiz and not (o.name.startswith("Palma_Alexandra") or o.name.startswith("Banano")):
        if o.type == "MESH" or not o.children:
            bpy.data.objects.remove(o, do_unlink=True)
        continue
    if o.type != "MESH" or not raiz.name.startswith("DIDA_Edificio"):
        continue
    m = o.matrix_world
    bm = bmesh.new()
    bm.from_mesh(o.data)
    fuera = []
    for f in bm.faces:
        c = m @ f.calc_center_median()
        if not (X0 <= c.x <= X1 and Z0 <= -c.y <= Z1):
            fuera.append(f)
    bmesh.ops.delete(bm, geom=fuera, context="FACES")
    bm.to_mesh(o.data)
    bm.free()
    if len(o.data.polygons) == 0:
        bpy.data.objects.remove(o, do_unlink=True)
    else:
        quedan += len(o.data.polygons)
bpy.ops.export_scene.gltf(filepath=salida, export_format="GLB", export_animations=False)
print(f"DIDA OK caras {quedan}")
