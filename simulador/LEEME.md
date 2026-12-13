# Modelo de vuelo e instrucción

La física, los modos de vuelo, los ejercicios y la estación del instructor están en Python (solo necesitan NumPy).
Unreal arranca `dronesim.py` al abrir el simulador y lo cierra al salir.

| Archivo | Qué hace |
|---|---|
| `modelo.py` | Cuadricóptero de seis grados de libertad (cuatro rotores, retardo de motor, resistencia, viento con ráfagas, batería) y su piloto en cascada: posición → velocidad → inclinación → control geométrico de actitud → mezcla de motores. |
| `ala_fija.py` | Drones de ala fija: avión de masa puntual con actitud (factor de carga limitado por el ala, así que la pérdida sale sola; empuje de hélice o de reacción; resistencia parásita e inducida; rodaje, despegue y toma). Cuatro perfiles (táctico, MALE/HALE, a reacción, merodeador) que se escalan con la envergadura del modelo elegido. Su piloto: mando asistido de alabeo, senda y velocidad con protección de pérdida, despegue, circuito de misión, regreso con espera en círculo y aterrizaje automático en la pista. |
| `ejercicios.py` | Ocho ejercicios con criterio medible y nota: estacionario, circuito en cuadrado, vuelo de frente al operador, aterrizaje de precisión, encuadre con la cámara, estacionario sin GPS con viento, batería baja en misión y pérdida de GPS. Cada uno trae una demostración que vuela el piloto automático. |
| `instructor.py` | Estación del instructor: página web local (`http://127.0.0.1:8770`) para elegir ejercicio, provocar fallas, cambiar viento, hora y nubes, congelar el vuelo, ver el mapa con la trayectoria y el registro de notas del alumno. Solo escucha en el propio equipo. |
| `consola_instructor.py` | La estación del instructor en su propia ventana (pywebview), sin navegador. La abre sola la vista de Godot. |
| `dronesim.py` | El programa principal: modos (armado, despegue, manual con GPS o sin él, misión, regreso, aterrizaje), emergencias (batería baja, pérdida de señal, pérdida de GPS, motor degradado, viento fuerte, accidente), registro por alumno y enlace con Unreal. |

## Probar sin Unreal

Cada ejercicio se puede volar en segundos con el piloto de demostración:

```bash
DRON_EJERCICIO=cuadrado DRON_DEMO=1 python simulador/dronesim.py 260 rapido
```

Imprime una línea `RESULTADO` con la nota y los criterios. Claves: `estacionario`, `cuadrado`, `de_frente`,
`aterrizaje`, `encuadre`, `sin_gps`, `bateria`, `perdida_gps`.

## Enlace con Unreal (UDP, solo en el propio equipo)

- A Unreal, 30 veces por segundo, puerto 49030: un JSON con `pos` (metros: adelante, derecha, altura; la casa en el
  origen), `rumbo`, `cabeceo`, `alabeo`, `rpm` de cada motor, batería, modo, avisos, el ejercicio en curso y sus marcas.
- De Unreal, puerto 49032: las palancas `gases`, `guinada`, `cabeceo`, `alabeo`, `camara` (de -1 a 1), una `orden`
  (`despegar`, `aterrizar`, `casa`, `mision`, `modo`, `reiniciar`) y el dron elegido.
