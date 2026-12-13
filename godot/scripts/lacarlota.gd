extends Node3D
## La Base Aerea Generalisimo Francisco de Miranda (La Carlota, Caracas) y sus alrededores, del repositorio
## escenarios-3d-venezuela (herramientas/preparar_lacarlota.py): el relieve real de 4 x 4 km, los edificios, calles y
## la pista de OpenStreetMap en celdas de 250 m, los arboles donde los ve el satelite, las luces de pista y, de fondo,
## 28 x 28 km de relieve con El Avila, todo con la imagen satelital encima.
##
## Ejes: x = este, -z = norte, y = metros sobre el centro de la pista. La casa (el marco del simulador) mira al norte;
## los multirrotores salen de una plataforma junto a la pista y los de ala fija, de la cabecera 11.

const Vegetacion := preload("res://scripts/vegetacion.gd")
const Cielo := preload("res://scripts/cielo.gd")
const CARPETA := "res://escenarios/lacarlota"
## Paso de la malla del terreno (m) y lado de sus trozos (en pasos).
const PASO := 4.0
const TROZO := 48
## La plataforma de los multirrotores: metros al este y al norte del centro de la pista.
const PLATAFORMA_EN := Vector2(-150.0, 95.0)
## Los de ala fija empiezan a esta distancia de la cabecera, sobre el eje de la pista.
const DESDE_CABECERA := 150.0

## Color (lineal), rugosidad y metalico de cada material de las celdas (de scripts/ue/04_importar_zona.py) y, si lleva,
## la textura de Poly Haven, lo que mide (m) y el gris medio de la foto (para teñirla con el color).
const MATERIALES := {
	"M_Fachada_Friso": [Color(0.62, 0.55, 0.43), 0.85, 0.0], "M_Fachada_Beige": [Color(0.64, 0.56, 0.42), 0.85, 0.0],
	"M_Fachada_Casa": [Color(0.70, 0.66, 0.58), 0.90, 0.0], "M_Fachada_Ladrillo": [Color(0.42, 0.22, 0.15), 0.85, 0.0],
	"M_Fachada_Ceramica": [Color(0.55, 0.53, 0.50), 0.50, 0.0], "M_Fachada_Concreto": [Color(0.45, 0.45, 0.43), 0.85, 0.0],
	"M_Fachada_Comercial": [Color(0.55, 0.52, 0.48), 0.80, 0.0], "M_Muro": [Color(0.60, 0.56, 0.48), 0.85, 0.0],
	"M_Techo": [Color(0.08, 0.075, 0.07), 0.90, 0.0], "M_Techo_Concreto": [Color(0.40, 0.39, 0.37), 0.90, 0.0],
	"M_Vidrio": [Color(0.02, 0.025, 0.03), 0.05, 0.0], "M_Vidrio_Oficina": [Color(0.03, 0.06, 0.07), 0.04, 0.3],
	"M_Vidrio_Local": [Color(0.03, 0.03, 0.03), 0.05, 0.0], "M_Marco": [Color(0.62, 0.63, 0.65), 0.35, 1.0],
	"M_Reja": [Color(0.03, 0.03, 0.03), 0.55, 0.7], "M_Cerca": [Color(0.03, 0.03, 0.03), 0.55, 0.7],
	"M_Santamaria": [Color(0.45, 0.47, 0.49), 0.5, 0.8], "M_Cebra": [Color(0.6, 0.6, 0.58), 0.6, 0.0],
	"M_Agua": [Color(0.02, 0.07, 0.07), 0.03, 0.0], "M_Seto": [Color(0.03, 0.09, 0.02), 0.9, 0.0],
	"M_Pista": [Color(0.03, 0.03, 0.032), 0.85, 0.0], "M_Rodaje": [Color(0.035, 0.035, 0.037), 0.85, 0.0],
	"M_Plataforma": [Color(0.35, 0.35, 0.34), 0.85, 0.0], "M_Pintura_Blanca": [Color(0.75, 0.75, 0.72), 0.6, 0.0],
	"M_Pintura_Amarilla": [Color(0.75, 0.55, 0.05), 0.6, 0.0], "M_Marca_Espera": [Color(0.75, 0.55, 0.05), 0.6, 0.0],
	"M_Zinc": [Color(0.5, 0.52, 0.53), 0.45, 0.8], "M_Hangar_Pared": [Color(0.72, 0.70, 0.64), 0.6, 0.0],
	"M_Muro_Cerca": [Color(0.45, 0.44, 0.41), 0.9, 0.0], "M_Barrotes": [Color(0.02, 0.02, 0.022), 0.5, 0.3],
	"M_Metal_Oscuro": [Color(0.04, 0.045, 0.05), 0.5, 0.6], "M_Letras": [Color(0.86, 0.86, 0.84), 0.3, 0.0],
	"M_Muro_Blanco": [Color(0.78, 0.78, 0.75), 0.85, 0.0], "M_Concreto_Claro": [Color(0.7, 0.69, 0.66), 0.85, 0.0],
	"M_Fachada_Gris": [Color(0.6, 0.61, 0.62), 0.85, 0.0], "M_Antepecho": [Color(0.9, 0.9, 0.88), 0.45, 0.0],
	"M_Letrero_Rojo": [Color(0.7, 0.03, 0.03), 0.4, 0.0], "M_Franjas_Verde": [Color(0.35, 0.4, 0.38), 0.25, 0.2],
	"M_Franjas_Gris": [Color(0.4, 0.4, 0.38), 0.4, 0.1], "M_Asfalto": [Color(0.035, 0.035, 0.037), 0.80, 0.0],
	"M_Acera": [Color(0.33, 0.32, 0.30), 0.90, 0.0], "M_Brocal": [Color(0.55, 0.55, 0.52), 0.85, 0.0],
	"M_Sendero": [Color(0.38, 0.35, 0.30), 0.90, 0.0], "M_Escalera": [Color(0.40, 0.40, 0.40), 0.90, 0.0],
	"M_Plaza": [Color(0.50, 0.44, 0.36), 0.85, 0.0], "M_Grama": [Color(0.07, 0.16, 0.03), 0.95, 0.0],
	"M_Pasto": [Color(0.09, 0.15, 0.04), 0.95, 0.0], "M_Cancha": [Color(0.08, 0.22, 0.12), 0.85, 0.0],
	"M_Terreno": [Color(0.18, 0.15, 0.10), 0.95, 0.0],
}
## material -> [textura, metros que cubre, gris medio de la foto]
const TEXTURAS := {
	"asphalt_02": [["M_Asfalto", "M_Pista", "M_Rodaje"], 3.0, 0.12],
	"concrete_floor_worn_001": [["M_Acera", "M_Plataforma", "M_Sendero", "M_Plaza", "M_Brocal", "M_Escalera", "M_Concreto_Claro"], 2.0, 0.45],
	"leafy_grass": [["M_Grama", "M_Pasto", "M_Seto"], 2.5, 0.3],
	"painted_plaster_wall": [["M_Fachada_Friso", "M_Fachada_Beige", "M_Fachada_Casa", "M_Fachada_Comercial", "M_Muro",
		"M_Hangar_Pared", "M_Antepecho", "M_Muro_Blanco", "M_Fachada_Gris"], 2.0, 0.6],
	"concrete_wall_008": [["M_Fachada_Concreto", "M_Techo_Concreto", "M_Muro_Cerca"], 2.0, 0.4],
	"red_brick_03": [["M_Fachada_Ladrillo"], 2.0, -1.0],
	"corrugated_iron": [["M_Zinc", "M_Santamaria"], 2.0, 0.4],
	"bitumen": [["M_Techo"], 2.0, 0.15],
}

var nombre := "Base Aérea La Carlota, Caracas"
## El relieve ya esta (el suelo se puede medir); las celdas y los arboles siguen llegando un rato despues.
var listo := false
var cargado := 0.0

var _zona: Dictionary
var _alt: PackedFloat32Array
var _n := 0
var _res := 2.0
var _ext := [-2016.0, -2016.0, 2016.0, 2016.0]
var _fondo: PackedFloat32Array
var _fondo_n := 0
var _fondo_res := 50.0
var _fondo_ext := [-14000.0, -14000.0, 14000.0, 14000.0]
var _cabecera := Vector2.ZERO
var _rumbo_pista := 0.0
var _casa := Transform3D.IDENTITY
var _cielo: Node3D
var _plataforma: Node3D
var _objetivo: Node3D
var _materiales := {}
var _terreno_mat: ShaderMaterial


## Esta preparado (herramientas/preparar_lacarlota.py) e importado por Godot.
static func disponible() -> bool:
	return FileAccess.file_exists(CARPETA + "/zona.json") and ResourceLoader.exists(CARPETA + "/celdas/celda_8_8.fbx")


func _ready() -> void:
	var f := FileAccess.open(CARPETA + "/zona.json", FileAccess.READ)
	_zona = JSON.parse_string(f.get_as_text())
	f.close()
	_cielo = Cielo.new()
	_cielo.niebla = 0.00012
	add_child(_cielo)
	_alt = FileAccess.get_file_as_bytes(CARPETA + "/altura.bin").to_float32_array()
	_n = int(_zona["relieve"]["n"])
	_res = float(_zona["relieve"]["res"])
	_ext = _zona["relieve"]["extension"]
	_fondo = FileAccess.get_file_as_bytes(CARPETA + "/fondo.bin").to_float32_array()
	_fondo_n = int(_zona["fondo"]["n"])
	_fondo_res = float(_zona["fondo"]["res"])
	_fondo_ext = _zona["fondo"]["extension"]
	_pista()
	_terreno_mat = ShaderMaterial.new()
	_terreno_mat.shader = load("res://shaders/terreno.gdshader")
	_terreno_mat.set_shader_parameter("satelite", load(CARPETA + "/satelite.jpg"))
	_terreno_mat.set_shader_parameter("pasto_color", load("res://texturas/leafy_grass_diff.jpg"))
	_terreno_mat.set_shader_parameter("pasto_normal", load("res://texturas/leafy_grass_nor_gl.jpg"))
	var e: Array = _zona["satelite"]["extension"]
	_terreno_mat.set_shader_parameter("extension", Vector4(e[0], e[1], e[2], e[3]))
	_plataforma = Node3D.new()
	add_child(_plataforma)
	_cilindro(_plataforma, 1.5, 0.18, Color(0.90, 0.28, 0.02))
	_cilindro(_plataforma, 1.0, 0.20, Color(0.85, 0.85, 0.85))
	_objetivo = Node3D.new()
	add_child(_objetivo)
	for par in [[Vector3(4.4, 0.9, 1.9), 0.75, Color(0.75, 0.06, 0.04)], [Vector3(2.2, 0.7, 1.7), 1.55, Color(0.08, 0.09, 0.11)]]:
		var b := BoxMesh.new()
		b.size = Vector3(par[0].z, par[0].y, par[0].x)
		var mi := MeshInstance3D.new()
		mi.mesh = b
		mi.material_override = _color(par[2], 0.8, 0.0)
		mi.position.y = par[1]
		_objetivo.add_child(mi)
	_objetivo.visible = false
	_terreno()
	listo = true
	_cargar()


## Lo que tarda: el fondo, las celdas, los arboles y las luces, de a poco para no congelar la pantalla.
func _cargar() -> void:
	await get_tree().process_frame
	_relieve_fondo()
	await get_tree().process_frame
	var celdas: Array = _zona["celdas"]
	for i in celdas.size():
		_celda(CARPETA + "/celdas/" + str(celdas[i]))
		cargado = 0.8 * (i + 1) / celdas.size()
		if i % 6 == 5:
			await get_tree().process_frame
	_luces()
	if OS.get_environment("DRON_SIN_ARBOLES") == "" and Vegetacion.disponible():
		await _arboles()
	cargado = 1.0
	print("DRONESIM La Carlota cargada")


# --- relieve ---------------------------------------------------------------------------------------------------

## Altura del terreno (m sobre el centro de la pista) en un punto (este, norte): el de la zona o, fuera, el de fondo.
func altura(e: float, n: float) -> float:
	var c: float = (e - _ext[0]) / _res
	var f: float = (_ext[3] - n) / _res
	if c >= 0.0 and f >= 0.0 and c < _n - 1 and f < _n - 1:
		return _bilineal(_alt, _n, c, f)
	c = (e - _fondo_ext[0]) / _fondo_res
	f = (_fondo_ext[3] - n) / _fondo_res
	return _bilineal(_fondo, _fondo_n, clampf(c, 0.0, _fondo_n - 1.001), clampf(f, 0.0, _fondo_n - 1.001))


static func _bilineal(a: PackedFloat32Array, n: int, c: float, f: float) -> float:
	var c0 := int(c)
	var f0 := int(f)
	var dc := c - c0
	var df := f - f0
	var i := f0 * n + c0
	return lerpf(lerpf(a[i], a[i + 1], dc), lerpf(a[i + n], a[i + n + 1], dc), df)


func _terreno() -> void:
	# la zona en trozos (para que la camara descarte los que no ve), con niveles de detalle
	var lado := (_n - 1) / int(PASO / _res)
	var salto := int(PASO / _res)
	var trozos := ceili(float(lado) / TROZO)
	for ty in trozos:
		for tx in trozos:
			var c0: int = tx * TROZO
			var f0: int = ty * TROZO
			var cn: int = mini(TROZO, lado - c0)
			var fn: int = mini(TROZO, lado - f0)
			if cn <= 0 or fn <= 0:
				continue
			_trozo(func(c: int, f: int) -> Vector3:
				var cc: int = (c0 + c) * salto
				var ff: int = (f0 + f) * salto
				# (algo por debajo: las areas planas de las celdas, como la plataforma, van sobre el relieve real y
				# entre sus vertices el relieve asomaria)
				return Vector3(_ext[0] + cc * _res, _alt[ff * _n + cc] - 0.8, -(_ext[3] - ff * _res)),
				cn, fn, PASO, false)


func _relieve_fondo() -> void:
	var trozo_f := 40
	var lado := _fondo_n - 1
	var trozos := ceili(float(lado) / trozo_f)
	for ty in trozos:
		for tx in trozos:
			var c0: int = tx * trozo_f
			var f0: int = ty * trozo_f
			var cn: int = mini(trozo_f, lado - c0)
			var fn: int = mini(trozo_f, lado - f0)
			_trozo(func(c: int, f: int) -> Vector3:
				var e: float = _fondo_ext[0] + (c0 + c) * _fondo_res
				var n: float = _fondo_ext[3] - (f0 + f) * _fondo_res
				var h: float = _fondo[(f0 + f) * _fondo_n + c0 + c]
				# dentro de la zona va bien por debajo de su relieve (que es mas fino): el de fondo sale de un modelo
				# de superficie, con los edificios grandes y las copas de los arboles incluidos
				if absf(e) < _ext[2] - 10.0 and absf(n) < _ext[3] - 10.0:
					h -= 6.0 if (absf(e) > _ext[2] - 120.0 or absf(n) > _ext[3] - 120.0) else 120.0
				return Vector3(e, h, -n),
				cn, fn, _fondo_res, true)


## Un trozo de malla de (cn x fn) cuadros; punto(c, f) da cada vertice.
func _trozo(punto: Callable, cn: int, fn: int, paso: float, es_fondo: bool) -> void:
	var v := PackedVector3Array()
	v.resize((cn + 1) * (fn + 1))
	for f in fn + 1:
		for c in cn + 1:
			v[f * (cn + 1) + c] = punto.call(c, f)
	var nor := PackedVector3Array()
	nor.resize(v.size())
	for f in fn + 1:
		for c in cn + 1:
			var i := f * (cn + 1) + c
			var hx := v[i + 1].y - v[i].y if c < cn else v[i].y - v[i - 1].y
			var hz := v[i + cn + 1].y - v[i].y if f < fn else v[i].y - v[i - cn - 1].y
			# (filas hacia el sur = +z)
			nor[i] = Vector3(-hx, paso, -hz).normalized()
	var idx := PackedInt32Array()
	idx.resize(cn * fn * 6)
	var k := 0
	for f in fn:
		for c in cn:
			var a := f * (cn + 1) + c
			var b := a + cn + 1
			idx[k] = a
			idx[k + 1] = a + 1
			idx[k + 2] = b
			idx[k + 3] = a + 1
			idx[k + 4] = b + 1
			idx[k + 5] = b
			k += 6
	var arr := []
	arr.resize(Mesh.ARRAY_MAX)
	arr[Mesh.ARRAY_VERTEX] = v
	arr[Mesh.ARRAY_NORMAL] = nor
	arr[Mesh.ARRAY_INDEX] = idx
	var im := ImporterMesh.new()
	im.add_surface(Mesh.PRIMITIVE_TRIANGLES, arr)
	im.generate_lods(25.0, 60.0, [])
	var mi := MeshInstance3D.new()
	mi.mesh = im.get_mesh()
	var mat := _terreno_mat
	if es_fondo:
		mat = _terreno_mat.duplicate()
		mat.set_shader_parameter("detalle", false)
	mi.material_override = mat
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF if es_fondo else GeometryInstance3D.SHADOW_CASTING_SETTING_ON
	add_child(mi)


# --- pista y casa ----------------------------------------------------------------------------------------------

## El eje de la pista sale de sus luces de borde: la direccion en que mas se reparten y sus dos extremos.
func _pista() -> void:
	var pts: Array[Vector2] = []
	for l in _zona["luces"]:
		if l[0] == "luz_pista":
			pts.append(Vector2(l[1], l[2]))
	var centro := Vector2.ZERO
	for p in pts:
		centro += p
	centro /= maxf(pts.size(), 1)
	var sxx := 0.0
	var sxy := 0.0
	var syy := 0.0
	for p in pts:
		var d := p - centro
		sxx += d.x * d.x
		sxy += d.x * d.y
		syy += d.y * d.y
	var ang := 0.5 * atan2(2.0 * sxy, sxx - syy)
	var eje := Vector2(cos(ang), sin(ang))
	if eje.x < 0.0:
		eje = -eje         # hacia el este: se despega por la 11 (rumbo ~105)
	var minimo := 1e9
	for p in pts:
		minimo = minf(minimo, (p - centro).dot(eje))
	_cabecera = centro + eje * minimo
	_rumbo_pista = fposmod(rad_to_deg(atan2(eje.x, eje.y)), 360.0)
	print("DRONESIM La Carlota: pista con rumbo %.1f, cabecera en %s, %d luces" % [_rumbo_pista, _cabecera, pts.size()])


## Donde esta la casa (mirando al norte): la plataforma o, para los de ala fija, la pista.
func casa(en_pista: bool) -> Transform3D:
	var en := PLATAFORMA_EN
	if en_pista:
		var r := deg_to_rad(_rumbo_pista)
		en = _cabecera + Vector2(sin(r), cos(r)) * DESDE_CABECERA
	# (unos centimetros sobre el relieve: las areas de grama y asfalto de las celdas van algo por encima)
	_casa = Transform3D(Basis.IDENTITY, Vector3(en.x, altura(en.x, en.y) + 0.12, -en.y))
	_plataforma.visible = not en_pista
	_plataforma.position = _casa.origin
	return _casa


func rumbo_pista() -> float:
	return _rumbo_pista


## Altura de lo que hay bajo ese punto (relieve o techo de un edificio), en metros sobre la casa.
func suelo_bajo(pos: Vector3) -> float:
	if Vector2(pos.x - _casa.origin.x, pos.z - _casa.origin.z).length() < 1.2:
		return 0.0     # la plataforma
	var h := altura(pos.x, -pos.z)
	var rayo := PhysicsRayQueryParameters3D.create(Vector3(pos.x, pos.y + 1.0, pos.z), Vector3(pos.x, h - 1.0, pos.z))
	var choque := get_world_3d().direct_space_state.intersect_ray(rayo)
	if not choque.is_empty():
		h = maxf(h, choque["position"].y)
	return h - _casa.origin.y


func poner_cielo(hora: float, nubes: float) -> void:
	_cielo.poner(hora, nubes)


func poner_objetivo(visible_: bool, pos: Vector3) -> void:
	_objetivo.visible = visible_
	if visible_:
		_objetivo.position = Vector3(pos.x, altura(pos.x, -pos.z), pos.z)
		_objetivo.rotation.y = -deg_to_rad(35.0)


# --- celdas ----------------------------------------------------------------------------------------------------

func _celda(ruta: String) -> void:
	if not ResourceLoader.exists(ruta):
		return
	var escena: Node3D = (load(ruta) as PackedScene).instantiate()
	add_child(escena)
	for n in escena.find_children("*", "MeshInstance3D", true, false):
		var mi := n as MeshInstance3D
		for s in mi.mesh.get_surface_count():
			var m := mi.mesh.surface_get_material(s)
			mi.set_surface_override_material(s, _material(m.resource_name if m != null else ""))
		mi.visibility_range_end = 4500.0
		if str(mi.name).begins_with("Edificios"):
			# (con colision: el dron se posa en los techos o choca contra ellos)
			mi.create_trimesh_collision()
		else:
			mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF


func _material(nombre_mat: String) -> Material:
	if _materiales.has(nombre_mat):
		return _materiales[nombre_mat]
	var d: Array = MATERIALES.get(nombre_mat, [Color(0.5, 0.5, 0.5), 0.85, 0.0])
	var m := _color(d[0], d[1], d[2])
	for tex in TEXTURAS:
		var t: Array = TEXTURAS[tex]
		if nombre_mat in t[0]:
			m.albedo_texture = load("res://texturas/%s_diff.jpg" % tex)
			m.normal_enabled = true
			m.normal_texture = load("res://texturas/%s_nor_gl.jpg" % tex)
			m.roughness_texture = load("res://texturas/%s_rough.jpg" % tex)
			m.roughness = 1.0
			# (las UV de las celdas van en metros)
			m.uv1_scale = Vector3.ONE / float(t[1])
			if float(t[2]) > 0.0:
				var k: Color = d[0] / float(t[2])
				m.albedo_color = Color(k.r, k.g, k.b).linear_to_srgb()
			else:
				m.albedo_color = Color.WHITE
	if nombre_mat.begins_with("M_Vidrio"):
		m.metallic_specular = 0.9
	_materiales[nombre_mat] = m
	return m


func _color(c: Color, rugosidad: float, metalico: float) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = c.linear_to_srgb()
	m.roughness = rugosidad
	m.metallic = metalico
	return m


func _cilindro(padre: Node3D, diametro: float, alto: float, color: Color) -> void:
	var c := CylinderMesh.new()
	c.top_radius = diametro * 0.5
	c.bottom_radius = diametro * 0.5
	c.height = alto
	c.radial_segments = 24
	var mi := MeshInstance3D.new()
	mi.mesh = c
	mi.material_override = _color(color, 0.8, 0.0)
	padre.add_child(mi)


# --- luces y arboles -------------------------------------------------------------------------------------------

func _luces() -> void:
	# luces de borde de pista (blancas), de rodaje (azules) y de umbral (verdes)
	var colores := {"luz_pista": Color(1.0, 0.95, 0.8), "luz_rodaje": Color(0.2, 0.4, 1.0), "luz_umbral": Color(0.2, 1.0, 0.3)}
	var esfera := SphereMesh.new()
	esfera.radius = 0.25
	esfera.height = 0.5
	esfera.radial_segments = 8
	esfera.rings = 4
	for tipo in colores:
		var lista: Array = _zona["luces"].filter(func(l): return l[0] == tipo)
		var mm := MultiMesh.new()
		mm.transform_format = MultiMesh.TRANSFORM_3D
		mm.mesh = esfera
		mm.instance_count = lista.size()
		for k in lista.size():
			var l: Array = lista[k]
			mm.set_instance_transform(k, Transform3D(Basis.IDENTITY, Vector3(l[1], altura(l[1], l[2]) + 0.35, -float(l[2]))))
		var mat := StandardMaterial3D.new()
		mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		mat.albedo_color = colores[tipo]
		var mmi := MultiMeshInstance3D.new()
		mmi.multimesh = mm
		mmi.material_override = mat
		mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(mmi)


func _arboles() -> void:
	var a := FileAccess.get_file_as_bytes(CARPETA + "/arboles.bin").to_float32_array()
	var lista: Array = []
	var pista_dir := Vector2(sin(deg_to_rad(_rumbo_pista)), cos(deg_to_rad(_rumbo_pista)))
	for i in range(0, a.size(), 5):
		var e := a[i]
		var n := a[i + 1]
		var p := Vector2(e, n)
		# fuera de la pista y de la plataforma
		var rel := p - _cabecera
		if absf(rel.dot(Vector2(-pista_dir.y, pista_dir.x))) < 40.0 and rel.dot(pista_dir) > -50.0 and rel.dot(pista_dir) < 2100.0:
			continue
		if p.distance_to(PLATAFORMA_EN) < 25.0:
			continue
		var h := fposmod(sin(e * 12.9898 + n * 78.233) * 43758.5453, 1.0)
		var especie := Vegetacion.elegir(h, fposmod(h * 7.31, 1.0))
		lista.append([especie[0], Vector3(e, a[i + 2], -n), float(especie[1]) * clampf(a[i + 3], 0.6, 1.4) * 0.8,
			deg_to_rad(a[i + 4])])
	var vegetacion := Vegetacion.new()
	# (son decenas de miles: sin el modelo completo, el aligerado hasta 220 m y despues la imagen)
	vegetacion.celda = 100.0
	vegetacion.cerca = 0.0
	vegetacion.medio = 220.0
	add_child(vegetacion)
	_cielo.vegetacion = vegetacion
	await vegetacion.plantar(lista)
	_cielo.refrescar()
	print("DRONESIM La Carlota: %d arboles" % lista.size())
