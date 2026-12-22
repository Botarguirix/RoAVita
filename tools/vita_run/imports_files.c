/* Capa nativa de la Vita: archivos de KERNEL32 (roadmap 3.1) sobre sceIo, la tabla de
   identificadores y la traduccion de rutas. El juego cree estar en C:\Rivals\ (GetModuleFileNameW);
   sus archivos (data.win, audiogroup*.dat, LOC_*.txt...) estan en ux0:data/rivals/. Las rutas de
   guardado (C:\Users\...\AppData\Local\RivalsofAether\...) van a ux0:data/rivals/home/... */
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include "vr.h"
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>

#define NH 512
static vr_handle handles[NH];
uint32_t vr_handle_new(int type) {
    for (int i = 1; i < NH; i++)
        if (handles[i].type == VH_FREE) { memset(&handles[i], 0, sizeof handles[i]); handles[i].type = type; return 0x1000u + 4u * (uint32_t)i; }
    vr_log("tabla de identificadores llena\n");
    return 0;
}
vr_handle *vr_handle_get(uint32_t h, int type) {
    uint32_t i = (h - 0x1000u) >> 2;
    if (h < 0x1000u || (h & 3) || i >= NH || handles[i].type == VH_FREE) return NULL;
    if (type && handles[i].type != type) return NULL;
    return &handles[i];
}
void vr_handle_free(uint32_t h) { vr_handle *v = vr_handle_get(h, 0); if (v) v->type = VH_FREE; }

void vr_w2a(uint32_t w, char *out, int max) {
    int i = 0;
    if (w) for (const uint16_t *s = P(w); *s && i < max - 1; s++) out[i++] = *s < 256 ? (char)*s : '?';
    out[i] = 0;
}
void vr_a2w(const char *a, uint32_t w, int max) {
    int i = 0;
    for (; a[i] && i < max - 1; i++) ((uint16_t *)P(w))[i] = (uint8_t)a[i];
    ((uint16_t *)P(w))[i] = 0;
}
void vr_path(const char *win, char *out, int max) {
    char t[512]; int k = 0;
    for (const char *s = win; *s && k < 511; s++) t[k++] = *s == '\\' ? '/' : *s;
    t[k] = 0;
    const char *p = t;
    if (!strncmp(p, "//?/", 4)) p += 4;
    if (isalpha((unsigned char)p[0]) && p[1] == ':') {
        p += 2; if (*p == '/') p++;
        if (!strncasecmp(p, "Rivals/", 7)) p += 7;
        else if (!strcasecmp(p, "Rivals")) p += 6;
        else { extern int vr_red_home; snprintf(out, max, "ux0:data/rivals/%s/%s", vr_red_home ? "home_red" : "home", p); return; }
    }
    while (p[0] == '.' && p[1] == '/') p += 2;
    snprintf(out, max, "ux0:data/rivals/%s", p);
    /* Windows acepta "carpeta\" con barra final; sceIo no: se quita */
    for (size_t n = strlen(out); n > 16 && out[n - 1] == '/'; n--) out[n - 1] = 0;
}

static void mkdirs(const char *path) {  /* crea las carpetas de una ruta (para home/) */
    char b[512]; snprintf(b, sizeof b, "%s", path);
    for (char *s = b + 9; *s; s++) if (*s == '/') { *s = 0; sceIoMkdir(b, 0777); *s = '/'; }
}

/* CreateFileW(nombre, acceso, compartir, seguridad, disposicion, flags, plantilla) */
IMP(KERNEL32, CreateFileW) {
    UNUSED_REGS; FIRST("CreateFileW");
    char wn[512], vp[512]; vr_w2a(ARG(0), wn, sizeof wn);
    if (!wn[0]) { vr_last_error = 3; RET(7, 0xFFFFFFFFu); }
    /* SACRIFICIO de memoria (roadmap 3.6/3.10): los grupos de audio 2-4 (128 MB que GameMaker carga
       enteros) "no existen"; el juego sigue sin musica ni efectos hasta tener audio en streaming */
    { const char *b = strrchr(wn, '\\'); b = b ? b + 1 : wn;
      if (!strncasecmp(b, "audiogroup", 10) && b[10] >= '2' && b[10] <= '9') {
          static int once; if (!once++) vr_log("  audio desactivado (memoria): %s y siguientes no se cargan\n", b);
          vr_last_error = 2; RET(7, 0xFFFFFFFFu);
      } }
    vr_path(wn, vp, sizeof vp);
    uint32_t acc = ARG(1), disp = ARG(4);
    int fl = (acc & 0x40000000u) ? ((acc & 0x80000000u) ? SCE_O_RDWR : SCE_O_WRONLY) : SCE_O_RDONLY;
    switch (disp) {
    case 1: fl |= SCE_O_CREAT | SCE_O_EXCL; break;   /* CREATE_NEW */
    case 2: fl |= SCE_O_CREAT | SCE_O_TRUNC; break;  /* CREATE_ALWAYS */
    case 4: fl |= SCE_O_CREAT; break;                /* OPEN_ALWAYS */
    case 5: fl |= SCE_O_TRUNC; break;                /* TRUNCATE_EXISTING */
    }
    if (fl & SCE_O_CREAT) mkdirs(vp);
    SceUID fd = sceIoOpen(vp, fl, 0666);
    vr_log("  CreateFileW(%s) -> %s: %s\n", wn, vp, fd >= 0 ? "ok" : "no existe");
    if (fd < 0) { vr_last_error = (fl & SCE_O_EXCL) ? 80 : 2; RET(7, 0xFFFFFFFFu); }  /* ERROR_FILE_EXISTS / NOT_FOUND */
    uint32_t h = vr_handle_new(VH_FILE);
    vr_handle_get(h, VH_FILE)->fd = fd;
    vr_last_error = 0;
    RET(7, h);
}
IMP(KERNEL32, ReadFile) {
    UNUSED_REGS; FIRST("ReadFile");
    vr_handle *v = vr_handle_get(ARG(0), VH_FILE);
    if (!v) { if (ARG(3)) ST32(ARG(3), 0); vr_last_error = 6; RET(5, 0); }
    int r = sceIoRead(v->fd, P(ARG(1)), ARG(2));
    if (ARG(3)) ST32(ARG(3), r > 0 ? (uint32_t)r : 0);
    RET(5, r >= 0);
}
IMP(KERNEL32, WriteFile);  /* imports_kernel32_b.c: consola; archivos aqui */
uint32_t vr_file_write(uint32_t h, uint32_t buf, uint32_t n, uint32_t done) {
    vr_handle *v = vr_handle_get(h, VH_FILE);
    if (!v) return 0;
    int r = sceIoWrite(v->fd, P(buf), n);
    if (done) ST32(done, r > 0 ? (uint32_t)r : 0);
    return r >= 0;
}
/* SetFilePointerEx(h, distancia baja, alta, nueva posicion, metodo) */
IMP(KERNEL32, SetFilePointerEx) {
    UNUSED_REGS; FIRST("SetFilePointerEx");
    vr_handle *v = vr_handle_get(ARG(0), VH_FILE);
    if (!v) { vr_last_error = 6; RET(5, 0); }
    int64_t d = (int64_t)((uint64_t)ARG(1) | ((uint64_t)ARG(2) << 32));
    SceOff r = sceIoLseek(v->fd, d, (int)ARG(4));  /* FILE_BEGIN/CURRENT/END = SEEK_SET/CUR/END */
    if (r < 0) { vr_last_error = 131; RET(5, 0); }
    if (ARG(3)) { ST32(ARG(3), (uint32_t)r); ST32(ARG(3) + 4, (uint32_t)((uint64_t)r >> 32)); }
    RET(5, 1);
}
IMP(KERNEL32, GetFileSizeEx) {
    UNUSED_REGS; FIRST("GetFileSizeEx");
    vr_handle *v = vr_handle_get(ARG(0), VH_FILE);
    if (!v) { vr_last_error = 6; RET(2, 0); }
    SceOff cur = sceIoLseek(v->fd, 0, SCE_SEEK_CUR), end = sceIoLseek(v->fd, 0, SCE_SEEK_END);
    sceIoLseek(v->fd, cur, SCE_SEEK_SET);
    ST32(ARG(1), (uint32_t)end); ST32(ARG(1) + 4, (uint32_t)((uint64_t)end >> 32));
    RET(2, 1);
}
IMP(KERNEL32, SetEndOfFile) {
    UNUSED_REGS; FIRST("SetEndOfFile");
    vr_handle *v = vr_handle_get(ARG(0), VH_FILE);
    if (!v) RET(1, 0);
    SceOff cur = sceIoLseek(v->fd, 0, SCE_SEEK_CUR);
    SceIoStat st; memset(&st, 0, sizeof st); st.st_size = cur;
    sceIoChstatByFd(v->fd, &st, SCE_CST_SIZE);
    RET(1, 1);
}
IMP(KERNEL32, GetFileInformationByHandle) {
    UNUSED_REGS; FIRST("GetFileInformationByHandle");
    vr_handle *v = vr_handle_get(ARG(0), VH_FILE);
    if (!v) RET(2, 0);
    SceIoStat st; sceIoGetstatByFd(v->fd, &st);
    uint8_t *o = P(ARG(1)); memset(o, 0, 52);  /* BY_HANDLE_FILE_INFORMATION */
    ST32(ARG(1), 0x80); ST32(ARG(1) + 36, (uint32_t)((uint64_t)st.st_size >> 32)); ST32(ARG(1) + 32, (uint32_t)st.st_size);
    ST32(ARG(1) + 40, 1);
    RET(2, 1);
}

/* Atributos y carpetas */
static uint32_t attrs_of(const char *vp, SceIoStat *st) {
    if (sceIoGetstat(vp, st) < 0) return 0xFFFFFFFFu;
    return SCE_S_ISDIR(st->st_mode) ? 0x10u : 0x80u;  /* DIRECTORY / NORMAL */
}
IMP(KERNEL32, GetFileAttributesW) {
    UNUSED_REGS; FIRST("GetFileAttributesW");
    char wn[512], vp[512]; vr_w2a(ARG(0), wn, sizeof wn);
    if (!wn[0]) { vr_last_error = 3; RET(1, 0xFFFFFFFFu); }  /* ruta vacia: en Windows falla */
    vr_path(wn, vp, sizeof vp);
    SceIoStat st; uint32_t a = attrs_of(vp, &st);
    if (a == 0xFFFFFFFFu) vr_last_error = 2;
    vr_log("  GetFileAttributesW(%s) = %x\n", wn, (unsigned)a);
    RET(1, a);
}
IMP(KERNEL32, GetFileAttributesExW) {
    UNUSED_REGS; FIRST("GetFileAttributesExW");
    char wn[512], vp[512]; vr_w2a(ARG(0), wn, sizeof wn);
    if (!wn[0]) { vr_last_error = 3; RET(3, 0); }
    vr_path(wn, vp, sizeof vp);
    SceIoStat st; uint32_t a = attrs_of(vp, &st);
    vr_log("  GetFileAttributesExW(%s) = %x\n", wn, (unsigned)a);
    if (a == 0xFFFFFFFFu) { vr_last_error = 2; RET(3, 0); }
    memset(P(ARG(2)), 0, 36);  /* WIN32_FILE_ATTRIBUTE_DATA */
    ST32(ARG(2), a); ST32(ARG(2) + 28, (uint32_t)((uint64_t)st.st_size >> 32)); ST32(ARG(2) + 32, (uint32_t)st.st_size);
    RET(3, 1);
}
IMP(KERNEL32, SetFileAttributesW) { UNUSED_REGS; FIRST("SetFileAttributesW"); RET(2, 1); }
IMP(KERNEL32, CreateDirectoryW) {
    UNUSED_REGS; FIRST("CreateDirectoryW");
    char wn[512], vp[512]; vr_w2a(ARG(0), wn, sizeof wn); vr_path(wn, vp, sizeof vp);
    mkdirs(vp);
    int r = sceIoMkdir(vp, 0777);
    if (r < 0) vr_last_error = 183;  /* ERROR_ALREADY_EXISTS */
    RET(2, r >= 0);
}
IMP(KERNEL32, RemoveDirectoryW) {
    UNUSED_REGS; FIRST("RemoveDirectoryW");
    char wn[512], vp[512]; vr_w2a(ARG(0), wn, sizeof wn); vr_path(wn, vp, sizeof vp);
    RET(1, sceIoRmdir(vp) >= 0);
}
IMP(KERNEL32, DeleteFileW) {
    UNUSED_REGS; FIRST("DeleteFileW");
    char wn[512], vp[512]; vr_w2a(ARG(0), wn, sizeof wn); vr_path(wn, vp, sizeof vp);
    int r = sceIoRemove(vp);
    if (r < 0) vr_last_error = 2;
    RET(1, r >= 0);
}
IMP(KERNEL32, MoveFileExW) {
    UNUSED_REGS; FIRST("MoveFileExW");
    char a[512], b[512], va[512], vb[512];
    vr_w2a(ARG(0), a, sizeof a); vr_w2a(ARG(1), b, sizeof b); vr_path(a, va, sizeof va); vr_path(b, vb, sizeof vb);
    if (ARG(2) & 1) sceIoRemove(vb);  /* MOVEFILE_REPLACE_EXISTING */
    RET(3, sceIoRename(va, vb) >= 0);
}
IMP(KERNEL32, MoveFileA) {
    UNUSED_REGS; FIRST("MoveFileA");
    char va[512], vb[512]; vr_path(P(ARG(0)), va, sizeof va); vr_path(P(ARG(1)), vb, sizeof vb);
    RET(2, sceIoRename(va, vb) >= 0);
}
IMP(KERNEL32, GetDriveTypeW) { UNUSED_REGS; FIRST("GetDriveTypeW"); RET(1, 3); }  /* DRIVE_FIXED */
/* GetFullPathNameW(nombre, cch, buffer, parte): relativas respecto a C:\Rivals */
IMP(KERNEL32, GetFullPathNameW) {
    UNUSED_REGS; FIRST("GetFullPathNameW");
    char wn[512], full[600]; vr_w2a(ARG(0), wn, sizeof wn);
    if (isalpha((unsigned char)wn[0]) && wn[1] == ':') snprintf(full, sizeof full, "%s", wn);
    else snprintf(full, sizeof full, "C:\\Rivals\\%s", (wn[0] == '.' && (wn[1] == '\\' || wn[1] == '/')) ? wn + 2 : wn);
    for (char *s = full; *s; s++) if (*s == '/') *s = '\\';
    uint32_t n = (uint32_t)strlen(full);
    if (ARG(1) <= n) RET(4, n + 1);
    vr_a2w(full, ARG(2), (int)ARG(1));
    if (ARG(3)) { char *sl = strrchr(full, '\\'); ST32(ARG(3), ARG(2) + 2u * (uint32_t)(sl ? sl + 1 - full : 0)); }
    RET(4, n);
}
/* ExpandEnvironmentStringsW(src, dst, cch): %LOCALAPPDATA%, %APPDATA%, %USERPROFILE%, %TEMP% */
IMP(KERNEL32, ExpandEnvironmentStringsW) {
    UNUSED_REGS; FIRST("ExpandEnvironmentStringsW");
    char in[512], out[600]; int k = 0; vr_w2a(ARG(0), in, sizeof in);
    for (const char *s = in; *s && k < 590;) {
        const char *e = *s == '%' ? strchr(s + 1, '%') : NULL;
        if (e) {
            char var[64]; int l = (int)(e - s - 1); if (l > 63) l = 63; memcpy(var, s + 1, l); var[l] = 0;
            const char *v = !strcasecmp(var, "LOCALAPPDATA") ? "C:\\Users\\vita\\AppData\\Local"
                          : !strcasecmp(var, "APPDATA") ? "C:\\Users\\vita\\AppData\\Roaming"
                          : !strcasecmp(var, "USERPROFILE") ? "C:\\Users\\vita"
                          : !strcasecmp(var, "TEMP") || !strcasecmp(var, "TMP") ? "C:\\Users\\vita\\AppData\\Local\\Temp" : NULL;
            if (v) { k += snprintf(out + k, sizeof out - k, "%s", v); s = e + 1; continue; }
        }
        out[k++] = *s++;
    }
    out[k] = 0;
    vr_log("  ExpandEnvironmentStringsW(%s) = %s\n", in, out);
    if (ARG(2) > (uint32_t)k) vr_a2w(out, ARG(1), (int)ARG(2));
    RET(3, k + 1);
}

/* Busqueda: FindFirstFileExW / FindFirstFileW / FindNextFileW / FindClose con comodines * y ? */
static int wild(const char *p, const char *s) {
    if (!*p) return !*s;
    if (*p == '*') return wild(p + 1, s) || (*s && wild(p, s + 1));
    if (*s && (*p == '?' || tolower((unsigned char)*p) == tolower((unsigned char)*s))) return wild(p + 1, s + 1);
    return 0;
}
typedef struct { SceUID d; char pat[128]; } finder;
static int find_next(vr_handle *v, uint32_t out) {  /* WIN32_FIND_DATAW */
    finder *f = v->p; SceIoDirent e;
    while (sceIoDread(f->d, &e) > 0) {
        if (!wild(f->pat, e.d_name)) continue;
        uint8_t *o = P(out); memset(o, 0, 592);
        ST32(out, SCE_S_ISDIR(e.d_stat.st_mode) ? 0x10u : 0x80u);
        ST32(out + 28, (uint32_t)((uint64_t)e.d_stat.st_size >> 32)); ST32(out + 32, (uint32_t)e.d_stat.st_size);
        vr_a2w(e.d_name, out + 44, 260);
        return 1;
    }
    return 0;
}
static uint32_t find_first(uint32_t name, uint32_t out) {
    char wn[512], vp[512]; vr_w2a(name, wn, sizeof wn);
    if (!wn[0]) { vr_last_error = 2; return 0xFFFFFFFFu; }  /* mascara vacia: en Windows falla */
    vr_path(wn, vp, sizeof vp);
    char *sl = strrchr(vp, '/');
    finder *f = calloc(1, sizeof *f);
    snprintf(f->pat, sizeof f->pat, "%s", sl ? sl + 1 : vp);
    if (sl) *sl = 0;
    f->d = sceIoDopen(vp);
    vr_log("  FindFirstFile(%s) en %s: %s\n", wn, vp, f->d >= 0 ? "ok" : "sin carpeta");
    if (f->d < 0) { free(f); vr_last_error = 3; return 0xFFFFFFFFu; }
    uint32_t h = vr_handle_new(VH_FIND); vr_handle *v = vr_handle_get(h, VH_FIND); v->p = f;
    if (!find_next(v, out)) { sceIoDclose(f->d); free(f); vr_handle_free(h); vr_last_error = 2; return 0xFFFFFFFFu; }
    return h;
}
IMP(KERNEL32, FindFirstFileExW) { UNUSED_REGS; FIRST("FindFirstFileExW"); RET(6, find_first(ARG(0), ARG(2))); }
IMP(KERNEL32, FindFirstFileW) { UNUSED_REGS; FIRST("FindFirstFileW"); RET(2, find_first(ARG(0), ARG(1))); }
IMP(KERNEL32, FindNextFileW) {
    UNUSED_REGS; FIRST("FindNextFileW");
    vr_handle *v = vr_handle_get(ARG(0), VH_FIND);
    if (!v || !find_next(v, ARG(1))) { vr_last_error = 18; RET(2, 0); }  /* ERROR_NO_MORE_FILES */
    RET(2, 1);
}
IMP(KERNEL32, FindClose) {
    UNUSED_REGS; FIRST("FindClose");
    vr_handle *v = vr_handle_get(ARG(0), VH_FIND);
    if (v) { finder *f = v->p; sceIoDclose(f->d); free(f); vr_handle_free(ARG(0)); }
    RET(1, 1);
}

/* CloseHandle: archivos aqui; eventos, hilos y temporizadores los cierra su modulo (vr_close_other) */
__attribute__((weak)) void vr_close_other(vr_handle *v) { (void)v; }
IMP(KERNEL32, CloseHandle) {
    UNUSED_REGS; FIRST("CloseHandle");
    vr_handle *v = vr_handle_get(ARG(0), 0);
    if (!v) RET(1, 1);
    if (v->type == VH_FILE) sceIoClose(v->fd);
    else vr_close_other(v);
    vr_handle_free(ARG(0));
    RET(1, 1);
}
