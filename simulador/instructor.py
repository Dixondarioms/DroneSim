"""Estación del instructor del simulador de drones: una página web servida por el propio simulador.

Solo escucha en este equipo (127.0.0.1): no tiene clave, así que no se abre a la red. El navegador pide el estado
varias veces por segundo y manda órdenes; las órdenes se encolan y el simulador las ejecuta en su bucle (nunca se toca
el vuelo desde dos hilos a la vez).
"""
import json
import queue
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

PUERTO = 8770

PAGINA = r"""<!doctype html>
<html lang="es"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Estación del instructor · Drones</title>
<style>
:root{--fondo:#0e141b;--panel:#17212c;--borde:#263545;--texto:#e6edf3;--tenue:#8b9bab;--acento:#35b6e6;--bien:#3fcf7f;--mal:#ff5d4d;--ambar:#f5b83d}
*{box-sizing:border-box}body{margin:0;background:var(--fondo);color:var(--texto);font:14px/1.45 "Segoe UI",system-ui,sans-serif}
header{display:flex;gap:16px;align-items:center;padding:10px 16px;border-bottom:1px solid var(--borde)}
header h1{font-size:16px;margin:0;font-weight:600;letter-spacing:.04em}header .est{margin-left:auto;color:var(--tenue)}
main{display:grid;grid-template-columns:330px 1fr 330px;gap:12px;padding:12px;align-items:start}
@media(max-width:1100px){main{grid-template-columns:1fr}}
section{background:var(--panel);border:1px solid var(--borde);border-radius:8px;padding:12px}
h2{font-size:12px;margin:0 0 8px;color:var(--tenue);text-transform:uppercase;letter-spacing:.08em;font-weight:600}
button{background:#22303f;color:var(--texto);border:1px solid var(--borde);border-radius:6px;padding:6px 10px;font:inherit;cursor:pointer}
button:hover{border-color:var(--acento)}button.on{background:#7a2a22;border-color:var(--mal)}button.pri{background:#17506b;border-color:var(--acento)}
input[type=text],input[type=number]{background:#0e141b;color:var(--texto);border:1px solid var(--borde);border-radius:6px;padding:6px 8px;font:inherit;width:100%}
input[type=range]{width:100%}
.ej{border-top:1px solid var(--borde);padding:8px 0}.ej:first-of-type{border-top:0}.ej b{display:block}.ej small{color:var(--tenue);display:block;margin:2px 0 6px}
.ej .fila{display:flex;gap:6px;align-items:center}.ej .mejor{margin-left:auto;color:var(--tenue);font-variant-numeric:tabular-nums}
.bloque{color:var(--acento);font-size:11px;text-transform:uppercase;letter-spacing:.08em;margin:10px 0 0}
.datos{display:grid;grid-template-columns:1fr 1fr;gap:6px 12px;font-variant-numeric:tabular-nums}
.datos div span{color:var(--tenue);display:block;font-size:11px;text-transform:uppercase;letter-spacing:.06em}
.datos div b{font-size:18px;font-weight:600}
canvas{width:100%;height:auto;background:#0b1016;border-radius:6px;display:block}
.fila{display:flex;gap:8px;flex-wrap:wrap;align-items:center}.fila label{color:var(--tenue);min-width:70px}
.aviso{color:var(--mal);font-weight:600;min-height:20px}.linea{color:var(--ambar);min-height:20px}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}td,th{padding:4px 6px;border-top:1px solid var(--borde);text-align:left}
th{color:var(--tenue);font-weight:500;font-size:11px;text-transform:uppercase}td.ok{color:var(--bien)}td.no{color:var(--mal)}
.res{border:1px solid var(--borde);border-radius:6px;padding:8px;margin-top:8px}.res .nota{font-size:26px;font-weight:700}
</style></head><body>
<header><h1>ESTACIÓN DEL INSTRUCTOR · SIMULADOR DE DRONES</h1><span class="est" id="enlace">conectando…</span></header>
<main>
<div>
<section><h2>Alumno</h2><div class="fila"><input type="text" id="alumno" placeholder="Nombre del alumno"><button onclick="orden({c:'alumno',nombre:alumno.value})">Fijar</button></div></section>
<section style="margin-top:12px"><h2>Ejercicios</h2><div id="ejercicios"></div>
<div class="fila" style="margin-top:10px"><button onclick="orden({c:'libre'})">Vuelo libre</button><button onclick="orden({c:'reiniciar'})">Reiniciar</button></div></section>
</div>
<div>
<section><h2>Mapa (casa en el centro · cuadrícula de 25 m)</h2><canvas id="mapa" width="900" height="620"></canvas>
<div class="linea" id="linea"></div><div class="aviso" id="aviso"></div><div id="resultado"></div></section>
<section style="margin-top:12px"><h2>Registro del alumno</h2><div id="registro"></div></section>
</div>
<div>
<section><h2>Vuelo</h2><div class="datos">
<div><span>Modo</span><b id="d_modo">—</b></div><div><span>Batería</span><b id="d_bat">—</b></div>
<div><span>Altura</span><b id="d_alto">—</b></div><div><span>Distancia a casa</span><b id="d_casa">—</b></div>
<div><span>Velocidad</span><b id="d_vel">—</b></div><div><span>Vertical</span><b id="d_vz">—</b></div>
<div><span>Rumbo</span><b id="d_rumbo">—</b></div><div><span>Tiempo</span><b id="d_t">—</b></div></div>
<div class="fila" style="margin-top:10px"><button id="b_cong" onclick="orden({c:'congelar'})">Congelar</button>
<button onclick="orden({c:'orden',o:'casa'})">Regreso a casa</button><button onclick="orden({c:'orden',o:'aterrizar'})">Aterrizar</button></div></section>
<section style="margin-top:12px"><h2>Fallas</h2><div class="fila" id="fallas"></div>
<div class="fila" style="margin-top:8px"><button onclick="orden({c:'bateria',pct:22})">Batería al 22 %</button><button onclick="orden({c:'bateria',pct:95})">Batería al 95 %</button></div></section>
<section style="margin-top:12px"><h2>Ambiente</h2>
<div class="fila"><label>Viento</label><input type="range" id="v_kt" min="0" max="30" value="4" oninput="viento()"><span id="v_txt"></span></div>
<div class="fila"><label>Viene de</label><input type="range" id="v_dir" min="0" max="350" step="10" value="0" oninput="viento()"></div>
<div class="fila"><label>Hora</label><input type="range" id="hora" min="5" max="22" step="0.5" value="10" oninput="orden({c:'hora',h:+hora.value});h_txt.textContent=hora.value+' h'"><span id="h_txt">10 h</span></div>
<div class="fila"><label>Nubes</label><input type="range" id="nubes" min="0" max="1" step="0.1" value="0.2" oninput="orden({c:'nubes',n:+nubes.value})"></div></section>
</div>
</main>
<script>
const FALLAS={sin_gps:'Sin GPS',sin_senal:'Sin señal',motor:'Motor degradado'};
let E=null,catalogo=null,ultAlumno=null,ultReg=0,estela=[];
function orden(o){fetch('/orden',{method:'POST',body:JSON.stringify(o)})}
function viento(){v_txt.textContent=v_kt.value+' kt de '+v_dir.value+'°';orden({c:'viento',kt:+v_kt.value,dir:+v_dir.value})}
function pintaEjercicios(){let h='',b='';for(const e of catalogo){if(e.bloque!==b){b=e.bloque;h+='<div class="bloque">'+b+'</div>'}
 const m=(E.mejores||{})[e.clave];h+='<div class="ej"><b>'+e.nombre+'</b><small>'+e.objetivo+'</small><div class="fila"><button class="pri" onclick="orden({c:\'ejercicio\',clave:\''+e.clave+'\'})">Iniciar</button><button onclick="orden({c:\'ejercicio\',clave:\''+e.clave+'\',demo:1})">Demostración</button><span class="mejor">'+(m==null?'sin intentos':'mejor '+m)+'</span></div></div>'}
 ejercicios.innerHTML=h}
function pintaMapa(){const c=mapa,g=c.getContext('2d'),W=c.width,H=c.height;g.clearRect(0,0,W,H);
 let r=80;for(const p of estela)r=Math.max(r,Math.abs(p[0])+15,Math.abs(p[1])+15);for(const m of E.marcas||[])r=Math.max(r,Math.abs(m[0])+15,Math.abs(m[1])+15);
 r=Math.max(r,Math.abs(E.a)+15,Math.abs(E.b)+15);const k=Math.min(W,H)/2/r,X=b=>W/2+b*k,Y=a=>H/2-a*k;
 g.strokeStyle='#18232f';g.lineWidth=1;const paso=r>300?100:r>120?50:25;for(let v=-Math.ceil(r/paso)*paso;v<=r;v+=paso){g.beginPath();g.moveTo(X(v),0);g.lineTo(X(v),H);g.stroke();g.beginPath();g.moveTo(0,Y(v));g.lineTo(W,Y(v));g.stroke()}
 for(const m of E.marcas||[]){g.beginPath();g.arc(X(m[1]),Y(m[0]),Math.max(3,m[3]*k),0,7);g.strokeStyle=m[4]==3?'#ff5d4d':m[4]==1||m[4]==4?'#5b6b7b':'#f5b83d';g.lineWidth=2;g.stroke()}
 g.fillStyle='#3fcf7f';g.fillRect(X(0)-5,Y(0)-5,10,10);g.fillStyle='#8b9bab';g.font='12px Segoe UI';g.fillText('CASA',X(0)+9,Y(0)+4);
 if(estela.length>1){g.beginPath();g.moveTo(X(estela[0][1]),Y(estela[0][0]));for(const p of estela)g.lineTo(X(p[1]),Y(p[0]));g.strokeStyle='#35b6e6';g.lineWidth=2;g.stroke()}
 const a=(E.rumbo-E.rumbo_base)*Math.PI/180;g.save();g.translate(X(E.b),Y(E.a));g.rotate(a);g.beginPath();g.moveTo(0,-11);g.lineTo(7,8);g.lineTo(0,4);g.lineTo(-7,8);g.closePath();g.fillStyle='#fff';g.fill();g.restore();
 g.fillStyle='#8b9bab';g.fillText('adelante ↑   cuadrícula '+paso+' m',10,H-10)}
function pintaRegistro(){fetch('/registros').then(r=>r.json()).then(L=>{let h='<table><tr><th>Fecha</th><th>Ejercicio</th><th>Nota</th><th>Resultado</th><th>Tiempo</th></tr>';
 for(const x of L.slice(0,14))h+='<tr><td>'+x.fecha+'</td><td>'+x.nombre+(x.demo?' (demostración)':'')+'</td><td>'+x.nota+'</td><td class="'+(x.aprobado?'ok':'no')+'">'+(x.aprobado?'Aprobado':'No aprobado'+(x.motivo?': '+x.motivo:''))+'</td><td>'+x.duracion+' s</td></tr>';
 registro.innerHTML=L.length?h+'</table>':'<span style="color:var(--tenue)">Sin vuelos registrados.</span>'})}
function tic(){fetch('/estado').then(r=>r.json()).then(e=>{E=e;enlace.textContent='simulador conectado · alumno: '+(e.alumno||'—');
 if(!catalogo){catalogo=e.catalogo;if(document.activeElement!==alumno)alumno.value=e.alumno||''}
 pintaEjercicios();
 d_modo.textContent=e.modo;d_bat.textContent=e.bateria.toFixed(0)+' %';d_alto.textContent=e.alto.toFixed(1)+' m';d_casa.textContent=e.casa_m.toFixed(0)+' m';
 d_vel.textContent=e.vel.toFixed(1)+' m/s';d_vz.textContent=(e.vz>=0?'+':'')+e.vz.toFixed(1)+' m/s';d_rumbo.textContent=e.rumbo.toFixed(0)+'°';d_t.textContent=e.t_ej.toFixed(0)+' s';
 b_cong.className=e.congelado?'on':'';b_cong.textContent=e.congelado?'Reanudar':'Congelar';
 let h='';for(const k in FALLAS)h+='<button class="'+(e.fallas[k]?'on':'')+'" onclick="orden({c:\'falla\',f:\''+k+'\'})">'+FALLAS[k]+'</button>';fallas.innerHTML=h;
 linea.textContent=(e.ejercicio?e.ejercicio+(e.demo?' (demostración)':'')+' — ':'Vuelo libre')+(e.linea||'');aviso.textContent=e.aviso||'';
 if(e.t_ej<0.6)estela=[];if(estela.length<(e.traza||[]).length)estela=e.traza.slice();estela.push([e.a,e.b]);if(estela.length>4000)estela.shift();pintaMapa();
 if(e.resultado){let r=e.resultado,t='<div class="res"><span class="nota" style="color:'+(r.aprobado?'var(--bien)':'var(--mal)')+'">'+r.nota+'</span> '+(r.aprobado?'APROBADO':'NO APROBADO')+(r.motivo?' — '+r.motivo:'')+'<table>';
  for(const c of r.criterios)t+='<tr><td>'+c[0]+'</td><td>'+c[1]+'</td><td class="'+(c[2]?'ok':'no')+'">'+(c[2]?'cumple':'no cumple')+'</td></tr>';resultado.innerHTML=t+'</table></div>'}else resultado.innerHTML='';
 if(e.alumno!==ultAlumno||e.n_registros!==ultReg){ultAlumno=e.alumno;ultReg=e.n_registros;pintaRegistro()}
 }).catch(()=>{enlace.textContent='sin conexión con el simulador'})}
setInterval(tic,250);tic();
</script></body></html>
"""


class Instructor:
    def __init__(self, puerto=PUERTO):
        self.puerto = puerto
        self.ordenes = queue.Queue()
        self.estado = {}
        self.registros = lambda: []
        self.candado = threading.Lock()
        self.httpd = None
        self.error = None

    def poner_estado(self, e):
        with self.candado:
            self.estado = e

    def iniciar(self):
        est = self

        class H(BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def _enviar(self, cuerpo, tipo):
                self.send_response(200)
                self.send_header("Content-Type", tipo)
                self.send_header("Content-Length", str(len(cuerpo)))
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                self.wfile.write(cuerpo)

            def do_GET(self):
                ruta = urlparse(self.path).path
                if ruta == "/":
                    self._enviar(PAGINA.encode("utf-8"), "text/html; charset=utf-8")
                elif ruta == "/estado":
                    with est.candado:
                        cuerpo = json.dumps(est.estado).encode("utf-8")
                    self._enviar(cuerpo, "application/json")
                elif ruta == "/registros":
                    self._enviar(json.dumps(est.registros()).encode("utf-8"), "application/json")
                else:
                    self.send_error(404)

            def do_POST(self):
                # solo órdenes de la propia página (mismo origen): un sitio web abierto en el navegador no puede mandar
                origen = self.headers.get("Origin")
                if origen is not None and origen not in (f"http://127.0.0.1:{est.puerto}", f"http://localhost:{est.puerto}"):
                    self.send_error(403)
                    return
                n = min(int(self.headers.get("Content-Length", "0") or 0), 4096)
                try:
                    o = json.loads(self.rfile.read(n).decode("utf-8"))
                except ValueError:
                    self.send_error(400)
                    return
                if urlparse(self.path).path == "/orden" and isinstance(o, dict):
                    est.ordenes.put(o)
                    self._enviar(b"{}", "application/json")
                else:
                    self.send_error(404)

        try:
            self.httpd = ThreadingHTTPServer(("127.0.0.1", self.puerto), H)
        except OSError as e:
            self.error = str(e)
            return False
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()
        return True
