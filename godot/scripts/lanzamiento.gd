extends Node3D
## Lo que acompana el despegue de los drones de ala fija (como en DSPawn.cpp): la rampa de lanzamiento, el carro de
## despegue que se queda atras y el cohete de arranque con su llama, su humo y el cohete vacio que cae.

const BOCANADAS := 160
const VIDA_S := 9.0

## El simulador (principal.gd): el dron, si esta en pista y el dron elegido.
var p

var _unidad := BoxMesh.new()
var _rueda := CylinderMesh.new()
var _rampa: Node3D
var _piezas_rampa: Array[MeshInstance3D] = []
var _rampa_puesta := Vector4.ZERO
var _carro: Node3D
var _piezas_carro: Array[MeshInstance3D] = []
var _carro_puesto := Vector2.ZERO
var _carro_antes := Vector3.ZERO
var _carro_vel := Vector3.ZERO
var _llama: MeshInstance3D
var _luz: OmniLight3D
var _suelto: MeshInstance3D
var _humo: Array[MeshInstance3D] = []
var _humo_mat: Array[StandardMaterial3D] = []
var _edad: PackedFloat32Array
var _vida: PackedFloat32Array
var _tam: PackedFloat32Array
var _vel: PackedVector3Array
var _siguiente := 0
var _cohete_antes := false
var _tobera_antes := Vector3.ZERO
var _cayendo := -1.0
var _vel_suelto := Vector3.ZERO


func _ready() -> void:
	_unidad.size = Vector3.ONE
	_rueda.top_radius = 0.5
	_rueda.bottom_radius = 0.5
	_rueda.height = 1.0
	_rueda.radial_segments = 16


func _mat(color: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = color.linear_to_srgb()
	m.roughness = 0.8
	return m


func _pieza(padre: Node3D, mesh: Mesh, mat: Material) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	mi.mesh = mesh
	mi.material_override = mat
	padre.add_child(mi)
	return mi


func actualizar(m: Dictionary, dt: float) -> void:
	_poner_rampa(m)
	_poner_cohete(m, dt)
	_poner_carro(m, dt)


func _poner_rampa(m: Dictionary) -> void:
	# dos rieles inclinados sobre cuatro patas, mirando a lo largo de la pista; se queda en tierra cuando el dron sale
	var r: Array = m.get("rampa", [])
	var hay: bool = p.en_pista and r.size() >= 3 and float(r[1]) > 0.1
	if not hay:
		if _rampa != null:
			_rampa.visible = false
		return
	var d: Dictionary = p.dron_elegido()
	var ancho := clampf(d["medidas"].y * 0.16, 0.14, 0.9)
	var medidas := Vector4(float(r[0]), float(r[1]), float(r[2]), ancho)
	if _rampa == null:
		_rampa = Node3D.new()
		add_child(_rampa)
		var pintura := _mat(Color(0.16, 0.17, 0.11))
		for i in 8:
			_piezas_rampa.append(_pieza(_rampa, _unidad, pintura))
	_rampa.visible = true
	# (en la casa, mirando a lo largo de la pista)
	_rampa.transform = p.casa * Transform3D(Basis(Vector3.UP, -deg_to_rad(p.escenario.rumbo_pista())), Vector3.ZERO)
	if medidas == _rampa_puesta:
		return
	_rampa_puesta = medidas
	var a := deg_to_rad(medidas.x)
	var largo := medidas.y
	var alto := medidas.z
	var co := cos(a)
	var se := sin(a)
	# (el riel empieza un poco detras del dron y pasa 6 cm por debajo de su panza)
	var s0 := -0.25 * largo
	var s1 := largo
	var grosor := clampf(ancho * 0.22, 0.05, 0.14)
	var punto := func(s: float, lado: float) -> Vector3:
		return Vector3(lado, alto - grosor * 0.5 - 0.06 + s * se, -s * co)
	for k in 2:
		var lado := -ancho if k == 0 else ancho
		var riel := _piezas_rampa[k]
		riel.position = punto.call((s0 + s1) * 0.5, lado)
		riel.basis = Basis.from_euler(Vector3(a, 0, 0)).scaled_local(Vector3(grosor, grosor, s1 - s0))
		for q in 2:
			var arriba: Vector3 = punto.call(0.85 * s1 if q == 0 else 0.8 * s0, lado)
			var pata := _piezas_rampa[2 + k * 2 + q]
			pata.position = Vector3(arriba.x, arriba.y * 0.5, arriba.z)
			pata.basis = Basis.from_scale(Vector3(grosor, maxf(arriba.y, 0.02), grosor))
	for q in 2:
		var centro: Vector3 = punto.call(0.85 * s1 if q == 0 else 0.8 * s0, 0.0)
		_piezas_rampa[6 + q].position = centro
		_piezas_rampa[6 + q].basis = Basis.from_scale(Vector3(2.0 * ancho, grosor, grosor))


func _poner_carro(m: Dictionary, dt: float) -> void:
	# un bastidor con tres ruedas a la medida del dron: lo sigue mientras va encima y, al despegar, rueda solo y frena
	var alto := float(m.get("carro", 0.0))
	if not (p.en_pista and alto > 0.05):
		if _carro != null:
			_carro.visible = false
		return
	var med: Vector3 = p.dron_elegido()["medidas"]
	var largo := med.x * 0.42
	var via := clampf(med.y * 0.22, 0.5, 2.6)
	var rueda := clampf(alto * 0.42, 0.18, 0.6)
	if _carro == null:
		_carro = Node3D.new()
		add_child(_carro)
		var naranja := _mat(Color(0.75, 0.24, 0.03))
		var goma := _mat(Color(0.02, 0.02, 0.02))
		# 0-2: largueros y travesano; 3-5: patas; 6-8: ruedas; 9-10: cunas donde apoya el dron
		for i in 11:
			var es_rueda := i >= 6 and i <= 8
			_piezas_carro.append(_pieza(_carro, _rueda if es_rueda else _unidad, goma if es_rueda else naranja))
	_carro.visible = true
	if not _carro_puesto.is_equal_approx(Vector2(largo, alto)):
		_carro_puesto = Vector2(largo, alto)
		var viga := clampf(alto * 0.09, 0.05, 0.14)
		var z_bast := rueda + viga
		var x0 := -largo * 0.5
		var x1 := largo * 0.5
		for k in 2:
			var y := (-1.0 if k == 0 else 1.0) * via * 0.5
			_caja(_piezas_carro[k], Vector3(0, y, z_bast), Vector3(largo, viga, viga))
			_poner_rueda(_piezas_carro[6 + k], Vector3(x0 * 0.8, y, rueda * 0.5), rueda)
			_caja(_piezas_carro[3 + k], Vector3(x0 * 0.8, y, (z_bast + rueda * 0.5) * 0.5), Vector3(viga, viga, z_bast - rueda * 0.5))
			var xc := x0 * 0.55 if k == 0 else x1 * 0.55
			_caja(_piezas_carro[9 + k], Vector3(xc, 0, (z_bast + alto) * 0.5), Vector3(viga, via, maxf(alto - z_bast, 0.02)))
		_caja(_piezas_carro[2], Vector3(x1 * 0.9, 0, z_bast), Vector3(viga, via, viga))
		_poner_rueda(_piezas_carro[8], Vector3(x1 * 0.9, 0, rueda * 0.5), rueda)
		_caja(_piezas_carro[5], Vector3(x1 * 0.9, 0, (z_bast + rueda * 0.5) * 0.5), Vector3(viga, viga, z_bast - rueda * 0.5))
	if bool(m.get("en_carro", false)):
		var pos: Vector3 = p.dron.global_position - Vector3(0, alto, 0)
		if dt > 1e-4 and _carro_antes != Vector3.ZERO:
			_carro_vel = (pos - _carro_antes) / dt
			_carro_vel.y = 0.0
		_carro_antes = pos
		_carro.position = pos
		_carro.rotation = Vector3(0, p.dron.global_rotation.y, 0)
	elif _carro_vel.length() > 0.05:
		var v := _carro_vel.length()
		_carro_vel *= maxf(0.0, v - 4.0 * dt) / v
		_carro.position += _carro_vel * dt
		_carro_antes = Vector3.ZERO


## Una pieza del carro en medidas de Unreal (m: adelante, derecha, arriba).
static func _caja(mi: MeshInstance3D, pos: Vector3, tam: Vector3) -> void:
	mi.position = Vector3(pos.y, pos.z, -pos.x)
	mi.basis = Basis.from_scale(Vector3(tam.y, tam.z, tam.x))


static func _poner_rueda(mi: MeshInstance3D, pos: Vector3, diametro: float) -> void:
	mi.position = Vector3(pos.y, pos.z, -pos.x)
	mi.basis = Basis.from_euler(Vector3(0, 0, PI / 2.0)).scaled_local(Vector3(diametro, diametro * 0.35, diametro))


func _armar_cohete() -> void:
	var fuego := StandardMaterial3D.new()
	fuego.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	fuego.albedo_color = Color(1.0, 0.62, 0.22)
	fuego.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	fuego.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	var esfera := SphereMesh.new()
	esfera.radial_segments = 12
	esfera.rings = 6
	_llama = _pieza(self, esfera, fuego)
	_llama.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_llama.visible = false
	_luz = OmniLight3D.new()
	_luz.light_color = Color(1.0, 0.55, 0.2)
	_luz.omni_range = 40.0
	_luz.visible = false
	add_child(_luz)
	_suelto = _pieza(self, _rueda, _mat(Color(0.12, 0.12, 0.11)))
	_suelto.visible = false
	var bocanada := SphereMesh.new()
	bocanada.radial_segments = 10
	bocanada.rings = 5
	for i in BOCANADAS:
		var mat := StandardMaterial3D.new()
		mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
		mat.roughness = 1.0
		mat.albedo_color = Color(0.9, 0.9, 0.9, 0.0)
		var mi := _pieza(self, bocanada, mat)
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		mi.visible = false
		_humo.append(mi)
		_humo_mat.append(mat)
	_edad.resize(BOCANADAS)
	_edad.fill(-1.0)
	_vida.resize(BOCANADAS)
	_tam.resize(BOCANADAS)
	_vel.resize(BOCANADAS)


func _poner_cohete(m: Dictionary, dt: float) -> void:
	var encendido := bool(m.get("cohete", false))
	if _llama == null:
		if not encendido:
			return
		_armar_cohete()
	var d: Dictionary = p.dron_elegido()
	var med: Vector3 = d["medidas"]
	# el tamano de todo va con el del dron (1 = un dron de 3,5 m de largo)
	var k := clampf(med.x / 3.5, 0.35, 2.5)
	var giro: Basis = p.dron.global_basis
	var adelante := -giro.z.normalized()
	var tobera: Vector3 = p.dron.global_position - adelante * (med.x * 0.5) + giro.y.normalized() * (med.z * 0.2)
	if encendido:
		var tiembla := randf_range(0.8, 1.25)
		_llama.visible = true
		_llama.global_transform = Transform3D(giro.orthonormalized().scaled_local(Vector3(0.42 * k, 0.42 * k, 2.3 * k * tiembla)),
			tobera - adelante * (0.95 * k * tiembla))
		_luz.visible = true
		_luz.global_position = tobera - adelante * (0.6 * k)
		_luz.light_energy = 6.0 * k * tiembla
		var desde := _tobera_antes if _cohete_antes else tobera
		var n := clampi(ceili(desde.distance_to(tobera) / (0.28 * k)), 2, 10)
		for i in n:
			var j := _siguiente
			_siguiente = (_siguiente + 1) % BOCANADAS
			_edad[j] = 0.0
			_tam[j] = randf_range(0.65, 1.45)
			_vida[j] = VIDA_S * randf_range(0.6, 1.0)
			var azar := Vector3(randf_range(-1, 1), randf_range(-1, 1), randf_range(-1, 1)).limit_length(1.0)
			_vel[j] = -adelante * randf_range(5.0, 15.0) + azar * 2.6
			_humo[j].global_position = desde.lerp(tobera, (i + randf()) / n) + azar * 0.22 * k
			_humo[j].visible = true
	else:
		_llama.visible = false
		_luz.visible = false
		if _cohete_antes and dt > 1e-4:
			# se apago: el cohete vacio se suelta y cae con la velocidad que llevaba
			_cayendo = 0.0
			_vel_suelto = (tobera - _tobera_antes) / dt * 0.9
			_suelto.global_transform = Transform3D(giro.orthonormalized() * Basis.from_euler(Vector3(-PI / 2.0, 0, 0)),
				tobera - giro.y.normalized() * 0.12 * k).scaled_local(Vector3(0.16 * k, 0.75 * k, 0.16 * k))
			_suelto.visible = true
	_cohete_antes = encendido
	_tobera_antes = tobera
	if _cayendo >= 0.0:
		_cayendo += dt
		_vel_suelto += Vector3(0, -9.81, 0) * dt
		_vel_suelto *= exp(-0.25 * dt)
		var pos := _suelto.global_position + _vel_suelto * dt
		var piso: float = p.casa.origin.y + 0.1
		if pos.y <= piso:
			pos.y = piso
			_cayendo = -1.0
		else:
			_suelto.rotate(_suelto.global_basis.x.normalized(), 2.4 * dt)
		_suelto.global_position = pos
	for j in BOCANADAS:
		if _edad[j] < 0.0:
			continue
		_edad[j] += dt
		var f := _edad[j] / _vida[j]
		if f >= 1.0:
			_edad[j] = -1.0
			_humo[j].visible = false
			continue
		# el chorro se frena enseguida; despues la bocanada sube despacio, se la lleva la brisa, crece y se aclara
		_vel[j] *= exp(-2.4 * dt)
		var radio := (0.35 + 1.55 * sqrt(_edad[j])) * _tam[j] * k * 0.5
		var pos := _humo[j].global_position + (_vel[j] + Vector3(0.2, 0.3 + 0.25 * _tam[j], -0.35)) * dt
		var piso_humo: float = p.casa.origin.y + radio * 0.45
		if pos.y < piso_humo:
			pos.y = piso_humo
			_vel[j].y = maxf(_vel[j].y, 0.0)
		_humo[j].global_position = pos
		_humo[j].scale = Vector3.ONE * radio * 2.0
		var calor := clampf(1.0 - _edad[j] / 0.22, 0.0, 1.0)
		var g := lerpf(0.95, 0.72, f)
		_humo_mat[j].albedo_color = Color(g, g * 0.99, g * 0.97).lerp(Color(1.0, 0.6, 0.2), calor) \
			* Color(1, 1, 1, 0.85 * minf(1.0, _edad[j] / 0.08) * pow(1.0 - f, 1.3))
