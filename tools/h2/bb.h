/* cobertura por bloque (tools/cold.py): un byte por linea de C */
extern unsigned char g_cov[];
#define X86_BB(n) (g_cov[n] = 1)
