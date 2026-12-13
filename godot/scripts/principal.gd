extends Node3D
## DroneSim en Godot (lo que en Unreal hacia ADSPawn): arranca el modelo de vuelo (simulador/dronesim.py), le manda
## las palancas (teclado o control), dibuja el dron donde dice el modelo y pone la camara en una de tres vistas:
## la del dron, la del operador junto a la plataforma y la exterior. Antes de volar, la eleccion de dron.
##
## Ejes: el simulador da metros (adelante, derecha, altura) con la casa en el origen; en Godot, adelante es -Z del
## marco de la casa (que pone el escenario: en el campo, el origen; en La Carlota, la plataforma o la pista).
## Opciones (despues de --): --sinmodelo (no arranca Python), --dron=<clave o parte del nombre>, --vista=operador|fuera,
## --escenario=campo|lacarlota

const Enlace := preload("res://scripts/enlace.gd")
const Modelos := preload("res://scripts/modelos.gd")
const Campo := preload("res://scripts/campo.gd")
const LaCarlota := preload("res://scripts/lacarlota.gd")
const Dron := preload("res://scripts/dron.gd")
const Hud := preload("res://scripts/hud.gd")
const Lanzamiento := preload("res://scripts/lanzamiento.gd")

const ALTO_PLATAFORMA := 0.10
const INSTRUCTOR := "http://127.0.0.1:8770"
const ORDENES := ["despegar", "aterrizar", "casa", "mision", "modo"]

var enlace = Enlace.new()
var modelos = Modelos.new()
## El escenario (campo.gd o lacarlota.gd) y donde esta la casa en el (el marco del simulador).
var escenario: Node3D
var escenario_id := ""
var casa := Transform3D.IDENTITY
var dron: Node3D
var lanzamiento: Node3D
var camara: Camera3D
var hud: Control

var menu := true
## 0 camara del dron, 1 operador, 2 exterior.
var vista := 0
var elegido := 0
var en_pista := false
var actual: Dictionary = {}
var hay_datos := false
var cargando := ""
var fallo_modelo := false

var _suelo_m := 0.0
var _suelo_adelante_m := 0.0
var _distancia_m := 3.0
var _mirada_yaw := 0.0
var _mirada_pitch := 0.0
var _giro_menu := 0.0
var _orden_pendiente := ""
var _ordenes_antes := 0
var _ultimo_envio := 0.0
var _pid_modelo := -1
var _pid_consola := -1
var _raiz := ""
var _opciones := {}


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var partes: PackedStringArray = a.trim_prefix("--").split("=", true, 1)
		_opciones[partes[0]] = partes[1] if partes.size() > 1 else ""
	_raiz = _buscar_raiz()
	modelos.raiz = _raiz
	modelos.cargar_lista()
	_poner_escenario(str(_opciones.get("escenario", "campo")))
	dron = Dron.new()
	add_child(dron)
	lanzamiento = Lanzamiento.new()
	lanzamiento.p = self
	add_child(lanzamiento)
	camara = Camera3D.new()
	camara.keep_aspect = Camera3D.KEEP_WIDTH      # (el campo de vision es el horizontal, como en Unreal)
	camara.fov = 78.0
	camara.near = 0.03
	camara.far = 32000.0     # (El Avila y el valle, en La Carlota)
	add_child(camara)
	camara.make_current()
	var capa := CanvasLayer.new()
	add_child(capa)
	hud = Hud.new()
	hud.p = self
	capa.add_child(hud)
	enlace.abrir()
	# el dron de entrenamiento por defecto: el DJI Mini 3 Pro, el primero de la lista (si no esta descargado, el basico)
	var inicial := 0
	var pedido: String = str(_opciones.get("dron", modelos.CLAVE_ENTRENAMIENTO)).to_lower()
	for i in modelos.drones.size():
		var d: Dictionary = modelos.drones[i]
		if d["clave"] == pedido or pedido in str(d["nombre"]).to_lower():
			inicial = i
			break
	_elegir(inicial)
	if _opciones.has("sinvsync"):
		DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	if _opciones.has("sinmenu"):
		_volar()
	if _opciones.has("vista"):
		vista = {"operador": 1, "fuera": 2}.get(_opciones["vista"], 0)
	if not _opciones.has("sinmodelo"):
		_arrancar_modelo()


func _buscar_raiz() -> String:
	# la carpeta del proyecto (donde esta simulador/dronesim.py): sobre esta carpeta o sobre el ejecutable
	for inicio in [ProjectSettings.globalize_path("res://"), OS.get_executable_path().get_base_dir()]:
		var dir: String = inicio.trim_suffix("/")
		for i in 5:
			if FileAccess.file_exists(dir.path_join("simulador/dronesim.py")):
				return dir
			dir = dir.get_base_dir()
	push_warning("DRONESIM no se encontro simulador/dronesim.py")
	return ProjectSettings.globalize_path("res://").trim_suffix("/").get_base_dir()


func _arrancar_modelo() -> void:
	# el modelo de vuelo es un programa de Python aparte: se arranca con el simulador y se cierra con el
	var python := _raiz.path_join(".venv/Scripts/python.exe")
	if not FileAccess.file_exists(python):
		python = "python"
	_pid_modelo = OS.create_process(python, [_raiz.path_join("simulador/dronesim.py"), "86400"])
	print("DRONESIM modelo de vuelo: ", python, " ", "arrancado" if _pid_modelo > 0 else "NO ARRANCO")
	if not _opciones.has("sinconsola"):
		_abrir_consola()


## La estacion del instructor en su propia ventana (simulador/consola_instructor.py; con un solo monitor empieza
## minimizada, y la tecla I la abre a la vista); sin pywebview, en el navegador.
func _abrir_consola(mostrar := false) -> void:
	if _pid_consola > 0 and OS.is_process_running(_pid_consola):
		if not mostrar:
			return
		OS.kill(_pid_consola)
	var pythonw := _raiz.path_join(".venv/Scripts/pythonw.exe")
	if not FileAccess.file_exists(pythonw):
		pythonw = "pythonw"
	var hay_webview := OS.execute(pythonw.replace("pythonw", "python"), ["-c", "import webview"]) == 0
	if hay_webview:
		var args := [_raiz.path_join("simulador/consola_instructor.py")]
		if mostrar:
			args.append("--mostrar")
		_pid_consola = OS.create_process(pythonw, args)
	if _pid_consola <= 0:
		OS.shell_open(INSTRUCTOR)


func _exit_tree() -> void:
	enlace.cerrar()
	if _pid_modelo > 0 and OS.is_process_running(_pid_modelo):
		OS.kill(_pid_modelo)
	if _pid_consola > 0 and OS.is_process_running(_pid_consola):
		OS.kill(_pid_consola)
	modelos.esperar_todo()


func dron_elegido() -> Dictionary:
	return modelos.drones[elegido]


## Del marco del simulador (adelante, derecha, altura desde la casa) al mundo de Godot.
func sim_a_godot(v: Vector3) -> Vector3:
	return casa * Vector3(v.y, v.z, -v.x)


func escenarios_disponibles() -> Array:
	return ["campo", "lacarlota"] if LaCarlota.disponible() else ["campo"]


func _poner_escenario(id: String) -> void:
	if not id in escenarios_disponibles():
		id = "campo"
	if escenario != null:
		remove_child(escenario)
		escenario.queue_free()
	escenario_id = id
	escenario = LaCarlota.new() if id == "lacarlota" else Campo.new()
	add_child(escenario)
	move_child(escenario, 0)
	_situar_casa()


func _situar_casa() -> void:
	casa = escenario.casa(en_pista)
	_orden_pendiente = "reiniciar"


func _cambiar_escenario() -> void:
	var lista := escenarios_disponibles()
	_poner_escenario(lista[(lista.find(escenario_id) + 1) % lista.size()])


## Direccion de un giro de Unreal (cabeceo y rumbo en grados) en Godot.
static func direccion(pitch: float, yaw: float) -> Vector3:
	var pr := deg_to_rad(pitch)
	var yr := deg_to_rad(yaw)
	return Vector3(cos(pr) * sin(yr), sin(pr), -cos(pr) * cos(yr))


func _elegir(indice: int) -> void:
	var n: int = modelos.drones.size()
	if n == 0:
		return
	elegido = posmod(indice, n)
	var d := dron_elegido()
	var antes := en_pista
	en_pista = d["tipo"] != "multirrotor"
	if en_pista != antes and escenario != null:
		# los de ala fija salen de la pista; los multirrotores, de la plataforma
		casa = escenario.casa(en_pista)
	fallo_modelo = false
	cargando = ""
	if d["clave"] == "basico":
		dron.poner(null, d["medidas"])
	else:
		var nodo: Node3D = modelos.obtener(d)
		if nodo != null:
			dron.poner(nodo, d["medidas"])
		else:
			cargando = d["clave"]
			dron.poner(null, d["medidas"], false)
	var med: Vector3 = d["medidas"]
	# la camara exterior, a una distancia acorde con el tamano del dron
	_distancia_m = clampf(maxf(med.x, maxf(med.y, med.z)) * (3.2 if en_pista else 5.0), 1.6, 140.0)


func _saltar_categoria(adelante: bool) -> void:
	var drones: Array = modelos.drones
	var cat: String = dron_elegido()["categoria"]
	var i := elegido
	for k in drones.size():
		i = posmod(i + (1 if adelante else -1), drones.size())
		if drones[i]["categoria"] != cat:
			break
	# (hacia atras: al primero de esa categoria)
	while not adelante and i > 0 and drones[i - 1]["categoria"] == drones[i]["categoria"]:
		i -= 1
	_elegir(i)


func _unhandled_input(ev: InputEvent) -> void:
	if ev is InputEventKey and ev.pressed and not ev.echo:
		var k: int = ev.physical_keycode
		if k == KEY_F11:
			var completa := DisplayServer.window_get_mode() == DisplayServer.WINDOW_MODE_FULLSCREEN
			DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_WINDOWED if completa else DisplayServer.WINDOW_MODE_FULLSCREEN)
		elif k == KEY_I:
			_abrir_consola(true)
		elif menu:
			match k:
				KEY_DOWN, KEY_S:
					_elegir(elegido + 1)
				KEY_UP, KEY_W:
					_elegir(elegido - 1)
				KEY_RIGHT, KEY_PAGEDOWN:
					_saltar_categoria(true)
				KEY_LEFT, KEY_PAGEUP:
					_saltar_categoria(false)
				KEY_ENTER, KEY_KP_ENTER, KEY_SPACE:
					_volar()
				KEY_TAB:
					_cambiar_escenario()
		else:
			match k:
				KEY_C:
					_cambiar_vista()
				KEY_ESCAPE:
					_al_menu()
	elif ev is InputEventJoypadButton and ev.pressed:
		var b: int = ev.button_index
		if menu:
			match b:
				JOY_BUTTON_DPAD_DOWN:
					_elegir(elegido + 1)
				JOY_BUTTON_DPAD_UP:
					_elegir(elegido - 1)
				JOY_BUTTON_DPAD_RIGHT:
					_saltar_categoria(true)
				JOY_BUTTON_DPAD_LEFT:
					_saltar_categoria(false)
				JOY_BUTTON_A:
					_volar()
				JOY_BUTTON_Y:
					_cambiar_escenario()
		else:
			match b:
				JOY_BUTTON_LEFT_SHOULDER:
					_cambiar_vista()
				JOY_BUTTON_START:
					_al_menu()
	elif ev is InputEventMouseMotion and not menu and Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT):
		# mirar alrededor con el boton derecho del raton
		_mirada_yaw = fmod(_mirada_yaw + ev.relative.x * 0.25, 360.0)
		_mirada_pitch = clampf(_mirada_pitch - ev.relative.y * 0.25, -80.0, 80.0)
	elif ev is InputEventMouseButton and ev.pressed and not menu:
		match ev.button_index:
			MOUSE_BUTTON_MIDDLE:
				_mirada_yaw = 0.0
				_mirada_pitch = 0.0
			MOUSE_BUTTON_WHEEL_UP:
				_distancia_m = maxf(1.2, _distancia_m * 0.85)
			MOUSE_BUTTON_WHEEL_DOWN:
				_distancia_m = minf(600.0, _distancia_m / 0.85)


func _volar() -> void:
	menu = false
	vista = 0
	_mirada_yaw = 0.0
	_mirada_pitch = 0.0
	_orden_pendiente = "reiniciar"
	_ordenes_antes = 0xff     # (la tecla que cerro el menu no cuenta como orden)


func _al_menu() -> void:
	menu = true
	_orden_pendiente = "reiniciar"


func _cambiar_vista() -> void:
	vista = (vista + 1) % 3
	_mirada_yaw = 0.0
	_mirada_pitch = 0.0


static func _tecla(mas: Key, menos: Key, fisica := true) -> float:
	if fisica:
		return (1.0 if Input.is_physical_key_pressed(mas) else 0.0) - (1.0 if Input.is_physical_key_pressed(menos) else 0.0)
	return (1.0 if Input.is_key_pressed(mas) else 0.0) - (1.0 if Input.is_key_pressed(menos) else 0.0)


static func _eje(eje: JoyAxis, signo := 1.0) -> float:
	var v := 0.0
	for j in Input.get_connected_joypads():
		var x := Input.get_joy_axis(j, eje) * signo
		if absf(x) > absf(v):
			v = x
	return 0.0 if absf(v) < 0.12 else v


static func _boton(b: JoyButton) -> bool:
	for j in Input.get_connected_joypads():
		if Input.is_joy_button_pressed(j, b):
			return true
	return false


func _enviar_palancas() -> void:
	# Teclado: W/S subir y bajar, A/D girar, flechas avanzar/retroceder y a los lados, R/F camara; T despegar,
	# L aterrizar, H volver a casa, M mision, G modo GPS/ATTI. Control (modo 2): palanca izquierda subir/bajar y girar,
	# derecha avanzar y a los lados, gatillos camara; A despegar, B aterrizar, Y casa, X mision, RB modo.
	var gases := 0.0
	var guinada := 0.0
	var cabeceo := 0.0
	var alabeo := 0.0
	var camara_eje := 0.0
	var orden := _orden_pendiente
	_orden_pendiente = ""
	var con_foco := get_window().has_focus()
	if not menu and con_foco:
		gases = clampf(_tecla(KEY_W, KEY_S) + _eje(JOY_AXIS_LEFT_Y, -1.0), -1.0, 1.0)
		guinada = clampf(_tecla(KEY_D, KEY_A) + _eje(JOY_AXIS_LEFT_X), -1.0, 1.0)
		cabeceo = clampf(_tecla(KEY_UP, KEY_DOWN, false) + _eje(JOY_AXIS_RIGHT_Y, -1.0), -1.0, 1.0)
		alabeo = clampf(_tecla(KEY_RIGHT, KEY_LEFT, false) + _eje(JOY_AXIS_RIGHT_X), -1.0, 1.0)
		camara_eje = clampf(_tecla(KEY_R, KEY_F) + _eje(JOY_AXIS_TRIGGER_RIGHT) - _eje(JOY_AXIS_TRIGGER_LEFT), -1.0, 1.0)
		var pulsadas := [
			Input.is_physical_key_pressed(KEY_T) or _boton(JOY_BUTTON_A),
			Input.is_physical_key_pressed(KEY_L) or _boton(JOY_BUTTON_B),
			Input.is_physical_key_pressed(KEY_H) or _boton(JOY_BUTTON_Y),
			Input.is_physical_key_pressed(KEY_M) or _boton(JOY_BUTTON_X),
			Input.is_physical_key_pressed(KEY_G) or _boton(JOY_BUTTON_RIGHT_SHOULDER)]
		var mascara := 0
		for i in 5:
			if pulsadas[i]:
				mascara |= 1 << i
				if (_ordenes_antes & (1 << i)) == 0 and orden == "":
					orden = ORDENES[i]     # solo al pulsar, no mientras se mantiene
		_ordenes_antes = mascara
	# --prueba=<s>: sin teclado, despega a esos segundos y 8 s despues avanza a fondo
	# (cuenta desde que llegan los datos del modelo de vuelo)
	if _opciones.has("prueba") and not menu and hay_datos:
		if not _opciones.has("_t0"):
			_opciones["_t0"] = Time.get_ticks_msec() / 1000.0
		var t := Time.get_ticks_msec() / 1000.0 - float(_opciones["_t0"])
		var desde := float(_opciones["prueba"])
		if t > desde and not _opciones.has("_despego"):
			_opciones["_despego"] = true
			orden = "despegar"
		if t > desde + 8.0:
			cabeceo = 1.0
	var ahora := Enlace.ahora()
	if orden == "" and ahora - _ultimo_envio < 1.0 / 30.0:
		return
	_ultimo_envio = ahora
	var d := dron_elegido()
	var med: Vector3 = d["medidas"]
	enlace.enviar({"gases": gases, "guinada": guinada, "cabeceo": cabeceo, "alabeo": alabeo, "camara": camara_eje,
		"orden": orden, "menu": menu, "dron": d["nombre"], "suelo": _suelo_m, "suelo2": _suelo_adelante_m,
		"tipo": d["tipo"], "env": med.y if en_pista else maxf(med.x, med.y),
		"pista": escenario.rumbo_pista() if en_pista else 0.0, "lanz": d["lanzamiento"], "largo": med.x})


func _process(dt: float) -> void:
	enlace.leer()
	if cargando != "":
		var e: int = modelos.estado(cargando)
		if e != 0:
			var d := dron_elegido()
			if d["clave"] == cargando:
				if e == 1:
					dron.poner(modelos.obtener(d), d["medidas"])
				else:
					fallo_modelo = true
					dron.poner(null, d["medidas"])
			cargando = ""
	_enviar_palancas()
	var m: Dictionary = enlace.muestrear(Enlace.ahora() - 0.08)
	hay_datos = not m.is_empty() and Enlace.ahora() - enlace.ultima_llegada() < 3.0
	actual = m
	_colocar(m, dt)
	_medir_suelo(m)
	lanzamiento.actualizar(m, dt)
	escenario.poner_cielo(float(m.get("hora", 10.0)), clampf(float(m.get("nubes", 0.2)), 0.0, 1.0))
	var objetivo := false
	var pos_obj := Vector3.ZERO
	for mc in m.get("marcas", []):
		if mc.size() >= 5 and int(mc[4]) == 3:
			objetivo = true
			pos_obj = sim_a_godot(Vector3(float(mc[0]), float(mc[1]), float(mc[2])))
	escenario.poner_objetivo(objetivo and not menu, pos_obj)
	hud.queue_redraw()
	if _opciones.has("fps") and Time.get_ticks_msec() / 2000 != int(_opciones.get("_fps_t", -1)):
		_opciones["_fps_t"] = Time.get_ticks_msec() / 2000
		print("DRONESIM-FPS t=%ds %d (%s)" % [Time.get_ticks_msec() / 1000, Engine.get_frames_per_second(), actual.get("modo", "")])
	# --captura=<s> [--capturanombre=x]: guarda la imagen en <proyecto>/Saved/Screenshots y cierra
	if _opciones.has("captura") and Time.get_ticks_msec() / 1000.0 > float(_opciones["captura"]):
		_opciones.erase("captura")
		await RenderingServer.frame_post_draw
		var ruta := _raiz.path_join("Saved/Screenshots")
		DirAccess.make_dir_recursive_absolute(ruta)
		get_viewport().get_texture().get_image().save_png(ruta.path_join(str(_opciones.get("capturanombre", "dronesim")) + ".png"))
		get_tree().quit()


## La altura del suelo bajo el dron (y, en ala fija, lo mas alto de lo que viene en 5, 10 y 15 s) para el modelo de
## vuelo, en metros sobre la casa: con eso se posa o choca contra el relieve y los edificios.
func _medir_suelo(m: Dictionary) -> void:
	if not escenario.listo:
		_suelo_m = 0.0
		_suelo_adelante_m = 0.0
		return
	var pos := dron.global_position
	_suelo_m = escenario.suelo_bajo(pos)
	_suelo_adelante_m = _suelo_m
	var v_aire := float(m.get("vel_aire", 0.0))
	if en_pista and v_aire > 5.0:
		var avance := -dron.global_basis.z
		avance.y = 0.0
		avance = avance.normalized() * v_aire
		for k in range(1, 4):
			_suelo_adelante_m = maxf(_suelo_adelante_m, escenario.suelo_bajo(pos + avance * 5.0 * k))


func _colocar(m: Dictionary, dt: float) -> void:
	var pos := sim_a_godot(m.get("_pos", Vector3.ZERO)) + casa.basis.y * ALTO_PLATAFORMA
	var rumbo := float(m.get("rumbo", 0.0))
	var giro := casa.basis * Basis.from_euler(Vector3(deg_to_rad(float(m.get("cabeceo", 0.0))), -deg_to_rad(rumbo),
		-deg_to_rad(float(m.get("alabeo", 0.0)))))
	var med: Vector3 = dron.medidas
	var centro := pos + Vector3(0, med.z * 0.5, 0)
	dron.actualizar(pos, giro, m, dt)
	dron.ocultar(not menu and vista == 0)
	if menu:
		# eleccion de dron: la camara gira despacio alrededor del dron posado en la plataforma
		_giro_menu += 14.0 * dt
		var dist := clampf(maxf(med.x, maxf(med.y, med.z)) * (1.5 if en_pista else 2.3), 0.45, 90.0)
		camara.fov = 60.0
		_mirar(centro - casa.basis * direccion(-16.0, _giro_menu) * dist, centro)
		# (el dron queda a la derecha de la imagen: a la izquierda va la lista)
		camara.global_rotate(Vector3.UP, deg_to_rad(14.0))
		return
	camara.fov = 55.0 if vista == 1 else 78.0
	# --camaralibre=adelante,derecha,alto,rumbo,cabeceo: camara fija para revisar el escenario (m desde la casa)
	if _opciones.has("camaralibre"):
		var v: PackedStringArray = str(_opciones["camaralibre"]).split(",")
		if v.size() == 5:
			camara.global_position = sim_a_godot(Vector3(float(v[0]), float(v[1]), float(v[2])))
			camara.global_basis = casa.basis * Basis.from_euler(Vector3(deg_to_rad(float(v[4])), -deg_to_rad(float(v[3])), 0.0))
			return
	if vista == 0:
		# la camara del dron: nivelada (no se inclina con el dron) y con el cabeceo del estabilizador
		camara.global_position = pos + giro * dron.lente
		camara.global_basis = casa.basis * Basis.from_euler(Vector3(deg_to_rad(float(m.get("gimbal", 0.0)) + _mirada_pitch),
			-deg_to_rad(rumbo + _mirada_yaw), 0.0))
	elif vista == 1:
		# el operador: de pie 4 m detras de la casa, siguiendo al dron con la mirada (como se vuela de verdad)
		var ojo := casa * Vector3(0, 1.7, 4.0)
		var d := casa.basis.inverse() * (centro - ojo)
		var yaw := rad_to_deg(atan2(d.x, -d.z)) + _mirada_yaw
		var pitch := clampf(rad_to_deg(atan2(d.y, Vector2(d.x, d.z).length())) + _mirada_pitch, -85.0, 85.0)
		camara.global_position = ojo
		camara.global_basis = casa.basis * Basis.from_euler(Vector3(deg_to_rad(pitch), -deg_to_rad(yaw), 0.0))
	else:
		# exterior: detras y un poco arriba, siguiendo el rumbo (sin meterse bajo el suelo)
		var cam := centro - casa.basis * direccion(-18.0 + _mirada_pitch, rumbo + _mirada_yaw) * _distancia_m
		if escenario.listo:
			cam.y = maxf(cam.y, casa.origin.y + escenario.suelo_bajo(cam) + 0.3)
		_mirar(cam, centro)


func _mirar(desde: Vector3, hacia: Vector3) -> void:
	camara.global_position = desde
	if desde.distance_squared_to(hacia) > 1e-6:
		var arriba := Vector3.UP if absf((hacia - desde).normalized().y) < 0.999 else Vector3.FORWARD
		camara.look_at(hacia, arriba)
