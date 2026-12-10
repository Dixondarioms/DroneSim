# Unreal (referencia del prototipo)

Código de Unreal Engine 5 del primer prototipo. **No es un proyecto de Unreal completo:** es la parte propia del dron,
guardada como referencia para armar el proyecto independiente.

- `Dron/AeroDronActor.h/.cpp`: el cuadricóptero hecho con formas básicas del motor (cuerpo, brazos, motores, hélices
  que giran con las rpm, cámara estabilizada), la plataforma de casa y el objetivo de los ejercicios de cámara.
- `integracion_aeroescuela.patch`: los cambios que conectan el dron con el proyecto donde nació (lectura del objeto
  `dron` del UDP, las tres vistas, el envío de palancas, y los datos en pantalla con avisos y marcas de ejercicios).
  Es un parche sobre archivos que no están en este repositorio: sirve para leer cómo se hizo, no para aplicarlo.
