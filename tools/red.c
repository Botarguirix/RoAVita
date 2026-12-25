/* Partida en red entre dos o mas consolas (o copias del arnes de PC). Cada una ejecuta el juego entero desde el primer paso;
   por la red solo van los 12 bytes del mando de cada jugador, con unos pasos de retardo. Para que todas calculen lo mismo,
   mientras red_on el juego recibe un reloj virtual (1/60 s por paso), una semilla y una fecha comunes (FN en rt_engine.c).
   - Cada paquete repite todo lo que el otro no ha confirmado: una perdida no cuesta un viaje de ida y vuelta.
   - Cada 60 pasos viaja una huella del estado; si no coincide, el registro dice en que paso.
   - Si un jugador calla LOST_MS, su mando se desconecta y los demas siguen solos.
   Diseno tomado de SamuraiGunnVita (motor/src/red.cpp), del mismo autor. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "red.h"
#ifdef __vita__
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/rtc.h>
#define rlog vr_log
#else
#include <winsock2.h>
#include <windows.h>
#define rlog h2_log
#endif
extern void rlog(const char *, ...);

#define MAGIC 0x31415652u   /* "RVA1": cambiarla si cambia el protocolo o la logica del port */
#define HIST 512
#define SEND 60             /* pasos por paquete, como mucho */
#define LOST_MS 10000
#define FIRST_MS 180000     /* la primera vez cada consola carga a su ritmo */
#pragma pack(push, 1)
typedef struct { uint8_t g[12]; } pad_t;
typedef struct { uint32_t magic; uint8_t type; uint32_t id, stamp, echo; } hello_t;                                                          /* 1 */
typedef struct { uint32_t magic; uint8_t type; uint32_t seed; uint64_t date; uint8_t n, delay; uint32_t ids[RED_MAX]; } start_t;             /* 2 */
typedef struct { uint32_t magic; uint8_t type; uint32_t seed; uint8_t who, n; uint32_t from, want[RED_MAX], hstep, hash; pad_t p[SEND]; } step_t; /* 3 */
#pragma pack(pop)
typedef struct { uint32_t ip; uint16_t port; } addr_t;      /* en orden de red */
typedef struct { uint32_t id; addr_t a; double t, rtt; uint32_t stamp; } seen_t;

int red_on; uint32_t red_n, red_seed; static uint32_t magic;
static red_cfg cf; static uint32_t my_id; static uint64_t date0; static addr_t peer_a;
static seen_t seen[8]; static int nseen; static double t_change, t_hello, t_start; static uint32_t last_set;
static int N, me, delay; static uint32_t ids[RED_MAX]; static addr_t to[RED_MAX]; static double heard[RED_MAX]; static int gone[RED_MAX], entered[RED_MAX];
static pad_t P[RED_MAX][HIST]; static uint32_t have[RED_MAX], want[RED_MAX];  /* have: pasos que tengo de cada uno; want: los mios que cada uno ya tiene */
static uint32_t hs[16], hsn[16]; static int desync;
static double w_sum, w_max; static uint32_t w_late, w_n;

/* ---- sistema ---- */
#ifdef __vita__
static int sk = -1;
static double now(void) { return sceKernelGetProcessTimeWide() / 1000.0; }
static void nap(void) { sceKernelDelayThread(300); }
static uint32_t noise(void) { SceRtcTick t; memset(&t, 0, sizeof t); sceRtcGetCurrentTick(&t); return (uint32_t)(t.tick ^ (t.tick >> 32)) * 2654435761u ^ (uint32_t)sceKernelGetProcessTimeWide() * 16777619u; }
static uint64_t sys_date(void) { SceRtcTick t; memset(&t, 0, sizeof t); sceRtcGetCurrentTick(&t); return (t.tick - 50491123200000000ull) * 10ull; }  /* microsegundos desde el ano 1 -> centenas de ns desde 1601 */
static uint16_t hs16(int p) { return sceNetHtons((uint16_t)p); }
static uint32_t ip_of(const char *s) { SceNetInAddr v; memset(&v, 0, sizeof v); sceNetInetPton(SCE_NET_AF_INET, s, &v); return v.s_addr; }
static void sk_close(void) { if (sk >= 0) sceNetSocketClose(sk); sk = -1; }
/* En ad hoc los juegos usan sockets P2P: el puerto es siempre el 3658 y lo que distingue al programa es el puerto virtual. addr_t.port guarda ese puerto virtual. */
static void sk_addr(SceNetSockaddrIn *a, uint32_t ip, uint16_t port) {
    memset(a, 0, sizeof *a); a->sin_len = sizeof *a; a->sin_family = SCE_NET_AF_INET; a->sin_addr.s_addr = ip;
    if (cf.adhoc) { a->sin_port = hs16(SCE_NET_ADHOC_PORT); a->sin_vport = port; } else a->sin_port = port;
}
static int sk_open(void) {
    sk = sceNetSocket("rivals", SCE_NET_AF_INET, cf.adhoc ? SCE_NET_SOCK_DGRAM_P2P : SCE_NET_SOCK_DGRAM, 0); if (sk < 0) { rlog("red: sceNetSocket %08x\n", (unsigned)sk); return sk; }
    int one = 1; sceNetSetsockopt(sk, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof one); sceNetSetsockopt(sk, SCE_NET_SOL_SOCKET, SCE_NET_SO_BROADCAST, &one, sizeof one);
    SceNetSockaddrIn a; sk_addr(&a, 0, hs16(cf.port));
    int r = sceNetBind(sk, (SceNetSockaddr *)&a, sizeof a); if (r < 0) { rlog("red: sceNetBind %08x\n", (unsigned)r); sk_close(); } return r;
}
static int sk_send(addr_t d, const void *p, int n) {
    SceNetSockaddrIn a; sk_addr(&a, d.ip, d.port);
    return sceNetSendto(sk, p, n, 0, (SceNetSockaddr *)&a, sizeof a);
}
static int sk_recv(addr_t *d, void *p, int n) {
    SceNetSockaddrIn a; unsigned l = sizeof a; memset(&a, 0, sizeof a); int r = sceNetRecvfrom(sk, p, n, 0, (SceNetSockaddr *)&a, &l);
    d->ip = a.sin_addr.s_addr; d->port = cf.adhoc ? a.sin_vport : a.sin_port; return r;
}
#else
static SOCKET sk = INVALID_SOCKET;
static double now(void) { LARGE_INTEGER a, f; QueryPerformanceCounter(&a); QueryPerformanceFrequency(&f); return a.QuadPart * 1000.0 / f.QuadPart; }
static void nap(void) { Sleep(0); }
static uint32_t noise(void) { LARGE_INTEGER a; QueryPerformanceCounter(&a); return (uint32_t)a.QuadPart * 2654435761u ^ GetCurrentProcessId() * 16777619u; }
static uint64_t sys_date(void) { FILETIME f; GetSystemTimeAsFileTime(&f); return (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime; }
static uint16_t hs16(int p) { return htons((uint16_t)p); }
static uint32_t ip_of(const char *s) { return inet_addr(s); }
static void sk_close(void) { if (sk != INVALID_SOCKET) closesocket(sk); sk = INVALID_SOCKET; }
static int sk_open(void) {
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); sk = socket(AF_INET, SOCK_DGRAM, 0); u_long nb = 1; ioctlsocket(sk, FIONBIO, &nb);
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((uint16_t)cf.port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  /* el arnes de PC es solo para pruebas: no se asoma a la red */
    if (bind(sk, (struct sockaddr *)&a, sizeof a)) { rlog("red: bind %d\n", WSAGetLastError()); sk_close(); return -1; } return 0;
}
static int sk_send(addr_t d, const void *p, int n) { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = d.port; a.sin_addr.s_addr = d.ip; return sendto(sk, p, n, 0, (struct sockaddr *)&a, sizeof a); }
static int sk_recv(addr_t *d, void *p, int n) {
    for (;;) { struct sockaddr_in a; int l = sizeof a, r = recvfrom(sk, p, n, 0, (struct sockaddr *)&a, &l);
        if (r < 0 && WSAGetLastError() == WSAECONNRESET) continue;  /* Windows avisa asi de un puerto cerrado */
        d->ip = a.sin_addr.s_addr; d->port = a.sin_port; return r; }
}
#endif
static void tx(addr_t d, const void *p, int n) {
    static uint32_t rnd = 1; rnd = rnd * 1103515245u + 12345u; if (cf.loss && (int)((rnd >> 16) % 100) < cf.loss) return;
    int r = sk_send(d, p, n); static int warn; if (r < 0 && warn++ < 5) rlog("red: envio fallido %08x\n", (unsigned)r);
}

int red_pc_lo, red_pc_hi;  /* solo pruebas en PC: puertos de las copias, en vez del aviso a toda la red */
/* ---- sala ---- */
int red_open(const red_cfg *c) {
    cf = *c; magic = MAGIC ^ c->data ^ (uint32_t)c->players * 0x01000193u;  /* una sala de 4 no se mezcla con una de 2 */ my_id = noise(); if (!my_id) my_id = 1; nseen = 0; t_change = now(); t_hello = t_start = 0; last_set = 0; memset(&peer_a, 0, sizeof peer_a);
    if (cf.peer) { char b[64]; snprintf(b, sizeof b, "%s", cf.peer); char *q = strchr(b, ':'); int p = cf.port; if (q) { *q = 0; p = atoi(q + 1); } peer_a.ip = ip_of(b); peer_a.port = hs16(p); }
    return sk_open();
}
void red_cancel(void) { sk_close(); }
static void say_hello(void) {
    hello_t h = {magic, 1, my_id, (uint32_t)now(), 0};
    if (cf.peer) { h.echo = nseen ? seen[0].stamp : 0; tx(peer_a, &h, sizeof h); return; }
#ifdef __vita__
    addr_t all = {0xFFFFFFFFu, hs16(cf.port)}; tx(all, &h, sizeof h);
#else
    for (int p = red_pc_lo; p && p <= red_pc_hi; p++) if (p != cf.port) { addr_t a = {ip_of("127.0.0.1"), hs16(p)}; tx(a, &h, sizeof h); }
#endif
    for (int i = 0; i < nseen; i++) { h.echo = seen[i].stamp; tx(seen[i].a, &h, sizeof h); }
#ifdef __vita__
    if (cf.adhoc) {
        /* Una tabla con 80 octetos por consola y la IP al principio; el primer dato es CUANTAS caben y vuelve con cuantas hay (como lo usan los juegos, segun Vita3K; el VitaSDK lo declara de otra forma) */
        static struct { uint32_t ip; uint8_t rest[76]; } pi[16]; unsigned l = 16; static int last = -99999; int k = 0, r = sceNetCtlAdhocGetPeerList(&l, pi); h.echo = 0;
        for (; r >= 0 && k < (int)l && k < 16; k++) if (pi[k].ip) { addr_t a = {pi[k].ip, hs16(cf.port)}; tx(a, &h, sizeof h); }
        int e = r < 0 ? r : k; if (e != last) { last = e; rlog("red: consolas en la red ad hoc: %d (%08x)\n", k, (unsigned)r); }
    }
#endif
}
static int begin(uint32_t seed, uint64_t date, int n, int d, const uint32_t *id) {
    int m = -1; addr_t t[RED_MAX]; memset(t, 0, sizeof t);
    for (int k = 0; k < n; k++) { if (id[k] == my_id) { m = k; continue; } int j = 0; while (j < nseen && seen[j].id != id[k]) j++; if (j == nseen) return 0; t[k] = seen[j].a; }
    if (m < 0) return 0;
    red_seed = seed; date0 = date; N = n; me = m; delay = d; memcpy(ids, id, n * 4); memcpy(to, t, sizeof to);
    memset(P, 0, sizeof P); memset(hsn, 0xFF, sizeof hsn); memset(gone, 0, sizeof gone); memset(entered, 0, sizeof entered); desync = 0;
    for (int k = 0; k < RED_MAX; k++) { have[k] = want[k] = (uint32_t)d; heard[k] = now() + FIRST_MS - LOST_MS; }
    red_n = 0; red_on = 1; w_sum = w_max = 0; w_late = w_n = 0;
    rlog("red: empieza con %d jugadores; soy el %d; semilla %08x; retardo %d pasos\n", N, me + 1, (unsigned)seed, delay);
    return 1;
}
static start_t st;
int red_lobby(char *text, int max) {
    double t = now(); char b[1500]; addr_t d; int r;
    if (t - t_hello > 100) { t_hello = t; say_hello(); }
    while ((r = sk_recv(&d, b, sizeof b)) > 0) {
        if (r == (int)sizeof(hello_t)) {
            hello_t h; memcpy(&h, b, sizeof h); if (h.magic != magic || h.type != 1 || h.id == my_id) continue;
            int j = 0; while (j < nseen && seen[j].id != h.id) j++;
            if (j == nseen) { if (nseen == 8) continue; nseen++; memset(&seen[j], 0, sizeof seen[j]); seen[j].id = h.id; }
            seen[j].a = d; seen[j].t = t; seen[j].stamp = h.stamp;
            if (h.echo) { double q = (double)(uint32_t)((uint32_t)t - h.echo); if (q < 2000) seen[j].rtt = seen[j].rtt ? seen[j].rtt * 0.8 + q * 0.2 : q; }  /* con el tiempo hasta su saludo: cota alta */
        } else if (r == (int)sizeof(start_t)) {
            start_t s; memcpy(&s, b, sizeof s); if (s.magic != magic || s.type != 2 || s.n < 2 || s.n > RED_MAX || !s.delay || s.delay > 20) continue;
            if (begin(s.seed, s.date, s.n, s.delay, s.ids)) return 1;
        }
    }
    for (int j = 0; j < nseen;) if (t - seen[j].t > 3000) seen[j] = seen[--nseen]; else j++;
    uint32_t id[9]; int n = 1; id[0] = my_id; for (int j = 0; j < nseen; j++) id[n++] = seen[j].id;
    for (int i = 1; i < n; i++) for (int j = i; j && id[j] < id[j - 1]; j--) { uint32_t q = id[j]; id[j] = id[j - 1]; id[j - 1] = q; }
    uint32_t s = 0; for (int i = 0; i < n; i++) s = s * 31 + id[i]; if (s != last_set) { last_set = s; t_change = t; }
    if (n > cf.players) n = cf.players;
    if (text) { if (n < cf.players) snprintf(text, max, "%d / %d", n, cf.players); else snprintf(text, max, "%d / %d  -  %d ms", n, cf.players, nseen ? (int)seen[0].rtt : 0); }
    if (n == cf.players && id[0] == my_id && t - t_change > 2500) {  /* el de numero mas bajo reparte; red_step repite el aviso a quien falte */
        double q = 0; for (int j = 0; j < nseen; j++) if (seen[j].rtt > q) q = seen[j].rtt;
        q -= 100; if (q < 0) q = 0;  /* el eco espera al siguiente saludo: hasta 100 ms de mas */
        int dl = cf.delay ? cf.delay : 2 + (int)((q / 2 + 8) / 16.7); if (dl < 3 && !cf.delay) dl = 3; if (dl > 12) dl = 12;
        memset(&st, 0, sizeof st); st.magic = magic; st.type = 2; st.seed = noise() | 1u; st.date = sys_date(); st.n = (uint8_t)n; st.delay = (uint8_t)dl; memcpy(st.ids, id, n * 4);
        if (!begin(st.seed, st.date, n, dl, id)) return 0;
        for (int i = 0; i < 40; i++) { for (int k = 1; k < N; k++) { hello_t h = {magic, 1, my_id, (uint32_t)now(), 0}; tx(to[k], &h, sizeof h); tx(to[k], &st, sizeof st); } for (double u = now(); now() - u < 40;) nap(); }  /* despues viene la carga, que no atiende la red */
        return 1;
    }
    return 0;
}

/* ---- partida ---- */
static void send_steps(void) {
    for (int k = 0; k < N; k++) if (k != me && !gone[k]) {
        if (!entered[k]) { if (!me) tx(to[k], &st, sizeof st); hello_t h = {magic, 1, my_id, (uint32_t)now(), 0}; tx(to[k], &h, sizeof h); }
        step_t m; memset(&m, 0, sizeof m - sizeof m.p); m.magic = magic; m.type = 3; m.seed = red_seed; m.who = (uint8_t)me; m.from = want[k];
        uint32_t c = have[me] - want[k]; if (c > SEND) c = SEND; m.n = (uint8_t)c; for (uint32_t i = 0; i < c; i++) m.p[i] = P[me][(want[k] + i) % HIST];
        memcpy(m.want, have, sizeof m.want);
        int h = 0; for (int i = 1; i < 16; i++) if (hsn[i] != 0xFFFFFFFFu && (hsn[h] == 0xFFFFFFFFu || hsn[i] > hsn[h])) h = i;
        m.hstep = hsn[h]; m.hash = hs[h]; tx(to[k], &m, (int)(sizeof m - (SEND - c) * sizeof(pad_t)));
    }
}
static void recv_steps(void) {
    char b[1500]; addr_t d; int r; const int head = (int)(sizeof(step_t) - SEND * sizeof(pad_t));
    while ((r = sk_recv(&d, b, sizeof b)) > 0) {
        if (r < head || r > (int)sizeof(step_t)) continue;
        step_t m; memcpy(&m, b, r); int k = m.who;
        if (m.magic != magic || m.type != 3 || m.seed != red_seed || k >= N || k == me || gone[k] || m.n > SEND || r != head + m.n * (int)sizeof(pad_t)) continue;
        if (d.ip != to[k].ip) continue; to[k].port = d.port;  /* un router puede cambiar el puerto */
        entered[k] = 1; heard[k] = now();
        if (m.want[me] > want[k] && m.want[me] <= have[me]) want[k] = m.want[me];
        for (uint32_t i = 0; i < m.n; i++) if (m.from + i == have[k] && have[k] < red_n + HIST / 2) P[k][have[k]++ % HIST] = m.p[i];
        if (m.hstep != 0xFFFFFFFFu) for (int i = 0; i < 16; i++) if (hsn[i] == m.hstep && hs[i] != m.hash && !desync) { desync = 1; rlog("red: DESINCRONIZADO con el jugador %d en el paso %u (%08x, %08x)\n", k + 1, (unsigned)m.hstep, (unsigned)hs[i], (unsigned)m.hash); }
    }
}
/* Entrada directa a la seleccion: desde el arranque, X lleva a titulo, menu, Local y Versus (son las opciones marcadas al
   empezar, con las partidas en red siempre vacias). Se pulsa por el mando 1 hasta llegar y luego una vez por cada uno de los
   demas, que asi quedan unidos. Todo sale del numero de paso y del estado del juego, iguales en todas las consolas: no hay que
   mandarlo por la red. Mientras tanto no se atienden los mandos. */
int red_auto; static uint32_t auto_css; static pad_t auto_p[RED_MAX];
extern int rt_css(void);
static void auto_step(void) {
    memset(auto_p, 0, sizeof auto_p);
    if (!auto_css && rt_css()) { auto_css = red_n; rlog("red: en la seleccion de personaje, paso %u\n", (unsigned)red_n); }
    if (!auto_css) { if (red_n > 300 && red_n % 50 < 6) auto_p[0].g[1] = 0x10; }
    else { uint32_t t = red_n - auto_css; for (int k = 1; k < N; k++) if (t >= 40u + 40u * k && t < 46u + 40u * k) auto_p[k].g[1] = 0x10; if (t > 80u + 40u * N) red_auto = 0; }
    if (red_n > 7200) { red_auto = 0; rlog("red: no se ha llegado a la seleccion; se sigue a mano\n"); }
}
double red_wait_ms;  /* lo que se espero al otro en el ultimo paso */
void red_step(const uint8_t local[12], uint32_t hash) {
    if (!red_on) return;
    static int first = 1; if (first) first = 0; else red_n++;
    if (red_n % 60 == 0) { int i = red_n / 60 % 16; hs[i] = hash; hsn[i] = red_n; }
    if (have[me] == red_n + (uint32_t)delay) memcpy(P[me][have[me]++ % HIST].g, local, 12);
    recv_steps(); send_steps();
    double t0 = now(), rep = t0;
    for (;;) {
        int miss = 0; double t = now();
        for (int k = 0; k < N; k++) if (k != me && !gone[k] && have[k] <= red_n) {
            if (t - heard[k] > LOST_MS) { gone[k] = 1; rlog("red: se ha perdido al jugador %d en el paso %u\n", k + 1, (unsigned)red_n); } else miss = 1;
        }
        if (!miss) break;
        nap(); recv_steps(); if (now() - rep > 15) { rep = now(); send_steps(); }
    }
    if (red_auto) auto_step();
    double w = now() - t0; red_wait_ms = w; if (red_n > 300) { w_sum += w; if (w > w_max) w_max = w; w_late += w > 5; w_n++; }
    if (red_n % 1200 == 1199 && w_n) { rlog("red: paso %u, espera media %.2f ms, peor %.1f, mas de 5 ms: %u de %u%s\n", (unsigned)red_n, w_sum / w_n, w_max, (unsigned)w_late, (unsigned)w_n, desync ? ", DESINCRONIZADO" : ", huellas iguales"); w_sum = w_max = 0; w_late = w_n = 0; }
}
int red_pad(int k, uint8_t g[12]) { if (k < 0 || k >= N || gone[k]) return 0; if (red_auto) { memcpy(g, auto_p[k].g, 12); return 1; } memcpy(g, P[k][red_n % HIST].g, 12); return 1; }
uint64_t red_us(void) { return 1000000ull + (uint64_t)red_n * 1000000ull / 60ull; }
uint64_t red_filetime(void) { return (date0 ? date0 : 134100000000000000ull) + (uint64_t)red_n * 10000000ull / 60ull; }
int red_me(void) { return me; } int red_players(void) { return N; } int red_desync(void) { return desync; }
int red_alone(void) { for (int k = 0; k < N; k++) if (k != me && !gone[k]) return 0; return 1; }
