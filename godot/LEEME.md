# DroneSim en Godot

La vista del simulador hecha en Godot 4.8, en lugar de Unreal. El modelo de vuelo, los ejercicios y la estación del instructor son los mismos de `simulador/` (Python), sin cambios: se hablan con esta vista por UDP igual que con Unreal (estado en el puerto 49030 y palancas en el 49032).

Usa el renderizador *Forward+* (Vulkan), con oclusión ambiental (SSAO), brillo, bruma de distancia y sombras suaves en cuatro tramos, y dibuja el 3D al 80 % de la resolución con FSR (el texto de pantalla va a resolución completa). En una Intel UHD integrada, a 1600x900, da unos 35 cuadros por segundo en el campo y de 30 a 40 en La Carlota. Si un equipo va lento, se puede usar el renderizador *Compatibility* (OpenGL), más rápido y más simple: `godot --path godot --rendering-method gl_compatibility`. La primera vez que se abre con Forward+ tarda unos 15 s en preparar los shaders.

## Cómo ponerlo en marcha

Hace falta Godot 4.8 (`winget install GodotEngine.GodotEngine`), Python 3 con NumPy y pywebview (`pip install pywebview`) y los modelos descargados con Git LFS (`git lfs pull`).

Lanzar con `Iniciar_DroneSim_Godot.bat` (en la raíz del proyecto) o con el acceso directo **DroneSim** del escritorio. El simulador arranca solo el modelo de vuelo de Python y la **estación del instructor** en su propia ventana (`simulador/consola_instructor.py`, con pywebview: la misma página de `instructor.py`, sin navegador), y los cierra al salir. Con dos monitores, la estación va maximizada en el segundo; con uno, empieza minimizada en la barra de tareas para no tapar el simulador, y la tecla `I` la abre a la vista. Sin pywebview se abre en el navegador, como antes. Con `--sinconsola` no se abre.

El dron de entrenamiento es el **DJI Mini 3 Pro**: encabeza la lista, en la categoría "Entrenamiento", y es el elegido al abrir (`CLAVE_ENTRENAMIENTO` en `scripts/modelos.gd`). El dron básico de formas simples queda detrás, para equipos lentos. Su modelo 3D venía girado unos 37°; lo endereza `"giro": 37` en `Datos/ajustes_modelos.json`.

Iconos: `iconos/simulador.ico` (ventana del simulador y acceso directo) e `iconos/instructor.ico` (ventana de la estación del instructor). Salen de `iconos/*_original.jpg` con `python herramientas\hacer_iconos.py`.

Los modelos 3D de los drones se leen directamente de `modelos/` al elegirlos, en segundo plano. Al cargarlos se hace lo mismo que hacían `herramientas/normalizar_dron.py` e `importar_drones.py` para Unreal: se giran para que miren hacia adelante, se llevan a su tamaño real, se centran y se apoyan en el suelo. Si un modelo no está descargado, no aparece en la lista.

## Hélices

Las hélices de los modelos giran con las rpm de cada motor que da el modelo de vuelo. Al cargar un modelo, `scripts/modelos.gd` busca las piezas con nombre de hélice (`prop`, `helic`, `blade`, `rotor`, `JY0`…; o las que diga `"helices": [...]` para ese modelo en `Datos/ajustes_modelos.json`), las agrupa por rotor según cómo está armado el modelo (las palas que cuelgan del mismo brazo) y cada grupo gira sobre su propio eje. Se dibujan a 7 vueltas por segundo como mucho (a las rpm reales, unas 90, la imagen las vería quietas o al revés) y, con el motor a fondo, un disco translúcido como el que se ve en un dron de verdad. En los modelos que traen las hélices fundidas con el cuerpo no se pueden girar.

## Escenarios

`Tab` en el menú cambia de escenario.

- **Campo de entrenamiento**: llano, con cuadrícula, pista, contenedores, galpones, árboles reales y el edificio de la DIDA.
- **Base Aérea La Carlota (Caracas)**: 4 × 4 km reales alrededor de la pista 11/29, con el relieve, los edificios, calles y áreas de OpenStreetMap, la imagen satelital, unos 56 000 árboles donde los ve el satélite, las luces de pista y, de fondo, 28 × 28 km de relieve con El Ávila. Los multirrotores salen de una plataforma junto a la pista; los de ala fija, de la cabecera 11. El dron se posa sobre el relieve y los techos, y choca contra los edificios. Tarda unos 25 s en cargarse.

La Carlota no va en git (pesa unos 100 MB y se regenera). Para prepararla:

```
git clone https://github.com/Dixondarioms/escenarios-3d-venezuela.git ..\escenarios-3d-venezuela
cd ..\escenarios-3d-venezuela
git lfs pull -I "datos/caracas/lacarlota/export/*,datos/caracas/lacarlota/terreno/*"
cd ..\SIMDRONE
python herramientas\preparar_lacarlota.py
godot --headless --path godot --import
```

El relieve de fondo se descarga de los mosaicos Terrarium de AWS (hace falta internet la primera vez).

## Árboles

En `vegetacion/`: el jacaranda y el `island_tree_02` de [Poly Haven](https://polyhaven.com) (CC0). Los originales tienen de 1 a 4 millones de triángulos; `herramientas/aligerar_arbol.py` (Blender) los deja en dos versiones: de cerca (100 000 a 200 000) y de lejos (15 000 a 25 000). Simplifica el tronco y, de las hojas, deja una parte y las agranda. `scripts/vegetacion.gd` los reparte en tres niveles según la distancia: el modelo de cerca, el de lejos y, más allá, una imagen del árbol que siempre mira a la cámara (se saca del modelo al arrancar). En La Carlota no se usa el de cerca: son demasiados.

Para rehacerlos (los originales, en formato glTF a 1K, se bajan de Poly Haven a `Saved/polyhaven/<nombre>/`):

```
blender -b --factory-startup -P herramientas\aligerar_arbol.py -- Saved\polyhaven\jacaranda_tree\jacaranda_tree.gltf godot\vegetacion\jacaranda_cerca.glb 12000 200000 7 2.0
blender -b --factory-startup -P herramientas\aligerar_arbol.py -- Saved\polyhaven\jacaranda_tree\jacaranda_tree.gltf godot\vegetacion\jacaranda_lejos.glb 1500 22000 7 6
blender -b --factory-startup -P herramientas\aligerar_arbol.py -- Saved\polyhaven\island_tree_02\island_tree_02.gltf godot\vegetacion\island_tree_02_cerca.glb 8000 120000 7 2.0
blender -b --factory-startup -P herramientas\aligerar_arbol.py -- Saved\polyhaven\island_tree_02\island_tree_02.gltf godot\vegetacion\island_tree_02_lejos.glb 1200 14000 7 6
```

Los números son los triángulos del tronco y de las hojas, la semilla y cuánto puede agrandarse cada grupo de hojas. Para probar sin árboles: variable de entorno `DRON_SIN_ARBOLES=1`.

## El edificio de la DIDA

Del repositorio [simulador-igla](https://github.com/Dixondarioms/simulador-igla) (`assets/dida_edificio`): va en el campo, con la fachada hacia la casa. Su modelo trae también el entorno (calle, hangares, árboles de bloques) mezclado con el edificio; `herramientas/recortar_dida.py` (Blender) deja solo el edificio, sus palmas y sus bananos:

```
blender -b --factory-startup -P herramientas\recortar_dida.py -- ..\simulador-igla\assets\dida_edificio\dida_edificio.glb godot\edificios\dida_edificio_solo.glb
```

No va en git: las palmas y los bananos son de Fab (licencia estándar de Fab, que no permite redistribuirlos sueltos). Sin él, el campo funciona igual.

## Teclas

Iguales que en Unreal. Además: `I` muestra la estación del instructor y `F11` cambia a pantalla completa. Con el botón derecho del ratón se mira alrededor, con la rueda se acerca o se aleja la cámara exterior y con el botón central se vuelve a mirar al frente.

## Archivos

| Archivo | Qué hace (y su equivalente en Unreal) |
| --- | --- |
| `scripts/principal.gd` | Menú, teclado y mando, vistas, escenarios, envío de palancas y arranque del modelo de vuelo (`DSPawn`). |
| `scripts/enlace.gd` | Enlace UDP con el modelo de vuelo e interpolación entre muestras (`DSEnlace`). |
| `scripts/campo.gd`, `shaders/suelo.gdshader` | Campo de entrenamiento (`DSCampo`). |
| `scripts/lacarlota.gd`, `shaders/terreno.gdshader` | La Carlota: relieve, celdas, materiales, luces, árboles, pista y suelo bajo el dron (`Mundo/`). |
| `scripts/cielo.gd` | Sol según la hora, cielo, nubes, bruma y efectos de Forward+. |
| `scripts/vegetacion.gd`, `shaders/impostor.gdshader` | Árboles en tres niveles de detalle. |
| `scripts/dron.gd` | El dron básico o el modelo elegido, con las hélices y la cámara estabilizada (`DSDron`). |
| `scripts/modelos.gd` | Lista de drones y carga de los `.glb` (`herramientas/normalizar_dron.py`). |
| `scripts/lanzamiento.gd` | Rampa, carro de despegue y cohete de arranque de los drones de ala fija. |
| `scripts/hud.gd` | Pantalla del operador y menú (`DSGameMode`). |
| `pruebas/ver_modelo.tscn` | Revisa un modelo: medidas, materiales y dos imágenes. |

## Opciones para pruebas

Se ponen después de `--`, por ejemplo `godot --path godot -- --dron=Mavic --sinmenu`:

- `--escenario=campo|lacarlota`: escenario al abrir.
- `--dron=<clave o parte del nombre>`: dron elegido al abrir.
- `--sinmenu`: empieza volando.
- `--vista=operador|fuera`: vista inicial.
- `--sinmodelo`: no arranca Python (para lanzarlo a mano).
- `--prueba=<s>`: despega a esos segundos de llegar los datos del modelo de vuelo y, 8 s después, avanza a fondo.
- `--camaralibre=adelante,derecha,alto,rumbo,cabeceo`: cámara fija (metros desde la casa) para revisar el escenario.
- `--captura=<s>` y `--capturanombre=<nombre>`: guarda una imagen en `Saved/Screenshots` y cierra.
- `--fps` y `--sinvsync`: muestran los cuadros por segundo en la consola y quitan la sincronización vertical.

## Texturas

En `texturas/`, de Poly Haven (CC0): `leafy_grass`, `sparse_grass`, `asphalt_02` y `aerial_grass_rock` (2K, el suelo del campo), y `concrete_floor_worn_001`, `painted_plaster_wall`, `corrugated_iron`, `bitumen`, `red_brick_03` y `concrete_wall_008` (1K, edificios y áreas de La Carlota). Sus archivos `.import` les ponen compresión de GPU y mipmaps; no hay que cambiarlos.

## Créditos de La Carlota

Edificios, calles y áreas: © OpenStreetMap contributors (ODbL) y Microsoft Global ML Building Footprints. Relieve: Copernicus DEM GLO-30 © DLR e.V. 2010-2014 y © Airbus Defence and Space GmbH 2014-2018, proporcionado bajo COPERNICUS por la Unión Europea y la ESA. Imagen: contiene datos modificados de Copernicus Sentinel 2024 (ESA). Relieve de fondo: Mapzen Terrarium (AWS Open Data).

## Lo que no está

- El escenario de la Base Aérea Mariscal Sucre: su contenido no está en el repositorio.
- En La Carlota, los carros, farolas y demás objetos de `props.json`, y la ciudad lejana (fuera de los 4 km solo hay relieve con la imagen satelital).
- La limpieza de modelos por `caja`, `islas_bajo` y `nivelar` de `Datos/ajustes_modelos.json`. Sí se aplican `giro`, `nombre` y `material`.
