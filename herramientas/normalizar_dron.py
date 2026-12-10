"""Deja un modelo de dron (.glb de la biblioteca) listo para DroneSim: una sola malla, a su tamaño real, con el frente
hacia +X, centrado y posado en el suelo (z = 0).

    blender -b --factory-startup -P herramientas/normalizar_dron.py -- entrada.glb salida.glb tamano_m giro_grados

tamano_m es el lado horizontal más largo del dron (de punta a punta de hélices). giro_grados gira el modelo alrededor
de la vertical por si su frente no quedó hacia adelante. Los modelos muy pesados se aligeran (250 000 triángulos y
texturas de 2048 como mucho).
"""
import math
import sys

import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index("--") + 1:]
entrada, salida = args[0], args[1]
tamano, giro = float(args[2]), float(args[3])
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
