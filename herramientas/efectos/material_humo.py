"""Crea /Game/Efectos/M_Humo: material translúcido sin luz para el humo y la llama del cohete de arranque.

    UnrealEditor-Cmd.exe DroneSim.uproject -ExecutePythonScript=herramientas/efectos/material_humo.py -unattended -nullrhi

Se pone en esferas (una por bocanada). Para que no parezcan bolas:
- ruido 3D que viaja con la bocanada (Semilla distinta en cada una) recorta la opacidad en jirones y abulta la
  superficie (desplazamiento de vértices);
- el borde se difumina (Fresnel) y se funde con el suelo y los objetos (DepthFade);
- luz falsa de volumen: más claro por donde le da el sol (DirLuz), más oscuro por debajo (Sombra).
Parámetros: Color (puede pasar de 1: la llama brilla), Opacidad, Semilla, Frecuencia, Bulto, Sombra, DirLuz.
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
n = [0]


def nodo(clase, **props):
    n[0] += 1
    e = MEL.create_material_expression(mat, clase, -1800 + 170 * (n[0] % 9), -500 + 140 * (n[0] // 9))
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def une(a, b, entrada, salida=""):
    if not MEL.connect_material_expressions(a, salida, b, entrada):
        unreal.log_error(f"DRONESIM-EFECTOS no se pudo unir {a.get_name()} -> {b.get_name()}.{entrada}")


def cte(v):
    return nodo(unreal.MaterialExpressionConstant, r=v)


def op(clase, a, b):
    e = nodo(clase)
    une(a, e, "A")
    une(b, e, "B")
    return e


def escalar(nombre, v):
    return nodo(unreal.MaterialExpressionScalarParameter, parameter_name=nombre, default_value=v)


def vector(nombre, r, g, b):
    return nodo(unreal.MaterialExpressionVectorParameter, parameter_name=nombre, default_value=unreal.LinearColor(r, g, b, 1.0))


def satura(a):
    e = nodo(unreal.MaterialExpressionSaturate)
    une(a, e, "")
    return e


M, S, A, D = (unreal.MaterialExpressionMultiply, unreal.MaterialExpressionSubtract, unreal.MaterialExpressionAdd,
              unreal.MaterialExpressionDivide)
# ruido que viaja con la bocanada (la esfera básica mide 50 de radio en su propio espacio)
local = op(D, nodo(unreal.MaterialExpressionLocalPosition), cte(50.0))
donde = op(A, op(M, local, escalar("Frecuencia", 1.3)), vector("Semilla", 0.0, 0.0, 0.0))
ruido = nodo(unreal.MaterialExpressionNoise, scale=1.0, levels=3, output_min=0.0, output_max=1.0, turbulence=False)
nombres = [str(x) for x in MEL.get_material_expression_input_names(ruido)]
unreal.log(f"DRONESIM-EFECTOS entradas del ruido: {nombres}")
une(donde, ruido, nombres[0])
# opacidad: centro lleno, borde blando, jirones del ruido, y fundido con lo que toca
fres = nodo(unreal.MaterialExpressionFresnel, exponent=1.4, base_reflect_fraction=0.0)
centro = nodo(unreal.MaterialExpressionOneMinus)
une(fres, centro, "")
jirones = satura(op(M, op(S, ruido, cte(0.30)), cte(2.6)))
opac = op(M, op(M, escalar("Opacidad", 0.5), centro), jirones)
funde = nodo(unreal.MaterialExpressionDepthFade, fade_distance_default=70.0)
une(opac, funde, "Opacity")
# color: luz falsa de volumen y algo de variación con el ruido
normal = nodo(unreal.MaterialExpressionVertexNormalWS)
punto = nodo(unreal.MaterialExpressionDotProduct)
une(normal, punto, "A")
une(vector("DirLuz", 0.35, 0.25, 0.9), punto, "B")
luz = satura(op(A, op(M, punto, cte(0.5)), cte(0.5)))
tono = nodo(unreal.MaterialExpressionLinearInterpolate)
une(escalar("Sombra", 0.45), tono, "A")
une(cte(1.0), tono, "B")
une(luz, tono, "Alpha")
grano = op(A, op(M, ruido, cte(0.35)), cte(0.80))
color = op(M, op(M, vector("Color", 0.8, 0.8, 0.8), tono), grano)
# bultos en la superficie
bulto = op(M, op(M, op(S, ruido, cte(0.5)), nodo(unreal.MaterialExpressionObjectRadius)), escalar("Bulto", 0.45))
mueve = op(M, normal, bulto)
MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.connect_material_property(funde, "", unreal.MaterialProperty.MP_OPACITY)
MEL.connect_material_property(mueve, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
MEL.recompile_material(mat)
ok = EAL.save_asset(f"{RUTA}/{NOMBRE}")
unreal.log(f"DRONESIM-EFECTOS {NOMBRE} guardado: {ok}, {n[0]} nodos")
