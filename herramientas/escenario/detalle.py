"""Grano del suelo visto de cerca, para volar bajo con un dron: lo comparten el material del relieve
(material_terreno.py) y el de la foto de la zona (material_zona.py).

La foto satelital da el color a gran escala pero de cerca es una mancha (de 0,5 a 12 m por pixel). Aqui se le
multiplica el dibujo de una textura de suelo elegida por el color de la foto (verde = grama, claro = concreto, lo
demas = tierra) a dos escalas: fina (1,3 m, con su color y su normal, hasta 70 m) y media (7 m, solo brillo, hasta
600 m). Cada muestra va dividida por el promedio de su textura, asi el color de conjunto sigue siendo el de la foto.

Tambien apaga los verdes chillones de las fotos y, de lejos, le da a los cerros un relieve de sombreado que la
malla de 30 m no tiene.

Texturas: /Game/Venezuela/Texturas (ambientCG y Poly Haven, CC0).
"""
import unreal

MEL = unreal.MaterialEditingLibrary
TEX = "/Game/Venezuela/Texturas/T_%s_%s"
CLASES = (("T", "red_laterite_soil_stones"), ("G", "leafy_grass"), ("C", "rough_concrete"))
FINA_CM, MEDIA_CM = 130.0, 700.0
MACRO_CM = (9000.0, 52000.0)

MASCARAS = r"""
float lum_ = dot(Base, float3(0.30, 0.59, 0.11));
float veg = saturate((Base.g - max(Base.r, Base.b) + 0.01) * 12.0);
float urb = saturate((lum_ - 0.30) * 5.0) * (1.0 - veg);
"""

TONO = r"""
// los verdes chillones de las fotos (pasto regado, cultivos): menos saturados y algo mas oscuros
float3 c = Foto;
float l = dot(c, float3(0.30, 0.59, 0.11));
float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b));
float s = (mx - mn) / max(mx, 0.001);
float chillon = saturate((s - 0.42) / 0.25) * saturate((c.g - max(c.r, c.b)) * 20.0);
return lerp(c, lerp(float3(l, l, l), c, 0.55) * 0.88, chillon);
"""

COLOR = MASCARAS + r"""
float3 L = float3(0.30, 0.59, 0.11);
float3 rf = lerp(lerp(Tf / max(Tp, 0.02), Gf / max(Gp, 0.02), veg), Cf / max(Cp, 0.02), urb);
float rm = lerp(lerp(dot(Tm, L) / max(dot(Tp, L), 0.02), dot(Gm, L) / max(dot(Gp, L), 0.02), veg), dot(Cm, L) / max(dot(Cp, L), 0.02), urb);
float wf = saturate(1.0 - D / 7000.0);
float wm = saturate(1.0 - D / 60000.0);
// (el concreto casi no cambia de color: solo brillo)
rf = lerp(rf, dot(rf, L).xxx, urb * 0.7);
float3 k = lerp(float3(1, 1, 1), rf, wf * (2.0 - wf) * 0.85 * W) * lerp(1.0, rm, wm * 0.55 * W);
return Base * k;
"""

NORMAL = MASCARAS + r"""
float wf = saturate(1.0 - D / 7000.0) * W;
float3 fino = lerp(lerp(Nt, Ng, veg), Nc, urb);
// relieve de lejos (los cerros): dos escalas, entra a partir de unos 150 m y no en lo llano de ciudad
float wl = saturate((D - 15000.0) / 40000.0) * W * (1.0 - urb) * Macro;
float2 xy = Previa.xy + fino.xy * wf * 0.9 + (Ma.xy * 0.55 + Mb.xy * 0.75) * wl;
return normalize(float3(xy, max(Previa.z, 0.2)));
"""


def fino(m, base, base_salida="", peso=None, previa=None, macro=1.0, x=-400, y=3000):
    """Anade el grano al color `base` (nodo y nombre de salida). peso: nodo escalar 0..1 que lo apaga (agua) o None.
    previa: la normal que ya habia, o None. Devuelve (nodo de color, nodo de normal)."""
    def e(clase, dy=0, dx=0, **props):
        n = MEL.create_material_expression(m, clase, x + dx, y + dy)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def c(a, sa, b, sb):
        if not MEL.connect_material_expressions(a, sa, b, sb):
            raise RuntimeError("no conecta %s.%s -> %s.%s" % (a.get_name(), sa, b.get_name(), sb))

    def const(v, dy=0):
        return e(unreal.MaterialExpressionConstant, dy, -200, r=v)

    def custom(codigo, entradas, nombre, dy=0):
        n = e(unreal.MaterialExpressionCustom, dy, 600, code=codigo, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, description=nombre)
        lista = []
        for nombre_entrada in entradas:
            ci = unreal.CustomInput()
            ci.set_editor_property("input_name", nombre_entrada)
            lista.append(ci)
        n.set_editor_property("inputs", lista)
        return n

    wp = e(unreal.MaterialExpressionWorldPosition, 0, -1400)
    xy = e(unreal.MaterialExpressionComponentMask, 0, -1200, r=True, g=True, b=False, a=False)
    c(wp, "", xy, "")

    def uv(cm, dy):
        d = e(unreal.MaterialExpressionDivide, dy, -1000)
        c(xy, "", d, "A")
        c(const(cm, dy + 40), "", d, "B")
        return d

    def muestra(textura, coords, dy, normal=False, promedio=False):
        t = e(unreal.MaterialExpressionTextureSample, dy, -600, texture=unreal.load_asset(textura),
              sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        if promedio:
            t.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_LEVEL)
            t.set_editor_property("const_mip_value", 12)
        c(coords, "", t, "UVs")
        return t

    uv_f, uv_m = uv(FINA_CM, 100), uv(MEDIA_CM, 200)
    pd = e(unreal.MaterialExpressionPixelDepth, 300, -1000)
    w = peso if peso is not None else const(1.0, 400)
    color = custom(COLOR, ["Base", "D", "W"] + [k + s for k, _ in CLASES for s in ("f", "p", "m")], "GranoSuelo", 0)
    c(base, base_salida, color, "Base")
    c(pd, "", color, "D")
    c(w, "", color, "W")
    normal = custom(NORMAL, ["Base", "D", "W", "Previa", "Macro", "Nt", "Ng", "Nc", "Ma", "Mb"], "NormalSuelo", 1800)
    c(base, base_salida, normal, "Base")
    c(pd, "", normal, "D")
    c(w, "", normal, "W")
    c(previa if previa is not None else e(unreal.MaterialExpressionConstant3Vector, 1900, -200, constant=unreal.LinearColor(0, 0, 1, 0)), "", normal, "Previa")
    c(const(macro, 2000), "", normal, "Macro")
    dy = 500
    for k, nombre in CLASES:
        c(muestra(TEX % (nombre, "color"), uv_f, dy), "RGB", color, k + "f")
        c(muestra(TEX % (nombre, "color"), uv_f, dy + 150, promedio=True), "RGB", color, k + "p")
        c(muestra(TEX % (nombre, "color"), uv_m, dy + 300), "RGB", color, k + "m")
        c(muestra(TEX % (nombre, "normal"), uv_f, dy + 450, normal=True), "RGB", normal, "N" + k.lower())
        dy += 600
    for i, cm in enumerate(MACRO_CM):
        c(muestra(TEX % (CLASES[0][1], "normal"), uv(cm, dy + 100), dy, normal=True), "RGB", normal, "M" + "ab"[i])
        dy += 250
    return color, normal


def tono(m, foto, foto_salida="", x=-2450, y=-400):
    n = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, x, y)
    n.set_editor_property("code", TONO)
    n.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    n.set_editor_property("description", "TonoFoto")
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", "Foto")
    n.set_editor_property("inputs", [ci])
    if not MEL.connect_material_expressions(foto, foto_salida, n, "Foto"):
        raise RuntimeError("no conecta el tono")
    return n
