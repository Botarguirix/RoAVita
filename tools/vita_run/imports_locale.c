/* Capa nativa de la Vita: configuracion regional y fechas de KERNEL32 (roadmap 3.1). La CRT las usa
   para tolower/toupper, strcoll, setlocale y localtime. Version minima: latin-1, una sola region
   (es-ES), zona horaria UTC. Mismo convenio que imports_kernel32.c. */
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "x86rt.h"

void vr_log(const char *fmt, ...);

#define ARG(i) LD32(esp + 4u + 4u * (i))
#define RET(n, v) do { g_esp = esp + 4u + 4u * (n); return (uint32_t)(v); } while (0)
#define FIRST(name) do { static int once; if (!once) { once = 1; vr_log("  importacion %s\n", name); } } while (0)

static uint16_t lower1(uint16_t c) { return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) ? c + 32 : c; }
static uint16_t upper1(uint16_t c) { return (c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) ? c - 32 : c; }
static int32_t wlen(const uint16_t *s, int32_t n) { if (n >= 0) return n; int32_t k = 0; while (s[k]) k++; return k + 1; }

/* LCMapStringW(lcid, flags, src, cch, dst, cchdst) */
uint64_t imp_KERNEL32_LCMapStringW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("LCMapStringW");
    uint32_t flags = ARG(1);
    const uint16_t *s = P(ARG(2));
    int32_t n = wlen(s, (int32_t)ARG(3)), cd = (int32_t)ARG(5);
    if (flags & 0x400) {  /* LCMAP_SORTKEY: bytes; clave simple = mayusculas en un byte */
        if (!cd) RET(6, n + 1);
        uint8_t *d = P(ARG(4));
        for (int32_t i = 0; i < n && i < cd; i++) d[i] = (uint8_t)upper1(s[i]);
        if (n < cd) d[n] = 0;
        RET(6, n + 1 <= cd ? n + 1 : 0);
    }
    if (!cd) RET(6, n);
    if (cd < n) RET(6, 0);
    uint16_t *d = P(ARG(4));
    for (int32_t i = 0; i < n; i++)
        d[i] = (flags & 0x100) ? lower1(s[i]) : (flags & 0x200) ? upper1(s[i]) : s[i];
    RET(6, n);
}
/* CompareStringW(lcid, flags, s1, n1, s2, n2): 1 menor, 2 igual, 3 mayor */
uint64_t imp_KERNEL32_CompareStringW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("CompareStringW");
    uint32_t flags = ARG(1);
    const uint16_t *a = P(ARG(2)), *b = P(ARG(4));
    int32_t na = (int32_t)ARG(3), nb = (int32_t)ARG(5);
    if (na < 0) na = wlen(a, -1) - 1;
    if (nb < 0) nb = wlen(b, -1) - 1;
    for (int32_t i = 0; i < na && i < nb; i++) {
        uint16_t x = a[i], y = b[i];
        if (flags & 1) { x = lower1(x); y = lower1(y); }  /* NORM_IGNORECASE */
        if (x != y) RET(6, x < y ? 1 : 3);
    }
    RET(6, na == nb ? 2 : na < nb ? 1 : 3);
}
static void put_w(uint32_t dst, int32_t cch, const char *v, int32_t *out) {
    int32_t n = (int32_t)strlen(v) + 1;
    *out = n;
    if (cch && cch >= n) for (int32_t i = 0; i < n; i++) ((uint16_t *)P(dst))[i] = (uint8_t)v[i];
    else if (cch) *out = 0;
}
/* GetLocaleInfoW(lcid, tipo, dst, cch): los campos que piden la CRT y GameMaker */
uint64_t imp_KERNEL32_GetLocaleInfoW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetLocaleInfoW");
    uint32_t t = ARG(1) & 0xFFFF;  /* sin LOCALE_NOUSEROVERRIDE ni RETURN_NUMBER */
    const char *v;
    switch (t) {
    case 0x01: v = "0c0a"; break;          /* LOCALE_ILANGUAGE */
    case 0x59: v = "es"; break;            /* LOCALE_SISO639LANGNAME */
    case 0x5A: v = "ES"; break;            /* LOCALE_SISO3166CTRYNAME */
    case 0x0E: v = ","; break;             /* LOCALE_SDECIMAL */
    case 0x0F: v = "."; break;             /* LOCALE_STHOUSAND */
    case 0x0B: v = "850"; break;           /* LOCALE_IDEFAULTCODEPAGE */
    case 0x1004: v = "1252"; break;        /* LOCALE_IDEFAULTANSICODEPAGE */
    case 0x0003: v = "ESN"; break;         /* LOCALE_SABBREVLANGNAME */
    case 0x1001: v = "Spanish"; break;     /* LOCALE_SENGLANGUAGE */
    case 0x1002: v = "Spain"; break;       /* LOCALE_SENGCOUNTRY */
    default: v = ""; vr_log("  GetLocaleInfoW: campo %x sin valor\n", (unsigned)t);
    }
    if (ARG(1) & 0x20000000u) {  /* LOCALE_RETURN_NUMBER: un DWORD */
        uint32_t num = t == 0x1004 ? 1252 : t == 0x0B ? 850 : t == 0x01 ? 0x0C0A : 0;
        if (ARG(3) >= 2) ST32(ARG(2), num);
        RET(4, 2);
    }
    int32_t n; put_w(ARG(2), (int32_t)ARG(3), v, &n);
    RET(4, n);
}
uint64_t imp_KERNEL32_IsValidLocale(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("IsValidLocale"); RET(2, 1);
}
uint64_t imp_KERNEL32_EnumSystemLocalesW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("EnumSystemLocalesW"); RET(2, 1);  /* no llama a la retrollamada */
}
/* Zona horaria: UTC (la Vita da la hora local en sceRtc; de momento sin cambio de hora) */
uint64_t imp_KERNEL32_GetTimeZoneInformation(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetTimeZoneInformation");
    memset(P(ARG(0)), 0, 172);  /* TIME_ZONE_INFORMATION */
    RET(1, 0);                  /* TIME_ZONE_ID_UNKNOWN */
}
static void ft_to_st(uint64_t ft, uint32_t st) {
    time_t t = (time_t)((ft - 116444736000000000ull) / 10000000ull);
    struct tm tm; gmtime_r(&t, &tm);
    uint16_t *w = P(st);  /* SYSTEMTIME */
    w[0] = (uint16_t)(tm.tm_year + 1900); w[1] = (uint16_t)(tm.tm_mon + 1); w[2] = (uint16_t)tm.tm_wday;
    w[3] = (uint16_t)tm.tm_mday; w[4] = (uint16_t)tm.tm_hour; w[5] = (uint16_t)tm.tm_min; w[6] = (uint16_t)tm.tm_sec;
    w[7] = (uint16_t)((ft / 10000ull) % 1000ull);
}
uint64_t imp_KERNEL32_FileTimeToSystemTime(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("FileTimeToSystemTime");
    uint64_t ft = LD32(ARG(0)) | ((uint64_t)LD32(ARG(0) + 4) << 32);
    ft_to_st(ft, ARG(1));
    RET(2, 1);
}
uint64_t imp_KERNEL32_SystemTimeToTzSpecificLocalTime(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("SystemTimeToTzSpecificLocalTime");
    memcpy(P(ARG(2)), P(ARG(1)), 16);  /* UTC = local */
    RET(3, 1);
}
/* GetDateFormatW / GetTimeFormatW(lcid, flags, systemtime, formato, dst, cch): dd/MM/yyyy y HH:mm:ss */
static uint32_t fmt_date(uint32_t esp, int time_) {
    const uint16_t *w = P(ARG(2));
    char b[32];
    if (time_) { b[0] = '0' + w[4] / 10; b[1] = '0' + w[4] % 10; b[2] = ':'; b[3] = '0' + w[5] / 10; b[4] = '0' + w[5] % 10;
                 b[5] = ':'; b[6] = '0' + w[6] / 10; b[7] = '0' + w[6] % 10; b[8] = 0; }
    else { b[0] = '0' + w[3] / 10; b[1] = '0' + w[3] % 10; b[2] = '/'; b[3] = '0' + w[1] / 10; b[4] = '0' + w[1] % 10; b[5] = '/';
           b[6] = '0' + w[0] / 1000; b[7] = '0' + w[0] / 100 % 10; b[8] = '0' + w[0] / 10 % 10; b[9] = '0' + w[0] % 10; b[10] = 0; }
    int32_t n; put_w(ARG(4), (int32_t)ARG(5), b, &n);
    return (uint32_t)n;
}
uint64_t imp_KERNEL32_GetDateFormatW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetDateFormatW"); RET(6, fmt_date(esp, 0));
}
uint64_t imp_KERNEL32_GetTimeFormatW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetTimeFormatW"); RET(6, fmt_date(esp, 1));
}
