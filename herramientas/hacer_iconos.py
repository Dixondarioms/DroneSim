"""Iconos del simulador y de la estación del instructor a partir de las imágenes de godot/iconos/*_original.jpg.

    python herramientas/hacer_iconos.py

Recorta el cuadrado redondeado de cada imagen, deja transparentes las esquinas y escribe en godot/iconos/:
simulador.png / simulador.ico (ventana de Godot y acceso directo) e instructor.png / instructor.ico (su ventana).
"""
from pathlib import Path

from PIL import Image, ImageDraw

CARPETA = Path(__file__).resolve().parent.parent / "godot" / "iconos"
TAMANOS = [(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)]
# (archivo, recorte del cuadrado redondeado en la imagen original, radio de sus esquinas en la imagen recortada)
ICONOS = [
    ("simulador", (0, 0, 1024, 1024), 190),
    ("instructor", (137, 136, 886, 885), 118),
]


def main():
    for nombre, caja, radio in ICONOS:
        img = Image.open(CARPETA / f"{nombre}_original.jpg").convert("RGBA").crop(caja)
        # (con 4x de resolucion la mascara sale suave)
        k = 4
        mascara = Image.new("L", (img.width * k, img.height * k), 0)
        ImageDraw.Draw(mascara).rounded_rectangle((2 * k, 2 * k, img.width * k - 2 * k, img.height * k - 2 * k),
                                                  radius=radio * k, fill=255)
        img.putalpha(mascara.resize(img.size, Image.LANCZOS))
        img = img.resize((512, 512), Image.LANCZOS)
        img.save(CARPETA / f"{nombre}.png")
        img.save(CARPETA / f"{nombre}.ico", sizes=TAMANOS)
        print("listo", nombre)


main()
