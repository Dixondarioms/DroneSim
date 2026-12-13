extends Node3D
## Arboles reales (Poly Haven, CC0, aligerados con herramientas/aligerar_arbol.py) repartidos por el campo, en tres
## niveles segun la distancia de su celda a la camara: el modelo completo, el aligerado y, lejos, una imagen del arbol
## que mira siempre a la camara (se saca del modelo al arrancar). Asi caben cientos de arboles en graficos integrados.

## Lado de las celdas en que se agrupan los arboles y distancias a las que cambian de nivel (m).
var celda := 80.0
var cerca := 90.0
var medio := 320.0

## Cada especie: los dos modelos y el alto real que puede tener (m); peso: cuanto aparece frente a las demas.
const ESPECIES := [
	{"id": "jacaranda", "cerca": "res://vegetacion/jacaranda_cerca.glb", "lejos": "res://vegetacion/jacaranda_lejos.glb",
		"alto": [11.0, 19.0], "peso": 1.0},
	{"id": "isla", "cerca": "res://vegetacion/island_tree_02_cerca.glb", "lejos": "res://vegetacion/island_tree_02_lejos.glb",
		"alto": [5.0, 10.0], "peso": 1.3},
]

var _impostores: Array[ShaderMaterial] = []
var _luz := Color(1, 1, 1)


## Hay modelos de arboles en el proyecto (si no, el campo pone los de formas simples).
static func disponible() -> bool:
	for e in ESPECIES:
		if not ResourceLoader.exists(e["cerca"]) or not ResourceLoader.exists(e["lejos"]):
			return false
	return true


## Elige la especie y el alto de un arbol con un numero al azar de 0 a 1 (y otro para el alto).
static func elegir(azar: float, azar_alto: float) -> Array:
	var total := 0.0
	for e in ESPECIES:
		total += e["peso"]
	var x := azar * total
	for i in ESPECIES.size():
		x -= ESPECIES[i]["peso"]
		if x <= 0.0 or i == ESPECIES.size() - 1:
			var a: Array = ESPECIES[i]["alto"]
			return [i, lerpf(a[0], a[1], azar_alto)]
	return [0, 10.0]


## arboles: [especie, posicion (Vector3), alto (m), giro (rad)]
func plantar(arboles: Array) -> void:
	for i in ESPECIES.size():
		var e: Dictionary = ESPECIES[i]
		var modelo_cerca := _malla(e["cerca"])
		var modelo_lejos := _malla(e["lejos"])
		var alto_modelo: float = modelo_lejos[0].get_aabb().size.y
		# por celda: transformaciones relativas a su centro
		var celdas := {}
		var alturas := {}
		var todos: Array = []
		for a in arboles:
			if a[0] != i:
				continue
			var pos: Vector3 = a[1]
			var c := Vector2i(floori(pos.x / celda), floori(pos.z / celda))
			if not celdas.has(c):
				celdas[c] = []
				# (el centro de la celda, a la altura del suelo de su primer arbol: con relieve tambien vale)
				alturas[c] = pos.y
			var k: float = a[2] / alto_modelo
			var t := Transform3D(Basis(Vector3.UP, a[3]).scaled(Vector3.ONE * k), pos)
			celdas[c].append(t)
			todos.append([t, k, Vector3((c.x + 0.5) * celda, alturas[c], (c.y + 0.5) * celda)])
		for c in celdas:
			var centro := Vector3((c.x + 0.5) * celda, alturas[c], (c.y + 0.5) * celda)
			# (cerca = 0: sin el modelo completo, para escenarios con muchos arboles)
			if cerca > 0.0:
				_grupo(modelo_cerca, celdas[c], centro, 0.0, cerca, true)
			_grupo(modelo_lejos, celdas[c], centro, cerca, medio, cerca <= 0.0)
		await _impostor(e["lejos"], todos)


func _malla(ruta: String) -> Array:
	# [malla, su transformacion dentro de la escena]
	var escena: Node3D = (load(ruta) as PackedScene).instantiate()
	var mi: MeshInstance3D = escena.find_children("*", "MeshInstance3D", true, false)[0]
	var t := mi.transform
	var p := mi.get_parent()
	while p != escena and p is Node3D:
		t = (p as Node3D).transform * t
		p = p.get_parent()
	var resultado := [mi.mesh, t]
	escena.free()
	return resultado


func _grupo(malla: Array, transformaciones: Array, centro: Vector3, desde: float, hasta: float, sombra: bool) -> void:
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.mesh = malla[0]
	mm.instance_count = transformaciones.size()
	for k in transformaciones.size():
		var t: Transform3D = transformaciones[k]
		mm.set_instance_transform(k, Transform3D(t.basis, t.origin - centro) * malla[1])
	# (centrada en el nodo: la distancia de la camara a la celda es la misma que usa el impostor)
	mm.custom_aabb = AABB(Vector3(-celda, -40, -celda), Vector3(2 * celda, 80, 2 * celda))
	var mmi := MultiMeshInstance3D.new()
	mmi.multimesh = mm
	mmi.position = centro
	mmi.visibility_range_begin = desde
	mmi.visibility_range_end = hasta
	mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON if sombra else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(mmi)


## Saca una imagen del arbol de lado (fondo transparente) y la reparte como impostor en todos los arboles lejanos.
func _impostor(ruta: String, arboles: Array) -> void:
	var vp := SubViewport.new()
	vp.size = Vector2i(512, 512)
	vp.own_world_3d = true
	vp.transparent_bg = true
	vp.render_target_update_mode = SubViewport.UPDATE_ONCE
	vp.msaa_3d = Viewport.MSAA_4X
	add_child(vp)
	var modelo: Node3D = (load(ruta) as PackedScene).instantiate()
	vp.add_child(modelo)
	var caja := AABB()
	var primera := true
	for n in modelo.find_children("*", "MeshInstance3D", true, false):
		var c := (n as MeshInstance3D).get_aabb()
		caja = c if primera else caja.merge(c)
		primera = false
	var lado := maxf(caja.size.y, maxf(caja.size.x, caja.size.z))
	var cam := Camera3D.new()
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL
	cam.size = lado
	cam.position = Vector3(caja.get_center().x, lado * 0.5, caja.get_center().z + lado * 2.0)
	vp.add_child(cam)
	var sol := DirectionalLight3D.new()
	sol.rotation = Vector3(deg_to_rad(-40), deg_to_rad(20), 0)
	sol.light_energy = 1.0
	vp.add_child(sol)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	# (fondo transparente: color con alfa 0 y sin efectos que lo vuelvan opaco)
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.55, 0.62, 0.7)
	env.ambient_light_energy = 0.6
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	env.glow_enabled = false
	env.ssao_enabled = false
	vp.use_taa = false
	vp.screen_space_aa = Viewport.SCREEN_SPACE_AA_DISABLED
	vp.scaling_3d_mode = Viewport.SCALING_3D_MODE_BILINEAR
	vp.scaling_3d_scale = 1.0
	we.environment = env
	vp.add_child(we)
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	var img := vp.get_texture().get_image()
	vp.queue_free()
	if OS.get_environment("DRON_VER_IMPOSTOR") != "":
		img.save_png(OS.get_environment("DRON_VER_IMPOSTOR").path_join(ruta.get_file().get_basename() + ".png"))
	img.fix_alpha_edges()
	img.generate_mipmaps()
	var mat := ShaderMaterial.new()
	mat.shader = load("res://shaders/impostor.gdshader")
	mat.set_shader_parameter("imagen", ImageTexture.create_from_image(img))
	mat.set_shader_parameter("desde", medio)
	mat.set_shader_parameter("luz", Vector3(_luz.r, _luz.g, _luz.b))
	_impostores.append(mat)
	# un cuadrado de 1 x 1 con el pie en el centro de su borde de abajo
	var quad := ArrayMesh.new()
	var arr := []
	arr.resize(Mesh.ARRAY_MAX)
	arr[Mesh.ARRAY_VERTEX] = PackedVector3Array([Vector3(-0.5, 0, 0), Vector3(0.5, 0, 0), Vector3(0.5, 1, 0), Vector3(-0.5, 1, 0)])
	arr[Mesh.ARRAY_TEX_UV] = PackedVector2Array([Vector2(0, 1), Vector2(1, 1), Vector2(1, 0), Vector2(0, 0)])
	arr[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 1, 2, 0, 2, 3])
	quad.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arr)
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_custom_data = true
	mm.mesh = quad
	mm.instance_count = arboles.size()
	var dx := caja.get_center().x
	for k in arboles.size():
		var t: Transform3D = arboles[k][0]
		var esc: float = arboles[k][1] * lado
		var centro_celda: Vector3 = arboles[k][2]
		mm.set_instance_transform(k, Transform3D(Basis.from_scale(Vector3(esc, esc, 1.0)), t.origin + Vector3(dx * arboles[k][1], 0, 0)))
		mm.set_instance_custom_data(k, Color(centro_celda.x, centro_celda.y, centro_celda.z, 0.0))
	mm.custom_aabb = AABB(Vector3(-3000, -50, -3000), Vector3(6000, 200, 6000))
	var mmi := MultiMeshInstance3D.new()
	mmi.multimesh = mm
	mmi.material_override = mat
	mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(mmi)


## La luz del dia sobre los impostores (que no reciben luz: la llevan en la imagen).
func poner_luz(color: Color) -> void:
	_luz = color
	for m in _impostores:
		m.set_shader_parameter("luz", Vector3(color.r, color.g, color.b))
