@echo off
rem DroneSim: abre el simulador (el modelo de vuelo arranca solo) y la pagina del instructor.
rem Menu: flechas arriba/abajo eligen dron, izquierda/derecha cambian de categoria, Enter vuela,
rem       Tab cambia de escenario (Base Sucre / campo de entrenamiento).
rem Vuelo: T despegar, W/S subir y bajar, A/D girar, flechas avanzar y a los lados, R/F camara,
rem        H volver a casa, L aterrizar, M mision automatica, G modo GPS / sin GPS (ATTI),
rem        C cambiar de vista (camara del dron, operador en tierra, exterior), Esc elegir otro dron.
rem Instructor: http://127.0.0.1:8770
cd /d "%~dp0"
start "" "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0DroneSim.uproject" -game
timeout /t 25 /nobreak >nul
start "" http://127.0.0.1:8770
