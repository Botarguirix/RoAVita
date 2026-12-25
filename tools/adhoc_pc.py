"""«Radio» ad hoc para probar con dos copias de Vita3K en un solo PC (dos copias en ad hoc no pueden compartir el puerto del sistema).
La copia 1 entra en ad hoc de verdad (V3K_RED="adhoc 2"); la 2, por Wi-Fi hacia esta radio (V3K=2 V3K_RED="wifi 2 27992 127.0.0.1:27993").
Aqui se hace de consola vecina en 127.0.0.2: se anuncia como lo hace Vita3K (puerto 3658 + 0x8235, 80 octetos) y se pasan los paquetes.
Uso: python tools/adhoc_pc.py [segundos] [perdida %] [sin_avisos]    sin_avisos: no se anuncia (para la espera agotada)"""
import random, select, socket, sys, time
SYS, GAME = 3658 + 0x8235, 3658 + 27990
seg = float(sys.argv[1]) if len(sys.argv) > 1 else 600
per = float(sys.argv[2]) if len(sys.argv) > 2 else 0
mudo = len(sys.argv) > 3
def sk(ip, p):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind((ip, p)); return s
aire, vecino, aviso = sk("127.0.0.2", GAME), sk("127.0.0.1", 27993), sk("127.0.0.2", SYS + 1)
n = [0, 0, 0]; origen = set(); t0 = t1 = tl = time.time()
while time.time() - t0 < seg:
    t = time.time()
    if not mudo and t - t1 > 1:
        t1 = t; aviso.sendto(socket.inet_aton("127.0.0.2") + bytes(76), ("127.0.0.1", SYS))
    for s in select.select([aire, vecino], [], [], 0.2)[0]:
        try: b, de = s.recvfrom(2048)
        except ConnectionResetError: continue  # Windows avisa asi de un puerto aun cerrado
        if random.random() * 100 < per: n[2] += 1; continue
        if s is aire:
            if de not in origen: origen.add(de); print("ad hoc: llega de", de, len(b), "octetos", flush=True)
            n[0] += 1; vecino.sendto(b, ("127.0.0.1", 27992))
        else: n[1] += 1; aire.sendto(b, ("127.0.0.1", GAME))
    if t - tl > 2: tl = t; print("%4d s  ad hoc->otra %d  otra->ad hoc %d  perdidos %d" % (t - t0, *n), flush=True)
