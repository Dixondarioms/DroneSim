# Simulador (prototipo)

Primer prototipo del simulador de operador de drones. La física, los modos de vuelo, los ejercicios y la estación del
instructor están en Python; la imagen la pone Unreal Engine, que recibe la posición del dron por UDP.

> **Estado:** este prototipo nació dentro de otro proyecto y todavía depende de él para dos cosas: los datos del
> aeropuerto donde se vuela (módulos `sim.geo` y `sim.world`, que `vuelo_dron_udp.py` importa) y el proyecto de Unreal
> que dibuja el escenario. **Tal como está aquí no corre solo.** El siguiente paso es convertirlo en un proyecto de
> Unreal propio dentro de este repositorio.

## Archivos

| Archivo | Qué hace |
|---|---|
| `modelo.py` | Cuadricóptero de seis grados de libertad (cuatro rotores, retardo de motor, resistencia, viento con ráfagas, batería) y su piloto en cascada: posición → velocidad → inclinación → control geométrico de actitud → mezcla de motores. No depende de nada más que de NumPy. |
| `ejercicios.py` | Ocho ejercicios con criterio medible y nota: estacionario, circuito en cuadrado, vuelo de frente al operador, aterrizaje de precisión, encuadre con la cámara, estacionario sin GPS con viento, batería baja en misión y pérdida de GPS. Cada uno trae una demostración que vuela el piloto automático. |
| `instructor.py` | Estación del instructor: una página web local (`http://127.0.0.1:8770`) para elegir ejercicio, provocar fallas, cambiar viento, hora y nubes, congelar el vuelo, ver el mapa con la trayectoria y el registro de notas del alumno. Solo escucha en el propio equipo. |
| `vuelo_dron_udp.py` | El programa principal: modos (armado, despegue, manual con GPS o sin él, misión, regreso, aterrizaje), emergencias (batería baja, pérdida de señal, pérdida de GPS, motor degradado, viento fuerte, accidente), registro por alumno y envío a Unreal. |
| `operador_prueba.py` | Operador de prueba: manda palancas y órdenes programadas por UDP, para probar sin teclado. |

## Mandos

Teclado en la vista de Unreal: `T` despegar, `W/S` subir y bajar, `A/D` girar, flechas avanzar y a los lados,
`R/F` cámara, `H` volver a casa, `L` aterrizar, `M` misión automática, `G` modo GPS / sin GPS, `C` cambiar de vista
(cámara del dron, operador en tierra, exterior). También acepta un control de consola o una emisora USB (esto último
está programado pero sin probar con una emisora real).

## Probar sin Unreal

Con la dependencia de aeropuertos disponible, cada ejercicio se puede volar en segundos con el piloto de demostración:

```bash
DRON_EJERCICIO=cuadrado DRON_DEMO=1 python vuelo_dron_udp.py 260 SVFM manual rapido
```

Imprime una línea `RESULTADO` con la nota y los criterios.

## Protocolo con Unreal

- El simulador envía 30 veces por segundo un JSON por UDP a `127.0.0.1:49020` con la posición (latitud, longitud,
  altitud), la actitud, las rpm de cada motor y un objeto `dron` con batería, distancia a casa, modo, avisos, el
  ejercicio en curso y sus marcas.
- Unreal envía las palancas a `127.0.0.1:49022`: `{"gases","guinada","cabeceo","alabeo","camara"}` de -1 a 1 y una
  `orden` (`despegar`, `aterrizar`, `casa`, `mision`, `modo`).

La parte de Unreal de este prototipo está en [`../unreal`](../unreal).
