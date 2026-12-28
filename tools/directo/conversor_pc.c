/* RivalsConversor.exe: el conversor para Windows en un solo archivo, sin compilador ni Python. Usa el mismo codigo que la consola
   (convierte.c y datos.c) y lleva dentro la VPK publica (vpk.sh), que no tiene codigo ni datos del juego.
   Sale la VPK personal, con el juego ya traducido, y la carpeta data para ux0:. Se compila con conversor_pc.sh. */
#include <windows.h>
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>
#include "convierte.h"
#include "datos.h"
#include "../version.h"
#define DAT "data/rivals/"
#define TMP "trabajo/"
#define CAB 88  /* cabecera de fun.bin: la misma marca que pone la consola en juego.ok (vita_main.c) */

static int pausa = 1; static DWORD t0; static FILE *reg;
static void di(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); fflush(stdout); if (reg) { va_start(a, f); vfprintf(reg, f, a); va_end(a); fflush(reg); } }
static void fin(int r) { if (reg) fclose(reg); if (pausa) { printf("\n  Pulsa Intro para cerrar / Press Enter to close.\n"); fflush(stdout); int c; while ((c = getchar()) != '\n' && c != EOF); } exit(r); }
#define MAL(...) do { di("\n\n  ERROR: "); di(__VA_ARGS__); di("\n"); fin(1); } while (0)

/* ---- progreso ---- */
static const char *const FASE[] = {"Comprobando RivalsofAether.exe", "Preparando el ejecutable", "Traduciendo el juego", "Comprobando el resultado", "Comprobando data.win", "Texturas", "Sonidos", "data.win para la Vita"};
static int fa = -1, ul = -1;
static int av(int f, uint32_t a, uint32_t b) {
    int p = b ? (int)(100ull * a / b) : 100; if (f == fa && p == ul) return 0;
    if (f != fa) { if (fa >= 0) printf("\n"); fa = f; if (reg) fprintf(reg, "%lu s: %s\n", (GetTickCount() - t0) / 1000, FASE[f]); }
    ul = p; printf("\r  %d/8 %-34s %3d %%", f + 1, FASE[f], p); fflush(stdout); return 0;
}
static int av_d(int f, uint32_t a, uint32_t b) { return av(CV_FASES + f, a, b); }

/* ---- la VPK de dentro (zip normal: sin cifrar, sin ZIP64) ---- */
static const uint8_t *Z; static uint32_t ZN;
static uint32_t g4(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t g2(const uint8_t *p) { return p[0] | p[1] << 8; }
static void p4(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void p2(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint32_t zcd, zn;
static void zabre(void) {
    HRSRC h = FindResourceA(0, "VPK", (LPCSTR)RT_RCDATA); if (!h) MAL("al programa le falta la VPK base"); Z = LockResource(LoadResource(0, h)); ZN = SizeofResource(0, h);
    for (uint32_t p = ZN - 22; p; p--) if (g4(Z + p) == 0x06054b50) { zn = g2(Z + p + 10); zcd = g4(Z + p + 16); return; }
    MAL("la VPK base no vale");
}
typedef struct { char n[200]; uint32_t met, crc, c, u; const uint8_t *d; } ent;
static uint32_t zlee(uint32_t p, ent *e) {  /* entrada del indice en p; devuelve la siguiente */
    const uint8_t *q = Z + p; uint32_t l = g2(q + 28); if (g4(q) != 0x02014b50 || l >= sizeof e->n) MAL("la VPK base no vale");
    memcpy(e->n, q + 46, l); e->n[l] = 0; e->met = g2(q + 10); e->crc = g4(q + 16); e->c = g4(q + 20); e->u = g4(q + 24);
    const uint8_t *c = Z + g4(q + 42); e->d = c + 30 + g2(c + 26) + g2(c + 28); return p + 46 + l + g2(q + 30) + g2(q + 32);
}
static uint8_t *zsaca(const char *n, uint32_t *un) {
    ent e; uint32_t p = zcd; for (uint32_t i = 0; i < zn; i++) { p = zlee(p, &e); if (strcmp(e.n, n)) continue;
        uint8_t *b = malloc(e.u + 1); if (!b) MAL("no hay memoria"); *un = e.u;
        if (!e.met) memcpy(b, e.d, e.u);
        else { z_stream z = {0}; inflateInit2(&z, -15); z.next_in = (Bytef *)e.d; z.avail_in = e.c; z.next_out = b; z.avail_out = e.u; int r = inflate(&z, Z_FINISH); inflateEnd(&z); if (r != Z_STREAM_END) MAL("%s no se puede leer", n); }
        if (crc32(0, b, e.u) != e.crc) MAL("%s esta estropeado", n); return b; }
    MAL("falta %s en la VPK base", n); return 0;
}
static uint8_t cd[1 << 16]; static uint32_t cn, on, ne; static FILE *O;
static void sale(const void *p, uint32_t n) { if (n && fwrite(p, 1, n, O) != n) MAL("no se puede escribir la VPK (disco lleno?)"); on += n; }
static void mete(const char *n, uint32_t met, uint32_t crc, uint32_t c, uint32_t u, const uint8_t *d) {
    uint32_t l = (uint32_t)strlen(n), o = on; uint8_t h[30] = {0}; if (cn + 46 + l > sizeof cd) MAL("demasiados archivos");
    p4(h, 0x04034b50); p2(h + 4, 20); p2(h + 8, met); p2(h + 12, 0x21); p4(h + 14, crc); p4(h + 18, c); p4(h + 22, u); p2(h + 26, l); sale(h, 30); sale(n, l); sale(d, c);
    uint8_t *q = cd + cn; memset(q, 0, 46); p4(q, 0x02014b50); p2(q + 4, 20); memcpy(q + 6, h + 4, 24); p4(q + 42, o); memcpy(q + 46, n, l); cn += 46 + l; ne++;
}
static uint8_t *lee(const char *p, uint32_t *n) { FILE *f = fopen(p, "rb"); if (!f) MAL("no se puede abrir %s", p); fseek(f, 0, SEEK_END); *n = (uint32_t)ftell(f); rewind(f); uint8_t *b = malloc(*n + 1); if (!b || fread(b, 1, *n, f) != *n) MAL("no se puede leer %s", p); fclose(f); return b; }
static void vuelca(const char *p, const void *b, uint32_t n) { FILE *f = fopen(p, "wb"); if (!f || fwrite(b, 1, n, f) != n || fclose(f)) MAL("no se puede escribir %s (disco lleno?)", p); }
static void vpk(const char *sal) {
    O = fopen("vpk.t", "wb"); if (!O) MAL("no se puede escribir en la carpeta de salida"); ent e; uint32_t p = zcd;
    for (uint32_t i = 0; i < zn; i++) { p = zlee(p, &e); if (strcmp(e.n, "plantilla.bin")) mete(e.n, e.met, e.crc, e.c, e.u, e.d); }  /* con el juego hecho, la plantilla sobra */
    uint32_t n, m; uint8_t *f = zsaca("fun.bin", &m), *b = lee(TMP "juego.bin", &n); mete("juego.ok", 0, crc32(0, f, CAB), CAB, CAB, f); free(f);
    uLong t = compressBound(n); uint8_t *c = malloc(t); if (!c) MAL("no hay memoria"); z_stream z = {0}; deflateInit2(&z, 6, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY); z.next_in = b; z.avail_in = n; z.next_out = c; z.avail_out = t;
    if (deflate(&z, Z_FINISH) != Z_STREAM_END) MAL("no se puede comprimir"); mete("juego.bin", 8, crc32(0, b, n), z.total_out, n, c); deflateEnd(&z); free(b); free(c);
    uint8_t x[22] = {0}; p4(x, 0x06054b50); p2(x + 8, ne); p2(x + 10, ne); p4(x + 12, cn); p4(x + 16, on); sale(cd, cn); sale(x, 22);
    if (fclose(O)) MAL("no se puede escribir la VPK (disco lleno?)"); remove(sal); if (rename("vpk.t", sal)) MAL("no se puede guardar %s", sal);
}

/* ---- la copia de Steam ---- */
static int hay(const char *p) { struct _stat64 s; return !_stat64(p, &s); }
static int vale(const char *d) { char p[600]; snprintf(p, sizeof p, "%s/RivalsofAether.exe", d); if (!hay(p)) return 0; snprintf(p, sizeof p, "%s/data.win", d); return hay(p); }
static int en(const char *raiz, char *d, size_t n) { snprintf(d, n, "%s/steamapps/common/Rivals of Aether", raiz); return vale(d); }
static int busca(char *d, size_t n) {
    static const struct { HKEY h; const char *k, *v; } R[] = {{HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath"}, {HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Valve\\Steam", "InstallPath"}, {HKEY_LOCAL_MACHINE, "SOFTWARE\\Valve\\Steam", "InstallPath"}};
    char r[4][400] = {"C:/Program Files (x86)/Steam"}; int k = 1;
    for (int i = 0; i < 3; i++) { HKEY h; DWORD z = 399; if (RegOpenKeyExA(R[i].h, R[i].k, 0, KEY_READ, &h)) continue; if (!RegQueryValueExA(h, R[i].v, 0, 0, (BYTE *)r[k], &z)) r[k++][z] = 0; RegCloseKey(h); }
    while (k--) { if (en(r[k], d, n)) return 1; char p[500]; snprintf(p, sizeof p, "%s/steamapps/libraryfolders.vdf", r[k]); FILE *f = fopen(p, "rb"); if (!f) continue;
        char l[1000]; while (fgets(l, sizeof l, f)) { char *q = strstr(l, "\"path\""); if (!q || !(q = strchr(q + 6, '"'))) continue; char *w = p; for (q++; *q && *q != '"' && w < p + 400; q++) { *w++ = *q; if (*q == '\\' && q[1] == '\\') q++; } *w = 0; if (en(p, d, n)) { fclose(f); return 1; } }
        fclose(f); }
    return 0;
}
static int saltar(const char *n) {  /* lo que se convierte, y lo que solo sirve en Windows */
    static const char *const N[] = {"data.win", "LOC_ES.txt", "LOC_EN.txt", "LOC_JP.txt", "LOC_RU.txt", 0}; static const char *const X[] = {".dll", ".exp", ".lib", ".bat", 0}; size_t l = strlen(n);
    for (int i = 0; N[i]; i++) if (!_stricmp(n, N[i])) return 1; for (int i = 0; X[i]; i++) if (l > 4 && !_stricmp(n + l - 4, X[i])) return 1; return 0;
}

int main(int n, char **v) {
    char d[500] = "", sal[500] = "", yo[500]; SetConsoleOutputCP(CP_UTF8); t0 = GetTickCount(); const char *arg = 0;
    for (int i = 1; i < n; i++) { if (!strcmp(v[i], "--sin-pausa")) pausa = 0; else if (!strcmp(v[i], "--salida") && i + 1 < n) snprintf(sal, sizeof sal, "%s", v[++i]); else arg = v[i]; }
    di("\n  Rivals of Aether para PS Vita - conversor " RV_VERSION "\n  Usa tu copia de Steam. No descarga ni envia nada. El resultado es solo para ti.\n\n");
    if (arg) { snprintf(d, sizeof d, "%s", arg); if (!vale(d)) { char *q = strrchr(d, '\\'), *w = strrchr(d, '/'); if (w > q) q = w; if (q) *q = 0; } }
    else busca(d, sizeof d);
    while (!vale(d)) { if (!pausa) MAL("no encuentro Rivals of Aether");
        di("  No encuentro Rivals of Aether. Arrastra aqui la carpeta del juego de Steam y pulsa Intro:\n  > "); char l[520]; if (!fgets(l, 500, stdin)) MAL("no encuentro Rivals of Aether");
        char *q = l; while (*q == ' ' || *q == '"') q++; q[strcspn(q, "\"\r\n")] = 0; snprintf(d, sizeof d, "%s", q); }
    if (strlen(d) > 230) MAL("la ruta del juego es demasiado larga"); { char f[500]; if (!_fullpath(f, d, 499)) MAL("ruta no valida"); strcpy(d, f); } for (char *q = d; *q; q++) if (*q == '\\') *q = '/';
    if (!*sal) { GetModuleFileNameA(0, yo, 499); char *q = strrchr(yo, '\\'); if (q) *q = 0; snprintf(sal, sizeof sal, "%.450s\\Rivals para la Vita", yo); }
    _mkdir(sal); if (_chdir(sal)) MAL("no se puede crear la carpeta %s", sal); reg = fopen("registro.txt", "w"); if (!reg) MAL("no se puede escribir en %s", sal);
    _mkdir("data"); _mkdir("data/rivals"); _mkdir("trabajo"); di("  Juego:   %s\n  Salida:  %s\n\n", d, sal);
    ULARGE_INTEGER l; if (GetDiskFreeSpaceExA(0, &l, 0, 0) && l.QuadPart < 1000ull << 20) MAL("hacen falta 1000 MB libres en el disco y hay %u", (unsigned)(l.QuadPart >> 20));
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);

    zabre(); static const char *const T[] = {"fun.bin", "nat.txt", "plantilla.bin"}; for (int i = 0; i < 3; i++) { uint32_t m; char p[60]; uint8_t *b = zsaca(T[i], &m); snprintf(p, sizeof p, TMP "%s", T[i]); vuelca(p, b, m); free(b); }
    char exe[300]; snprintf(exe, sizeof exe, "%s/RivalsofAether.exe", d); strcat(d, "/");
    conv c = {exe, TMP "fun.bin", TMP "nat.txt", TMP "plantilla.bin", TMP "juego.bin", TMP "juego.est", av, ""}; if (convierte(&c)) MAL("%s", c.error);
    datos_c k = {d, DAT, av_d, ""}; if (datos(&k)) MAL("%s", k.error);
    printf("\n"); di("\n  Copiando el resto de archivos del juego...\n"); char p[600]; snprintf(p, sizeof p, "%s*", d); WIN32_FIND_DATAA w; HANDLE h = FindFirstFileA(p, &w); if (h == INVALID_HANDLE_VALUE) MAL("no se puede leer %s", d); int na = 0;
    do { if (w.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || saltar(w.cFileName)) continue; char a[900], b[600]; snprintf(a, sizeof a, "%s%s", d, w.cFileName); snprintf(b, sizeof b, DAT "%s", w.cFileName);
        if (!CopyFileA(a, b, 0)) MAL("no se puede copiar %s (disco lleno?)", w.cFileName); SetFileAttributesA(b, FILE_ATTRIBUTE_NORMAL); na++; } while (FindNextFileA(h, &w)); FindClose(h);
    di("  %d archivos.\n  Creando RivalsVita.vpk...\n", na); vpk("RivalsVita.vpk");
    for (int i = 0; i < 3; i++) { snprintf(p, sizeof p, TMP "%s", T[i]); remove(p); } remove(TMP "juego.bin"); _rmdir("trabajo");
    static const char LEE[] = "\xEF\xBB\xBFRIVALS OF AETHER EN PS VITA " RV_VERSION " - TU COPIA PERSONAL\r\n\r\nSale de tu copia de Steam y lleva codigo y archivos del juego: NO la compartas.\r\n\r\n"
        "1. En la Vita: HENkaku/Enso, VitaShell, los plugins DMR y CapUnlocker, y ur0:data/libshacccg.suprx (se saca con ShaRKBR33D).\r\n   Unos 600 MB libres en ux0:.\r\n2. Copia la carpeta  data  de aqui dentro de ux0: (queda ux0:data/rivals).\r\n3. Copia RivalsVita.vpk a la Vita e instalalo con VitaShell.\r\n4. El primer arranque tarda. L + R + SELECT abre el menu MODS.\r\n\r\n"
        "Tus partidas estan en ux0:data/rivals/home: no borres esa carpeta al actualizar.\r\nPara jugar en red, todas las consolas necesitan la misma version.\r\n\r\n---\r\n\r\n"
        "YOUR PERSONAL COPY - contains game code and files: DO NOT share it.\r\n1. On the Vita: HENkaku/Enso, VitaShell, the DMR and CapUnlocker plugins, and ur0:data/libshacccg.suprx. About 600 MB free on ux0:.\r\n2. Copy the  data  folder into ux0:.\r\n3. Install RivalsVita.vpk with VitaShell.\r\n";
    vuelca("LEEME.txt", LEE, sizeof LEE - 1); unsigned s = (GetTickCount() - t0) / 1000;
    di("\n  LISTO en %u min %02u s.\n  Queda en: %s\n  Los pasos para la Vita estan en LEEME.txt.\n", s / 60, s % 60, sal); if (pausa) ShellExecuteA(0, "open", ".", 0, 0, SW_SHOWNORMAL); fin(0);
}
