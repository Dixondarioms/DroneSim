extends Node3D
## Revisa un modelo: lo pone sobre el campo, saca una imagen de frente y otra de lado, e informa sus medidas.
##     godot --path godot res://pruebas/ver_modelo.tscn -- --modelo=<ruta .glb> --salida=<ruta .png>

const Campo := preload("res://scripts/campo.gd")


func _ready() -> void:
	var op := {}
	for a in OS.get_cmdline_user_args():
		var p: PackedStringArray = a.trim_prefix("--").split("=", true, 1)
		op[p[0]] = p[1] if p.size() > 1 else ""
	if not op.has("sincampo"):
		add_child(Campo.new())
	var ruta: String = op.get("modelo", "")
	var m: Node3D
	if ruta.begins_with("res://"):
		# importado por Godot (fbx, glb...)
		m = (load(ruta) as PackedScene).instantiate()
	else:
		var doc := GLTFDocument.new()
		var est := GLTFState.new()
		if doc.append_from_file(ruta if ruta.is_absolute_path() else ProjectSettings.globalize_path("res://").path_join(ruta), est) != OK:
			push_error("no se pudo leer " + ruta)
			get_tree().quit()
			return
		m = doc.generate_scene(est)
	add_child(m)
	if op.has("detalle"):
		var mats := {}
		for n in m.find_children("*", "MeshInstance3D", true, false):
			var mi := n as MeshInstance3D
			for s in mi.mesh.get_surface_count():
				var mat := mi.mesh.surface_get_material(s)
				var nombre: String = mat.resource_name if mat != null else "(sin material)"
				var arr := mi.mesh.surface_get_arrays(s)
				mats[nombre] = mats.get(nombre, 0) + 1
				if mats[nombre] == 1:
					var uv = arr[Mesh.ARRAY_TEX_UV]
					print("  material %s  nodo %s  uv %s  ejemplo uv %s" % [nombre, mi.name, uv != null and uv.size() > 0,
						str(uv.slice(0, 3)) if uv != null else "-"])
		print("MATERIALES ", mats)
	var caja := AABB()
	var primera := true
	var tris := 0
	for n in m.find_children("*", "MeshInstance3D", true, false):
		var mi := n as MeshInstance3D
		var c := mi.global_transform * mi.get_aabb()
		caja = c if primera else caja.merge(c)
		primera = false
		for s in mi.mesh.get_surface_count():
			tris += mi.mesh.surface_get_array_index_len(s) / 3
	print("MODELO caja %s tris %d" % [caja, tris])
	var cam := Camera3D.new()
	add_child(cam)
	var centro := caja.get_center()
	var d := maxf(caja.size.length(), 1.0) * 1.1
	cam.position = centro + Vector3(0, d * 0.15, d)
	cam.look_at(centro)
	await get_tree().create_timer(1.5).timeout
	await RenderingServer.frame_post_draw
	var salida: String = op.get("salida", "user://ver.png")
	get_viewport().get_texture().get_image().save_png(salida)
	cam.position = centro + Vector3(d, d * 0.15, 0)
	cam.look_at(centro)
	await get_tree().create_timer(0.3).timeout
	await RenderingServer.frame_post_draw
	get_viewport().get_texture().get_image().save_png(salida.get_basename() + "_lado.png")
	get_tree().quit()
