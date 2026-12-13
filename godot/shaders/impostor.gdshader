// Arbol lejano: una imagen del arbol (sacada del modelo al arrancar) que gira para mirar siempre a la camara.
// Un solo MultiMesh para todos; cada arbol se muestra solo cuando su celda esta mas lejos que "desde" (lo mismo que
// usan los modelos 3D para ocultarse: INSTANCE_CUSTOM.xyz es el centro de la celda).
shader_type spatial;
render_mode cull_disabled, unshaded;

uniform sampler2D imagen : source_color, filter_linear_mipmap;
uniform float desde = 450.0;
uniform vec3 luz = vec3(1.0);

void vertex() {
	vec3 centro = MODEL_MATRIX[3].xyz;
	float ancho = length(MODEL_MATRIX[0].xyz);
	float alto = length(MODEL_MATRIX[1].xyz);
	vec3 a_cam = CAMERA_POSITION_WORLD - centro;
	float d_celda = length(INSTANCE_CUSTOM.xyz - CAMERA_POSITION_WORLD);
	a_cam.y = 0.0;
	a_cam = normalize(a_cam + vec3(0.0001, 0.0, 0.0));
	vec3 der = normalize(cross(vec3(0.0, 1.0, 0.0), a_cam));
	vec3 p = centro + der * VERTEX.x * ancho + vec3(0.0, VERTEX.y * alto, 0.0);
	// (las celdas cercanas tienen el modelo 3D: aqui no se dibuja)
	if (d_celda < desde) {
		p = vec3(0.0, -1000.0, 0.0);
	}
	POSITION = PROJECTION_MATRIX * VIEW_MATRIX * vec4(p, 1.0);
}

void fragment() {
	vec4 c = texture(imagen, UV);
	ALBEDO = c.rgb * luz;
	ALPHA = c.a;
	ALPHA_SCISSOR_THRESHOLD = 0.45;
}
