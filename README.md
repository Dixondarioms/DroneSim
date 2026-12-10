# DroneSim

Simulador de vuelo de drones para entrenamiento. Este repositorio contiene el primer prototipo del simulador ([`simulador/`](simulador/LEEME.md) y [`unreal/`](unreal/LEEME.md); todavía no corre solo) y la biblioteca de modelos 3D: **125 drones y accesorios en formato GLB** (1894.5 MB), clasificados por tipo.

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
