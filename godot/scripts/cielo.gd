extends Node3D
## El cielo de cualquier escenario: sol segun la hora, cielo con nubes, luz ambiente, bruma y, con Forward+, oclusion
## ambiental, brillo y sombras suaves. Lo usan campo.gd y lacarlota.gd.

## Los arboles del escenario (vegetacion.gd): sus impostores llevan la luz en la imagen y hay que avisarles.
var vegetacion: Node3D
## Densidad de la bruma (mas baja donde hay montanas lejanas que ver).
var niebla := 0.0005

var _sol: DirectionalLight3D
var _entorno: Environment
var _cielo: ProceduralSkyMaterial
var _hora_puesta := -1.0
var _nubes_puestas := -1.0


func _ready() -> void:
	_cielo = ProceduralSkyMaterial.new()
	var ruido := FastNoiseLite.new()
	ruido.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
	ruido.frequency = 0.004
	ruido.fractal_octaves = 5
	var nubes := NoiseTexture2D.new()
	nubes.width = 1024
	nubes.height = 512
	nubes.seamless = true
	nubes.noise = ruido
	var rampa := Gradient.new()
	rampa.set_color(0, Color(1, 1, 1, 0))
	rampa.set_color(1, Color(1, 1, 1, 1))
	rampa.set_offset(0, 0.45)
	rampa.set_offset(1, 0.8)
	nubes.color_ramp = rampa
	_cielo.sky_cover = nubes
	var cielo := Sky.new()
	cielo.sky_material = _cielo
	_entorno = Environment.new()
	_entorno.background_mode = Environment.BG_SKY
	_entorno.sky = cielo
	_entorno.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	_entorno.tonemap_mode = Environment.TONE_MAPPER_AGX
	_entorno.fog_enabled = true
	_entorno.fog_density = niebla * 0.7
	_entorno.fog_sky_affect = 0.0
	var forward_plus := RenderingServer.get_current_rendering_method() == "forward_plus"
	if forward_plus:
		# lo que solo da Forward+: sombras de contacto entre objetos, brillo y bruma de distancia
		_entorno.ssao_enabled = true
		_entorno.ssao_radius = 1.5
		_entorno.ssao_intensity = 1.6
		_entorno.glow_enabled = true
		_entorno.glow_intensity = 0.5
		_entorno.glow_bloom = 0.04
		_entorno.fog_aerial_perspective = 0.6
		_entorno.fog_density = niebla
	var we := WorldEnvironment.new()
	we.environment = _entorno
	add_child(we)
	_sol = DirectionalLight3D.new()
	_sol.shadow_enabled = true
	_sol.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
	_sol.directional_shadow_max_distance = 150.0
	_sol.directional_shadow_split_1 = 0.04
	_sol.shadow_blur = 1.5
	if forward_plus:
		# sombras suaves como las del sol (mas nitidas junto al objeto) y en cuatro tramos de distancia
		_sol.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
		_sol.directional_shadow_split_1 = 0.03
		_sol.directional_shadow_split_2 = 0.12
		_sol.directional_shadow_split_3 = 0.4
		_sol.light_angular_distance = 0.5
	add_child(_sol)
	poner(10.0, 0.2)


## Vuelve a aplicar la hora y las nubes (por ejemplo, cuando ya estan los arboles).
func refrescar() -> void:
	var h := _hora_puesta
	_hora_puesta = -1.0
	poner(h, _nubes_puestas)


## El sol sale a las 6 por el este-noreste, pasa alto al mediodia y se pone a las 18; las nubes de 0 a 1.
func poner(hora: float, nubes: float) -> void:
	if absf(hora - _hora_puesta) < 0.01 and absf(nubes - _nubes_puestas) < 0.01:
		return
	_hora_puesta = hora
	_nubes_puestas = nubes
	var altura := 68.0 * sin((hora - 6.0) / 12.0 * PI)
	var rumbo := 60.0 + (hora - 6.0) * 15.0
	_sol.rotation = Vector3(deg_to_rad(-maxf(altura, 2.0)), -deg_to_rad(rumbo + 180.0), 0.0)
	var dia := smoothstep(-6.0, 12.0, altura)
	var ocaso := 1.0 - smoothstep(0.0, 22.0, absf(altura))
	_sol.light_energy = smoothstep(-1.0, 8.0, altura) * 1.0 * (1.0 - 0.55 * nubes)
	_sol.light_color = Color(1.0, 0.97, 0.92).lerp(Color(1.0, 0.62, 0.32), ocaso)
	_sol.visible = altura > -1.0
	var noche_arriba := Color(0.008, 0.012, 0.03)
	var noche_horizonte := Color(0.03, 0.04, 0.07)
	var arriba := noche_arriba.lerp(Color(0.22, 0.42, 0.75), dia)
	var horizonte := noche_horizonte.lerp(Color(0.66, 0.74, 0.84), dia).lerp(Color(0.95, 0.55, 0.32), ocaso * dia * 0.8)
	var gris := Color(0.55, 0.57, 0.6) * (0.15 + 0.85 * dia)
	arriba = arriba.lerp(gris, nubes * 0.6)
	horizonte = horizonte.lerp(gris, nubes * 0.5)
	_cielo.sky_top_color = arriba
	_cielo.sky_horizon_color = horizonte
	_cielo.ground_horizon_color = horizonte
	_cielo.ground_bottom_color = Color(0.1, 0.12, 0.08) * (0.2 + 0.8 * dia)
	_cielo.sky_cover_modulate = Color(1, 1, 1, clampf(nubes * 1.2, 0.0, 1.0)) * Color(0.3 + 0.7 * dia, 0.3 + 0.7 * dia, 0.3 + 0.7 * dia, 1.0)
	_cielo.sun_angle_max = 30.0
	_entorno.ambient_light_energy = 0.15 + 0.45 * dia
	_entorno.fog_light_color = horizonte
	if vegetacion != null:
		vegetacion.poner_luz(Color(1, 1, 1).lerp(_sol.light_color, 0.5) * (0.12 + 0.88 * dia) * (1.0 - 0.3 * nubes))
