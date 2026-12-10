"""Ejercicios del simulador de drones: cada uno prepara la escena, mide lo que hace el alumno y pone una nota.

Los puntos se dan en el marco de la casa: (adelante, derecha, altura) en metros, con "adelante" hacia donde mira el dron
al empezar. Cada ejercicio tiene un criterio medible para aprobar (nota >= 70 y sin accidente) y una demostración
(demo) que el piloto automático vuela para enseñar cómo se hace.
"""
import math

import numpy as np


def _dif(a, b):
    """Diferencia de ángulos a - b en (-180, 180]."""
    return (a - b + 540.0) % 360.0 - 180.0


class Ejercicio:
    clave = ""
    nombre = ""
    objetivo = ""
    bloque = ""
    limite_s = 120.0
    viento_kt = 4.0

    def __init__(self):
        self.linea = ""              # lo que debe hacer ahora (se ve en pantalla)
        self.resultado = None
        self.fase = 0
        self.t_fase = 0.0

    # --- lo que cada ejercicio define ---
    def preparar(self, sim):
        sim.colocar_en_tierra()

    def marcas(self, sim):
        return []

    def paso(self, sim, dt):
        pass

    def demo(self, sim):
        return {}

    # --- utilidades ---
    def avanzar(self, sim):
        self.fase += 1
        self.t_fase = sim.t_ej

    def terminar(self, nota, criterios, motivo=""):
        nota = int(round(max(0.0, min(100.0, nota))))
        ok = nota >= 70 and all(c[2] for c in criterios)
        self.resultado = {"nota": nota, "aprobado": bool(ok), "criterios": criterios, "motivo": motivo}
        self.linea = ("APROBADO" if ok else "NO APROBADO") + f"   NOTA {nota}"

    def fallar(self, motivo):
        self.resultado = {"nota": 0, "aprobado": False, "criterios": [], "motivo": motivo}
        self.linea = "NO APROBADO   " + motivo.upper()


class Estacionario(Ejercicio):
    clave, bloque = "estacionario", "Mando básico"
    nombre = "Despegue y estacionario"
    objetivo = "Despegar, subir a la esfera (10 m) y mantenerse dentro 20 s. Luego aterrizar en la marca."
    limite_s = 150.0

    def preparar(self, sim):
        sim.colocar_en_tierra()
        self.dentro = 0.0
        self.err = []
        self.punto = sim.local(0.0, 0.0, 10.0)

    def marcas(self, sim):
        return [(self.punto, 2.0, "esfera"), (sim.local(0, 0, 0), 1.0, "suelo")]

    def paso(self, sim, dt):
        d = sim.dron
        e = d.pos - self.punto
        eh, ev = float(np.hypot(e[0], e[1])), abs(float(e[2]))
        if self.fase == 0:
            self.linea = "T: DESPEGAR Y SUBIR A LA ESFERA"
            if not d.en_tierra and eh < 2.0 and ev < 1.5:
                self.avanzar(sim)
        elif self.fase == 1:
            if eh < 2.0 and ev < 1.5:
                self.dentro += dt
                self.err.append(float(np.linalg.norm(e)))
            else:
                self.dentro = max(0.0, self.dentro - 2.0 * dt)
            self.linea = f"MANTENERSE EN LA ESFERA   {self.dentro:4.1f} / 20 s"
            if self.dentro >= 20.0:
                self.avanzar(sim)
        else:
            self.linea = "ATERRIZAR EN LA MARCA (L)"
            if d.en_tierra and sim.modo == "EN TIERRA":
                dist = float(np.hypot(*(d.pos[:2] - sim.casa[:2])))
                medio = float(np.mean(self.err)) if self.err else 9.0
                self.terminar(100.0 - 18.0 * medio - 20.0 * max(0.0, dist - 0.5) - 0.3 * max(0.0, sim.t_ej - 90.0), [
                    ["Error medio en el estacionario", f"{medio:.2f} m", medio < 1.5],
                    ["Distancia a la marca al aterrizar", f"{dist:.2f} m", dist < 1.5],
                    ["Tiempo", f"{sim.t_ej:.0f} s", True]])

    def demo(self, sim):
        if self.fase == 0 and sim.dron.en_tierra:
            return {"orden": "despegar"}
        if self.fase < 2:
            return {"destino": self.punto, "v": 3.0}
        return {"orden": "aterrizar"} if sim.modo != "ATERRIZAJE" else {}


class Cuadrado(Ejercicio):
    clave, bloque = "cuadrado", "Mando básico"
    nombre = "Circuito en cuadrado"
    objetivo = "Pasar por las cuatro esferas en orden, a 12 m, con la nariz hacia donde se avanza."
    limite_s = 150.0

    def preparar(self, sim):
        sim.colocar_en_tierra()
        self.pts = [sim.local(a, b, 12.0) for a, b in ((12, -15), (42, -15), (42, 15), (12, 15), (12, -15))]
        self.desv = []
        self.t_ini = None

    def marcas(self, sim):
        return [(p, 3.0, "esfera" if i == self.fase else "esfera_gris") for i, p in enumerate(self.pts[:4])]

    def paso(self, sim, dt):
        d = sim.dron
        if self.fase >= len(self.pts):
            return
        p = self.pts[self.fase]
        self.linea = f"ESFERA {min(self.fase + 1, 4)} DE 4" if self.fase < 4 else "CERRAR EL CUADRADO EN LA PRIMERA"
        if self.fase > 0:
            a = self.pts[self.fase - 1]
            ab = p - a
            u = float(np.clip((d.pos - a) @ ab / (ab @ ab), 0.0, 1.0))
            self.desv.append(float(np.linalg.norm(d.pos - (a + u * ab))))
        if float(np.linalg.norm(d.pos - p)) < 3.0:
            if self.fase == 0:
                self.t_ini = sim.t_ej
            self.avanzar(sim)
            if self.fase == len(self.pts):
                medio = float(np.mean(self.desv)) if self.desv else 0.0
                t = sim.t_ej - self.t_ini
                self.terminar(100.0 - 12.0 * medio - 0.6 * max(0.0, t - 45.0), [
                    ["Desviación media de la línea", f"{medio:.2f} m", medio < 3.0],
                    ["Tiempo del circuito", f"{t:.0f} s", t < 110.0]])

    def demo(self, sim):
        if sim.dron.en_tierra:
            return {"orden": "despegar"}
        if self.fase < len(self.pts):
            return {"destino": self.pts[self.fase], "v": 6.0, "nariz": True}
        return {}


class DeFrente(Ejercicio):
    clave, bloque = "de_frente", "Mando básico"
    nombre = "Vuelo de frente al operador"
    objetivo = "Con la nariz apuntando al operador (los mandos se invierten), ir a las tres esferas."
    limite_s = 150.0

    def preparar(self, sim):
        sim.colocar_en_aire(8.0, 0.0, 6.0)
        self.pts = [sim.local(25, 0, 6), sim.local(25, -14, 6), sim.local(25, 14, 6), sim.local(25, 0, 6)]
        self.bien = self.total = 0.0

    def marcas(self, sim):
        return [(p, 2.5, "esfera" if i == self.fase else "esfera_gris") for i, p in enumerate(self.pts[:3])]

    def hacia_casa(self, sim):
        v = sim.casa[:2] - sim.dron.pos[:2]
        return math.degrees(math.atan2(v[1], v[0])) % 360.0

    def paso(self, sim, dt):
        d = sim.dron
        if self.fase >= len(self.pts):
            return
        err = abs(_dif(d.angulos()[0], self.hacia_casa(sim)))
        if self.fase > 0:
            self.total += dt
            self.bien += dt if err < 25.0 else 0.0
        self.linea = (f"ESFERA {min(self.fase + 1, 3)} DE 3" if self.fase < 3 else "VOLVER AL CENTRO") + \
            ("   NARIZ HACIA USTED: BIEN" if err < 25.0 else "   GIRE LA NARIZ HACIA USTED")
        if float(np.linalg.norm(d.pos - self.pts[self.fase])) < 2.5 and (self.fase > 0 or err < 25.0):
            self.avanzar(sim)
            if self.fase == len(self.pts):
                frac = self.bien / max(self.total, 1e-3)
                self.terminar(100.0 * frac - 0.4 * max(0.0, sim.t_ej - 70.0), [
                    ["Tiempo con la nariz hacia el operador", f"{100 * frac:.0f} %", frac > 0.8],
                    ["Tiempo", f"{sim.t_ej:.0f} s", True]])

    def demo(self, sim):
        if self.fase < len(self.pts):
            return {"destino": self.pts[self.fase], "v": 3.0, "rumbo": self.hacia_casa(sim)}
        return {}


class AterrizajePreciso(Ejercicio):
    clave, bloque = "aterrizaje", "Mando básico"
    nombre = "Aterrizaje de precisión"
    objetivo = "Llevar el dron sobre la marca y posarlo a menos de 50 cm del centro."
    limite_s = 120.0
    viento_kt = 7.0

    def preparar(self, sim):
        sim.colocar_en_aire(40.0, 22.0, 18.0)

    def marcas(self, sim):
        return [(sim.local(0, 0, 0), 0.5, "suelo"), (sim.local(0, 0, 0), 1.5, "suelo_gris")]

    def paso(self, sim, dt):
        d = sim.dron
        dist = float(np.hypot(*(d.pos[:2] - sim.casa[:2])))
        self.linea = f"POSARSE EN LA MARCA   A {dist:4.1f} m"
        if d.en_tierra and sim.modo == "EN TIERRA":
            self.terminar(100.0 - 45.0 * max(0.0, dist - 0.5) - 12.0 * max(0.0, d.golpe - 1.2) - 0.3 * max(0.0, sim.t_ej - 60.0), [
                ["Distancia al centro", f"{dist:.2f} m", dist < 1.0],
                ["Velocidad al tocar", f"{d.golpe:.1f} m/s", d.golpe < 2.0],
                ["Tiempo", f"{sim.t_ej:.0f} s", True]])

    def demo(self, sim):
        d = sim.dron
        sobre = sim.local(0, 0, max(3.0, -d.pos[2]))
        if float(np.hypot(*(d.pos[:2] - sim.casa[:2]))) > 0.25:
            return {"destino": sobre, "v": 6.0}
        return {"orden": "aterrizar"} if sim.modo != "ATERRIZAJE" else {}


class Encuadre(Ejercicio):
    clave, bloque = "encuadre", "Vuelo por cámara"
    nombre = "Encuadrar un objetivo"
    objetivo = "Volando por la cámara, acercarse a 40-90 m del objetivo y tenerlo en la retícula 8 s."
    limite_s = 150.0

    def preparar(self, sim):
        sim.colocar_en_aire(0.0, 0.0, 30.0)
        self.obj = sim.local(170.0, 70.0, 1.0)
        self.t_ok = 0.0

    def marcas(self, sim):
        return [(self.obj, 4.0, "objetivo")]

    def error(self, sim):
        d = sim.dron
        v = self.obj - d.pos
        dist = float(np.linalg.norm(v))
        rumbo = math.radians(d.angulos()[0])
        g = math.radians(sim.gimbal)
        mira = np.array([math.cos(rumbo) * math.cos(g), math.sin(rumbo) * math.cos(g), -math.sin(g)])
        return math.degrees(math.acos(max(-1.0, min(1.0, float(v @ mira) / max(dist, 1e-3))))), dist

    def paso(self, sim, dt):
        err, dist = self.error(sim)
        cerca = 40.0 <= dist <= 90.0
        if cerca and err < 4.0:
            self.t_ok += dt
        else:
            self.t_ok = 0.0
        if not cerca:
            self.linea = f"OBJETIVO A {dist:3.0f} m: " + ("ACERCARSE" if dist > 90.0 else "ALEJARSE")
        else:
            self.linea = f"CENTRAR EL OBJETIVO   {self.t_ok:3.1f} / 8 s   ERROR {err:3.1f}°"
        if self.t_ok >= 8.0:
            self.terminar(100.0 - 0.7 * max(0.0, sim.t_ej - 55.0), [["Tiempo hasta encuadrar", f"{sim.t_ej:.0f} s", sim.t_ej < 120.0]])

    def demo(self, sim):
        d = sim.dron
        v = self.obj - d.pos
        rumbo = math.degrees(math.atan2(v[1], v[0])) % 360.0
        dist_h = float(np.hypot(v[0], v[1]))
        destino = d.pos.copy() if dist_h < 70.0 else np.array([self.obj[0], self.obj[1], d.pos[2]])
        return {"destino": destino, "v": 9.0, "rumbo": rumbo, "camara": -math.degrees(math.atan2(v[2], dist_h))}


class SinGps(Ejercicio):
    clave, bloque = "sin_gps", "Emergencias"
    nombre = "Estacionario sin GPS con viento"
    objetivo = "Sin GPS el dron deriva con el viento: mantenerlo 30 s dentro del círculo de 6 m."
    limite_s = 120.0
    viento_kt = 9.0

    def preparar(self, sim):
        sim.colocar_en_aire(0.0, 0.0, 10.0)
        sim.fallas["sin_gps"] = True
        self.punto = sim.local(0.0, 0.0, 10.0)
        self.dentro = 0.0
        self.err = []

    def marcas(self, sim):
        return [(sim.local(0, 0, 0), 6.0, "suelo"), (self.punto, 1.0, "esfera")]

    def paso(self, sim, dt):
        d = sim.dron
        eh = float(np.hypot(*(d.pos[:2] - self.punto[:2])))
        if eh < 6.0:
            self.dentro += dt
            self.err.append(eh)
        self.linea = f"MANTENERSE SOBRE EL CIRCULO   {self.dentro:4.1f} / 30 s   A {eh:4.1f} m"
        if eh > 40.0:
            self.fallar("el dron se fue con el viento")
        elif self.dentro >= 30.0:
            medio = float(np.mean(self.err))
            self.terminar(100.0 - 9.0 * medio - 0.5 * max(0.0, sim.t_ej - 40.0), [
                ["Distancia media al centro", f"{medio:.2f} m", medio < 4.0],
                ["Tiempo para sumar 30 s dentro", f"{sim.t_ej:.0f} s", True]])

    def demo(self, sim):
        return {"destino": self.punto, "v": 3.0}


class BateriaBaja(Ejercicio):
    clave, bloque = "bateria", "Emergencias"
    nombre = "Batería baja en misión"
    objetivo = "Lanzar la misión (M). Cuando avise batería baja, ordenar el regreso (H) antes de 8 s y aterrizar."
    limite_s = 240.0

    def preparar(self, sim):
        sim.colocar_en_tierra()
        self.t_aviso = None
        self.t_reaccion = None

    def paso(self, sim, dt):
        d = sim.dron
        if self.fase == 0:
            self.linea = "M: LANZAR LA MISION"
            if sim.modo == "MISION" and sim.wp >= 1:
                # la batería cae de golpe (celda dañada) y gasta el triple
                d.energia = d.BATERIA_WH * 0.24
                d.gasto = 3.0
                self.t_aviso = sim.t_ej
                self.avanzar(sim)
        elif self.fase == 1:
            self.linea = "BATERIA BAJA: QUE HACE?"
            if sim.regreso_automatico:
                self.t_reaccion = None
                self.avanzar(sim)
            elif sim.modo in ("REGRESO", "ATERRIZAJE"):
                self.t_reaccion = sim.t_ej - self.t_aviso
                self.avanzar(sim)
        else:
            self.linea = "VOLVER Y ATERRIZAR EN CASA"
            if d.en_tierra and sim.modo == "EN TIERRA":
                dist = float(np.hypot(*(d.pos[:2] - sim.casa[:2])))
                reac = self.t_reaccion
                nota = 55.0 if reac is None else 100.0 - 7.0 * max(0.0, reac - 4.0)
                self.terminar(nota - 3.0 * max(0.0, dist - 3.0), [
                    ["Reacción al aviso", "no reaccionó: regresó solo" if reac is None else f"{reac:.1f} s", reac is not None and reac < 8.0],
                    ["Batería al aterrizar", f"{d.bateria():.0f} %", d.bateria() > 5.0],
                    ["Distancia a casa", f"{dist:.1f} m", dist < 10.0]])

    def demo(self, sim):
        if self.fase == 0 and sim.dron.en_tierra and sim.modo != "DESPEGUE":
            return {"orden": "mision"}
        if self.fase == 1 and sim.t_ej - self.t_aviso > 2.5:
            return {"orden": "casa"}
        return {"dejar": True}


class PerdidaGps(Ejercicio):
    clave, bloque = "perdida_gps", "Emergencias"
    nombre = "Pérdida de GPS en vuelo"
    objetivo = "A los 8 s falla el GPS. Traer el dron a mano y posarlo a menos de 5 m de casa."
    limite_s = 180.0
    viento_kt = 6.0

    def preparar(self, sim):
        sim.colocar_en_aire(60.0, 10.0, 18.0)

    def marcas(self, sim):
        return [(sim.local(0, 0, 0), 5.0, "suelo")]

    def paso(self, sim, dt):
        d = sim.dron
        dist = float(np.hypot(*(d.pos[:2] - sim.casa[:2])))
        if self.fase == 0:
            self.linea = "VUELO NORMAL"
            if sim.t_ej > 8.0:
                sim.fallas["sin_gps"] = True
                self.avanzar(sim)
        else:
            self.linea = f"SIN GPS: TRAERLO A MANO Y POSARLO   CASA A {dist:4.0f} m"
            if dist > 250.0:
                self.fallar("el dron se alejó sin control")
            elif d.en_tierra and sim.modo == "EN TIERRA":
                self.terminar(100.0 - 7.0 * max(0.0, dist - 2.0) - 12.0 * max(0.0, d.golpe - 1.2) - 0.25 * max(0.0, sim.t_ej - 80.0), [
                    ["Distancia a casa al posarse", f"{dist:.1f} m", dist < 5.0],
                    ["Velocidad al tocar", f"{d.golpe:.1f} m/s", d.golpe < 2.0]])

    def demo(self, sim):
        d = sim.dron
        if float(np.hypot(*(d.pos[:2] - sim.casa[:2]))) > 0.8 or -d.pos[2] > 3.5:
            return {"destino": sim.local(0, 0, 3.0), "v": 5.0}
        return {"orden": "aterrizar"} if sim.modo != "ATERRIZAJE" else {}


CATALOGO = [Estacionario, Cuadrado, DeFrente, AterrizajePreciso, Encuadre, SinGps, BateriaBaja, PerdidaGps]


def crear(clave):
    for c in CATALOGO:
        if c.clave == clave:
            return c()
    return None
