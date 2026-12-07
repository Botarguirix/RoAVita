/* gfx.c se compila con estos nombres: sus funciones las llama solo el hilo de dibujo (gfxq.c) */
#define vr_gfx_tex_free gx_tex_free
#define vr_gfx_tex_upload gx_tex_upload
#define vr_gfx_target gx_target
#define vr_gfx_texture gx_texture
#define vr_gfx_viewport gx_viewport
#define vr_gfx_scissor gx_scissor
#define vr_gfx_raster gx_raster
#define vr_gfx_blend gx_blend
#define vr_gfx_sampler gx_sampler
#define vr_gfx_topology gx_topology
#define vr_gfx_clear gx_clear
#define vr_gfx_draw gx_draw
#define vr_gfx_present gx_present
