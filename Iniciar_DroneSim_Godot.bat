@echo off
rem DroneSim con Godot (sin Unreal): abre el simulador (el modelo de vuelo y la estacion
rem del instructor, en su propia ventana, arrancan solos).
rem Menu: flechas arriba/abajo eligen dron, izquierda/derecha cambian de categoria, Enter vuela,
rem       Tab cambia de escenario (campo de entrenamiento / La Carlota, si esta preparada).
rem Vuelo: T despegar, W/S subir y bajar, A/D girar, flechas avanzar y a los lados, R/F camara,
rem        H volver a casa, L aterrizar, M mision automatica, G modo GPS / sin GPS (ATTI),
rem        C cambiar de vista (camara del dron, operador en tierra, exterior), Esc elegir otro dron.
rem        I muestra la estacion del instructor, F11 pantalla completa.
rem Con dos monitores, la estacion del instructor va maximizada en el segundo; con uno, empieza minimizada.
rem Si Godot esta en otro sitio: set GODOT=ruta\Godot_v4.8-stable_win64.exe antes de lanzar este archivo.
cd /d "%~dp0"
if not defined GODOT set "GODOT=%LOCALAPPDATA%\Microsoft\WinGet\Packages\GodotEngine.GodotEngine_Microsoft.Winget.Source_8wekyb3d8bbwe\Godot_v4.8-stable_win64.exe"
if not exist "%GODOT%" (
  echo No se encontro Godot 4.8 en "%GODOT%".
  echo Instalalo con:  winget install GodotEngine.GodotEngine
  pause
  exit /b 1
)
rem (el simulador abre solo la estacion del instructor en su propia ventana: simulador\consola_instructor.py)
start "" "%GODOT%" --path "%~dp0godot"
