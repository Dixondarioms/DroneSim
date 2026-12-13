"""Aligera un arbol de Poly Haven (millones de triangulos) para repartirlo por el campo de DroneSim en Godot.

    blender -b --factory-startup -P herramientas/aligerar_arbol.py -- entrada.gltf salida.glb tris_tronco tris_hojas [semilla] [escala_max]

El tronco se simplifica (Decimate). Las hojas y las ramas finas son tarjetas sueltas: se queda una parte al azar
(por isla, con Geometry Nodes) y cada una se agranda para que la copa no quede rala. Queda una sola malla, a su
tamano real, con el pie en el origen. Las texturas van dentro del .glb.
"""
import math
import sys

import bpy

args = sys.argv[sys.argv.index("--") + 1:]
entrada, salida = args[0], args[1]
tris_tronco, tris_hojas = int(args[2]), int(args[3])
semilla = int(args[4]) if len(args) > 4 else 7
ESCALA_MAX = float(args[5]) if len(args) > 5 else 3.5     # una tarjeta de hojas crece como mucho esto


def tris(o):
    return sum(len(p.vertices) - 2 for p in o.data.polygons)


def es_tarjeta(o):
    n = " ".join(m.name.lower() for m in o.data.materials if m)
    return "leaves" in n or "branches" in n or "leaf" in n


def nodos_raleo(conservar, escala):
    g = bpy.data.node_groups.new("raleo", "GeometryNodeTree")
    g.interface.new_socket("Geometry", in_out="INPUT", socket_type="NodeSocketGeometry")
    g.interface.new_socket("Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")
    N = g.nodes
    L = g.links
    ent = N.new("NodeGroupInput")
    sal = N.new("NodeGroupOutput")
    isla = N.new("GeometryNodeInputMeshIsland")
    azar = N.new("FunctionNodeRandomValue")
    azar.data_type = "FLOAT"
    azar.inputs["Seed"].default_value = semilla
    L.new(isla.outputs["Island Index"], azar.inputs["ID"])
    mayor = N.new("FunctionNodeCompare")
    mayor.data_type = "FLOAT"
    mayor.operation = "GREATER_THAN"
    mayor.inputs[1].default_value = conservar
    salida_azar = next(s for s in azar.outputs if s.enabled and s.type == "VALUE")
    L.new(salida_azar, mayor.inputs[0])
    borrar = N.new("GeometryNodeDeleteGeometry")
    borrar.domain = "FACE"
    L.new(ent.outputs[0], borrar.inputs["Geometry"])
    L.new(mayor.outputs[0], borrar.inputs["Selection"])
    # (en el dominio de caras, cada grupo de caras unidas crece alrededor de su centro)
    crecer = N.new("GeometryNodeScaleElements")
    crecer.domain = "FACE"
    crecer.inputs["Scale"].default_value = escala
    L.new(borrar.outputs[0], crecer.inputs["Geometry"])
    L.new(crecer.outputs[0], sal.inputs[0])
    return g


bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=entrada)
mallas = [o for o in bpy.context.scene.objects if o.type == "MESH"]
bpy.ops.object.select_all(action="DESELECT")
for o in mallas:
    o.select_set(True)
bpy.context.view_layer.objects.active = mallas[0]
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
if len(mallas) > 1:
    bpy.ops.object.join()
arbol = bpy.context.view_layer.objects.active
# una pieza por material: tronco por un lado, tarjetas de hojas y ramas por otro
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.mesh.separate(type="MATERIAL")
bpy.ops.object.mode_set(mode="OBJECT")
piezas = [o for o in bpy.context.scene.objects if o.type == "MESH"]
total_tarjetas = sum(tris(o) for o in piezas if es_tarjeta(o))
total_tronco = sum(tris(o) for o in piezas if not es_tarjeta(o))
print(f"ARBOL piezas {[(o.data.materials[0].name, tris(o)) for o in piezas]}")
for o in piezas:
    bpy.context.view_layer.objects.active = o
    if es_tarjeta(o):
        conservar = min(1.0, tris_hojas / max(total_tarjetas, 1))
        if conservar < 1.0:
            m = o.modifiers.new("raleo", "NODES")
            m.node_group = nodos_raleo(conservar, min(ESCALA_MAX, 1.0 / math.sqrt(conservar)))
            bpy.ops.object.modifier_apply(modifier=m.name)
    else:
        ratio = min(1.0, tris_tronco / max(total_tronco, 1))
        if ratio < 1.0:
            m = o.modifiers.new("simplificar", "DECIMATE")
            m.ratio = ratio
            bpy.ops.object.modifier_apply(modifier=m.name)
bpy.ops.object.select_all(action="SELECT")
bpy.context.view_layer.objects.active = piezas[0]
bpy.ops.object.join()
arbol = bpy.context.view_layer.objects.active
# el pie en el origen
xs = [v.co.x for v in arbol.data.vertices]
ys = [v.co.y for v in arbol.data.vertices]
z0 = min(v.co.z for v in arbol.data.vertices)
cx = sum(xs) / len(xs)
cy = sum(ys) / len(ys)
for v in arbol.data.vertices:
    v.co.x -= cx
    v.co.y -= cy
    v.co.z -= z0
alto = max(v.co.z for v in arbol.data.vertices)
bpy.ops.export_scene.gltf(filepath=salida, export_format="GLB", export_animations=False)
print(f"ARBOL OK tris {tris(arbol)} alto {alto:.1f} m (tronco {total_tronco}, tarjetas {total_tarjetas})")
