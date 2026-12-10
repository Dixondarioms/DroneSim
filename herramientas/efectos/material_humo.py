"""Crea /Game/Efectos/M_Humo: material translúcido sin luz para el humo y la llama del cohete de arranque.

    UnrealEditor-Cmd.exe DroneSim.uproject -ExecutePythonScript=herramientas/efectos/material_humo.py -unattended -nullrhi

Parámetros: Color (puede pasar de 1: la llama brilla) y Opacidad. Se pone en esferas: el borde se difumina (Fresnel)
para que cada bocanada se vea blanda y no como una bola.
"""
import unreal

RUTA, NOMBRE = "/Game/Efectos", "M_Humo"
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
if EAL.does_asset_exist(f"{RUTA}/{NOMBRE}"):
    EAL.delete_asset(f"{RUTA}/{NOMBRE}")
mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NOMBRE, RUTA, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
color = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, -100)
color.set_editor_property("parameter_name", "Color")
color.set_editor_property("default_value", unreal.LinearColor(0.8, 0.8, 0.8, 1.0))
opac = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 150)
opac.set_editor_property("parameter_name", "Opacidad")
opac.set_editor_property("default_value", 0.6)
fres = MEL.create_material_expression(mat, unreal.MaterialExpressionFresnel, -900, 300)
fres.set_editor_property("exponent", 1.6)
fres.set_editor_property("base_reflect_fraction", 0.0)
centro = MEL.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -700, 300)
MEL.connect_material_expressions(fres, "", centro, "")
prod = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -450, 200)
MEL.connect_material_expressions(opac, "", prod, "A")
MEL.connect_material_expressions(centro, "", prod, "B")
MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.connect_material_property(prod, "", unreal.MaterialProperty.MP_OPACITY)
MEL.recompile_material(mat)
ok = EAL.save_asset(f"{RUTA}/{NOMBRE}")
unreal.log(f"DRONESIM-EFECTOS {NOMBRE} guardado: {ok}")
