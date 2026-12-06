/* Etapa 2 (roadmap 3.3): Direct3D 11 -> vitaGL. Primer paso: la pantalla.
   - vr_gfx_init: arranca vitaGL en el hilo del juego antes del punto de entrada, con un pool de CDRAM
     moderado (el resto de la CDRAM la sigue usando el heap del juego, pool.c), y pinta un azul oscuro
     ("arrancando") para saber que la pantalla responde.
   - vr_gfx_clear: ClearRenderTargetView sobre el backbuffer -> glClear con el color del juego.
   - vr_gfx_present: Present -> vglSwapBuffers.
   Despues vendran texturas, shaders, buffers y llamadas de dibujo. */
#include <vitaGL.h>
#include <malloc.h>
#include "vr.h"

static int ready;

void vr_gfx_init(void) {
    /* legacy pool 1 MB, 960x544, RAM 8 MB, CDRAM 32 MB, sin phycont ni dialogos, sin MSAA */
    /* ojo: devuelve GL_TRUE si ha tenido que cambiar la resolucion, no si ha ido bien */
    GLboolean fb = vglInitWithCustomSizes(0x100000, 960, 544, 8u << 20, 32u << 20, 0, 0, SCE_GXM_MULTISAMPLE_NONE);
    ready = 1;
    glViewport(0, 0, 960, 544);
    glClearColor(0.05f, 0.05f, 0.25f, 1.0f);
    for (int i = 0; i < 3; i++) { glClear(GL_COLOR_BUFFER_BIT); vglSwapBuffers(GL_FALSE); }  /* llena la cola de pantalla */
    struct mallinfo mi = mallinfo();
    vr_log("vitaGL: pantalla lista (cambio de resolucion %d); libre en sus pools: CDRAM %u KiB, RAM %u KiB; newlib: usado %u KiB, hueco %u KiB\n",
           fb, (unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10), (unsigned)(vglMemFree(VGL_MEM_RAM) >> 10),
           (unsigned)(mi.uordblks >> 10), (unsigned)(mi.fordblks >> 10));
}

void vr_gfx_clear(const float *rgba) {
    if (!ready) return;
    static int n;
    if (n++ < 3) vr_log("  ClearRenderTargetView del backbuffer: %.2f %.2f %.2f %.2f\n", rgba[0], rgba[1], rgba[2], rgba[3]);
    glClearColor(rgba[0], rgba[1], rgba[2], rgba[3]);
    glClear(GL_COLOR_BUFFER_BIT);
}

void vr_gfx_present(void) {
    if (!ready) return;
    vglSwapBuffers(GL_FALSE);
}
