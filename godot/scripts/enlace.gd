extends RefCounted
## Enlace UDP con el modelo de vuelo (simulador/dronesim.py): recibe el estado del dron (puerto 49030) y le manda las
## palancas (49032). Guarda las muestras de los ultimos 2 s para dibujar el dron interpolado entre ellas.

const PUERTO_ESTADO := 49030
const PUERTO_PALANCAS := 49032

var total := 0
var _rx: PacketPeerUDP
var _tx: PacketPeerUDP
var _muestras: Array = []


static func ahora() -> float:
	return Time.get_ticks_usec() / 1000000.0


func abrir() -> bool:
	cerrar()
	_rx = PacketPeerUDP.new()
	var ok := _rx.bind(PUERTO_ESTADO, "127.0.0.1") == OK
	_tx = PacketPeerUDP.new()
	_tx.set_dest_address("127.0.0.1", PUERTO_PALANCAS)
	print("DRONESIM-UDP ", "escuchando" if ok else "NO se pudo abrir", " en el puerto ", PUERTO_ESTADO)
	return ok


func cerrar() -> void:
	if _rx != null:
		_rx.close()
	if _tx != null:
		_tx.close()


func enviar(datos: Dictionary) -> void:
	if _tx != null:
		_tx.put_packet(JSON.stringify(datos).to_utf8_buffer())


## Lee lo que haya llegado; devuelve cuantas muestras nuevas.
func leer() -> int:
	if _rx == null or not _rx.is_bound():
		return 0
	var nuevas := 0
	while _rx.get_available_packet_count() > 0:
		var d = JSON.parse_string(_rx.get_packet().get_string_from_utf8())
		if typeof(d) != TYPE_DICTIONARY or not d.has("pos"):
			continue
		var p: Array = d["pos"]
		if p.size() < 3:
			continue
		# del simulador: metros (adelante, derecha, altura), la casa en el origen
		d["_pos"] = Vector3(float(p[0]), float(p[1]), float(p[2]))
		d["_llegada"] = ahora()
		# si el vuelo vuelve a empezar (t retrocede) no se interpola con lo anterior
		if _muestras.size() > 0 and float(d.get("t", 0.0)) + 0.5 < float(_muestras[-1].get("t", 0.0)):
			_muestras.clear()
		_muestras.append(d)
		total += 1
		nuevas += 1
		while _muestras.size() > 2 and float(_muestras[0]["_llegada"]) < float(d["_llegada"]) - 2.0:
			_muestras.pop_front()
	return nuevas


func ultima_llegada() -> float:
	return float(_muestras[-1]["_llegada"]) if _muestras.size() > 0 else 0.0


## El estado en un instante (interpolado entre muestras); vacio si aun no llego nada.
func muestrear(instante: float) -> Dictionary:
	if _muestras.is_empty():
		return {}
	if _muestras.size() == 1 or instante <= float(_muestras[0]["_llegada"]):
		return (_muestras[0] if float(_muestras[0]["_llegada"]) >= instante else _muestras[-1]).duplicate()
	var i := _muestras.size() - 2
	for k in range(_muestras.size() - 1):
		if float(_muestras[k + 1]["_llegada"]) >= instante:
			i = k
			break
	var a: Dictionary = _muestras[i]
	var b: Dictionary = _muestras[i + 1]
	# mas alla de la ultima muestra se extrapola como mucho un paso (si se corta el envio, el dron se queda quieto)
	var f := clampf((instante - float(a["_llegada"])) / maxf(float(b["_llegada"]) - float(a["_llegada"]), 1e-3), 0.0, 2.0)
	var s := b.duplicate()
	s["_pos"] = (a["_pos"] as Vector3).lerp(b["_pos"], f)
	for k in ["rumbo", "cabeceo", "alabeo"]:
		var va := float(a.get(k, 0.0))
		s[k] = va + wrapf(float(b.get(k, 0.0)) - va, -180.0, 180.0) * f
	s["gimbal"] = lerpf(float(a.get("gimbal", 0.0)), float(b.get("gimbal", 0.0)), f)
	return s
