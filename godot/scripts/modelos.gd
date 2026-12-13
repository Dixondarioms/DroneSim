extends RefCounted
## La lista de drones (Datos/drones.json) y sus modelos 3D (modelos/*.glb), que se cargan en tiempo de ejecucion y en
## segundo plano. Hace lo que en Unreal hacian herramientas/normalizar_dron.py e importar_drones.py: gira el modelo
## para que mire hacia adelante, lo lleva a su tamano real, lo centra y lo posa en el suelo.

const MAX_TEXTURA := 2048
const EN_MEMORIA := 3          # modelos que se quedan cargados (los ultimos elegidos)
## El dron de entrenamiento: el DJI Mini 3 Pro (clave en Datos/drones.json).
const CLAVE_ENTRENAMIENTO := "d_a67e84ebce"
## Nombres de pieza que suelen ser helices (JY = jiang ye, "pala" en los modelos de DJI) y los que no lo son.
const PATRONES_HELICE := ["propel", "prop_", "prop.", "props", "helic", "hélic", "blade", "rotor", "jy0", "paddle"]
const NO_HELICE := ["propriet", "protect", "guard", "motor"]

var raiz := ""
## Cada dron: clave, nombre, categoria, autor, licencia, tipo, lanzamiento, medidas (largo, ancho, alto en m),
## archivo (ruta absoluta del .glb), giro (grados), limpiar (lo que sobra en el modelo).
var drones: Array = []
var sin_archivo := 0

var _cache := {}
var _uso: Array = []
var _tareas := {}
var _resultados := {}
var _cerrojo := Mutex.new()


## Decodifica las imagenes del .glb en la CPU (en el hilo de carga): 2048 como mucho y con mipmaps (sin ellas, de
## lejos parpadean). Asi no hay que leer las texturas de vuelta de la tarjeta, que frena todo.
class Imagenes extends GLTFDocumentExtension:
	func _parse_image_data(_estado: GLTFState, datos: PackedByteArray, mime: String, img: Image) -> Error:
		var cabeza := datos.slice(0, 12)
		var err := ERR_SKIP
		if mime == "image/png" or (cabeza.size() >= 4 and cabeza[1] == 0x50 and cabeza[2] == 0x4E and cabeza[3] == 0x47):
			err = img.load_png_from_buffer(datos)
		elif mime == "image/jpeg" or (cabeza.size() >= 2 and cabeza[0] == 0xFF and cabeza[1] == 0xD8):
			err = img.load_jpg_from_buffer(datos)
		elif mime == "image/webp" or (cabeza.size() >= 12 and cabeza.slice(8, 12).get_string_from_ascii() == "WEBP"):
			err = img.load_webp_from_buffer(datos)
		if err != OK:
			return ERR_SKIP
		if img.is_compressed():
			return OK
		if img.get_width() > MAX_TEXTURA or img.get_height() > MAX_TEXTURA:
			var f := float(MAX_TEXTURA) / maxf(img.get_width(), img.get_height())
			img.resize(maxi(1, int(img.get_width() * f)), maxi(1, int(img.get_height() * f)), Image.INTERPOLATE_BILINEAR)
		img.generate_mipmaps()
		return OK


static var _extension_puesta := false


func cargar_lista() -> void:
	if not _extension_puesta:
		_extension_puesta = true
		GLTFDocument.register_gltf_document_extension(Imagenes.new())
	drones.clear()
	sin_archivo = 0
	var basico := {"clave": "basico", "nombre": "Dron de entrenamiento", "categoria": "Entrenamiento", "autor": "DroneSim",
		"licencia": "", "tipo": "multirrotor", "lanzamiento": "", "medidas": Vector3(0.55, 0.55, 0.17), "archivo": "",
		"giro": 0.0, "limpiar": {}}
	var lista = _json(raiz.path_join("Datos/drones.json"))
	var catalogo = _json(raiz.path_join("modelos/modelos.json"))
	var ajustes = _json(raiz.path_join("Datos/ajustes_modelos.json"))
	if typeof(lista) != TYPE_ARRAY:
		push_warning("DRONESIM no se pudo leer Datos/drones.json: solo el dron basico")
		drones.append(basico)
		return
	var archivos := {}
	if typeof(catalogo) == TYPE_ARRAY:
		for m in catalogo:
			archivos["d_" + str(m.get("id", "")).substr(0, 10)] = raiz.path_join(str(m.get("archivo", "")))
	if typeof(ajustes) != TYPE_DICTIONARY:
		ajustes = {}
	# por categoria (el basico primero), en el orden en que vienen
	var por_categoria := {}
	for o in lista:
		var clave := str(o.get("clave", ""))
		var archivo := str(archivos.get(clave, ""))
		if archivo == "" or not _es_glb(archivo):
			sin_archivo += 1
			continue
		var aj: Dictionary = ajustes.get(clave, {})
		var d := {"clave": clave, "nombre": str(o.get("nombre", clave)), "categoria": str(o.get("categoria", "")),
			"autor": str(o.get("autor", "")), "licencia": str(o.get("licencia", "")),
			"tipo": str(o.get("tipo", "multirrotor")), "lanzamiento": str(o.get("lanzamiento", "")),
			"medidas": Vector3(float(o.get("largo_m", 0.5)), float(o.get("ancho_m", 0.5)), float(o.get("alto_m", 0.2))),
			"archivo": archivo, "giro": float(aj.get("giro", 0.0)), "limpiar": aj.get("limpiar", {}),
			"helices": aj.get("helices", [])}
		if not por_categoria.has(d["categoria"]):
			por_categoria[d["categoria"]] = []
		por_categoria[d["categoria"]].append(d)
	# el dron de entrenamiento es el DJI Mini 3 Pro (encabeza la lista, en "Entrenamiento"); el basico de formas
	# simples queda detras, para equipos lentos o si el Mini no esta descargado
	var entrenamiento: Dictionary = {}
	for c in por_categoria:
		for d in por_categoria[c]:
			if d["clave"] == CLAVE_ENTRENAMIENTO:
				entrenamiento = d
		por_categoria[c].erase(entrenamiento)
	if not entrenamiento.is_empty():
		entrenamiento["categoria"] = "Entrenamiento"
		drones.append(entrenamiento)
		basico["nombre"] = "Dron básico (formas simples)"
	drones.append(basico)
	var categorias := por_categoria.keys()
	categorias.sort()
	for c in categorias:
		drones.append_array(por_categoria[c])
	print("DRONESIM lista: %d drones (%d sin descargar)" % [drones.size(), sin_archivo])


## El modelo ya listo, o null si todavia se esta cargando (lo empieza a cargar si hace falta).
func obtener(d: Dictionary) -> Node3D:
	var clave: String = d["clave"]
	if _cache.has(clave):
		_uso.erase(clave)
		_uso.append(clave)
		return _cache[clave]
	if not _tareas.has(clave):
		_tareas[clave] = WorkerThreadPool.add_task(_cargar.bind(d), false, "modelo " + clave)
	return null


## 0 cargando, 1 listo, 2 fallo.
func estado(clave: String) -> int:
	if _cache.has(clave):
		return 1
	if not _tareas.has(clave):
		return 2
	var id: int = _tareas[clave]
	if not WorkerThreadPool.is_task_completed(id):
		return 0
	WorkerThreadPool.wait_for_task_completion(id)
	_tareas.erase(clave)
	_cerrojo.lock()
	var nodo = _resultados.get(clave)
	_resultados.erase(clave)
	_cerrojo.unlock()
	if nodo == null:
		return 2
	_cache[clave] = nodo
	_uso.append(clave)
	while _uso.size() > EN_MEMORIA:
		var viejo: String = _uso.pop_front()
		var n: Node = _cache[viejo]
		_cache.erase(viejo)
		if n.get_parent() != null:
			n.get_parent().remove_child(n)
		n.queue_free()
	return 1


func esperar_todo() -> void:
	for clave in _tareas:
		WorkerThreadPool.wait_for_task_completion(_tareas[clave])
	_tareas.clear()


func _cargar(d: Dictionary) -> void:
	var t0 := Time.get_ticks_msec()
	var doc := GLTFDocument.new()
	var est := GLTFState.new()
	var nodo: Node3D = null
	var t1 := t0
	var t2 := t0
	if doc.append_from_file(d["archivo"], est) == OK:
		t1 = Time.get_ticks_msec()
		var escena := doc.generate_scene(est)
		t2 = Time.get_ticks_msec()
		if escena is Node3D:
			nodo = _normalizar(escena, d)
		elif escena != null:
			escena.free()
	print("DRONESIM modelo %s: %s en %d ms (leer %d, generar %d, ajustar %d)" % [d["nombre"],
		"listo" if nodo != null else "NO SE PUDO CARGAR", Time.get_ticks_msec() - t0, t1 - t0, t2 - t1, Time.get_ticks_msec() - t2])
	_cerrojo.lock()
	_resultados[d["clave"]] = nodo
	_cerrojo.unlock()


func _normalizar(escena: Node3D, d: Dictionary) -> Node3D:
	var base := Node3D.new()
	base.name = "Modelo"
	var giro := Node3D.new()
	base.add_child(giro)
	giro.add_child(escena)
	# glTF mira hacia +Z; con un cuarto de vuelta mira a +X y con otro, a -Z (el adelante de Godot)
	giro.rotation.y = deg_to_rad(180.0 + float(d["giro"]))
	# sin animacion: el modelo se queda en la pose de reposo
	for a in escena.find_children("*", "AnimationPlayer", true, false):
		(a as AnimationPlayer).autoplay = ""
	var limpiar: Dictionary = d["limpiar"] if typeof(d["limpiar"]) == TYPE_DICTIONARY else {}
	var fuera: Array = limpiar.get("nombre", [])
	var mats: Array = limpiar.get("material", [])
	var invisible := StandardMaterial3D.new()
	invisible.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	invisible.albedo_color = Color(0, 0, 0, 0)
	var caja := AABB()
	var primera := true
	for n in escena.find_children("*", "MeshInstance3D", true, false):
		var mi := n as MeshInstance3D
		if mi.mesh == null:
			continue
		var nombre := (str(mi.name) + " " + str(mi.get_parent().name)).to_lower()
		# lo que viene en el archivo y no es del dron (rampa, riel, carro de despegue): se quita
		if fuera.any(func(x): return str(x).to_lower() in nombre):
			mi.visible = false
			continue
		for s in mi.mesh.get_surface_count():
			var mat := mi.mesh.surface_get_material(s)
			if mat == null:
				continue
			if mats.any(func(x): return str(x).to_lower() in mat.resource_name.to_lower()):
				mi.set_surface_override_material(s, invisible)
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_ON
		var c := _relativa(mi, base) * mi.get_aabb()
		caja = c if primera else caja.merge(c)
		primera = false
	if primera:
		base.free()
		return null
	# a su tamano real (el lado horizontal mas largo), centrado y posado en el suelo
	var medidas: Vector3 = d["medidas"]
	var k := maxf(medidas.x, medidas.y) / maxf(maxf(caja.size.x, caja.size.z), 1e-6)
	giro.scale = Vector3.ONE * k
	var centro := caja.get_center() * k
	giro.position = Vector3(-centro.x, -caja.position.y * k, -centro.z)
	_preparar_helices(base, escena, d)
	print("DRONESIM helices de %s: %d" % [d["nombre"], base.get_meta("helices", []).size()])
	return base


## Las helices del modelo, para que giren: las piezas con nombre de helice (o las que diga "helices" en
## Datos/ajustes_modelos.json) se agrupan por rotor (las que se tocan) y cada grupo pasa a colgar de un eje propio.
## Deja en base.get_meta("helices") una lista de [eje (Node3D), direccion de giro, disco, motor, sentido].
func _preparar_helices(base: Node3D, escena: Node3D, d: Dictionary) -> void:
	var patrones: Array = d.get("helices", []) if not d.get("helices", []).is_empty() else PATRONES_HELICE
	var medidas: Vector3 = d["medidas"]
	var tam := maxf(medidas.x, medidas.y)
	var piezas: Array = []
	for n in escena.find_children("*", "MeshInstance3D", true, false):
		var mi := n as MeshInstance3D
		if not mi.visible or mi.mesh == null:
			continue
		var nombre := (str(mi.name) + " " + str(mi.get_parent().name) + " " + str(mi.get_parent().get_parent().name)).to_lower()
		if NO_HELICE.any(func(x): return x in nombre) or not patrones.any(func(x): return str(x).to_lower() in nombre):
			continue
		var t := _relativa(mi, base)
		var caja := t * mi.get_aabb()
		if caja.size.length() > tam * 0.8:
			continue      # (demasiado grande para ser una helice: es otra cosa)
		piezas.append([mi, t, caja])
		if OS.get_environment("DRON_VER_HELICES") != "":
			print("  pieza %s centro %s tam %s" % [nombre, caja.get_center(), caja.size])
	if piezas.is_empty():
		return
	# por rotor, segun como esta armado el modelo: cada pieza sube por sus padres hasta el primero que tiene otra
	# pieza de helice (las palas de un mismo rotor cuelgan del mismo brazo). Si ese padre las tiene todas (un grupo
	# "helices" con los cuatro rotores), la pieza va sola. (Por distancia no sirve: en los plegables, las palas de
	# rotores vecinos estan casi tan cerca como las del mismo rotor.)
	var claves := {}
	for p in piezas:
		var nodo: Node = p[0]
		var clave: Node = p[0]
		while nodo.get_parent() != null and nodo.get_parent() != base:
			nodo = nodo.get_parent()
			var dentro := piezas.filter(func(q): return nodo.is_ancestor_of(q[0])).size()
			if dentro >= 2:
				if dentro < piezas.size() or piezas.size() <= 2:
					clave = nodo
				break
		if not claves.has(clave):
			claves[clave] = [p[2], []]
		claves[clave][0] = claves[clave][0].merge(p[2])
		claves[clave][1].append(p)
	var grupos: Array = claves.values()
	if grupos.size() > 8:
		return
	var lista: Array = []
	var disco_mat := StandardMaterial3D.new()
	disco_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	disco_mat.albedo_color = Color(0.12, 0.12, 0.13, 0.0)
	disco_mat.roughness = 0.6
	disco_mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	for g in grupos:
		var caja: AABB = g[0]
		var centro_rotor := caja.get_center()
		# el eje: vertical en los multirrotores; si no, la direccion en que el rotor es mas delgado
		var eje := Vector3.UP
		if d["tipo"] != "multirrotor":
			var s := caja.size
			eje = Vector3.RIGHT if s.x <= s.y and s.x <= s.z else (Vector3.UP if s.y <= s.z else Vector3.BACK)
		var pivote := Node3D.new()
		pivote.name = "Helice"
		pivote.position = centro_rotor
		base.add_child(pivote)
		for p in g[1]:
			var mi: MeshInstance3D = p[0]
			mi.get_parent().remove_child(mi)
			mi.owner = null
			pivote.add_child(mi)
			mi.transform = pivote.transform.affine_inverse() * p[1]
		# el disco que deja la helice al girar rapido
		var radio := 0.5 * maxf(caja.size.x if eje != Vector3.RIGHT else caja.size.y,
			caja.size.z if eje != Vector3.BACK else caja.size.y)
		var cil := CylinderMesh.new()
		cil.top_radius = radio
		cil.bottom_radius = radio
		cil.height = maxf(tam * 0.002, 0.001)
		cil.radial_segments = 32
		cil.rings = 1
		var disco := MeshInstance3D.new()
		disco.mesh = cil
		disco.material_override = disco_mat.duplicate()
		disco.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		disco.position = centro_rotor
		if eje == Vector3.RIGHT:
			disco.rotation.z = PI / 2.0
		elif eje == Vector3.BACK:
			disco.rotation.x = PI / 2.0
		base.add_child(disco)
		# que motor es (0 delante-derecha, 1 atras-izquierda, 2 delante-izquierda, 3 atras-derecha) y hacia donde gira
		var motor := 0
		if grupos.size() == 4:
			var delante := centro_rotor.z < 0.0
			var derecha := centro_rotor.x > 0.0
			motor = (0 if derecha else 2) if delante else (3 if derecha else 1)
		lista.append([pivote, eje, disco, motor, 1.0 if motor < 2 else -1.0])
	base.set_meta("helices", lista)


func _relativa(n: Node3D, hasta: Node3D) -> Transform3D:
	var t := n.transform
	var p := n.get_parent()
	while p != null and p != hasta:
		if p is Node3D:
			t = (p as Node3D).transform * t
		p = p.get_parent()
	return t


static func _es_glb(ruta: String) -> bool:
	# (sin Git LFS el archivo es un puntero de texto, no el modelo)
	var f := FileAccess.open(ruta, FileAccess.READ)
	if f == null:
		return false
	var ok := f.get_length() > 1024 and f.get_buffer(4).get_string_from_ascii() == "glTF"
	f.close()
	return ok


static func _json(ruta: String):
	var f := FileAccess.open(ruta, FileAccess.READ)
	if f == null:
		return null
	var d = JSON.parse_string(f.get_as_text())
	f.close()
	return d
