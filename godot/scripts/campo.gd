extends Node3D
## El campo de entrenamiento (como DSCampo.cpp en Unreal): suelo con cuadricula y pista, plataforma de casa,
## contenedores, galpones, torre, postes, arboles, el edificio de la DIDA y el vehiculo objetivo de los ejercicios de
## camara. Es llano y la casa esta en el origen, mirando hacia -Z.
##
## Lo que todo escenario da a principal.gd: nombre, casa(en_pista), rumbo_pista(), suelo_bajo(pos), poner_cielo(),
## poner_objetivo() y listo (true cuando termino de armarse).

const Vegetacion := preload("res://scripts/vegetacion.gd")
const Cielo := preload("res://scripts/cielo.gd")
const DIDA_GIRO := 132.0

var nombre := "Campo de entrenamiento"
var listo := true

var _cielo: Node3D
var _objetivo: Node3D
var _mats := {}


static func ue(x: float, y: float, z: float) -> Vector3:
	# de metros de Unreal (adelante, derecha, arriba) a Godot (derecha, arriba, atras)
	return Vector3(y, z, -x)


func _ready() -> void:
	_cielo = Cielo.new()
	add_child(_cielo)
	var suelo := MeshInstance3D.new()
	var plano := PlaneMesh.new()
	plano.size = Vector2(4000, 4000)
	suelo.mesh = plano
	var sm := ShaderMaterial.new()
	sm.shader = load("res://shaders/suelo.gdshader")
	# texturas de Poly Haven (CC0)
	for par in [["pasto", "leafy_grass"], ["ralo", "sparse_grass"], ["asfalto", "asphalt_02"], ["aerea", "aerial_grass_rock"]]:
		sm.set_shader_parameter(par[0] + "_color", load("res://texturas/%s_diff.jpg" % par[1]))
		sm.set_shader_parameter(par[0] + "_normal", load("res://texturas/%s_nor_gl.jpg" % par[1]))
		sm.set_shader_parameter(par[0] + "_rugosidad", load("res://texturas/%s_rough.jpg" % par[1]))
	suelo.material_override = sm
	suelo.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(suelo)
	# plataforma de casa: aro naranja de 1,5 m y centro blanco de 1 m (la cara de arriba a 10 cm)
	_cilindro(Vector3(0, 0, 0), 1.5, 0.18, Color(0.90, 0.28, 0.02))
	_cilindro(Vector3(0, 0, 0), 1.0, 0.20, Color(0.85, 0.85, 0.85))
	# contenedores de 6 m
	var azul := Color(0.03, 0.12, 0.33)
	var rojo := Color(0.42, 0.05, 0.03)
	var ocre := Color(0.55, 0.36, 0.06)
	var cont := Vector3(6.1, 2.4, 2.6)
	_caja(ue(60, 40, 1.3), cont, 20, azul)
	_caja(ue(63, 44, 3.9), cont, 20, rojo)
	_caja(ue(72, 36, 1.3), cont, -35, rojo)
	_caja(ue(-45, 55, 1.3), cont, 80, ocre)
	_caja(ue(-52, 51, 1.3), cont, 80, azul)
	_caja(ue(110, -25, 1.3), cont, 5, ocre)
	# galpones y torre
	var galpon := Color(0.50, 0.52, 0.54)
	var techo := Color(0.20, 0.07, 0.05)
	var galpones := [Vector2(-70, -95), Vector2(150, 120), Vector2(330, 60)]
	for i in 3:
		var g: Vector2 = galpones[i]
		_caja(ue(g.x, g.y, 3.5), Vector3(30, 18, 7), i * 25.0, galpon)
		_caja(ue(g.x, g.y, 7.3), Vector3(31, 19, 0.6), i * 25.0, techo)
	_caja(ue(220, -140, 12), Vector3(5, 5, 24), 0, galpon)
	_caja(ue(220, -140, 24.5), Vector3(7, 7, 1), 0, techo)
	# postes de 8 m a 100 m de casa, con la punta roja
	for i in 8:
		var a := i * PI / 4.0
		var p := Vector2(cos(a) * 100.0, sin(a) * 100.0)
		_cilindro(ue(p.x, p.y, 4), 0.14, 8, Color(0.75, 0.75, 0.72))
		var punta := _malla(_esfera(0.2), Color(0.9, 0.1, 0.05))
		punta.position = ue(p.x, p.y, 8.1)
	_arboles(galpones)
	_edificio_dida()
	# el objetivo de los ejercicios de camara: un vehiculo rojo con la cabina oscura encima
	_objetivo = Node3D.new()
	add_child(_objetivo)
	var carroceria := _malla(_caja_malla(Vector3(4.4, 1.9, 0.9)), Color(0.75, 0.06, 0.04), _objetivo)
	carroceria.position = Vector3(0, 0.75, 0)
	var cabina := _malla(_caja_malla(Vector3(2.2, 1.7, 0.7)), Color(0.08, 0.09, 0.11), _objetivo)
	cabina.position = Vector3(0, 1.55, 0)
	_objetivo.visible = false


## Donde esta la casa: en el campo, en el origen para todos (los de ala fija salen de ahi a lo largo de -Z).
func casa(_en_pista: bool) -> Transform3D:
	return Transform3D.IDENTITY


func rumbo_pista() -> float:
	return 0.0


## Altura de lo que hay bajo ese punto, en metros sobre la casa (el campo es llano).
func suelo_bajo(_pos: Vector3) -> float:
	return 0.0


func poner_cielo(hora: float, nubes: float) -> void:
	_cielo.poner(hora, nubes)


func poner_objetivo(visible_: bool, pos: Vector3) -> void:
	_objetivo.visible = visible_
	if visible_:
		_objetivo.position = Vector3(pos.x, 0.0, pos.z)
		_objetivo.rotation.y = -deg_to_rad(35.0)


func _material(color: Color) -> StandardMaterial3D:
	if not _mats.has(color):
		var m := StandardMaterial3D.new()
		m.albedo_color = color.linear_to_srgb()
		m.roughness = 0.85
		_mats[color] = m
	return _mats[color]


func _malla(mesh: Mesh, color: Color, padre: Node3D = null) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	mi.mesh = mesh
	mi.material_override = _material(color)
	(padre if padre != null else self).add_child(mi)
	return mi


## Una caja con medidas de Unreal (largo adelante, ancho, alto) y su giro.
static func _caja_malla(tam_ue: Vector3) -> BoxMesh:
	var b := BoxMesh.new()
	b.size = Vector3(tam_ue.y, tam_ue.z, tam_ue.x)
	return b


static func _esfera(radio: float) -> SphereMesh:
	var s := SphereMesh.new()
	s.radius = radio
	s.height = radio * 2.0
	s.radial_segments = 12
	s.rings = 6
	return s


func _caja(pos: Vector3, tam_ue: Vector3, yaw: float, color: Color) -> void:
	var mi := _malla(_caja_malla(tam_ue), color)
	mi.position = pos
	mi.rotation.y = -deg_to_rad(yaw)


func _cilindro(pos: Vector3, diametro: float, alto: float, color: Color) -> void:
	var c := CylinderMesh.new()
	c.top_radius = diametro * 0.5
	c.bottom_radius = diametro * 0.5
	c.height = alto
	c.radial_segments = 24
	_malla(c, color).position = pos


func _arboles(galpones: Array) -> void:
	# repartidos a partir de 130 m, siempre los mismos: modelos reales si estan (vegetacion.gd), si no tronco y copa
	if OS.get_environment("DRON_SIN_ARBOLES") != "":
		return
	if Vegetacion.disponible():
		var lista: Array = []
		var azar_v := RandomNumberGenerator.new()
		azar_v.seed = 20261210
		for i in 420:
			var r := 130.0 + 1500.0 * pow(azar_v.randf(), 2.0)
			var a := azar_v.randf() * TAU
			var p := Vector2(cos(a) * r, sin(a) * r)
			var especie := Vegetacion.elegir(azar_v.randf(), azar_v.randf())
			if (p.x > 90.0 and p.x < 410.0 and absf(p.y + 60.0) < 25.0) or p.distance_to(galpones[1]) < 30.0 \
					or p.distance_to(galpones[2]) < 30.0:
				continue
			lista.append([especie[0], ue(p.x, p.y, 0.0), especie[1], azar_v.randf() * TAU])
		var vegetacion := Vegetacion.new()
		add_child(vegetacion)
		_cielo.vegetacion = vegetacion
		await vegetacion.plantar(lista)
		_cielo.refrescar()
		return
	var tronco := CylinderMesh.new()
	tronco.top_radius = 0.5
	tronco.bottom_radius = 0.5
	tronco.height = 1.0
	tronco.radial_segments = 6
	var copa := _esfera(0.5)
	var grupos := [[], [], []]
	var azar := RandomNumberGenerator.new()
	azar.seed = 20261210
	for i in 420:
		var r := 130.0 + 1500.0 * pow(azar.randf(), 2.0)
		var a := azar.randf() * TAU
		var p := Vector2(cos(a) * r, sin(a) * r)
		if (p.x > 90.0 and p.x < 410.0 and absf(p.y + 60.0) < 25.0) or p.distance_to(galpones[1]) < 30.0 \
				or p.distance_to(galpones[2]) < 30.0:
			continue
		var h := 5.0 + 7.0 * azar.randf()
		grupos[0].append(Transform3D(Basis.from_scale(Vector3(0.35, h * 0.6, 0.35)), ue(p.x, p.y, h * 0.3)))
		grupos[1 + i % 2].append(Transform3D(Basis.from_scale(Vector3(h * 0.7, h * 0.65, h * 0.7)), ue(p.x, p.y, h * 0.75)))
	var colores := [Color(0.10, 0.065, 0.035), Color(0.035, 0.115, 0.030), Color(0.060, 0.150, 0.035)]
	for g in 3:
		var mm := MultiMesh.new()
		mm.transform_format = MultiMesh.TRANSFORM_3D
		mm.mesh = tronco if g == 0 else copa
		mm.instance_count = grupos[g].size()
		for k in grupos[g].size():
			mm.set_instance_transform(k, grupos[g][k])
		var mmi := MultiMeshInstance3D.new()
		mmi.multimesh = mm
		mmi.material_override = _material(colores[g])
		add_child(mmi)


## El edificio de la DIDA (Maracay, del repositorio simulador-igla) junto a la casa, con sus palmas y bananos y la
## fachada mirando a la casa. Su entorno (calle, hangares, arboles de bloques) lo quita herramientas/recortar_dida.py.
## No va en git (lleva vegetacion de Fab, que no se puede redistribuir): si no esta, el campo sigue sin el.
func _edificio_dida() -> void:
	const RUTA := "res://edificios/dida_edificio_solo.glb"
	if not ResourceLoader.exists(RUTA):
		return
	var dida: Node3D = (load(RUTA) as PackedScene).instantiate()
	dida.position = ue(-38.0, -42.0, 0.0)
	dida.rotation.y = deg_to_rad(DIDA_GIRO)
	add_child(dida)
