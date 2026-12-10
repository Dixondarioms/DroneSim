"""Modelo de vuelo del cuadricóptero y su piloto automático (simulador de operador de drones).

Ejes NED: mundo (norte, este, abajo); cuerpo (adelante, derecha, abajo). Solo necesita NumPy.
"""
import math

import numpy as np

G = 9.80665


class Dron:
    """Cuadricóptero en X: cuerpo rígido de seis grados de libertad con cuatro rotores."""

    MASA = 1.40                              # kg (con batería y cámara)
    BRAZO = 0.18                             # m del centro a cada motor
    INERCIA = np.array([0.0125, 0.0125, 0.0230])
    EMPUJE_MAX = 2.1 * MASA * G / 4.0        # N por motor (relación empuje/peso 2,1)
    K_PAR = 0.016                            # m: par de reacción por newton de empuje
    TAU_MOTOR = 0.045                        # s
    CD_LINEAL = 0.22                         # N por m/s (resistencia de las hélices)
    CD_AREA = 0.035                          # m2 de área equivalente (0,5 rho v2 CdA)
    RPM_ESTAC = 5200.0                       # rpm en vuelo estacionario
    BATERIA_WH = 77.0                        # una batería de 4S 5200 mAh
    POT_ESTAC = 165.0                        # W en estacionario

    def __init__(self, pos, rumbo_deg=0.0):
        d = self.BRAZO / math.sqrt(2.0)
        # motores: 0 delante-derecha, 1 atrás-izquierda (giran igual), 2 delante-izquierda, 3 atrás-derecha
        xs = np.array([d, -d, d, -d])
        ys = np.array([d, -d, -d, d])
        giro = np.array([1.0, 1.0, -1.0, -1.0])
        # [empuje, par x (alabeo), par y (cabeceo), par z (guiñada)] = mezcla @ f, con el empuje hacia -z del cuerpo
        self.mezcla = np.array([np.ones(4), -ys, xs, giro * self.K_PAR])
        self.mezcla_inv = np.linalg.inv(self.mezcla)
        self.limite = np.ones(4)             # fracción del empuje máximo que da cada motor (falla: motor degradado)
        self.gasto = 1.0                     # multiplicador del consumo (batería envejecida, para los ejercicios)
        self.suelo = 0.0                     # altura del terreno bajo el dron, m sobre la casa (la da la vista)
        self.reiniciar(pos, rumbo_deg)

    def reiniciar(self, pos, rumbo_deg=0.0, en_tierra=True, bateria=97.0):
        self.pos = np.array(pos, float)
        self.vel = np.zeros(3)
        self.om = np.zeros(3)
        c, s = math.cos(math.radians(rumbo_deg)), math.sin(math.radians(rumbo_deg))
        self.R = np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]])
        self.en_tierra = bool(en_tierra)
        self.f = np.zeros(4) if en_tierra else np.full(4, self.MASA * G / 4.0)
        self.energia = self.BATERIA_WH * bateria / 100.0
        self.golpe = 0.0                     # velocidad vertical del último contacto con el suelo (m/s)
        self.vuelco = 0.0                    # inclinación en ese contacto (grados)
        self.toques = 0

    def angulos(self):
        """(rumbo, cabeceo, alabeo) en grados: guiñada desde el norte, cabeceo + arriba, alabeo + a la derecha."""
        R = self.R
        cabeceo = -math.asin(max(-1.0, min(1.0, R[2, 0])))
        alabeo = math.atan2(R[2, 1], R[2, 2])
        rumbo = math.atan2(R[1, 0], R[0, 0])
        return math.degrees(rumbo) % 360.0, math.degrees(cabeceo), math.degrees(alabeo)

    def inclinacion(self):
        return math.degrees(math.acos(max(-1.0, min(1.0, float(self.R[2, 2])))))

    def paso(self, dt, orden, viento, rho=1.10):
        """orden = [empuje total, par x, par y, par z] que pide el controlador."""
        tope = self.EMPUJE_MAX * self.limite * (1.0 if self.energia > 0.0 else 0.0)
        f_obj = np.clip(self.mezcla_inv @ np.asarray(orden, float), 0.0, tope)
        self.f += (f_obj - self.f) * min(1.0, dt / self.TAU_MOTOR)
        empuje, tx, ty, tz = self.mezcla @ self.f
        v_aire = self.vel - viento
        v = float(np.linalg.norm(v_aire))
        resistencia = -self.CD_LINEAL * v_aire - 0.5 * rho * self.CD_AREA * v * v_aire
        fuerza = self.R @ np.array([0.0, 0.0, -empuje]) + resistencia + np.array([0.0, 0.0, self.MASA * G])
        if self.en_tierra:
            if empuje > self.MASA * G * 1.02:
                self.en_tierra = False
            else:
                fuerza[:] = 0.0
                self.vel[:] = 0.0
                self.om[:] = 0.0
        self.vel += fuerza / self.MASA * dt
        self.pos += self.vel * dt
        if not self.en_tierra:
            par = np.array([tx, ty, tz]) - 0.002 * self.om
            self.om += (par - np.cross(self.om, self.INERCIA * self.om)) / self.INERCIA * dt
            wx, wy, wz = self.om
            self.R = self.R @ (np.eye(3) + np.array([[0, -wz, wy], [wz, 0, -wx], [-wy, wx, 0]]) * dt)
            u, _, vt = np.linalg.svd(self.R)
            self.R = u @ vt
        z_suelo = -self.suelo                # (eje z hacia abajo)
        hundido = float(self.pos[2] - z_suelo)
        if self.en_tierra:
            self.pos[2] = z_suelo
        elif hundido >= 0.0 and (self.vel[2] >= 0.0 or hundido > 0.3):
            # tocar el suelo corriendo también es un golpe: contra una ladera, un techo o una copa cuenta la velocidad
            # horizontal (menos 1,5 m/s, lo que aguanta un aterrizaje con algo de deriva)
            self.golpe = max(0.0, float(self.vel[2]), float(np.hypot(self.vel[0], self.vel[1])) - 1.5)
            self.vuelco = self.inclinacion()
            self.toques += 1
            self.pos[2] = z_suelo
            self.vel[:] = 0.0
            self.om[:] = 0.0
            rumbo = math.atan2(self.R[1, 0], self.R[0, 0])
            c, s = math.cos(rumbo), math.sin(rumbo)
            self.R = np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]])
            self.en_tierra = True
        # batería: la potencia crece con el empuje^1,5 (teoría del disco)
        potencia = self.POT_ESTAC * float(np.sum((self.f / (self.MASA * G / 4.0)) ** 1.5)) / 4.0 + 6.0
        self.energia = max(0.0, self.energia - self.gasto * potencia * dt / 3600.0)

    def rpm(self):
        return [self.RPM_ESTAC * math.sqrt(max(x, 0.0) / (self.MASA * G / 4.0)) for x in self.f]

    def bateria(self):
        return 100.0 * self.energia / self.BATERIA_WH


class Piloto:
    """Control en cascada: posición -> velocidad -> aceleración -> actitud (control geométrico) -> pares."""

    INCLINACION_MAX = 28.0                   # grados

    def __init__(self, dron):
        self.d = dron
        self.int_v = np.zeros(3)

    def reiniciar(self):
        self.int_v[:] = 0.0

    def orden(self, dt, destino, v_max, rumbo_obj, v_sube=3.5, v_baja=2.5):
        """Va a un punto sin pasar de v_max (más despacio al llegar)."""
        err = np.asarray(destino, float) - self.d.pos
        v_obj = np.zeros(3)
        dist_h = float(np.hypot(err[0], err[1]))
        if dist_h > 1e-3:
            v_obj[:2] = err[:2] / dist_h * min(v_max, 0.9 * dist_h)
        v_obj[2] = max(-v_sube, min(v_baja, 1.2 * err[2]))
        return self.orden_vel(dt, v_obj, rumbo_obj)

    def orden_vel(self, dt, v_obj, rumbo_obj):
        """Sigue una velocidad (norte, este, abajo) con el rumbo pedido: lo que hace el modo GPS."""
        e_v = np.asarray(v_obj, float) - self.d.vel
        self.int_v = np.clip(self.int_v + e_v * dt, -3.0, 3.0)
        a_obj = 2.4 * e_v + 0.5 * self.int_v
        return self._actitud(a_obj, rumbo_obj)

    def orden_actitud(self, dt, a_h, vz_obj, rumbo_obj):
        """Modo sin GPS: el operador pide inclinación (aceleración horizontal a_h, norte y este) y velocidad vertical.
        Nada corrige la deriva: el viento se lleva al dron."""
        e_z = float(vz_obj) - float(self.d.vel[2])
        self.int_v[2] = max(-3.0, min(3.0, self.int_v[2] + e_z * dt))
        self.int_v[:2] = 0.0
        return self._actitud(np.array([a_h[0], a_h[1], 2.4 * e_z + 0.5 * self.int_v[2]]), rumbo_obj)

    def _actitud(self, a_obj, rumbo_obj):
        d = self.d
        a_obj = np.array(a_obj, float)
        a_h = float(np.hypot(a_obj[0], a_obj[1]))
        a_tope = G * math.tan(math.radians(self.INCLINACION_MAX))
        if a_h > a_tope:
            a_obj[:2] *= a_tope / a_h
        a_obj[2] = max(-5.0, min(4.0, a_obj[2]))
        F = d.MASA * (a_obj - np.array([0.0, 0.0, G]))           # la fuerza que debe dar el empuje
        empuje = float(F @ (d.R @ np.array([0.0, 0.0, -1.0])))
        # actitud deseada: el eje z del cuerpo (abajo) opuesto a esa fuerza, x hacia el rumbo pedido
        zc = -F / max(float(np.linalg.norm(F)), 1e-6)
        psi = math.radians(rumbo_obj)
        xr = np.array([math.cos(psi), math.sin(psi), 0.0])
        yc = np.cross(zc, xr)
        yc /= max(float(np.linalg.norm(yc)), 1e-6)
        xc = np.cross(yc, zc)
        Rd = np.column_stack([xc, yc, zc])
        E = 0.5 * (Rd.T @ d.R - d.R.T @ Rd)
        e_R = np.array([E[2, 1], E[0, 2], E[1, 0]])
        par = -np.array([0.55, 0.55, 0.20]) * e_R - np.array([0.085, 0.085, 0.060]) * d.om
        par = np.clip(par, [-0.9, -0.9, -0.12], [0.9, 0.9, 0.12])
        return np.array([max(0.0, empuje), par[0], par[1], par[2]])


class Viento:
    """Viento medio (de dónde viene, en grados, y nudos) más ráfagas (ruido filtrado)."""

    def __init__(self, dir_deg=0.0, kt=0.0, semilla=7):
        self.raf = np.zeros(3)
        self.rng = np.random.default_rng(semilla)
        self.poner(dir_deg, kt)

    def poner(self, dir_deg, kt):
        self.dir, self.kt = float(dir_deg) % 360.0, max(0.0, float(kt))
        self.medio = -np.array([math.cos(math.radians(self.dir)), math.sin(math.radians(self.dir)), 0.0]) * self.kt * 0.5144
        self.sigma = 0.25 * self.kt * 0.5144 + 0.15

    def paso(self, dt):
        self.raf += (-self.raf / 2.5) * dt + self.sigma * math.sqrt(2.0 * dt / 2.5) * self.rng.standard_normal(3) * [1, 1, 0.4]
        return self.medio + self.raf
