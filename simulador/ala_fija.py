"""Modelo de vuelo de los drones de ala fija: tácticos pequeños, MALE/HALE, a reacción y municiones merodeadoras.

El avión es una masa puntual con actitud: velocidad respecto al aire, ángulo de trayectoria, rumbo y alabeo. La
sustentación se pide como factor de carga y la limita el coeficiente máximo del ala, así que la pérdida sale sola (por
debajo de la velocidad de pérdida no hay sustentación para sostenerse y el morro cae). Empuje de hélice (cae con la
velocidad) o de reacción, resistencia parásita e inducida, rodaje por la pista, despegue, toma y frenado.

Cada tipo (PERFILES) se describe con pocas cifras por unidad de ala (carga alar, alargamiento, empuje/peso...): el peso
y la superficie salen de la envergadura del modelo elegido, así un Raven y un Reaper vuelan cada uno a su escala.

VueloAla es el piloto: el operador manda como en una estación de tierra (alabeo, senda y velocidad, con protección de
pérdida) y hay despegue, misión, regreso con espera en círculo y aterrizaje automático.

Ejes: x norte, y este, z abajo (como el cuadricóptero); el rumbo 0 mira al norte.
"""
import math

import numpy as np

from modelo import G

RHO = 1.10          # kg/m3 (aire templado a unos 450 m)

PERFILES = {
    # carga: kg por m2 de ala con la envergadura b_ref (m); ar: alargamiento; tw: empuje estático / peso; alabeo y subida en grados; giro: grados/s
    # de alabeo; crucero y tope: en veces la velocidad de pérdida; altos en m sobre la casa; senda: grados de la final
    "ala": dict(b_ref=3.0, nombre="ala fija táctica", carga=18.0, ar=9.0, cl_max=1.30, cd0=0.035, tw=0.45, reaccion=False, alabeo=45.0,
                giro=70.0, n_max=3.5, subida=12.0, lanzamiento="catapulta", crucero=1.6, tope=2.5, alto_salida=60.0,
                alto_crucero=150.0, senda=6.0, autonomia_h=1.5),
    "male": dict(b_ref=16.0, nombre="MALE / HALE", carga=70.0, ar=18.0, cl_max=1.50, cd0=0.028, tw=0.28, reaccion=False, alabeo=30.0,
                 giro=20.0, n_max=2.5, subida=7.0, lanzamiento="pista", crucero=1.55, tope=2.3, alto_salida=120.0,
                 alto_crucero=400.0, senda=3.5, autonomia_h=4.0),
    "reaccion": dict(b_ref=12.0, nombre="a reacción", carga=280.0, ar=4.0, cl_max=1.30, cd0=0.020, tw=0.60, reaccion=True, alabeo=60.0,
                     giro=90.0, n_max=6.0, subida=18.0, lanzamiento="pista", crucero=2.0, tope=3.6, alto_salida=250.0,
                     alto_crucero=800.0, senda=3.0, autonomia_h=1.0),
    "merodeador": dict(b_ref=2.5, nombre="munición merodeadora", carga=55.0, ar=2.5, cl_max=1.10, cd0=0.030, tw=0.40, reaccion=False,
                       alabeo=50.0, giro=80.0, n_max=4.0, subida=10.0, lanzamiento="catapulta", crucero=1.6, tope=2.5,
                       alto_salida=100.0, alto_crucero=300.0, senda=5.0, autonomia_h=2.0),
}


ALTO_MANO = 1.8          # m: a esta altura lo sostiene quien lo lanza a mano
LANZAMIENTOS = ("pista", "carro", "catapulta", "cohete", "mano")


def envolver(a):
    """Ángulo en radianes llevado a -pi..pi."""
    return (a + math.pi) % (2.0 * math.pi) - math.pi


class AlaFija:
    """El avión. Estado: pos (m), V (m/s respecto al aire), gamma (senda), chi (rumbo) y phi (alabeo), en radianes."""

    def __init__(self, tipo, envergadura, lanzamiento=""):
        p = PERFILES[tipo]
        # cómo sale: "pista" (con su tren), "carro" (rueda sobre un carro que se queda en la pista), "catapulta",
        # "cohete" (rampa con cohete de arranque) o "mano"; sin tren (todo menos pista), aterriza de panza
        self.lanzamiento = lanzamiento if lanzamiento in LANZAMIENTOS else p["lanzamiento"]
        self.en_rampa = False
        self.alto_carro = 0.0                # m del suelo a la panza mientras va sobre su carro de despegue
        self.p = p
        self.tipo = tipo
        self.b = max(0.4, float(envergadura))
        self.S = self.b * self.b / p["ar"]
        # la carga alar crece con el tamaño (un avión el doble de grande pesa bastante más del cuádruple)
        self.MASA = p["carga"] * max(0.4, min(1.6, (self.b / p["b_ref"]) ** 0.8)) * self.S
        self.k = 1.0 / (math.pi * 0.8 * p["ar"])                 # resistencia inducida
        self.EMPUJE = p["tw"] * self.MASA * G
        self.vs = math.sqrt(2.0 * self.MASA * G / (RHO * self.S * p["cl_max"]))
        self.v_crucero = p["crucero"] * self.vs
        self.v_tope = p["tope"] * self.vs
        self.BATERIA_WH = 100.0                                  # (combustible o batería, en tanto por ciento)
        self.limite = np.ones(4)                                 # limite[0] < 1: motor con potencia reducida
        self.gasto = 1.0
        self.suelo = 0.0
        self.reiniciar(np.zeros(3), 0.0)

    def reiniciar(self, pos, rumbo_deg=0.0, en_tierra=True, bateria=97.0):
        self.pos = np.array(pos, float)
        self.chi = math.radians(rumbo_deg)
        self.gamma = 0.0
        self.phi = 0.0
        self.V = 0.0 if en_tierra else self.v_crucero
        self.n = 1.0
        self.gas = 0.0 if en_tierra else 0.5
        self.en_tierra = bool(en_tierra)
        self.vel = np.zeros(3)
        self.energia = self.BATERIA_WH * bateria / 100.0
        self.perdida = False
        self.en_rampa = False
        self.sobre_carro = self.lanzamiento == "carro" and bool(en_tierra)
        self.en_mano = False                 # sostenido en alto por quien lo va a lanzar
        self.accidente = False
        self.golpe = 0.0
        self.toques = 0
        self.cl = 0.3
        self._velocidad()

    def lanzar(self):
        """Lanzado a mano: sale ya volando, justo por encima de la pérdida."""
        self.en_tierra = False
        self.en_mano = False
        self.V = 1.15 * self.vs
        self.gamma = math.radians(10.0)
        self.pos[2] = -self.suelo - ALTO_MANO
        self.gas = 1.0

    def _velocidad(self, viento=None):
        cg = math.cos(self.gamma)
        self.vel = np.array([self.V * cg * math.cos(self.chi), self.V * cg * math.sin(self.chi), -self.V * math.sin(self.gamma)])
        if viento is not None and not self.en_tierra:
            self.vel[0] += viento[0]
            self.vel[1] += viento[1]

    def empuje(self):
        if self.energia <= 0.0:
            return 0.0
        t = self.EMPUJE * self.gas * float(self.limite[0])
        if not self.p["reaccion"]:
            # la hélice pierde empuje con la velocidad (se queda en un 12 % a 1,35 veces la velocidad tope)
            t *= max(0.12, 1.0 - self.V / (1.35 * self.v_tope))
        return t

    def paso(self, dt, n_cmd, phi_cmd, gas, viento, freno=False):
        p = self.p
        self.gas += (max(0.0, min(1.0, gas)) - self.gas) * min(1.0, dt / (1.2 if p["reaccion"] else 0.5))
        peso = self.MASA * G
        q = 0.5 * RHO * self.V * self.V
        t = self.empuje()
        if self.en_tierra:
            sust = min(peso, q * self.S * 0.4)
            roce = (0.50 if freno else 0.03 if self.lanzamiento == "pista" or self.sobre_carro else 0.45) * (peso - sust)
            a = (t - q * self.S * (p["cd0"] + 0.02)) / self.MASA
            self.V += a * dt
            # (el roce frena, pero no hace andar hacia atrás)
            self.V = max(0.0, self.V - roce / self.MASA * dt)
            self.gamma = self.phi = 0.0
            self.n = 1.0
            self.cl = 0.3
            self.perdida = False
            if n_cmd > 1.02 and self.V >= 1.1 * self.vs:
                self.en_tierra = False
                self.sobre_carro = False          # (el carro se queda en la pista)
                self.gamma = math.radians(1.0)
            self._velocidad()
            self.pos += self.vel * dt
            if self.en_tierra:
                self.pos[2] = -self.suelo - (self.alto_carro if self.sobre_carro else ALTO_MANO if self.en_mano else 0.0)
        else:
            v = max(self.V, 1.0)
            n_aero = q * self.S * p["cl_max"] / peso
            self.n = max(-1.0, min(n_cmd, p["n_max"], n_aero))
            self.perdida = n_aero < max(1.0, min(n_cmd, p["n_max"])) - 0.03 and n_aero < 1.25
            self.cl = self.n * peso / max(q * self.S, 1e-3)
            resistencia = q * self.S * (p["cd0"] + self.k * self.cl * self.cl)
            giro = math.radians(p["giro"])
            self.phi += max(-giro, min(giro, (phi_cmd - self.phi) / 0.35)) * dt
            self.V = max(1.0, self.V + ((t - resistencia) / self.MASA - G * math.sin(self.gamma)) * dt)
            self.gamma += G / v * (self.n * math.cos(self.phi) - math.cos(self.gamma)) * dt
            self.gamma = max(-1.45, min(1.45, self.gamma))
            self.chi = envolver(self.chi + G * self.n * math.sin(self.phi) / (v * max(math.cos(self.gamma), 0.2)) * dt)
            self._velocidad(viento)
            self.pos += self.vel * dt
            hundido = float(self.pos[2] + self.suelo)
            if hundido >= 0.0:
                # toca: una toma (suave, con las alas niveladas y sobre el suelo que venía viendo) o un accidente
                self.golpe = float(self.vel[2])
                self.toques += 1
                self.accidente = self.golpe > 4.0 or abs(self.phi) > math.radians(25.0) or hundido > 2.0 or self.gamma < math.radians(-12.0)
                self.pos[2] = -self.suelo
                self.en_tierra = True
                self.gamma = self.phi = 0.0
                if self.accidente:
                    self.V = 0.0
                self._velocidad()
        consumo = (0.12 + 0.88 * self.gas ** 1.5) / 0.45          # 1 = el gasto en crucero (con el motor al 45 %)
        self.energia = max(0.0, self.energia - self.gasto * consumo * 100.0 / (p["autonomia_h"] * 3600.0) * dt)

    # --- lo mismo que ofrece el cuadricóptero al simulador ---
    def angulos(self):
        """(rumbo, cabeceo, alabeo) en grados; el cabeceo es la senda más el ángulo de ataque."""
        ataque = 0.0 if self.en_tierra or self.en_rampa else math.degrees(self.cl / 5.0) - 1.0
        return math.degrees(self.chi) % 360.0, math.degrees(self.gamma) + ataque * math.cos(self.phi), math.degrees(self.phi)

    def inclinacion(self):
        return abs(math.degrees(self.phi))

    def rpm(self):
        r = 900.0 + 4600.0 * self.gas if self.energia > 0.0 else 0.0
        return [r, r, r, r]

    def bateria(self):
        return 100.0 * self.energia / self.BATERIA_WH


class VueloAla:
    """El piloto y los modos de un dron de ala fija. Comparte con el simulador el modo, las fallas y el viento."""

    def __init__(self, sim, tipo, envergadura, rumbo_pista=0.0, lanzamiento="", largo=0.0):
        self.sim = sim
        self.av = AlaFija(tipo, envergadura, lanzamiento)
        # La rampa (catapulta o cohete de arranque). Catapulta: riel a 12 grados que suelta al avión un 25 % por
        # encima de la pérdida. Cohete: riel corto a 20 grados; el cohete sigue empujando en el aire hasta 1,4
        # veces la pérdida, se apaga y se desprende.
        av = self.av
        cohete = av.lanzamiento == "cohete"
        self.rampa_angulo = math.radians(20.0 if cohete else 12.0)
        self.rampa_largo = max(2.5, 1.3 * largo) if cohete else max(3.0, min(9.0, 2.2 * av.b))
        self.rampa_alto = 0.5 + 0.12 * max(largo, av.b)             # del suelo al avión, al pie de la rampa
        av.alto_carro = 0.3 + 0.08 * max(largo, av.b) if av.lanzamiento == "carro" else 0.0
        self.v_suelta = (1.4 if cohete else 1.25) * av.vs
        self.rampa_acel = min(35.0, max(20.0, self.v_suelta ** 2 / (2.0 * self.rampa_largo))) if cohete \
            else self.v_suelta ** 2 / (2.0 * self.rampa_largo)
        self.p = self.av.p
        self.rumbo_pista = float(rumbo_pista)
        u = math.radians(self.rumbo_pista)
        self.eje = np.array([math.cos(u), math.sin(u)])            # a lo largo de la pista
        self.lado = np.array([-math.sin(u), math.cos(u)])          # a su derecha
        av = self.av
        self.radio = max(120.0, 1.6 * av.v_crucero ** 2 / (G * math.tan(math.radians(self.p["alabeo"] * 0.6))))
        h = self.p["alto_crucero"]
        largo, ancho = max(1500.0, 45.0 * av.v_crucero), max(1000.0, 28.0 * av.v_crucero)
        # circuito a derechas a partir de la pista: tramo de salida, viento cruzado, viento en cola y base
        self.mision = [self.punto(largo, 0.0, h), self.punto(largo, ancho, h), self.punto(-0.4 * largo, ancho, h),
                       self.punto(-0.4 * largo, 0.0, h)]
        self.colocar()

    def punto(self, adelante, derecha, alto):
        p = self.sim.casa[:2] + self.eje * adelante + self.lado * derecha
        return np.array([p[0], p[1], -float(alto)])

    def colocar(self):
        self.av.reiniciar(self.sim.casa, self.rumbo_pista, en_tierra=True)
        self.t_lanza = None
        self.s_rampa = 0.0
        self.cohete_encendido = False
        if self.av.lanzamiento in ("catapulta", "cohete"):
            self._en_rampa(0.0, 0.0)
        elif self.av.lanzamiento == "mano":
            self.av.en_mano = True
            self.av.pos[2] = self.sim.casa[2] - ALTO_MANO
        self.sim.modo = "ARMADO"
        self.sim.wp = 0
        self.sim.t_despegue = None
        self.sigue = "MANUAL"
        self.v_obj = self.av.v_crucero
        self.i_gas = 0.0
        self.fase = 0
        self.entrada = None
        self.centro = None
        self.t_sin_senal = 0.0
        self.regreso_automatico = False
        self.toques_vistos = 0
        self.sim.gimbal, self.sim.gimbal_manual = -10.0, None

    # --- la rampa ---
    def _en_rampa(self, s, v):
        """Pone al avión sobre la recta de la rampa, a s metros de su pie y con velocidad v."""
        av = self.av
        av.en_rampa = True
        av.en_tierra = True
        av.gamma, av.phi, av.V = self.rampa_angulo, 0.0, v
        c, sn = math.cos(self.rampa_angulo), math.sin(self.rampa_angulo)
        base = self.sim.casa
        av.pos = np.array([base[0] + self.eje[0] * s * c, base[1] + self.eje[1] * s * c, base[2] - self.rampa_alto - s * sn])
        av.vel = np.array([self.eje[0] * v * c, self.eje[1] * v * c, -v * sn])

    def _lanzar(self, dt):
        """El lanzamiento: motor a fondo, un instante de espera, y la carrera por la rampa hasta soltarlo."""
        sim, av = self.sim, self.av
        av.gas = min(1.0, av.gas + dt / 0.6)
        t = sim.t - self.t_lanza
        if t < 1.5:
            self._en_rampa(0.0, 0.0)
            return
        cohete = av.lanzamiento == "cohete"
        self.cohete_encendido = cohete
        v = av.V + self.rampa_acel * dt
        self.s_rampa += v * dt
        self._en_rampa(self.s_rampa, v)
        # la catapulta suelta al final del riel; el cohete sigue empujando en línea recta hasta dar la velocidad
        if (not cohete and self.s_rampa >= self.rampa_largo) or (cohete and v >= self.v_suelta and self.s_rampa >= self.rampa_largo):
            av.en_rampa = False
            av.en_tierra = False
            self.cohete_encendido = False
            if cohete:
                sim.aviso_tmp = ("COHETE DE ARRANQUE DESPRENDIDO", sim.t + 3.0)

    # --- lazos ---
    def _mandar(self, dt, phi_cmd, gamma_cmd, v_cmd, proteger=True, gas=None, freno=False):
        av, p = self.av, self.p
        tope = math.radians(p["alabeo"])
        phi_cmd = max(-tope, min(tope, phi_cmd))
        if proteger and not av.en_tierra and av.V < 1.12 * av.vs:
            # protección de pérdida: morro abajo, alas a nivel y motor a fondo
            gamma_cmd = min(gamma_cmd, math.radians(-4.0))
            phi_cmd *= 0.4
            gas = 1.0
        v = max(av.V, 1.0)
        n_cmd = (math.cos(av.gamma) + 1.3 * (gamma_cmd - av.gamma) * v / G) / max(math.cos(av.phi), 0.4)
        if gas is None:
            # velocidad con el motor: lo que hace falta para la senda, más la corrección del error
            err = v_cmd - av.V
            self.i_gas = max(-0.4, min(0.4, self.i_gas + 0.02 * err * dt))
            base = 0.45 + math.sin(gamma_cmd) * av.MASA * G / max(av.EMPUJE, 1.0)
            gas = base + 0.12 * err + self.i_gas
        av.paso(dt, n_cmd, phi_cmd, gas, self.sim.viento_actual, freno=freno)

    def _alabeo_a_rumbo(self, chi_d):
        av = self.av
        # (se guía por la trayectoria sobre el suelo, no por el morro: con viento de costado el avión va de lado)
        vh = float(np.hypot(av.vel[0], av.vel[1]))
        va = math.atan2(av.vel[1], av.vel[0]) if vh > 3.0 and not av.en_tierra else av.chi
        return math.atan(0.55 * max(av.V, 5.0) * envolver(chi_d - va) / G)

    def _senda_a_altura(self, h_obj):
        av = self.av
        sube = max(-0.8, min(1.0, 0.25 * (h_obj + float(av.pos[2])) / max(av.V, 5.0)))
        tope = math.radians(self.p["subida"])
        return max(-tope, min(tope, math.asin(sube * math.sin(tope) / 1.0) if abs(sube) < 1.0 else math.copysign(tope, sube)))

    def _hacia(self, punto):
        d = punto[:2] - self.av.pos[:2]
        return math.atan2(d[1], d[0]), float(np.hypot(d[0], d[1]))

    def _orbita(self, centro, radio):
        """Rumbo para dar vueltas a derechas alrededor de un punto."""
        d = self.av.pos[:2] - centro[:2]
        dist = float(np.hypot(d[0], d[1]))
        return math.atan2(d[1], d[0]) + math.pi / 2.0 + math.atan(1.6 * (dist - radio) / radio)

    def _linea(self, a, rumbo):
        """Rumbo para seguir la recta que pasa por a con ese rumbo, y lo que falta hasta a (m, negativo si ya pasó)."""
        d = a[:2] - self.av.pos[:2]
        u = np.array([math.cos(rumbo), math.sin(rumbo)])
        falta = float(d @ u)
        lado = float(-d[0] * u[1] + d[1] * u[0])                    # + si el avión está a la izquierda de la recta
        return rumbo + max(-1.0, min(1.0, math.atan(lado / max(3.0 * self.av.V, 40.0)))), falta

    def _suelo_minimo(self, h_obj, margen=60.0):
        # (sobre lo que hay debajo y sobre lo que viene: cerros, torres)
        return max(h_obj, max(self.av.suelo, self.sim.palancas.suelo_adelante) + margen)

    # --- un paso ---
    def paso(self, dt, orden, ej):
        sim, av, p = self.sim, self.av, self.p
        av.suelo = sim.palancas.suelo
        av.limite[0] = 0.3 if sim.fallas["motor"] else 1.0
        gps = not sim.fallas["sin_gps"]
        en_aire = not av.en_tierra
        h = -float(av.pos[2])
        agl = h - av.suelo
        if sim.fallas["sin_senal"]:
            orden = ""
            ej = dict.fromkeys(ej, 0.0)
            self.t_sin_senal += dt
            if self.t_sin_senal > 3.0 and en_aire and sim.modo in ("MANUAL", "MISION", "ESPERA") and gps:
                sim.modo = "REGRESO"
        else:
            self.t_sin_senal = 0.0
        movidas = any(abs(ej[k]) > 0.12 for k in ("guinada", "cabeceo", "alabeo"))

        if orden == "reiniciar":
            self.colocar()
            return
        if orden in ("casa", "mision") and not gps:
            sim.aviso_tmp = ("SIN GPS: NO DISPONIBLE", sim.t + 3.0)
        elif orden in ("despegar", "mision") and sim.modo in ("ARMADO", "EN TIERRA"):
            sim.modo, self.sigue = "DESPEGUE", ("MISION" if orden == "mision" else "MANUAL")
            sim.wp = 0
            sim.t_despegue = sim.t
            if av.lanzamiento == "mano":
                av.lanzar()
            elif av.lanzamiento in ("catapulta", "cohete"):
                # (si aterrizó y vuelve a salir, se supone recogido y puesto otra vez en la rampa)
                self._en_rampa(0.0, 0.0)
                self.t_lanza = sim.t
                self.s_rampa = 0.0
        elif orden == "mision" and en_aire and sim.modo not in ("ACCIDENTE",):
            sim.modo = "MISION"
        elif orden == "casa" and en_aire and sim.modo not in ("ACCIDENTE",):
            sim.modo = "REGRESO"
        elif orden == "aterrizar" and en_aire and sim.modo not in ("ACCIDENTE",):
            sim.modo, self.fase, self.entrada = "ATERRIZAJE", 0, None
        elif orden == "modo" and en_aire and sim.modo not in ("ACCIDENTE", "DESPEGUE"):
            if sim.modo == "ESPERA":
                sim.modo = "MANUAL"
            else:
                sim.modo = "ESPERA"
                self.centro = av.pos.copy() + np.array([-math.sin(av.chi), math.cos(av.chi), 0.0]) * self.radio
                self.h_espera = h
        # al mover la palanca en un vuelo automático, el operador toma el mando (en la final, es un motor y al aire)
        if movidas and sim.modo in ("MISION", "REGRESO", "ESPERA", "ATERRIZAJE") and en_aire:
            sim.modo = "MANUAL"
            self.v_obj = max(self.v_obj, 1.3 * av.vs)
        if not gps and sim.modo in ("MISION", "REGRESO", "ESPERA", "ATERRIZAJE") and en_aire:
            sim.modo = "MANUAL"
        # combustible: regreso automático al 15 %, y a tierra al 7 %
        if en_aire and av.bateria() < 15.0 and not self.regreso_automatico and sim.modo in ("MANUAL", "MISION", "ESPERA") and gps:
            self.regreso_automatico = True
            sim.modo = "REGRESO"
        if en_aire and av.bateria() < 7.0 and sim.modo in ("MANUAL", "MISION", "ESPERA", "REGRESO") and gps:
            sim.modo, self.fase, self.entrada = "ATERRIZAJE", 0, None

        # la cámara
        if abs(ej["camara"]) > 0.12:
            base = sim.gimbal if sim.gimbal_manual is None else sim.gimbal_manual
            sim.gimbal_manual = max(-90.0, min(20.0, base + 35.0 * ej["camara"] * dt))
        obj = sim.gimbal_manual if sim.gimbal_manual is not None else (-35.0 if sim.modo in ("ESPERA", "MISION") else -10.0)
        sim.gimbal += max(-60.0 * dt, min(60.0 * dt, obj - sim.gimbal))

        tope_alabeo = math.radians(p["alabeo"])
        tope_senda = math.radians(p["subida"])
        modo = sim.modo
        if modo in ("ARMADO", "EN TIERRA", "ACCIDENTE"):
            if not av.en_rampa:
                av.paso(dt, 1.0, 0.0, 0.0, sim.viento_actual, freno=True)
        elif modo == "DESPEGUE":
            if av.en_rampa:
                self._lanzar(dt)
            elif av.en_tierra:
                # carrera: motor a fondo; al llegar a la velocidad de rotación, arriba
                self._rueda(dt)
                self._mandar(dt, 0.0, tope_senda * 0.8 if av.V >= 1.15 * av.vs else 0.0, av.v_crucero, proteger=False, gas=1.0)
            else:
                # sube sobre la prolongación de la pista (con poco alabeo), aunque haya viento de costado
                hacia = self._linea(sim.casa, math.radians(self.rumbo_pista))[0]
                self._mandar(dt, max(-0.26, min(0.26, self._alabeo_a_rumbo(hacia))), tope_senda * 0.8, 1.35 * av.vs, gas=1.0)
                if agl >= p["alto_salida"]:
                    sim.modo = self.sigue
                    self.v_obj = av.v_crucero
        elif modo == "MANUAL":
            # como en la estación de tierra: la palanca pide alabeo y senda; los gases, la velocidad que se quiere
            self.v_obj = max(1.2 * av.vs, min(av.v_tope, self.v_obj + 0.12 * av.v_crucero * ej["gases"] * dt))
            alabeo = tope_alabeo * max(-1.0, min(1.0, ej["alabeo"] + 0.7 * ej["guinada"]))
            if av.en_tierra:
                # en el suelo: con gases adelante acelera y despega; si no, frena
                acelera = ej["gases"] > 0.3 or ej["cabeceo"] < -0.3
                self._mandar(dt, 0.0, tope_senda * 0.6 if (acelera and av.V >= 1.15 * av.vs) else 0.0, self.v_obj, proteger=False,
                             gas=1.0 if acelera else 0.0, freno=not acelera)
                if not acelera and av.V < 0.5:
                    sim.modo = "EN TIERRA"
            else:
                self._mandar(dt, alabeo, -tope_senda * ej["cabeceo"], self.v_obj)
        elif modo == "MISION":
            destino = self.mision[sim.wp]
            rumbo, dist = self._hacia(destino)
            if dist < max(1.2 * self.radio, 150.0):
                if sim.wp < len(self.mision) - 1:
                    sim.wp += 1
                else:
                    sim.modo = "REGRESO"
            self._mandar(dt, self._alabeo_a_rumbo(rumbo), self._senda_a_altura(self._suelo_minimo(-destino[2])), av.v_crucero)
        elif modo in ("REGRESO", "ESPERA"):
            if modo == "REGRESO":
                centro, alto = sim.casa, p["alto_crucero"] * 0.6
                rumbo, dist = self._hacia(centro)
                if dist < 2.5 * self.radio:
                    rumbo = self._orbita(centro, self.radio)
            else:
                centro, alto = self.centro, self.h_espera
                rumbo = self._orbita(centro, self.radio)
            self._mandar(dt, self._alabeo_a_rumbo(rumbo), self._senda_a_altura(self._suelo_minimo(alto)), av.v_crucero * 0.9)
        elif modo == "ATERRIZAJE":
            self._aterrizar(dt, agl)

        # contacto con el suelo
        if av.toques != self.toques_vistos:
            self.toques_vistos = av.toques
            if av.accidente:
                sim.modo = "ACCIDENTE"
            elif modo not in ("ATERRIZAJE", "MANUAL"):
                sim.modo = "MANUAL"
        if sim.modo in ("EN TIERRA", "ACCIDENTE"):
            sim.t_despegue = None

    def _rueda(self, dt):
        """En el suelo, la rueda de morro lleva al eje de la pista."""
        av = self.av
        if av.V > 1.0:
            rumbo = math.radians(self.rumbo_pista)
            hacia = rumbo + max(-0.25, min(0.25, self._linea(self.sim.casa, rumbo)[0] - rumbo))
            av.chi = envolver(av.chi + max(-0.35 * dt, min(0.35 * dt, envolver(hacia - av.chi))))

    def _aterrizar(self, dt, agl):
        """Aproximación a la pista de salida: punto de entrada, tramo final con senda, recogida y frenado."""
        sim, av, p = self.sim, self.av, self.p
        rumbo = math.radians(self.rumbo_pista)
        if av.en_tierra:
            self._rueda(dt)
            self._mandar(dt, 0.0, 0.0, 0.0, proteger=False, gas=0.0, freno=True)
            if av.V < 0.5:
                sim.modo = "EN TIERRA"
            return
        senda = math.radians(p["senda"])
        v_ap = 1.3 * av.vs
        r = max(100.0, 1.5 * v_ap ** 2 / (G * math.tan(math.radians(p["alabeo"] * 0.6))))
        h_ap = p["alto_salida"]
        largo = h_ap / math.tan(senda)
        toma = sim.casa
        if self.fase == 0 and self.entrada is None:
            d = av.pos[:2] - toma[:2]
            atras = -float(d @ self.eje)
            lado = float(d @ self.lado)
            # si ya esta detras de la entrada, va directo a ella; si no, a un punto al costado para entrar virando
            desvio = 0.0 if atras > largo + 6.0 * r else math.copysign(2.0 * r, lado if abs(lado) > 1.0 else 1.0)
            self.entrada = self.punto(-(largo + 6.0 * r), desvio, h_ap)
            self.desvio = desvio
        entrada = self.entrada
        if self.fase == 0:
            # al punto de entrada, bien detrás de la pista
            hacia, dist = self._hacia(entrada)
            self._mandar(dt, self._alabeo_a_rumbo(hacia), self._senda_a_altura(self._suelo_minimo(h_ap)), 1.2 * v_ap)
            if dist < 1.3 * r:
                self.fase = 1
                self.entrada = None
            return
        hacia, falta = self._linea(toma, rumbo)
        if self.fase == 1:
            self._mandar(dt, self._alabeo_a_rumbo(hacia), self._senda_a_altura(self._suelo_minimo(h_ap)), 1.1 * v_ap)
            if falta < largo:
                self.fase = 2
            return
        # la final: la altura que toca según lo que falta; cerca del suelo, recogida con el motor al mínimo
        recogida = max(2.5, 0.9 * v_ap * math.sin(senda) * 2.2)
        if agl > recogida:
            h_obj = max(0.0, falta) * math.tan(senda)
            if falta > 250.0:
                h_obj = max(h_obj, av.suelo + 12.0)
            err = h_obj + float(av.pos[2])
            gamma = max(-2.2 * senda, min(math.radians(3.0), -senda + 0.06 * err / max(1.0, v_ap) * 3.0))
            self._mandar(dt, self._alabeo_a_rumbo(hacia), gamma, v_ap)
        else:
            self._mandar(dt, max(-0.14, min(0.14, self._alabeo_a_rumbo(hacia))), math.radians(-0.8), v_ap, proteger=False, gas=0.0)

    def avisos(self):
        sim, av = self.sim, self.av
        a = []
        if sim.modo == "ACCIDENTE":
            a.append("ACCIDENTE")
        if sim.modo == "DESPEGUE" and av.en_rampa:
            a.append("COHETE DE ARRANQUE" if self.cohete_encendido else "CATAPULTA" if self.s_rampa > 0.0 else "MOTOR A FONDO")
        if av.perdida and not av.en_tierra:
            a.append("PERDIDA")
        if sim.fallas["sin_senal"]:
            a.append("SIN SEÑAL" + (": REGRESO AUTOMATICO" if sim.modo == "REGRESO" else ""))
        if sim.fallas["sin_gps"]:
            a.append("SIN GPS")
        if self.regreso_automatico:
            a.append("COMBUSTIBLE BAJO: REGRESO AUTOMATICO")
        elif av.bateria() < 25.0:
            a.append("COMBUSTIBLE BAJO")
        if sim.fallas["motor"]:
            a.append("MOTOR: POTENCIA REDUCIDA")
        if (not av.en_tierra and sim.modo != "ATERRIZAJE" and -float(av.pos[2]) - av.suelo < 40.0 and av.vel[2] > 1.0):
            a.append("TERRENO")
        if sim.aviso_tmp[1] > sim.t:
            a.append(sim.aviso_tmp[0])
        return "   ".join(a[:2])

    def marcas(self):
        """Los puntos de la misión (esferas) para la pantalla del operador."""
        if self.sim.modo != "MISION":
            return []
        return [(p, 40.0, "esfera" if i == self.sim.wp else "esfera_gris") for i, p in enumerate(self.mision)]
