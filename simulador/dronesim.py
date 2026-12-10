"""DroneSim: modelo de vuelo, modos, fallas, ejercicios y estación del instructor.

    python simulador/dronesim.py [segundos] [mision] [rapido]

Lo arranca solo el simulador de Unreal (DroneSim.uproject) y se cierra con él. Calcula el vuelo del dron 240 veces
por segundo y le manda a Unreal su estado 30 veces por segundo (UDP, 127.0.0.1:49030); de Unreal recibe las palancas
y las órdenes del operador (49032). El instructor entra por http://127.0.0.1:8770.

El campo es llano, con la casa en el origen: las posiciones van en metros (adelante, derecha, altura) y el rumbo 0
mira hacia adelante.

Modos: ARMADO -> DESPEGUE -> MANUAL (GPS o ATTI) / MISION -> REGRESO -> ATERRIZAJE -> EN TIERRA; ACCIDENTE.
Para pruebas sin Unreal: "rapido" (sin esperar al reloj) con las variables DRON_EJERCICIO=<clave> y DRON_DEMO=1 (lo
vuela el piloto automático) o DRON_GUION (palancas programadas: "5:orden=despegar;20:cabeceo=1").
"""
import json
import math
import os
import socket
import sys
import time

import numpy as np

AQUI = os.path.dirname(os.path.abspath(__file__))
PROYECTO = os.path.dirname(AQUI)
sys.path.insert(0, AQUI)

import ejercicios  # noqa: E402
from ala_fija import PERFILES, VueloAla  # noqa: E402
from instructor import Instructor  # noqa: E402
from modelo import G, Dron, Piloto, Viento  # noqa: E402

DURACION = float(sys.argv[1]) if len(sys.argv) > 1 else 3600.0
INICIO = "mision" if "mision" in sys.argv[2:] else "manual"
RAPIDO = "rapido" in sys.argv[2:]
PUERTO = 49030              # a Unreal: el estado del dron
PUERTO_PALANCAS = 49032     # de Unreal: {"gases","guinada","cabeceo","alabeo","camara" de -1 a 1, "orden", "menu", "dron"}
DATOS = os.path.join(PROYECTO, "Saved", "Dron")
EJES = ("gases", "guinada", "cabeceo", "alabeo", "camara")
TIPOS_MARCA = {"esfera": 0, "esfera_gris": 1, "suelo": 2, "objetivo": 3, "suelo_gris": 4}


class Palancas:
    """Lo que manda el operador: de Unreal por UDP, de una emisora o control USB, o de un guion de prueba."""

    def __init__(self):
        self.ejes = dict.fromkeys(EJES, 0.0)
        self.udp = dict.fromkeys(EJES, 0.0)
        self.ultimo = -1e9
        self.hubo_vista = False              # ya llegó algo de Unreal (si después calla 15 s, se cerró: este programa termina)
        self.en_menu = False
        self.suelo = 0.0                     # altura del terreno bajo el dron que mide la vista (m sobre la casa)
        self.dron = ""                       # el dron elegido en Unreal (va al registro del alumno)
        # qué vuela: "multirrotor" o un tipo de ala fija (ala_fija.PERFILES), su envergadura y el rumbo de la pista
        self.suelo_adelante = 0.0            # lo más alto del suelo en los próximos segundos de vuelo (ala fija)
        self.tipo = os.environ.get("DRON_TIPO", "multirrotor")
        self.env = float(os.environ.get("DRON_ENV", "2.5"))
        self.pista = float(os.environ.get("DRON_PISTA", "0"))
        self.lanz = os.environ.get("DRON_LANZ", "")     # cómo sale el ala fija (ala_fija.LANZAMIENTOS) y su largo (m)
        self.largo = float(os.environ.get("DRON_LARGO", "0"))
        self.sock = None
        self.mando = None
        self.mapa = None
        self.botones_antes = set()
        if not RAPIDO:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            self.sock.bind(("127.0.0.1", PUERTO_PALANCAS))
            self.sock.setblocking(False)
            self.abrir_mando()
        # guion de prueba: "t:eje=valor,eje=valor;t:orden=despegar;..." (los ejes se quedan hasta que se cambian)
        self.guion = []
        for parte in os.environ.get("DRON_GUION", "").split(";"):
            if ":" in parte:
                t, resto = parte.split(":", 1)
                self.guion.append((float(t), dict(x.split("=") for x in resto.split(","))))
        self.guion.sort(key=lambda x: x[0])
        self.con_guion = bool(self.guion)

    def abrir_mando(self):
        """Emisora de radiocontrol o control por USB (cualquier joystick que vea Windows). El reparto de ejes y botones
        está en Saved/Dron/mando.json (se crea con el reparto habitual de una emisora: alerón, profundidad, gases, dirección)."""
        try:
            os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
            os.environ.setdefault("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1")
            os.environ.setdefault("PYGAME_HIDE_SUPPORT_PROMPT", "1")
            import pygame
            pygame.init()
            pygame.joystick.init()
            if pygame.joystick.get_count() == 0:
                print("mando USB: ninguno conectado (se usa el teclado o el control de la vista)")
                return
            self.pygame = pygame
            self.mando = pygame.joystick.Joystick(0)
            ruta = os.path.join(DATOS, "mando.json")
            if not os.path.exists(ruta):
                os.makedirs(DATOS, exist_ok=True)
                with open(ruta, "w", encoding="utf-8") as f:
                    json.dump({"ejes": {"alabeo": 0, "cabeceo": 1, "gases": 2, "guinada": 3, "camara": None},
                               "invertir": {"cabeceo": True, "gases": False, "alabeo": False, "guinada": False, "camara": False},
                               "botones": {"despegar": 0, "aterrizar": 1, "casa": 2, "modo": 3},
                               "zona_muerta": 0.06}, f, indent=2)
            with open(ruta, encoding="utf-8") as f:
                self.mapa = json.load(f)
            print(f"mando USB: {self.mando.get_name()} ({self.mando.get_numaxes()} ejes); reparto en {ruta}")
        except Exception as e:      # sin pygame o sin mando: se sigue con el teclado de la vista
            print("mando USB: no disponible (", e, ")")
            self.mando = None

    def leer(self, t):
        """Devuelve la orden que llegó en este paso ("" si ninguna) y deja los ejes al día."""
        orden = ""
        while self.guion and self.guion[0][0] <= t:
            for k, v in self.guion.pop(0)[1].items():
                if k == "orden":
                    orden = v
                else:
                    self.udp[k] = float(v)
            self.ultimo = 1e18     # (el guion no caduca)
        while self.sock is not None:
            try:
                dato, _ = self.sock.recvfrom(2048)
            except (BlockingIOError, ConnectionResetError):
                break
            try:
                d = json.loads(dato.decode("utf-8"))
                for k in EJES:
                    self.udp[k] = max(-1.0, min(1.0, float(d.get(k, 0.0))))
                orden = str(d.get("orden", "") or orden)
                self.en_menu = bool(d.get("menu", False))
                self.dron = str(d.get("dron", ""))[:60]
                self.suelo = max(-500.0, min(4000.0, float(d.get("suelo", 0.0))))
                self.suelo_adelante = max(self.suelo, min(4000.0, float(d.get("suelo2", self.suelo))))
                self.tipo = str(d.get("tipo", "multirrotor"))
                self.env = max(0.2, min(80.0, float(d.get("env", self.env))))
                self.pista = float(d.get("pista", self.pista))
                self.lanz = str(d.get("lanz", self.lanz))
                self.largo = max(0.0, min(80.0, float(d.get("largo", self.largo))))
                self.hubo_vista = True
            except (ValueError, TypeError, AttributeError):
                continue
            self.ultimo = t
        # sin noticias de la vista en medio segundo: sus palancas al centro
        if t - self.ultimo > 0.5:
            for k in EJES:
                self.udp[k] = 0.0
        self.ejes.update(self.udp)
        if self.mando is not None:
            try:
                self.pygame.event.pump()
                zm = float(self.mapa.get("zona_muerta", 0.06))
                for k in EJES:
                    i = self.mapa["ejes"].get(k)
                    if i is None or i >= self.mando.get_numaxes():
                        continue
                    v = self.mando.get_axis(i) * (-1.0 if self.mapa.get("invertir", {}).get(k) else 1.0)
                    if abs(v) > zm:
                        self.ejes[k] = max(-1.0, min(1.0, v))
                abajo = {n for n, i in self.mapa.get("botones", {}).items()
                         if i is not None and i < self.mando.get_numbuttons() and self.mando.get_button(i)}
                nuevos = abajo - self.botones_antes
                self.botones_antes = abajo
                if nuevos and not orden:
                    orden = sorted(nuevos)[0]
            except Exception:
                self.mando = None
        return orden


class Simulador:
    ALTO_SALIDA = 5.0            # m a los que se queda tras despegar
    ALTO_REGRESO = 30.0          # m a los que vuelve a casa

    def __init__(self):
        self.lugar = "Campo de entrenamiento"
        self.rumbo_base = 0.0
        self.casa = np.zeros(3)
        self.eje_a, self.eje_b = np.array([1.0, 0.0]), np.array([0.0, 1.0])
        self.dron = Dron(self.casa, self.rumbo_base)
        self.piloto = Piloto(self.dron)
        self.viento = Viento(self.rumbo_base + 40.0, 4.0)
        self.palancas = Palancas()
        self.ala = None                      # el piloto de ala fija (ala_fija.VueloAla) cuando el dron elegido lo es
        self.vehiculo_puesto = ("multirrotor", 0.0, 0.0, "", 0.0)
        self.viento_actual = np.zeros(3)
        self.instructor = None
        self.mision = [(self.local(260, 0, 45), 10.0), (self.local(500, 105, 60), 11.0), (self.local(640, -25, 50), 9.0),
                       (self.local(300, -85, 35), 11.0)]
        self.hora, self.nubes = 10.0, 0.2
        self.alumno = "Alumno"
        self.fallas = {"sin_gps": False, "sin_senal": False, "motor": False}
        self.atti = False                    # el operador eligió volar sin ayuda del GPS
        self.congelado = False
        self.ej = None
        self.demo = False
        self.guardado = False
        self.t = 0.0
        self.t_ej = 0.0
        self.aviso_tmp = ("", -1.0)
        self.orden_pendiente = ""
        self.n_registros = 0
        self.mejores_cache = {}
        self.traza = []
        self.colocar_en_tierra()

    # --- geometría: marco de la casa (adelante, derecha, altura) ---
    def local(self, a, b, h):
        p = self.casa[:2] + self.eje_a * a + self.eje_b * b
        return np.array([p[0], p[1], -float(h)])

    def a_local(self, pos):
        d = np.asarray(pos[:2], float) - self.casa[:2]
        return float(d @ self.eje_a), float(d @ self.eje_b), -float(pos[2])

    def vehiculo(self):
        """Lo que vuela ahora: el cuadricóptero o el avión."""
        return self.ala.av if self.ala is not None else self.dron

    def dist_casa(self):
        return float(np.hypot(*(self.vehiculo().pos[:2] - self.casa[:2])))

    def poner_vehiculo(self):
        """Cambia de modelo de vuelo cuando el operador elige otro tipo de dron (o uno de otro tamaño)."""
        p = self.palancas
        pedido = (p.tipo if p.tipo in PERFILES else "multirrotor", round(p.env, 2), round(p.pista, 1), p.lanz,
                  round(p.largo, 2))
        if pedido[0] == "multirrotor":
            pedido = ("multirrotor", 0.0, 0.0, "", 0.0)
        if pedido == self.vehiculo_puesto:
            return
        self.vehiculo_puesto = pedido
        self.ej = None
        self.demo = False
        self.fallas = dict.fromkeys(self.fallas, False)
        if pedido[0] == "multirrotor":
            self.ala = None
            self.colocar_en_tierra()
        else:
            self._limpiar()
            self.ala = VueloAla(self, *pedido)
            av = self.ala.av
            print(f"ala fija: {pedido[0]}, envergadura {av.b:.1f} m, {av.MASA:.0f} kg, pérdida {av.vs * 3.6:.0f} km/h, "
                  f"crucero {av.v_crucero * 3.6:.0f} km/h, pista {pedido[2]:.0f}, sale por {av.lanzamiento}", flush=True)

    # --- colocar el dron ---
    def _limpiar(self):
        self.piloto.reiniciar()
        self.rumbo_obj = self.rumbo_base
        self.wp = 0
        self.sigue = "MANUAL"
        self.frenando = False
        self.t_despegue = None
        self.t_sin_senal = 0.0
        self.regreso_automatico = False
        self.aterrizaje_forzoso = False
        self.gimbal, self.gimbal_manual = -12.0, None
        self.toques_vistos = 0

    def colocar_en_tierra(self):
        self.dron.reiniciar(self.casa, self.rumbo_base, en_tierra=True)
        self._limpiar()
        self.modo = "ARMADO"
        self.quieto = self.dron.pos.copy()

    def colocar_en_aire(self, a, b, h, rumbo_rel=0.0):
        self.dron.reiniciar(self.local(a, b, h), self.rumbo_base + rumbo_rel, en_tierra=False)
        self._limpiar()
        self.rumbo_obj = self.rumbo_base + rumbo_rel
        self.modo = "MANUAL"
        self.quieto = self.dron.pos.copy()
        self.t_despegue = self.t

    # --- ejercicios y registro ---
    def iniciar_ejercicio(self, clave, demo=False):
        if self.ala is not None:
            # los ejercicios con nota son de multirrotor; con un ala fija, vuelo libre desde la pista
            if clave:
                self.aviso_tmp = ("EJERCICIOS: SOLO CON MULTIRROTOR", self.t + 4.0)
            self.fallas = dict.fromkeys(self.fallas, False)
            self.congelado = False
            self.ej = None
            self.ala.colocar()
            return
        self.fallas = dict.fromkeys(self.fallas, False)
        self.dron.limite[:] = 1.0
        self.dron.gasto = 1.0
        self.atti = False
        self.congelado = False
        self.ej = ejercicios.crear(clave) if clave else None
        self.demo = bool(demo) and self.ej is not None
        self.t_ej = 0.0
        self.traza = []
        self.guardado = False
        if self.ej is not None:
            self.viento.poner(self.rumbo_base + 40.0, self.ej.viento_kt)
            self.ej.preparar(self)
        else:
            self.colocar_en_tierra()

    def carpeta_alumno(self):
        nombre = "".join(c for c in self.alumno if c.isalnum() or c in " _-").strip() or "Alumno"
        return os.path.join(DATOS, "registros", nombre)

    def guardar_registro(self):
        r = self.ej.resultado
        carpeta = self.carpeta_alumno()
        os.makedirs(carpeta, exist_ok=True)
        with open(os.path.join(carpeta, time.strftime("%Y%m%d_%H%M%S") + "_" + self.ej.clave + ".json"), "w", encoding="utf-8") as f:
            json.dump({"fecha": time.strftime("%Y-%m-%d %H:%M"), "alumno": self.alumno, "clave": self.ej.clave,
                       "nombre": self.ej.nombre, "demo": self.demo, "nota": r["nota"], "aprobado": r["aprobado"],
                       "motivo": r["motivo"], "criterios": r["criterios"], "duracion": round(self.t_ej, 1),
                       "viento_kt": self.viento.kt, "bateria_fin": round(self.dron.bateria(), 1), "lugar": self.lugar,
                       "dron": self.palancas.dron,
                       "traza": self.traza}, f, ensure_ascii=False)
        self.n_registros += 1

    def registros(self):
        carpeta = self.carpeta_alumno()
        lista = []
        if os.path.isdir(carpeta):
            for n in sorted(os.listdir(carpeta), reverse=True)[:60]:
                try:
                    with open(os.path.join(carpeta, n), encoding="utf-8") as f:
                        d = json.load(f)
                    d.pop("traza", None)
                    lista.append(d)
                except (OSError, ValueError):
                    pass
        return lista

    def mejores(self):
        m = {}
        for d in self.registros():
            if not d.get("demo"):
                m[d["clave"]] = max(m.get(d["clave"], 0), d["nota"])
        return m

    # --- órdenes del instructor ---
    def atender_instructor(self):
        while self.instructor is not None and not self.instructor.ordenes.empty():
            o = self.instructor.ordenes.get()
            try:
                self._orden_instructor(o)
            except (ValueError, TypeError):
                pass

    def _orden_instructor(self, o):
        c = o.get("c")
        if c == "ejercicio":
            self.iniciar_ejercicio(str(o.get("clave", "")), bool(o.get("demo")))
        elif c == "libre":
            self.iniciar_ejercicio("")
        elif c == "reiniciar":
            self.iniciar_ejercicio(self.ej.clave if self.ej is not None else "", self.demo)
        elif c == "falla" and o.get("f") in self.fallas:
            self.fallas[o["f"]] = not self.fallas[o["f"]]
        elif c == "bateria":
            self.vehiculo().energia = self.vehiculo().BATERIA_WH * max(1.0, min(100.0, float(o.get("pct", 50)))) / 100.0
            self.regreso_automatico = self.aterrizaje_forzoso = False
            if self.ala is not None:
                self.ala.regreso_automatico = False
        elif c == "viento":
            self.viento.poner(self.rumbo_base + float(o.get("dir", 0)), min(40.0, float(o.get("kt", 0))))
        elif c == "hora":
            self.hora = max(0.0, min(24.0, float(o.get("h", 10))))
        elif c == "nubes":
            self.nubes = max(0.0, min(1.0, float(o.get("n", 0.2))))
        elif c == "congelar":
            self.congelado = not self.congelado
        elif c == "alumno":
            self.alumno = str(o.get("nombre", "")).strip()[:40] or "Alumno"
            self.n_registros += 1
        elif c == "orden":
            self.orden_pendiente = str(o.get("o", ""))

    # --- un paso de simulación ---
    def paso(self, dt):
        d = self.dron
        self.t += dt
        orden_op = self.palancas.leer(self.t)
        ej = dict(self.palancas.ejes)
        if self.orden_pendiente:
            orden_op, self.orden_pendiente = self.orden_pendiente, ""
        self.poner_vehiculo()
        if self.congelado:
            return
        self.t_ej += dt
        if self.ala is not None:
            self.viento_actual = self.viento.paso(dt)
            self.ala.paso(dt, orden_op, ej)
            return
        gps = not self.fallas["sin_gps"]
        d.limite[0] = 0.55 if self.fallas["motor"] else 1.0
        en_aire = not d.en_tierra

        # pérdida de señal: el operador no manda; a los 3 s el dron vuelve solo (o baja, si tampoco hay GPS)
        if self.fallas["sin_senal"]:
            orden_op = ""
            ej = dict.fromkeys(EJES, 0.0)
            self.t_sin_senal += dt
            if self.t_sin_senal > 3.0 and en_aire and self.modo in ("MANUAL", "MISION"):
                self.modo = "REGRESO" if gps else "ATERRIZAJE"
                self.quieto = d.pos.copy()
        else:
            self.t_sin_senal = 0.0
        movidas = any(abs(ej[k]) > 0.12 for k in ("gases", "guinada", "cabeceo", "alabeo"))

        # la demostración: el piloto automático hace de alumno
        guia = {}
        if self.demo and self.ej is not None and self.ej.resultado is None:
            guia = self.ej.demo(self) or {}
            if guia.get("orden"):
                orden_op = guia["orden"]

        # órdenes del operador
        arriba = np.array([d.pos[0], d.pos[1], -self.ALTO_SALIDA])
        if orden_op == "reiniciar":
            # el operador volvió a la elección de dron o salió de ella: vuelo libre desde la casa
            self.iniciar_ejercicio("")
            return
        if orden_op == "modo":
            self.atti = not self.atti
        if orden_op in ("casa", "mision") and not gps:
            self.aviso_tmp = ("SIN GPS: NO DISPONIBLE", self.t + 3.0)
        elif orden_op == "despegar" and self.modo in ("ARMADO", "EN TIERRA"):
            self.modo, self.sigue, self.quieto = "DESPEGUE", "MANUAL", arriba
        elif orden_op == "mision" and self.modo in ("ARMADO", "EN TIERRA"):
            self.modo, self.sigue, self.wp, self.quieto = "DESPEGUE", "MISION", 0, arriba
        elif orden_op == "mision" and self.modo in ("MANUAL", "REGRESO"):
            self.modo = "MISION"
        elif orden_op == "casa" and self.modo in ("MANUAL", "MISION"):
            self.modo = "REGRESO"
        elif orden_op == "aterrizar" and self.modo in ("MANUAL", "MISION", "REGRESO", "DESPEGUE"):
            self.modo = "ATERRIZAJE"
            self.quieto = d.pos.copy()
        # al mover una palanca en vuelo automático, el operador toma el mando
        if movidas and self.modo in ("MISION", "REGRESO"):
            self.modo = "MANUAL"
            self.frenando = True
        if (self.modo == "ARMADO" and INICIO == "mision" and self.ej is None and not self.palancas.con_guion
                and self.t_ej > 1.0 and gps):
            self.modo, self.sigue, self.wp, self.quieto = "DESPEGUE", "MISION", 0, arriba
        if self.modo == "DESPEGUE" and self.t_despegue is None:
            self.t_despegue = self.t
        # sin GPS no hay navegación automática
        if not gps and self.modo in ("MISION", "REGRESO"):
            self.modo = "MANUAL"

        # batería: regreso automático al 15 % y aterrizaje forzoso al 7 %
        bat = d.bateria()
        if en_aire and bat < 15.0 and not self.regreso_automatico and self.modo in ("MANUAL", "MISION"):
            self.regreso_automatico = True
            self.modo = "REGRESO" if gps else "ATERRIZAJE"
            self.quieto = d.pos.copy()
        if en_aire and bat < 7.0 and self.modo != "ATERRIZAJE":
            self.aterrizaje_forzoso = True
            self.modo = "ATERRIZAJE"
            self.quieto = d.pos.copy()

        psi = math.radians(d.angulos()[0])
        # el terreno bajo el dron (lo mide la vista en los escenarios con relieve; en el campo llano es 0)
        d.suelo = self.palancas.suelo
        alto = -float(d.pos[2]) - d.suelo     # sobre lo que tiene debajo: lo usan la protección de aterrizaje y la bajada
        a_tope = G * math.tan(math.radians(self.piloto.INCLINACION_MAX))

        def a_mundo(adelante, derecha):
            return np.array([adelante * math.cos(psi) - derecha * math.sin(psi), adelante * math.sin(psi) + derecha * math.cos(psi)])

        if self.modo in ("ARMADO", "EN TIERRA", "ACCIDENTE"):
            orden = np.array([d.MASA * G * (0.25 if self.modo == "ARMADO" else 0.0), 0.0, 0.0, 0.0])
        elif self.modo == "MANUAL" and guia.get("destino") is not None:
            # demostración: va al punto que marca el ejercicio
            destino = np.asarray(guia["destino"], float)
            err = destino - d.pos
            if guia.get("rumbo") is not None:
                quiere = guia["rumbo"]
            elif guia.get("nariz") and float(np.hypot(err[0], err[1])) > 3.0:
                quiere = math.degrees(math.atan2(err[1], err[0]))
            else:
                quiere = self.rumbo_obj
            dif = (quiere - self.rumbo_obj + 540.0) % 360.0 - 180.0
            self.rumbo_obj += max(-70.0 * dt, min(70.0 * dt, dif))
            orden = self.piloto.orden(dt, destino, guia.get("v", 5.0), self.rumbo_obj)
            if guia.get("camara") is not None:
                self.gimbal_manual = max(-90.0, min(20.0, float(guia["camara"])))
            self.quieto = d.pos.copy()
        elif self.modo == "MANUAL":
            self.rumbo_obj = (self.rumbo_obj + 100.0 * ej["guinada"] * dt) % 360.0
            # cerca del suelo no deja bajar rápido (protección de aterrizaje)
            baja = 3.0 if alto > 3.0 else 0.9
            vz = -(4.0 if ej["gases"] > 0 else baja) * ej["gases"]
            if self.atti or not gps:
                # sin GPS: las palancas piden inclinación; nada sujeta la posición
                orden = self.piloto.orden_actitud(dt, a_mundo(a_tope * ej["cabeceo"], a_tope * ej["alabeo"]), vz, self.rumbo_obj)
                self.quieto = d.pos.copy()
                self.frenando = False
            else:
                # modo GPS: las palancas piden velocidad; al soltarlas frena y se queda en el sitio
                vh = a_mundo(13.0 * ej["cabeceo"], 11.0 * ej["alabeo"])
                if movidas:
                    self.frenando = True
                    orden = self.piloto.orden_vel(dt, np.array([vh[0], vh[1], vz]), self.rumbo_obj)
                else:
                    if self.frenando and float(np.linalg.norm(d.vel)) < 0.6:
                        self.frenando = False
                        self.quieto = d.pos.copy()
                    orden = (self.piloto.orden_vel(dt, np.zeros(3), self.rumbo_obj) if self.frenando
                             else self.piloto.orden(dt, self.quieto, 3.0, self.rumbo_obj))
        else:
            if self.modo == "DESPEGUE":
                destino, v_max = self.quieto, 3.0
            elif self.modo == "MISION":
                destino, v_max = self.mision[self.wp]
            elif self.modo == "REGRESO":
                # vuelve a la altura de regreso sobre la casa, o más alto si el terreno de debajo lo pide (20 m de margen)
                z_reg = min(-self.ALTO_REGRESO, -(d.suelo + 20.0))
                destino, v_max = np.array([self.casa[0], self.casa[1], min(d.pos[2], z_reg)]), 10.0
                # si está bajo y lejos, primero sube
                if d.pos[2] > z_reg + 2.0 and self.dist_casa() > 15.0:
                    destino = np.array([d.pos[0], d.pos[1], z_reg])
            else:     # ATERRIZAJE: baja donde está (o sobre casa si viene del regreso)
                destino, v_max = np.array([self.quieto[0], self.quieto[1], 0.5 - d.suelo]), 2.0
            err = destino - d.pos
            dist = float(np.linalg.norm(err))
            dist_h = float(np.hypot(err[0], err[1]))
            if self.modo == "DESPEGUE" and dist < 0.6:
                self.modo = self.sigue
                self.quieto = d.pos.copy()
            elif self.modo == "MISION" and dist < 4.0:
                if self.wp < len(self.mision) - 1:
                    self.wp += 1
                else:
                    self.modo = "REGRESO"
            elif self.modo == "REGRESO" and self.dist_casa() < 1.0 and float(np.linalg.norm(d.vel)) < 1.0:
                self.modo = "ATERRIZAJE"
                self.quieto = np.array([self.casa[0], self.casa[1], 0.0])
            elif self.modo == "ATERRIZAJE" and d.en_tierra:
                self.modo = "EN TIERRA"
            # la nariz hacia donde va (cuando hay recorrido por delante); gira como mucho 50 grados/s
            if dist_h > 6.0 and self.modo in ("MISION", "REGRESO"):
                quiere = math.degrees(math.atan2(err[1], err[0]))
                dif = (quiere - self.rumbo_obj + 540.0) % 360.0 - 180.0
                self.rumbo_obj += max(-50.0 * dt, min(50.0 * dt, dif))
            v_baja = 2.5 if self.modo != "ATERRIZAJE" else (3.0 if alto > 8.0 else 1.2)
            if gps:
                orden = self.piloto.orden(dt, destino, v_max, self.rumbo_obj, v_baja=v_baja)
            else:
                # sin GPS sube o baja en vertical, pero no sujeta la posición: el operador corrige con las palancas
                self.rumbo_obj = (self.rumbo_obj + 100.0 * ej["guinada"] * dt) % 360.0
                vz = max(-3.0, min(v_baja, 1.2 * err[2]))
                orden = self.piloto.orden_actitud(dt, a_mundo(a_tope * ej["cabeceo"], a_tope * ej["alabeo"]), vz, self.rumbo_obj)
            if self.modo == "EN TIERRA":
                orden = np.zeros(4)

        # la cámara: el operador la sube y la baja (y se queda); si no la toca, mira más abajo en el recorrido
        if abs(ej["camara"]) > 0.12:
            base = self.gimbal if self.gimbal_manual is None else self.gimbal_manual
            self.gimbal_manual = max(-90.0, min(20.0, base + 35.0 * ej["camara"] * dt))
        if self.gimbal_manual is not None:
            self.gimbal += max(-60.0 * dt, min(60.0 * dt, self.gimbal_manual - self.gimbal))
        else:
            obj = -28.0 if self.modo in ("MISION", "REGRESO") else -12.0
            self.gimbal += max(-20.0 * dt, min(20.0 * dt, obj - self.gimbal))

        d.paso(dt, orden, self.viento.paso(dt))

        # contacto con el suelo: accidente si fue duro o de lado
        if d.toques != self.toques_vistos:
            self.toques_vistos = d.toques
            if d.golpe > 2.6 or d.vuelco > 50.0:
                self.modo = "ACCIDENTE"
            elif self.modo == "MANUAL":
                self.modo = "EN TIERRA"
        if self.modo in ("EN TIERRA", "ACCIDENTE"):
            self.t_despegue = None

        # el ejercicio mide y decide
        if self.ej is not None and self.ej.resultado is None:
            if self.modo == "ACCIDENTE":
                self.ej.fallar("accidente")
            elif self.t_ej > self.ej.limite_s:
                self.ej.fallar("se acabó el tiempo")
            else:
                self.ej.paso(self, dt)
        if self.ej is not None and self.ej.resultado is not None and not self.guardado:
            self.guardado = True
            if not RAPIDO:
                self.guardar_registro()

    # --- lo que se manda a la vista y al instructor ---
    def nombre_modo(self):
        if self.ala is not None:
            return self.modo
        if self.modo == "MANUAL":
            return "MANUAL ATTI" if (self.atti or self.fallas["sin_gps"]) else "MANUAL GPS"
        return self.modo

    def avisos(self):
        if self.ala is not None:
            return self.ala.avisos()
        a = []
        if self.modo == "ACCIDENTE":
            a.append("ACCIDENTE")
        if self.fallas["sin_senal"]:
            a.append("SIN SEÑAL" + (": REGRESO AUTOMATICO" if self.modo == "REGRESO" else ""))
        if self.fallas["sin_gps"]:
            a.append("SIN GPS")
        if self.aterrizaje_forzoso:
            a.append("BATERIA CRITICA: ATERRIZANDO")
        elif self.regreso_automatico:
            a.append("BATERIA BAJA: REGRESO AUTOMATICO")
        elif self.dron.bateria() < 25.0:
            a.append("BATERIA BAJA")
        if self.fallas["motor"]:
            a.append("MOTOR 1: POTENCIA REDUCIDA")
        if self.viento.kt >= 18.0:
            a.append("VIENTO FUERTE")
        if self.aviso_tmp[1] > self.t:
            a.append(self.aviso_tmp[0])
        return "   ".join(a[:2])

    def datagrama(self):
        d = self.vehiculo()
        mis = self.ala.mision if self.ala is not None else [m[0] for m in self.mision]
        rumbo, cabeceo, alabeo = d.angulos()
        a, b, alto = self.a_local(d.pos)
        vh = float(np.hypot(d.vel[0], d.vel[1]))
        wp_m = float(np.linalg.norm(mis[self.wp] - d.pos)) if self.modo == "MISION" else 0.0
        marcas = []
        if self.ej is not None and self.ej.resultado is None:
            for p, radio, tipo in self.ej.marcas(self)[:6]:
                ma, mb, mh = self.a_local(p)
                marcas.append([round(ma, 2), round(mb, 2), round(mh, 2), radio, TIPOS_MARCA.get(tipo, 0)])
        if self.ala is not None:
            for p, radio, tipo in self.ala.marcas()[:6]:
                ma, mb, mh = self.a_local(p)
                marcas.append([round(ma, 1), round(mb, 1), round(mh, 1), radio, TIPOS_MARCA.get(tipo, 0)])
        res = self.ej.resultado if self.ej is not None else None
        return {
            "t": round(self.t, 3), "pos": [round(a, 3), round(b, 3), round(alto, 3)],
            "rumbo": round(rumbo, 2), "cabeceo": round(cabeceo, 2), "alabeo": round(alabeo, 2),
            "rpm": [round(x, 0) for x in d.rpm()], "en_tierra": bool(d.en_tierra),
            "bateria": round(d.bateria(), 1), "casa_m": round(self.dist_casa(), 1), "alto_m": round(alto, 1), "agl_m": round(alto - d.suelo, 1),
            "vel_ms": round(vh, 1), "vz_ms": round(-float(d.vel[2]), 1), "gimbal": round(self.gimbal, 1),
            "modo": self.nombre_modo(), "wp": self.wp + 1, "wp_total": len(mis), "wp_m": round(wp_m, 0),
            "sats": 0 if self.fallas["sin_gps"] else 17, "senal": 0 if self.fallas["sin_senal"] else 100,
            "t_vuelo": round(self.t - self.t_despegue, 0) if self.t_despegue is not None else 0.0,
            "aviso": self.avisos(), "ej": (self.ej.nombre.upper() + (" (DEMOSTRACION)" if self.demo else "")) if self.ej else "",
            "linea": self.ej.linea if self.ej else "", "fin": 0 if res is None else (1 if res["aprobado"] else 2),
            "tipo": self.vehiculo_puesto[0],
            "rampa": [round(math.degrees(self.ala.rampa_angulo), 1), round(self.ala.rampa_largo, 2), round(self.ala.rampa_alto, 2)]
            if self.ala is not None and self.ala.av.lanzamiento in ("catapulta", "cohete") else [],
            "carro": round(self.ala.av.alto_carro, 2) if self.ala is not None else 0.0,
            "en_carro": bool(self.ala is not None and self.ala.av.sobre_carro),
            "cohete": bool(self.ala is not None and self.ala.cohete_encendido), "vel_aire": round(float(getattr(d, "V", vh)), 1),
            "v_obj": round(self.ala.v_obj, 1) if self.ala is not None else 0.0,
            "congelado": bool(self.congelado), "marcas": marcas, "hora": self.hora, "nubes": self.nubes,
        }

    def estado(self):
        d = self.vehiculo()
        a, b, h = self.a_local(d.pos)
        marcas = []
        if self.ej is not None:
            for p, radio, tipo in self.ej.marcas(self)[:8]:
                ma, mb, mh = self.a_local(p)
                marcas.append([round(ma, 1), round(mb, 1), round(mh, 1), radio, TIPOS_MARCA.get(tipo, 0)])
        return {"modo": self.nombre_modo(), "bateria": d.bateria(), "alto": h, "casa_m": float(np.hypot(a, b)),
                "vel": float(np.hypot(d.vel[0], d.vel[1])), "vz": -float(d.vel[2]), "rumbo": d.angulos()[0],
                "rumbo_base": self.rumbo_base, "a": round(a, 1), "b": round(b, 1), "t_ej": self.t_ej,
                "fallas": dict(self.fallas), "congelado": self.congelado, "alumno": self.alumno, "aviso": self.avisos(),
                "ejercicio": self.ej.nombre if self.ej else "", "demo": self.demo, "linea": self.ej.linea if self.ej else "",
                "resultado": self.ej.resultado if self.ej else None, "marcas": marcas, "traza": [[p[1], p[2]] for p in self.traza], "n_registros": self.n_registros,
                "viento_kt": self.viento.kt, "lugar": self.lugar, "mejores": self.mejores_cache,
                "catalogo": [{"clave": c.clave, "nombre": c.nombre, "objetivo": c.objetivo, "bloque": c.bloque} for c in ejercicios.CATALOGO]}


def main():
    try:
        sys.stdout.reconfigure(encoding="utf-8")
    except (AttributeError, ValueError):
        pass
    sim = Simulador()
    print(f"DroneSim: {DURACION:.0f} s, inicio {INICIO}, estado a 127.0.0.1:{PUERTO}, palancas en {PUERTO_PALANCAS}")
    sock = None
    if not RAPIDO:
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sim.instructor = Instructor()
        sim.instructor.registros = sim.registros
        if sim.instructor.iniciar():
            print(f"estación del instructor: http://127.0.0.1:{sim.instructor.puerto}")
        else:
            print("estación del instructor: no se pudo abrir (", sim.instructor.error, ")")
    sim.mejores_cache = sim.mejores()
    reg_vistos = sim.n_registros
    espera = float(os.environ.get("DRON_ESPERA", "0"))
    clave = os.environ.get("DRON_EJERCICIO", "")
    demo = os.environ.get("DRON_DEMO", "") == "1"
    arrancado = not clave
    dt = 1.0 / 240.0
    paso = 0
    t0 = time.perf_counter()
    enviados = 0
    fin_visto = None
    while paso * dt < DURACION:
        t = paso * dt
        if not arrancado and t >= espera:
            arrancado = True
            sim.iniciar_ejercicio(clave, demo)
        sim.atender_instructor()
        sim.paso(dt)
        paso += 1
        if paso % 8 == 0 and sock is not None:        # 30 veces por segundo
            sock.sendto(json.dumps(sim.datagrama(), separators=(",", ":"), ensure_ascii=False).encode("utf-8"), ("127.0.0.1", PUERTO))
            enviados += 1
        if paso % 48 == 0:                   # 5 veces por segundo: instructor, traza y cielo
            if sim.n_registros != reg_vistos:
                reg_vistos = sim.n_registros
                sim.mejores_cache = sim.mejores()
            if sim.instructor is not None:
                sim.instructor.poner_estado(sim.estado())
            if sim.ej is not None and sim.ej.resultado is None and paso % 96 == 0 and not sim.congelado:
                a, b, h = sim.a_local(sim.vehiculo().pos)
                sim.traza.append([round(sim.t_ej, 1), round(a, 1), round(b, 1), round(h, 1)])
            # Unreal se cerró (dejó de mandar): este programa termina con él
            if sim.palancas.hubo_vista and sim.t - sim.palancas.ultimo > 15.0:
                print("Unreal dejó de responder: fin")
                break
        if paso % (240 * (5 if RAPIDO else 15)) == 0:
            d = sim.vehiculo()
            a, b, h = sim.a_local(d.pos)
            print(f"t={t:5.0f} s  {sim.nombre_modo():12s} a {a:6.1f} b {b:6.1f} alto {h:5.1f}  vel {np.hypot(d.vel[0], d.vel[1]):4.1f}  "
                  f"bat {d.bateria():4.1f} %  {sim.ej.linea if sim.ej else ''}  {sim.avisos()}", flush=True)
        if RAPIDO and sim.ej is not None and sim.ej.resultado is not None:
            if fin_visto is None:
                fin_visto = t
                print("RESULTADO", sim.ej.clave, json.dumps(sim.ej.resultado, ensure_ascii=False))
            elif t - fin_visto > 2.0:
                break
        if not RAPIDO:
            falta = t0 + paso * dt - time.perf_counter()
            if falta > 0:
                time.sleep(falta)
    print(f"fin: {enviados} datagramas; modo {sim.nombre_modo()}, a {sim.dist_casa():.1f} m de casa, batería {sim.vehiculo().bateria():.1f} %")


if __name__ == "__main__":
    main()
