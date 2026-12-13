// Terreno de un escenario real: el color sale de la imagen satelital (Sentinel-2, 10 m por pixel) y, de cerca, el
// pasto de Poly Haven le pone detalle sin cambiarle el tono. Ejes del mundo: x = este, -z = norte.
shader_type spatial;
render_mode specular_schlick_ggx;

uniform sampler2D satelite : source_color, filter_linear_mipmap_anisotropic, repeat_disable;
uniform sampler2D pasto_color : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D pasto_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
// lo que cubre la imagen: (oeste, sur, este, norte) en metros
uniform vec4 extension = vec4(-14000.0, -14000.0, 14000.0, 14000.0);
uniform float tam_pasto = 2.5;
// con detalle (la zona) o solo la imagen (el relieve de fondo)
uniform bool detalle = true;
// la imagen sale algo apagada: un poco mas de contraste y verde
uniform float brillo = 1.15;

varying vec3 p_mundo;

void vertex() {
	p_mundo = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	vec2 en = vec2(p_mundo.x, -p_mundo.z);
	vec2 uv = vec2((en.x - extension.x) / (extension.z - extension.x), (extension.w - en.y) / (extension.w - extension.y));
	vec3 sat = texture(satelite, uv).rgb * brillo;
	float lejos = smoothstep(30.0, 180.0, length(VERTEX));
	vec3 c = sat;
	vec3 n = vec3(0.5, 0.5, 1.0);
	vec2 up = en / tam_pasto;
	vec2 dx = dFdx(up), dy = dFdy(up);
	if (detalle && lejos < 0.999) {
		vec3 p = textureGrad(pasto_color, up, dx, dy).rgb;
		// (el ultimo mipmap es el color medio del pasto)
		vec3 medio = max(textureLod(pasto_color, vec2(0.5), 12.0).rgb, vec3(0.01));
		float luz = dot(p, vec3(0.333)) / dot(medio, vec3(0.333));
		c = mix(sat * clamp(luz, 0.4, 1.8), sat, lejos);
		if (lejos < 0.6) {
			n = mix(textureGrad(pasto_normal, up, dx, dy).rgb, n, lejos / 0.6);
		}
	}
	ALBEDO = c;
	NORMAL_MAP = n;
	ROUGHNESS = 0.92;
	SPECULAR = 0.25;
}
