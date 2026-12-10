"""Rehace los dos materiales del suelo de la Base Sucre con el grano de cerca (detalle.py), sin reimportar nada:

    UnrealEditor-Cmd DroneSim.uproject -ExecutePythonScript=<ruta>/herramientas/escenario/rehacer_materiales.py -unattended -nullrhi

- /Game/Materiales/M_Terreno_satelite: el relieve (foto satelital por capas, agua, grano).
- /Game/Zonas/M_ZonaDetalle: la foto de detalle tendida alrededor de la base (3 km).
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import detalle  # noqa: E402
import material_terreno  # noqa: E402

import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
ID, LUGAR = "svbs", "maracay_sucre"

# (el ajuste de tono de la foto de la zona: pasto seco y quemado hacia el verde del entorno; ver el original en
# el simulador de paracaidismo, material_zona_tono.py)
TONO_ZONA = r"""
float3 c = Foto;
float l = dot(c, float3(0.30, 0.59, 0.11));
float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b));
float sat = (mx - mn) / max(mx, 0.001);
float oscuro = saturate((0.30 - l) / 0.10);
float teja = saturate((c.r - 1.45 * c.g) / max(c.g, 0.01) * 4.0) * saturate((sat - 0.35) * 5.0);
float gris = 1.0 - saturate((sat - 0.06) / 0.10);
float veg = oscuro * (1.0 - teja) * (1.0 - gris * saturate((l - 0.05) / 0.05));
float3 pasto = float3(0.19, 0.24, 0.075);
pasto *= l / dot(pasto, float3(0.30, 0.59, 0.11));
pasto = lerp(pasto, pasto * 1.5, saturate((0.06 - l) / 0.06));
return lerp(c, pasto, saturate(Verdor) * veg * 0.9);
"""


def terreno():
    datos = json.load(open(os.path.join(unreal.Paths.project_content_dir(), "Data", "sat_%s.json" % ID), encoding="utf-8"))
    capas = []
    for i, k in enumerate(datos["capas"]):
        textura = "/Game/Lugares/T_Sat_%s_%d" % (ID, i)
        if EAL.does_asset_exist(textura):
            capas.append((textura, k["este0"], k["norte0"], k["este1"], k["norte1"]))
    agua = None
    k = datos.get("agua")
    if k and EAL.does_asset_exist("/Game/Lugares/T_Agua_%s" % ID):
        agua = ("/Game/Lugares/T_Agua_%s" % ID, k["este0"], k["norte0"], k["este1"], k["norte1"])
    ruta = "/Game/Materiales/M_Terreno_satelite"
    m = unreal.load_asset(ruta)
    MEL.delete_all_material_expressions(m)
    material_terreno.construir(m, "/Game/Lugares/T_Satelite_" + LUGAR, capas, agua)
    EAL.save_asset(ruta, only_if_is_dirty=False)
    unreal.log("DRONESIM-MATERIAL relieve: %d capas, agua %s, %d nodos" % (len(capas), agua is not None, MEL.get_num_material_expressions(m)))


def zona():
    ruta = "/Game/Zonas/M_ZonaDetalle"
    m = unreal.load_asset(ruta)
    textura = None
    for nombre in MEL.get_texture_parameter_names(m):
        textura = MEL.get_material_default_texture_parameter_value(m, nombre)
    MEL.delete_all_material_expressions(m)
    foto = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -2900, 0)
    foto.set_editor_property("parameter_name", "Foto")
    if textura is not None:
        foto.set_editor_property("texture", textura)
    verdor = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -2900, 250)
    verdor.set_editor_property("parameter_name", "Verdor")
    verdor.set_editor_property("default_value", 0.65)
    t = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -2500, 0)
    t.set_editor_property("code", TONO_ZONA)
    t.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    t.set_editor_property("description", "TonoZona")
    entradas = []
    for n in ["Foto", "Verdor"]:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        entradas.append(ci)
    t.set_editor_property("inputs", entradas)
    MEL.connect_material_expressions(foto, "RGB", t, "Foto")
    MEL.connect_material_expressions(verdor, "", t, "Verdor")
    color, normal = detalle.fino(m, t, macro=0.0, x=-400, y=600)
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    vertice = MEL.create_material_expression(m, unreal.MaterialExpressionVertexColor, -450, 300)
    MEL.connect_material_property(vertice, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    mate = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -450, 400)
    mate.set_editor_property("r", 0.95)
    MEL.connect_material_property(mate, "", unreal.MaterialProperty.MP_ROUGHNESS)
    brillo = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -450, 480)
    brillo.set_editor_property("r", 0.15)
    MEL.connect_material_property(brillo, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(m)
    EAL.save_asset(ruta, only_if_is_dirty=False)
    unreal.log("DRONESIM-MATERIAL zona: %d nodos" % MEL.get_num_material_expressions(m))


try:
    terreno()
    zona()
    unreal.log("DRONESIM-MATERIAL listo")
except Exception as error:
    import traceback
    unreal.log_error("DRONESIM-MATERIAL ERROR %s\n%s" % (error, traceback.format_exc()))
