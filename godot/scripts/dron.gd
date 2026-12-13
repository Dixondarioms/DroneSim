extends Node3D
## El dron en la vista: el modelo 3D elegido o, si no hay, el dron basico de entrenamiento hecho con formas simples.
## Su origen esta en el suelo, bajo el centro; mira hacia -Z.

## Largo, ancho y alto en metros.
var medidas := Vector3(0.55, 0.55, 0.17)
## Donde va la camara del dron (en el marco del dron).
var lente := Vector3(0.0, 0.045, -0.15)

var _basico: Node3D
var _helices: Array[MeshInstance3D] = []
var _angulos := [0.0, 0.0, 0.0, 0.0]
var _estabilizador: Node3D
var _modelo: Node3D = null
## Las helices del modelo cargado (modelos.gd: [eje, direccion, disco, motor, sentido]) y cuanto lleva girado cada una.
var _helices_modelo: Array = []
var _angulos_modelo := PackedFloat32Array()
var _ver_basico := true
var _oculto := false


func _ready() -> void:
	_basico = Node3D.new()
	add_child(_basico)
	# (medidas del dron de Unreal, en cm: X adelante, Y derecha, Z arriba)
	var z0 := 11.0
	var gris := Color(0.035, 0.038, 0.045)
	var claro := Color(0.55, 0.57, 0.60)
	var negro := Color(0.008, 0.008, 0.010)
	_pieza("caja", _basico, Vector3(0, 0, z0), 0.0, Vector3(0.24, 0.11, 0.055), gris)
	_pieza("caja", _basico, Vector3(-3, 0, z0 + 3.4), 0.0, Vector3(0.15, 0.08, 0.022), claro)
	var dm := 15.5
	var motores := [Vector2(dm, dm), Vector2(-dm, -dm), Vector2(dm, -dm), Vector2(-dm, dm)]
	for i in 4:
		var p: Vector2 = motores[i]
		var yaw := rad_to_deg(atan2(p.y, p.x))
		_pieza("caja", _basico, Vector3(p.x * 0.5, p.y * 0.5, z0 + 1.0), yaw, Vector3(0.22, 0.024, 0.018), gris)
		_pieza("cilindro", _basico, Vector3(p.x, p.y, z0 + 3.2), 0.0, Vector3(0.034, 0.034, 0.032), negro)
		# los de delante con la luz roja, los de atras verde: se sabe hacia donde mira el dron desde lejos
		var luz := _pieza("esfera", _basico, Vector3(p.x, p.y, z0 - 0.4), 0.0, Vector3(0.022, 0.022, 0.022),
			Color(0.9, 0.03, 0.02) if p.x > 0.0 else Color(0.03, 0.8, 0.08))
		var m := luz.material_override as StandardMaterial3D
		m.emission_enabled = true
		m.emission = m.albedo_color
		m.emission_energy_multiplier = 2.0
		_helices.append(_pieza("caja", _basico, Vector3(p.x, p.y, z0 + 5.2), 0.0, Vector3(0.235, 0.022, 0.004), claro))
		_pieza("caja", _basico, Vector3(p.x * 0.82, p.y * 0.82, z0 - 5.0), 0.0, Vector3(0.014, 0.014, 0.12), gris)
	_estabilizador = Node3D.new()
	_basico.add_child(_estabilizador)
	_estabilizador.position = _cm(Vector3(11, 0, z0 - 6.5))
	_pieza("esfera", _estabilizador, Vector3.ZERO, 0.0, Vector3(0.052, 0.052, 0.052), negro)
	var lente_cam := _pieza("cilindro", _estabilizador, Vector3(2.6, 0, 0), 0.0, Vector3(0.026, 0.026, 0.012), Color(0.02, 0.03, 0.06))
	lente_cam.rotation = Vector3(-PI / 2.0, 0.0, 0.0)
	_pieza("caja", _basico, Vector3(11, 0, z0 - 3.4), 0.0, Vector3(0.02, 0.066, 0.014), gris)


static func _cm(ue: Vector3) -> Vector3:
	# de cm de Unreal (adelante, derecha, arriba) a metros de Godot
	return Vector3(ue.y, ue.z, -ue.x) / 100.0


func _pieza(forma: String, padre: Node3D, pos_cm: Vector3, yaw: float, tam: Vector3, color: Color) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	match forma:
		"caja":
			var b := BoxMesh.new()
			b.size = Vector3(tam.y, tam.z, tam.x)
			mi.mesh = b
		"cilindro":
			var c := CylinderMesh.new()
			c.top_radius = tam.x * 0.5
			c.bottom_radius = tam.x * 0.5
			c.height = tam.z
			c.radial_segments = 16
			mi.mesh = c
		_:
			var s := SphereMesh.new()
			s.radius = tam.x * 0.5
			s.height = tam.x
			s.radial_segments = 12
			s.rings = 6
			mi.mesh = s
	var mat := StandardMaterial3D.new()
	mat.albedo_color = color.linear_to_srgb()
	mat.roughness = 0.6
	mi.material_override = mat
	mi.position = _cm(pos_cm)
	mi.rotation.y = -deg_to_rad(yaw)
	padre.add_child(mi)
	return mi


## Pone un modelo (null: el dron basico; o nada, mientras carga el modelo, si ver_basico es false).
func poner(modelo: Node3D, med: Vector3, ver_basico := true) -> void:
	if _modelo != null and _modelo.get_parent() == self:
		remove_child(_modelo)
	_modelo = modelo
	_helices_modelo = []
	if _modelo != null:
		add_child(_modelo)
		_helices_modelo = _modelo.get_meta("helices", [])
		_angulos_modelo.resize(_helices_modelo.size())
		_angulos_modelo.fill(0.0)
		medidas = med
		# la camara: delante y un poco por debajo de la mitad de la altura (donde suelen llevarla)
		lente = Vector3(0.0, medidas.z * 0.35, -(medidas.x * 0.5 + 0.03))
		if maxf(medidas.x, maxf(medidas.y, medidas.z)) > 1.5:
			# los aviones llevan la camara en una torreta bajo el morro
			lente = Vector3(0.0, medidas.z * 0.15, -medidas.x * 0.30)
	else:
		medidas = Vector3(0.55, 0.55, 0.17) if ver_basico else med
		lente = Vector3(0.0, 0.045, -0.15)
	_ver_basico = _modelo == null and ver_basico
	ocultar(_oculto)


func actualizar(pos: Vector3, giro: Basis, m: Dictionary, dt: float) -> void:
	global_transform = Transform3D(giro, pos)
	var rpm: Array = m.get("rpm", [0, 0, 0, 0])
	for i in _helices.size():
		var sentido := 1.0 if i < 2 else -1.0
		var r := float(rpm[i]) if i < rpm.size() else 0.0
		_angulos[i] = fmod(_angulos[i] + sentido * _vueltas_visibles(r) * 360.0 * dt, 360.0)
		_helices[i].rotation.y = -deg_to_rad(_angulos[i])
	for i in _helices_modelo.size():
		var h: Array = _helices_modelo[i]
		var motor: int = h[3]
		var r := float(rpm[motor]) if motor < rpm.size() else 0.0
		_angulos_modelo[i] = fmod(_angulos_modelo[i] + h[4] * _vueltas_visibles(r) * TAU * dt, TAU)
		(h[0] as Node3D).basis = Basis(h[1], -_angulos_modelo[i])
		# el disco que se ve con la helice a toda velocidad
		var mat := (h[2] as MeshInstance3D).material_override as StandardMaterial3D
		var c := mat.albedo_color
		c.a = 0.28 * smoothstep(1500.0, 4500.0, r)
		mat.albedo_color = c
	# la camara se queda nivelada aunque el dron se incline
	_estabilizador.global_basis = Basis.from_euler(Vector3(deg_to_rad(float(m.get("gimbal", 0.0))),
		-deg_to_rad(float(m.get("rumbo", 0.0))), 0.0))


## Vueltas por segundo que se dibujan: a las rpm reales (unas 90 vueltas por segundo) la imagen las muestrearia y se
## verian quietas o girando al reves; con un tope de 7 se ve claro que giran, y el disco hace el resto.
static func _vueltas_visibles(rpm: float) -> float:
	return 7.0 * smoothstep(0.0, 2500.0, rpm)


func ocultar(oculto: bool) -> void:
	_oculto = oculto
	_basico.visible = _ver_basico and not oculto
	if _modelo != null:
		_modelo.visible = not oculto
