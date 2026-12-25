/* Partida en red: solo viajan los botones (ver red.c) */
#pragma once
#include <stdint.h>
enum { RED_MAX = 4 };
typedef struct {
    int port;                 /* puerto UDP propio */
    int adhoc;                /* 1: ademas de por broadcast, se busca en la lista de consolas del sistema */
    int players;              /* con cuantos se empieza (2..4) */
    int loss;                 /* pruebas: % de paquetes que se tiran */
    uint32_t data;            /* version del port y del juego: solo se juntan las iguales */
    int delay;                /* 0: segun el ping; si no, pasos fijos */
    const char *peer;         /* "ip:puerto" (internet y pruebas); NULL: se busca en la red local */
} red_cfg;
extern int red_on;            /* reloj virtual, semilla comun y botones de la red */
extern uint32_t red_n;        /* paso en marcha */
extern uint32_t red_seed;
int red_open(const red_cfg *c);              /* 0: bien */
int red_lobby(char *text, int max);          /* 1: empieza la partida; 0: seguir llamando; text: que ensenar */
void red_cancel(void);
void red_step(const uint8_t local[12], uint32_t hash);  /* una vez por paso del motor: manda los mios y espera los de todos */
extern int red_auto;          /* 1 al abrir: ir solos hasta la seleccion de personaje, con todos unidos; 0 al llegar (o si no se llega) */
int red_pad(int k, uint8_t g[12]);           /* 0: ese mando no existe */
uint64_t red_us(void);                       /* reloj virtual: 1/60 s por paso */
uint64_t red_filetime(void);                 /* fecha comun (FILETIME) */
int red_me(void); int red_players(void); int red_desync(void); int red_alone(void);
