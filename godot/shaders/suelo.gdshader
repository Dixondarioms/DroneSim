// El suelo del campo de entrenamiento: pasto, zona de trabajo de 200 m, pista de 300 m, losa de la casa y la
// cuadricula de 25 m hasta 500 m (en Unreal eran losas medio enterradas; aqui se pinta, sin parpadeos de lejos).
// Texturas de Poly Haven (CC0, texturas/): dos pastos que se alternan por manchas, asfalto, y una foto aerea que de
// lejos sustituye al detalle (asi no se nota que el pasto se repite). Ejes: x = derecha, -z = adelante desde la casa.
shader_type spatial;
render_mode specular_schlick_ggx;

uniform sampler2D pasto_color : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D pasto_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D pasto_rugosidad : hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D ralo_color : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D ralo_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D asfalto_color : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D asfalto_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D asfalto_rugosidad : hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D aerea_color : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
// metros que cubre cada textura
uniform float tam_pasto = 2.5;
uniform float tam_ralo = 3.0;
uniform float tam_asfalto = 3.0;
uniform float tam_aerea = 45.0;

varying vec3 p_mundo;

void vertex() {
	p_mundo = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

float rect(vec2 p, vec2 c, vec2 mitad) {
	vec2 d = abs(p - c) - mitad;
	float dist = max(d.x, d.y);
	float aa = max(fwidth(dist), 0.0005);
	return 1.0 - smoothstep(-aa, aa, dist);
}

// lineas de la cuadricula a lo largo de "otro" (cada 25 m; cada 100 m, mas anchas)
float linea(float u, float otro) {
	float n = round(u / 25.0);
	if (abs(n) > 20.0 || abs(otro) > 500.0) {
		return 0.0;
	}
	float media = (mod(n, 4.0) == 0.0) ? 0.125 : 0.06;
	float d = abs(u - n * 25.0);
	float fw = max(fwidth(u), 0.0005);
	float m = clamp((media - d) / fw + 0.5, 0.0, 1.0);
	// de lejos la linea es mas fina que un pixel: se aclara en vez de parpadear
	return m * clamp(2.0 * media / fw, 0.0, 1.0);
}

float ruido(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = fract(sin(dot(i, vec2(127.1, 311.7))) * 43758.5453);
	float b = fract(sin(dot(i + vec2(1.0, 0.0), vec2(127.1, 311.7))) * 43758.5453);
	float c = fract(sin(dot(i + vec2(0.0, 1.0), vec2(127.1, 311.7))) * 43758.5453);
	float d = fract(sin(dot(i + vec2(1.0, 1.0), vec2(127.1, 311.7))) * 43758.5453);
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

void fragment() {
	vec2 p = p_mundo.xz;
	float lejos = smoothstep(25.0, 160.0, length(VERTEX));
	// pasto: dos texturas por manchas de unos 20 m, la segunda girada para que no se vea la repeticion
	vec2 q = mat2(vec2(0.8, 0.6), vec2(-0.6, 0.8)) * p;
	float manchas = smoothstep(0.3, 0.85, ruido(q / 31.0) * 0.6 + ruido(p / 9.0) * 0.4);
	// (el pasto ralo tiene mucha tierra: solo asoma en algunas manchas)
	float ralo_k = manchas * 0.35;
	// (de lejos no se leen las texturas de detalle: es lo que mas cuesta en graficos integrados; dentro de un "if"
	// las derivadas se calculan antes, fuera)
	vec2 up = p / tam_pasto;
	vec2 uq = q / tam_ralo;
	vec2 dpx = dFdx(up), dpy = dFdy(up), dqx = dFdx(uq), dqy = dFdy(uq);
	vec3 pasto = vec3(0.0);
	vec3 n_pasto = vec3(0.5, 0.5, 1.0);
	float r_pasto = 0.9;
	if (lejos < 0.999) {
		pasto = mix(textureGrad(pasto_color, up, dpx, dpy).rgb, textureGrad(ralo_color, uq, dqx, dqy).rgb, ralo_k);
		if (lejos < 0.6) {
			n_pasto = mix(textureGrad(pasto_normal, up, dpx, dpy).rgb, textureGrad(ralo_normal, uq, dqx, dqy).rgb, ralo_k);
			r_pasto = textureGrad(pasto_rugosidad, up, dpx, dpy).r;
		}
	}
	// tropical: algo mas verde que las fotos
	pasto *= vec3(0.9, 1.05, 0.75);
	// la foto aerea: variacion de tono de cerca, y el color de lejos
	vec3 aerea = texture(aerea_color, p / tam_aerea).rgb;
	vec3 aerea2 = texture(aerea_color, q / (tam_aerea * 4.3)).rgb;
	// (el ultimo mipmap es el color medio de la foto)
	float luz_media = max(dot(textureLod(aerea_color, vec2(0.5), 12.0).rgb, vec3(0.333)), 0.001);
	float luz_aerea = dot(aerea, vec3(0.333)) * dot(aerea2, vec3(0.333)) / (luz_media * luz_media);
	pasto *= clamp(mix(0.75, 1.25, luz_aerea * 0.5), 0.7, 1.3);
	vec3 media = vec3(0.055, 0.085, 0.025);
	vec3 de_lejos = mix(media, aerea * vec3(0.75, 1.0, 0.55), 0.35) * clamp(mix(0.75, 1.25, luz_aerea * 0.5), 0.7, 1.3);
	pasto = mix(pasto, de_lejos * mix(1.0, 1.15, manchas), lejos);
	// zona de trabajo de 200 m: pasto cortado, algo mas claro
	pasto *= mix(1.0, 1.12, rect(p, vec2(0.0), vec2(100.0)));
	// asfalto: la pista y la losa de la casa
	float asf = max(rect(p, vec2(-60.0, -250.0), vec2(6.0, 150.0)), rect(p, vec2(0.0), vec2(3.0)));
	vec2 ua = p / tam_asfalto;
	vec2 dax = dFdx(ua), day = dFdy(ua);
	vec3 c = pasto;
	vec3 n = n_pasto;
	float r = r_pasto;
	if (asf > 0.0) {
		c = mix(pasto, textureGrad(asfalto_color, ua, dax, day).rgb * 0.8, asf);
		n = mix(n_pasto, textureGrad(asfalto_normal, ua, dax, day).rgb, asf);
		r = mix(r_pasto, textureGrad(asfalto_rugosidad, ua, dax, day).r, asf);
	}
	// pintura: cuadricula y rayas de la pista
	float l = max(linea(p.x, p.y), linea(p.y, p.x));
	if (abs(p.x + 60.0) < 2.0) {
		for (int i = 0; i < 12; i++) {
			l = max(l, rect(p, vec2(-60.0, -(112.0 + float(i) * 25.0)), vec2(0.15, 5.0)));
		}
	}
	c = mix(c, vec3(0.42, 0.46, 0.36), l);
	n = mix(n, vec3(0.5, 0.5, 1.0), max(l, lejos * 0.6));
	ALBEDO = c;
	NORMAL_MAP = n;
	NORMAL_MAP_DEPTH = 1.0;
	ROUGHNESS = mix(r, 0.6, l);
	SPECULAR = 0.3;
}
