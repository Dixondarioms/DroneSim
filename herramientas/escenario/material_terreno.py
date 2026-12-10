"""Material del relieve: la foto satelital manda en el color (gran escala) y una textura de detalle, elegida por el
color de la foto (verde = grama, gris claro = ciudad, lo demas = tierra), le da grano de cerca a dos escalas (6 y 41 m)
con su normal. El detalle solo cambia el brillo (cada muestra dividida por el promedio de su textura, que da el mip 12)
y se apaga hacia los 3 km. Lo usa rehacer_materiales.py (dentro del editor). Viene de AeroEscuela; aqui se le suma
el grano fino de detalle.py para volar bajo con un dron.

Texturas: /Game/Venezuela/Texturas (del Igla; ambientCG y Poly Haven, CC0).
"""
import unreal

import detalle

MEL = unreal.MaterialEditingLibrary
TEX = "/Game/Venezuela/Texturas/T_%s_%s"
CLASES = {"grama": "leafy_grass", "tierra": "red_laterite_soil_stones", "ciudad": "rough_concrete"}
ESCALAS_M = (6.0, 41.0)     # (la fina, de 1,3 m, la pone detalle.py)
LEJOS_CM = 300000.0          # el detalle se apaga a 3 km
FUERZA = 0.75                # cuanto pesa el detalle en el brillo (0..1)
ACLARAR = 1.9                # Sentinel-2 cloudless viene oscura al lado de la foto de 1,5 m de las celdas
ACLARAR_ESRI = 1.15          # las de Esri (Maxar) vienen casi con el brillo de las celdas
LUM = unreal.LinearColor(0.3, 0.59, 0.11, 0.0)


def construir(m, satelite, capas=(), agua=None):
    """Arma el grafo en el material m (vacio) con la foto satelital del relieve (UV de la malla) y, encima, las capas
    del simulador (satelite_sim.py): [(textura, este0, norte0, este1, norte1)] de la mas gruesa a la mas fina, cada
    una en su rectangulo del mundo (m) con un borde fundido. agua = (mascara, este0, norte0, este1, norte1): ahi la
    superficie es lisa (refleja el cielo) y sin el grano de cerca."""
    x = [-2600]

    def e(clase, y=0, **props):
        n = MEL.create_material_expression(m, clase, x[0], y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def c(a, sa, b, sb):
        MEL.connect_material_expressions(a, sa, b, sb)

    def const(v, y=0):
        return e(unreal.MaterialExpressionConstant, y, r=v)

    def op(clase, a, b, y=0, sa="", sb=""):
        n = e(clase, y)
        c(a, sa, n, "A")
        c(b, sb, n, "B")
        return n

    def muestra(textura, uv, normal=False, promedio=False, y=0):
        t = e(unreal.MaterialExpressionTextureSample, y, texture=unreal.load_asset(textura),
              sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal
              else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        if promedio:
            t.set_editor_property("mip_value_mode", unreal.TextureMipValueMode.TMVM_MIP_LEVEL)
            t.set_editor_property("const_mip_value", 12)
        if uv is not None:
            c(uv, "", t, "UVs")
        return t

    # ---- la foto satelital, aclarada
    sat = muestra(satelite, None)
    sat_c = op(unreal.MaterialExpressionMultiply, sat, const(ACLARAR, 200), sa="RGB")

    # ---- las fotos del simulador (Esri), cada una en su rectangulo; manda la mas fina
    wp0 = e(unreal.MaterialExpressionWorldPosition, -600)
    wx = e(unreal.MaterialExpressionComponentMask, -600, r=True, g=False, b=False, a=False)
    wy = e(unreal.MaterialExpressionComponentMask, -500, r=False, g=True, b=False, a=False)
    c(wp0, "", wx, "")
    c(wp0, "", wy, "")
    for i, (textura, este0, norte0, este1, norte1) in enumerate(capas):
        y = -1600 - 700 * i
        ancho, alto = este1 - este0, norte1 - norte0
        # u = (X/100 - este0) / ancho ; v = (norte1 - N) / alto con N = -Y/100 (la imagen va con el norte arriba)
        u = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, wx, const(1.0 / (100.0 * ancho), y), y),
               const(-este0 / ancho, y + 60), y)
        v = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, wy, const(1.0 / (100.0 * alto), y + 120), y + 120),
               const(norte1 / alto, y + 180), y + 120)
        uv = op(unreal.MaterialExpressionAppendVector, u, v, y + 240)
        foto = muestra(textura, uv, y=y + 300)
        # dentro del rectangulo, con el borde (el ultimo 3 %) fundido
        bu = op(unreal.MaterialExpressionMin, u, op(unreal.MaterialExpressionSubtract, const(1.0, y + 400), u, y + 400), y + 400)
        bv = op(unreal.MaterialExpressionMin, v, op(unreal.MaterialExpressionSubtract, const(1.0, y + 460), v, y + 460), y + 460)
        dentro = e(unreal.MaterialExpressionSaturate, y + 520)
        c(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionMin, bu, bv, y + 520), const(33.0, y + 580), y + 520), "", dentro, "")
        n = e(unreal.MaterialExpressionLinearInterpolate, y + 300)
        c(sat_c, "", n, "A")
        c(op(unreal.MaterialExpressionMultiply, foto, const(ACLARAR_ESRI, y + 640), y + 640, sa="RGB"), "", n, "B")
        c(dentro, "", n, "Alpha")
        sat_c = n

    # ---- los verdes chillones, apagados (detalle.py)
    sat_c = detalle.tono(m, sat_c)

    # ---- mascaras por el color de la foto
    x[0] = -2300
    r = e(unreal.MaterialExpressionComponentMask, 0, r=True, g=False, b=False, a=False)
    g = e(unreal.MaterialExpressionComponentMask, 100, r=False, g=True, b=False, a=False)
    b = e(unreal.MaterialExpressionComponentMask, 200, r=False, g=False, b=True, a=False)
    for n in (r, g, b):
        c(sat_c, "", n, "")
    x[0] = -2100
    verde = op(unreal.MaterialExpressionSubtract, g, op(unreal.MaterialExpressionMax, r, b, 100), 0)
    veg = e(unreal.MaterialExpressionSaturate, 0)
    c(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionAdd, verde, const(0.01, 300)), const(12.0, 400)), "", veg, "")
    lum = e(unreal.MaterialExpressionDotProduct, 600)
    c(sat_c, "", lum, "A")
    c(e(unreal.MaterialExpressionConstant3Vector, 700, constant=LUM), "", lum, "B")
    x[0] = -1900
    urb0 = e(unreal.MaterialExpressionSaturate, 600)
    c(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, lum, const(0.30, 800)), const(5.0, 900)), "", urb0, "")
    no_veg = e(unreal.MaterialExpressionOneMinus, 300)
    c(veg, "", no_veg, "")
    urb = op(unreal.MaterialExpressionMultiply, urb0, no_veg, 600)

    # ---- coordenadas del mundo (m) para el detalle
    x[0] = -2600
    wp = e(unreal.MaterialExpressionWorldPosition, 1200)
    xy = e(unreal.MaterialExpressionComponentMask, 1300, r=True, g=True, b=False, a=False)
    c(wp, "", xy, "")
    uvs = [op(unreal.MaterialExpressionDivide, xy, const(s * 100.0, 1400 + 100 * i), 1400 + 100 * i) for i, s in enumerate(ESCALAS_M)]

    # ---- cercania (1 cerca, 0 desde LEJOS_CM)
    x[0] = -2300
    pd = e(unreal.MaterialExpressionPixelDepth, 1800)
    cerca = e(unreal.MaterialExpressionOneMinus, 1800)
    sat_pd = e(unreal.MaterialExpressionSaturate, 1800)
    c(op(unreal.MaterialExpressionDivide, pd, const(LEJOS_CM, 1900), 1800), "", sat_pd, "")
    c(sat_pd, "", cerca, "")

    # ---- detalle de cada clase: brillo relativo (muestra / promedio) a las dos escalas, y su normal
    x[0] = -1600
    rel, nor = {}, {}
    y0 = 1000
    for nombre, base in CLASES.items():
        factores = []
        for i, uv in enumerate(uvs):
            col = muestra(TEX % (base, "color"), uv, y=y0)
            prom = muestra(TEX % (base, "color"), uv, promedio=True, y=y0 + 120)
            l1 = e(unreal.MaterialExpressionDotProduct, y0)
            c(col, "RGB", l1, "A")
            c(e(unreal.MaterialExpressionConstant3Vector, y0 + 60, constant=LUM), "", l1, "B")
            l2 = e(unreal.MaterialExpressionDotProduct, y0 + 120)
            c(prom, "RGB", l2, "A")
            c(e(unreal.MaterialExpressionConstant3Vector, y0 + 180, constant=LUM), "", l2, "B")
            factores.append(op(unreal.MaterialExpressionDivide, l1, op(unreal.MaterialExpressionMax, l2, const(0.02, y0 + 240), y0 + 240), y0))
            y0 += 320
        rel[nombre] = op(unreal.MaterialExpressionMultiply, factores[0], factores[1], y0)
        nor[nombre] = muestra(TEX % (base, "normal"), uvs[0], normal=True, y=y0)
        y0 += 200
    x[0] = -900
    # tierra -> grama (veg) -> ciudad (urb)
    def mezcla(a, b, alfa, sa="", sb="", y=0):
        n = e(unreal.MaterialExpressionLinearInterpolate, y)
        c(a, sa, n, "A")
        c(b, sb, n, "B")
        c(alfa, "", n, "Alpha")
        return n

    f = mezcla(mezcla(rel["tierra"], rel["grama"], veg, y=1000), rel["ciudad"], urb, y=1100)
    nmap = mezcla(mezcla(nor["tierra"], nor["grama"], veg, sa="RGB", sb="RGB", y=1400), nor["ciudad"], urb, sb="RGB", y=1500)
    x[0] = -600
    # ---- agua: 1 en lagos, embalses y mar (mascara del simulador)
    en_agua = const(0.0, 2000)
    if agua is not None:
        textura, este0, norte0, este1, norte1 = agua
        ancho, alto = este1 - este0, norte1 - norte0
        u = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, wx, const(1.0 / (100.0 * ancho), 2000), 2000),
               const(-este0 / ancho, 2060), 2000)
        v = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, wy, const(1.0 / (100.0 * alto), 2120), 2120),
               const(norte1 / alto, 2180), 2120)
        mascara = e(unreal.MaterialExpressionTextureSample, 2200, texture=unreal.load_asset(textura),
                    sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
        c(op(unreal.MaterialExpressionAppendVector, u, v, 2240), "", mascara, "UVs")
        en_agua = e(unreal.MaterialExpressionSaturate, 2300)
        c(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, mascara, const(0.3, 2360), 2300, sa="R"),
             const(2.5, 2420), 2300), "", en_agua, "")
    seco = e(unreal.MaterialExpressionOneMinus, 2500)
    c(en_agua, "", seco, "")
    cerca = op(unreal.MaterialExpressionMultiply, cerca, seco, 1800)     # sin grano ni normal sobre el agua
    peso = op(unreal.MaterialExpressionMultiply, cerca, const(FUERZA, 1300), 1200)
    factor = mezcla(const(1.0, 1000), f, peso, y=1000)
    color = op(unreal.MaterialExpressionMultiply, sat_c, factor, 0)
    normal = mezcla(e(unreal.MaterialExpressionConstant3Vector, 1500, constant=unreal.LinearColor(0, 0, 1, 0)), nmap,
                    op(unreal.MaterialExpressionMultiply, cerca, const(0.8, 1600), 1600), y=1500)
    # ---- el grano fino para volar bajo y el relieve de sombreado de los cerros (detalle.py)
    color, normal = detalle.fino(m, color, peso=seco, previa=normal)
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    x[0] = -300
    # el agua lisa refleja el cielo (Lumen); la tierra, mate
    MEL.connect_material_property(mezcla(const(0.95, 300), const(0.1, 360), en_agua, y=300), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(mezcla(const(0.5, 420), const(0.8, 480), en_agua, y=420), "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(m)
