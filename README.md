# DroneSim

Simulador de operador de drones para entrenamiento, hecho en Unreal Engine 5. Se elige un dron de la biblioteca, se
vuela en un campo de entrenamiento y un instructor dirige la sesión con ejercicios evaluados y fallas.

**Estado: prototipo.** Vuelan 103 modelos de la biblioteca más un dron básico de entrenamiento: los multirrotores
y helicópteros con un modelo de vuelo de cuadricóptero, y los de ala fija (tácticos, MALE/HALE, a reacción y
merodeadores) con un modelo de avión a la escala de cada uno, que sale de la pista y vuelve a ella. Los ejercicios
con nota son, por ahora, solo para multirrotor.

## Qué trae

- **Dos escenarios** (tecla `Tab` en el menú): la Base Aérea Mariscal Sucre de Maracay, con su relieve, la ciudad,
  la pista y el cielo, y un campo de entrenamiento llano con cuadrícula y obstáculos. El de la base necesita su
  contenido en `Content/`, que no va en este repositorio; sin él, el simulador abre el campo de entrenamiento.
- **Elección de dron**: lista por categorías con el modelo a tamaño real sobre la plataforma.
- **Vuelo**: modo GPS (el dron frena y se queda en el sitio al soltar las palancas) y modo sin GPS (deriva con el
  viento), misión automática, regreso a casa y aterrizaje.
- **Tres vistas**: la cámara del dron con sus datos en pantalla, el operador de pie junto a la plataforma, y exterior.
- **Emergencias**: batería baja con regreso automático, pérdida de señal, pérdida de GPS, motor degradado, viento.
- **Ocho ejercicios con nota** y una demostración de cada uno.
- **Estación del instructor** en `http://127.0.0.1:8770`: ejercicios, fallas, viento, hora, congelar, mapa y registro
  por alumno.

## Cómo ponerlo en marcha

Hace falta Windows, Unreal Engine 5.8 con Visual Studio (C++), Python 3 con NumPy, Blender 4.x y Git LFS.

1. Clonar con Git LFS (ver más abajo) y abrir `DroneSim.uproject` una vez para que compile.
2. Preparar los drones (los pasa por Blender: una sola malla, tamaño real, centrados):
   `python herramientas/preparar_modelos.py`
3. Importarlos a Unreal:
   `UnrealEditor-Cmd DroneSim.uproject -ExecutePythonScript=herramientas/importar_drones.py -unattended`
4. Lanzar con `Iniciar_DroneSim.bat`.

Sin los pasos 2 y 3 el simulador funciona igual, solo con el dron básico de entrenamiento.

Teclas: en el menú, flechas, Enter y `Tab` para cambiar de escenario. En vuelo: `T` despegar, `W/S` subir y bajar, `A/D` girar, flechas avanzar y a
los lados, `R/F` cámara, `H` volver a casa, `L` aterrizar, `M` misión, `G` GPS / sin GPS, `C` vista, `Esc` cambiar de
dron. También acepta un control de consola.

## Carpetas

| Carpeta | Contenido |
|---|---|
| `Source/DroneSim` | El simulador en Unreal (C++): campo de entrenamiento, dron, vistas, menú y pantalla del operador. |
| `Source/DroneSim/Mundo` | Los escenarios reales: relieve, ciudad (OpenStreetMap), árboles, luces de pista, suelo de detalle y cielo. |
| `simulador` | Modelo de vuelo, ejercicios y estación del instructor (Python). Ver [`simulador/LEEME.md`](simulador/LEEME.md). |
| `herramientas` | Preparación de los modelos con Blender e importación a Unreal. |
| `Datos` | `drones.json` (la lista que muestra el simulador) y `ajustes_modelos.json` (tamaño, giro o exclusión de cada modelo). |
| `modelos` | La biblioteca de modelos 3D (abajo). |

# Biblioteca de modelos 3D

**125 drones y accesorios en formato GLB** (1894.5 MB), clasificados por tipo.

## Estructura

| Carpeta en `modelos/` | Modelos | Tamaño |
|---|---:|---:|
| 01 Militares - MALE y HALE (ala fija, larga autonomia) | 14 | 144.6 MB |
| 02 Militares - Tacticos y reconocimiento (ala fija pequena) | 11 | 171.0 MB |
| 03 Militares - Furtivos, a reaccion y blancos aereos | 10 | 62.7 MB |
| 04 Militares - Municiones merodeadoras (kamikaze) | 13 | 191.0 MB |
| 05 Militares - FPV de combate, bombarderos e interceptores | 12 | 221.2 MB |
| 06 Militares - Helicopteros no tripulados y VTOL | 4 | 71.3 MB |
| 07 Militares - Lanzadores y cargas | 3 | 64.2 MB |
| 11 Civiles - DJI de camara (Mavic, Mini, Air, Phantom, Inspire) | 15 | 264.5 MB |
| 12 Civiles - FPV y carreras | 10 | 216.0 MB |
| 13 Civiles - Profesionales, agricolas y reparto | 11 | 304.2 MB |
| 14 Civiles - Genericos y otras marcas | 7 | 59.5 MB |
| 21 Mandos, helices y accesorios | 7 | 113.7 MB |
| 22 Escenarios - puertas y banderas de carreras | 8 | 10.5 MB |

- `modelos/modelos.json`: catálogo legible por programa (id de Sketchfab, nombre, autor, licencia, ruta y tamaño).
- `modelos/CREDITOS.md`: créditos de cada modelo con su autor y licencia.

## Descargar el repositorio

Los `.glb` se guardan con [Git LFS](https://git-lfs.com). Instálalo antes de clonar:

```bash
git lfs install
git clone https://github.com/Dixondarioms/DroneSim.git
```

Sin Git LFS solo se descargan punteros de texto en lugar de los modelos.

## Usar los modelos

El formato GLB (glTF 2.0 binario) se importa en:

- **Unity**: paquete [glTFast](https://docs.unity3d.com/Packages/com.unity.cloud.gltfast@latest).
- **Unreal Engine**: plugin *glTF Importer* (incluido desde UE 5.x).
- **Godot 4**: importación nativa.
- **Blender**: *Archivo → Importar → glTF 2.0*.

Los modelos vienen de autores distintos: revisa la escala y la orientación al importarlos.

## Licencias

Cada modelo conserva la licencia de su autor (detalle en `modelos/CREDITOS.md`):

| Licencia | Modelos |
|---|---:|
| CC BY 4.0 | 112 |
| CC0 1.0 | 5 |
| CC BY-NC 4.0 | 4 |
| CC BY-NC-ND 4.0 | 2 |
| CC BY-NC-SA 4.0 | 2 |

- **CC BY**: uso libre, incluso comercial, citando al autor.
- **CC0**: dominio público.
- **NC** (no comercial): no se pueden usar en un producto comercial. Si el simulador se vende, hay que retirarlos.
