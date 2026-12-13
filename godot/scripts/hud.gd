extends Control
## La pantalla del operador (como ADSHud en Unreal): en el menu, la lista de drones por categorias y la ficha del
## elegido; en vuelo, modo, rumbo, bateria, avisos, ejercicio, marcas en alambre y datos de vuelo. Todo se dibuja en
## unidades de una pantalla de 1080 de alto.

## El simulador (principal.gd).
var p

var _fuente: Font
var _k := 1.0
var _ancho_ref := 1920.0
var _blanco := _lin(1, 1, 1, 0.95)
var _verde := _lin(0.35, 1, 0.5, 0.95)
var _ambar := _lin(1, 0.75, 0.15, 0.95)
var _rojo := _lin(1, 0.2, 0.15, 0.95)
var _azul := _lin(0.35, 0.75, 1, 0.95)
var _tenue := Color(1, 1, 1, 0.6)


static func _lin(r: float, g: float, b: float, a: float) -> Color:
	var c := Color(r, g, b).linear_to_srgb()
	c.a = a
	return c


func _ready() -> void:
	set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	var f := SystemFont.new()
	f.font_names = PackedStringArray(["Segoe UI", "Arial", "Sans-Serif"])
	f.font_weight = 600
	_fuente = f


func _texto(t: String, x: float, y: float, escala: float, c: Color, alinea := 0) -> void:
	var tam := maxi(6, int(round(22.0 * escala * _k)))
	var ancho := _fuente.get_string_size(t, HORIZONTAL_ALIGNMENT_LEFT, -1, tam).x
	var x0 := x * _k - (ancho * 0.5 if alinea == 1 else (ancho if alinea == 2 else 0.0))
	var y0 := y * _k + _fuente.get_ascent(tam)
	draw_string(_fuente, Vector2(x0 + 1.5 * _k, y0 + 1.5 * _k), t, HORIZONTAL_ALIGNMENT_LEFT, -1, tam, Color(0, 0, 0, 0.67))
	draw_string(_fuente, Vector2(x0, y0), t, HORIZONTAL_ALIGNMENT_LEFT, -1, tam, c)


func _ancho_texto(t: String, escala: float) -> float:
	var tam := maxi(6, int(round(22.0 * escala * _k)))
	return _fuente.get_string_size(t, HORIZONTAL_ALIGNMENT_LEFT, -1, tam).x / _k


func _caja(x: float, y: float, w: float, h: float, c: Color) -> void:
	draw_rect(Rect2(x * _k, y * _k, w * _k, h * _k), c)


func _linea(x1: float, y1: float, x2: float, y2: float, c: Color, grosor := 2.0) -> void:
	draw_line(Vector2(x1, y1) * _k, Vector2(x2, y2) * _k, c, grosor * _k, true)


## Un tramo entre dos puntos del mundo (si los dos estan delante de la camara).
func _tramo(a: Vector3, b: Vector3, c: Color, grosor: float) -> void:
	var cam: Camera3D = p.camara
	if cam.is_position_behind(a) or cam.is_position_behind(b):
		return
	draw_line(cam.unproject_position(a), cam.unproject_position(b), c, grosor * _k, true)


func _aro(centro: Vector3, u: Vector3, v: Vector3, radio: float, c: Color, grosor: float) -> void:
	var n := 28
	var antes := centro + u * radio
	for i in range(1, n + 1):
		var a := TAU * i / n
		var q := centro + (u * cos(a) + v * sin(a)) * radio
		_tramo(antes, q, c, grosor)
		antes = q


func _draw() -> void:
	if p == null:
		return
	var pantalla := get_viewport_rect().size
	_k = pantalla.y / 1080.0
	_ancho_ref = pantalla.x / _k
	if p.menu:
		_dibujar_menu()
	else:
		_dibujar_vuelo()


func _dibujar_menu() -> void:
	var alto_fila := 34.0
	var x0 := 48.0
	var ancho_lista := 640.0
	_caja(0, 0, ancho_lista + 60.0, 1080, Color(0, 0, 0, 0.62))
	_texto("DRONESIM", x0, 34, 2.6, _blanco)
	_texto("ELIGE TU DRON", x0, 96, 1.2, _ambar)
	# filas: un titulo por categoria y debajo sus drones; se desplaza para que el elegido quede a la vista
	var filas: Array = []
	var fila_elegida := 0
	var cat := "\u0000"
	var drones: Array = p.modelos.drones
	for i in drones.size():
		var d: Dictionary = drones[i]
		if d["categoria"] != cat:
			cat = d["categoria"]
			filas.append([-1, cat.to_upper()])
		if i == p.elegido:
			fila_elegida = filas.size()
		filas.append([i, d["nombre"]])
	var visibles := 23
	var primera := clampi(fila_elegida - visibles / 2, 0, maxi(0, filas.size() - visibles))
	for f in range(primera, mini(filas.size(), primera + visibles)):
		var y := 150.0 + (f - primera) * alto_fila
		var fila: Array = filas[f]
		if fila[0] < 0:
			_texto(str(fila[1]).left(52), x0, y + 8, 0.85, _azul)
			continue
		var el: bool = fila[0] == p.elegido
		if el:
			_caja(x0 - 12, y - 2, ancho_lista, alto_fila - 2, Color(1, 0.88, 0.42, 0.22))
			_caja(x0 - 12, y - 2, 5, alto_fila - 2, _ambar)
		_texto(str(fila[1]).left(46), x0 + 14, y + 2, 1.15, _blanco if el else Color(1, 1, 1, 0.72))
	if primera + visibles < filas.size():
		_texto("...", x0 + 14, 150 + visibles * alto_fila, 1.15, _tenue)
	_texto("%d de %d" % [p.elegido + 1, drones.size()], ancho_lista + 30, 100, 1.0, _tenue, 2)
	_texto("ARRIBA / ABAJO  elegir      IZQUIERDA / DERECHA  categoria      ENTER  volar", x0, 1030, 0.8, _tenue)
	_texto("ESCENARIO", x0, 980, 0.85, _azul)
	_texto(str(p.escenario.nombre).left(44), x0 + 130, 974, 1.15, _blanco)
	if p.escenarios_disponibles().size() > 1:
		_texto("TAB  cambiar", ancho_lista + 30, 980, 0.9, _tenue, 2)
	_texto("I  instructor", ancho_lista + 30, 940, 0.9, _tenue, 2)
	if not p.escenario.listo:
		_texto("CARGANDO ESCENARIO...", _ancho_ref - 48, 80, 1.0, _ambar, 2)
	if p.modelos.sin_archivo > 0:
		_texto("%d modelos sin descargar (git lfs pull)" % p.modelos.sin_archivo, x0, 940, 0.8, _tenue)
	# ficha
	var d: Dictionary = p.dron_elegido()
	var xr := _ancho_ref - 48.0
	_texto(str(d["nombre"]).left(60), xr, 880, 2.0, _blanco, 2)
	var med: Vector3 = d["medidas"]
	_texto("%.0f x %.0f x %.0f cm" % [med.x * 100, med.y * 100, med.z * 100], xr, 938, 1.2, _ambar, 2)
	if d["licencia"] != "":
		_texto("Modelo 3D: %s  (%s)" % [d["autor"], d["licencia"]], xr, 976, 1.0, _tenue, 2)
	if p.cargando != "":
		_texto("CARGANDO MODELO 3D...", xr, 840, 1.0, _ambar, 2)
	elif p.fallo_modelo:
		_texto("NO SE PUDO CARGAR EL MODELO 3D", xr, 840, 1.0, _rojo, 2)
	if not p.hay_datos:
		_texto("ESPERANDO AL MODELO DE VUELO...", xr, 40, 1.0, _ambar, 2)


func _dibujar_vuelo() -> void:
	var m: Dictionary = p.actual
	var camara: bool = p.vista == 0
	var cx := _ancho_ref * 0.5
	var ex := Vector3(0, 0, -1)
	var ey := Vector3(1, 0, 0)
	var ez := Vector3(0, 1, 0)
	# marcas del ejercicio, en alambre sobre la imagen (se ve a traves de ellas)
	for mm in m.get("marcas", []):
		if mm.size() < 5:
			continue
		var tipo := int(mm[4])
		var radio := float(mm[3])
		var gris := tipo == 1 or tipo == 4
		var c := Color(0.9, 0.9, 0.9, 0.45) if gris else (_lin(1, 0.15, 0.1, 0.95) if tipo == 3 else _lin(1, 0.75, 0.1, 0.95))
		var g := 1.5 if gris else 2.5
		var pos: Vector3 = p.sim_a_godot(Vector3(float(mm[0]), float(mm[1]), float(mm[2]))) + ez * p.ALTO_PLATAFORMA
		if tipo == 2 or tipo == 4:
			var s := pos + ez * 0.04
			_aro(s, ex, ey, radio, c, g)
			_tramo(s - ex * 0.3, s + ex * 0.3, c, g)
			_tramo(s - ey * 0.3, s + ey * 0.3, c, g)
		else:
			_aro(pos, ex, ey, radio, c, g)
			_aro(pos, ex, ez, radio, c, g)
			_aro(pos, ey, ez, radio, c, g)
			if not gris and tipo != 3 and pos.y > radio:
				# una linea hasta el suelo: ayuda a ver a que distancia esta
				_tramo(pos - ez * radio, Vector3(pos.x, p.casa.origin.y, pos.z), _lin(1, 0.75, 0.1, 0.4), 1.2)
	if float(m.get("casa_m", 0.0)) > 25.0:
		var cam: Camera3D = p.camara
		var casa: Vector3 = p.casa * Vector3(0, 1.5, 0)
		if not cam.is_position_behind(casa):
			var pc := cam.unproject_position(casa) / _k
			if pc.x > 0 and pc.x < _ancho_ref and pc.y > 80 and pc.y < 1080 - 100:
				_linea(pc.x - 10, pc.y - 14, pc.x, pc.y, _verde, 2.5)
				_linea(pc.x + 10, pc.y - 14, pc.x, pc.y, _verde, 2.5)
				_linea(pc.x - 10, pc.y - 14, pc.x + 10, pc.y - 14, _verde, 2.5)
				_texto("CASA", pc.x, pc.y - 42, 1.0, _verde, 1)
	# franjas oscuras arriba y abajo para que se lea sobre cualquier fondo
	_caja(0, 0, _ancho_ref, 74, Color(0, 0, 0, 0.38))
	_caja(0, 1080 - 96, _ancho_ref, 96, Color(0, 0, 0, 0.38))
	# arriba a la izquierda: modo de vuelo y punto de paso
	var modo := str(m.get("modo", ""))
	var color_modo := _rojo if (modo == "ACCIDENTE" or modo == "") else (_ambar if "ATTI" in modo else _verde)
	_texto(modo if modo != "" else "SIN DATOS", 36, 18, 1.9, color_modo)
	if modo == "MISION" and int(m.get("wp_total", 0)) > 0:
		_texto("PUNTO %d/%d   %.0f m" % [int(m.get("wp", 0)), int(m.get("wp_total", 0)), float(m.get("wp_m", 0))], 300, 24, 1.45, _blanco)
	var parpadea := fmod(Time.get_ticks_msec() / 1000.0, 1.0) < 0.6
	# ejercicio en curso: nombre, lo que hay que hacer ahora y, al terminar, el resultado
	var ej := str(m.get("ej", ""))
	var linea := str(m.get("linea", ""))
	var fin := int(m.get("fin", 0))
	if ej != "":
		_texto(ej, 36, 88, 1.15, _blanco)
	if fin != 0:
		_caja(cx - 430, 300, 860, 120, Color(0, 0, 0, 0.6))
		_texto(linea, cx, 318, 2.6, _verde if fin == 1 else _rojo, 1)
		_texto("EL INSTRUCTOR ELIGE EL SIGUIENTE EJERCICIO", cx, 384, 1.0, _tenue, 1)
	elif linea != "":
		_texto(linea, cx, 132, 1.5, _ambar, 1)
	# avisos (bateria, senal, GPS, viento, motor): en rojo y parpadeando
	var aviso := str(m.get("aviso", ""))
	if aviso != "":
		var an := _ancho_texto(aviso, 1.7) + 60.0
		_caja(cx - an * 0.5, 186, an, 52, Color(0.75, 0, 0, 0.8 if parpadea else 0.45))
		_texto(aviso, cx, 194, 1.7, _blanco, 1)
	if bool(m.get("congelado", false)):
		_caja(cx - 330, 470, 660, 60, Color(0, 0, 0, 0.6))
		_texto("CONGELADO POR EL INSTRUCTOR", cx, 482, 1.6, _ambar, 1)
	# arriba en el centro: cinta de rumbo (10 grados cada 60 unidades); 0 es "adelante" desde la casa
	var rumbo := fposmod(float(m.get("rumbo", 0.0)), 360.0)
	for g in range(-40, 41):
		var marca := int(round(rumbo)) + g
		if marca % 5 != 0:
			continue
		var x := cx + (marca - rumbo) * 6.0
		var n := posmod(marca, 360)
		var grande := n % 30 == 0
		_linea(x, 40 if grande else 50, x, 62, _blanco, 2.0 if grande else 1.2)
		if grande:
			var cardinal: String = {0: "N", 90: "E", 180: "S", 270: "O"}.get(n, "")
			_texto(cardinal if cardinal != "" else str(n), x, 12, 1.15, _ambar if cardinal != "" else _blanco, 1)
	_linea(cx, 62, cx - 9, 76, _ambar, 2.5)
	_linea(cx, 62, cx + 9, 76, _ambar, 2.5)
	_texto("%03d°" % int(round(rumbo)) , cx, 80, 1.6, _blanco, 1)
	# arriba a la derecha: senal del mando, tiempo, satelites y bateria
	var seg := int(float(m.get("t_vuelo", 0.0)))
	var ar := _ancho_ref
	if parpadea and camara:
		_caja(ar - 600, 27, 18, 18, _rojo)
	var senal := float(m.get("senal", 100.0))
	_texto("RC %.0f" % senal, ar - 710, 22, 1.45, _rojo if senal < 30 else _blanco)
	_texto("%s %02d:%02d" % ["REC" if camara else "T", seg / 60, seg % 60], ar - 572, 22, 1.45, _blanco)
	var sats := int(m.get("sats", 0))
	_texto("SAT %d" % sats, ar - 360, 22, 1.45, _rojo if sats < 6 else _blanco)
	var bat := clampf(float(m.get("bateria", 100.0)), 0.0, 100.0)
	var color_bat := _verde if bat > 30 else (_ambar if bat > 15 else _rojo)
	_caja(ar - 232, 22, 74, 30, Color(1, 1, 1, 0.9))
	_caja(ar - 229, 25, 68, 24, Color(0, 0, 0, 0.85))
	_caja(ar - 227, 27, 64 * bat / 100.0, 20, color_bat)
	_caja(ar - 158, 30, 6, 14, Color(1, 1, 1, 0.9))
	_texto("%.0f %%" % bat, ar - 36, 20, 1.6, color_bat, 2)
	# que teclas sirven ahora
	var tipo_dron := str(m.get("tipo", ""))
	var ala := tipo_dron != "" and tipo_dron != "multirrotor"
	if modo == "ARMADO" or modo == "EN TIERRA":
		_texto("T  DESPEGAR        M  MISION AUTOMATICA        C  VISTA        ESC  CAMBIAR DE DRON", cx, 880, 1.3, _ambar, 1)
	elif ala and modo == "MANUAL":
		_texto("FLECHAS  ALABEO Y MORRO      W / S  VELOCIDAD      G  ESPERA EN CIRCULO      H  REGRESO      L  ATERRIZAR      M  MISION", cx, 940, 1.0, _tenue, 1)
	elif ala and modo != "ACCIDENTE":
		_texto("VUELO AUTOMATICO: AL MOVER LAS FLECHAS TOMAS EL MANDO", cx, 940, 1.0, _tenue, 1)
	elif modo.begins_with("MANUAL"):
		_texto("H  VOLVER A CASA      L  ATERRIZAR      M  MISION      G  GPS / ATTI      C  VISTA", cx, 940, 1.1, _tenue, 1)
	if not camara:
		_texto("VISTA DEL OPERADOR" if p.vista == 1 else "VISTA EXTERIOR", ar - 36, 88, 1.0, _tenue, 2)
	else:
		# reticula de la camara (cuatro esquinas y una cruz pequena)
		var cy := 540.0
		var r := 70.0
		var lr := 22.0
		for sx in [-1, 1]:
			for sy in [-1, 1]:
				_linea(cx + sx * r, cy + sy * r, cx + sx * (r - lr), cy + sy * r, _blanco)
				_linea(cx + sx * r, cy + sy * r, cx + sx * r, cy + sy * (r - lr), _blanco)
		_linea(cx - 9, cy, cx + 9, cy, _blanco, 1.5)
		_linea(cx, cy - 9, cx, cy + 9, _blanco, 1.5)
	# abajo: distancia a casa y altura; velocidades; el dron y la camara
	_texto("D", 40, 1080 - 78, 1.3, _ambar)
	_texto("%.0f m" % float(m.get("casa_m", 0.0)), 76, 1080 - 86, 2.1, _blanco)
	_texto("H", 300, 1080 - 78, 1.3, _ambar)
	_texto("%.1f m" % float(m.get("alto_m", 0.0)), 336, 1080 - 86, 2.1, _blanco)
	if ala:
		_texto("VEL", cx - 270, 1080 - 78, 1.3, _ambar)
		_texto("%.0f km/h" % (float(m.get("vel_aire", 0.0)) * 3.6), cx - 200, 1080 - 86, 2.1, _blanco)
	else:
		_texto("VH", cx - 250, 1080 - 78, 1.3, _ambar)
		_texto("%.1f m/s" % float(m.get("vel_ms", 0.0)), cx - 200, 1080 - 86, 2.1, _blanco)
	_texto("VV", cx + 40, 1080 - 78, 1.3, _ambar)
	_texto("%+.1f m/s" % float(m.get("vz_ms", 0.0)), cx + 90, 1080 - 86, 2.1, _blanco)
	_texto(str(p.dron_elegido()["nombre"]).left(34), ar - 36, 1080 - 88, 1.3, _blanco, 2)
	_texto("CAM %.0f°" % float(m.get("gimbal", 0.0)), ar - 36, 1080 - 50, 1.3, _blanco, 2)
