# Rivals of Aether → PS Vita

Hablar en español. Estado y tareas: `docs/ROADMAP.md` (leerlo primero). Cifras: `docs/VIABILIDAD.md`. Traductor: `docs/TRADUCTOR.md`.

## Separación entre proyectos
- Este proyecto vive **solo** en esta carpeta del repo: `D:\Proyectos\GameMaker\RivalsVita` en la PC de trabajo y `C:\Users\ikari\Documents\RoAVita\RivalsVita` en la de casa. Remoto (desde el 04-12-2026): **https://github.com/Botarguirix/RoAVita**, público por decisión del usuario (rama `main`; en local `master` sigue a `origin/main`). Solo herramientas y documentos: nada del juego ni el C traducido (`work/` está ignorado). No modificar ValdisStoryVita, MomodoraVita ni otros proyectos: de ellos solo se leen documentos y experiencias.
- Lo común entre proyectos va a `_VitaComun` (`D:\Proyectos\_VitaComun` en el trabajo; en casa hay una copia de solo lectura de las guías en `C:\Users\ikari\Documents\RoAVita\_VitaComun`), con las guías en `conocimiento\00_INDICE.md`, **solo añadiendo**: no cambiar lo que escribieron otros proyectos.
- `work/` no viaja con el repo: se regenera con los comandos de `docs/TRADUCTOR.md` § Regenerar work/.
- Herramientas propias en `tools/` (UndertaleModTool CLI copiado en `tools/utmt_cli/`, ignorado por git).

## Vita
- PC de trabajo: la PCH-1101 tiene la IP **192.168.1.61** desde el 16-12 (antes .42; mismo emparejamiento, solo cambia `vita_ip` en la configuración del agente). Se reserva como `61`. Compartida con otros proyectos (12 is Better Than 6).
- PC de casa (desde el 03-12): **192.168.1.42**. La .41 (PCH-1010) la usa otro proyecto: no tocarla. Agente: `~/wsl-agent-rivals.sh` (configuración `~/vita-agent-config-rivals`, ver `tools/local.env`; hay que apuntarla a la .42).
- En casa la RAM es justa (11,7 GB) y otros proyectos (Touhou) compilan con vitasdk en Windows: antes de compilar en WSL, mirar la RAM libre y los `cc1` en marcha.
- **Una sola sesión de agente a la vez**: antes de nada, `pgrep -af vita_agent.py` en WSL y `system snapshot` (mirar `foreground`). Si otro proyecto la está usando, esperar.

## Reglas del encargo
- Solo la copia legal de Steam (App 383980). Nada del juego (ni el C traducido) en el repositorio ni en un VPK público: todo eso va en `work/`.
- 60 fps fijos; RAM < 381 MiB (DMR), VRAM < 112 MiB, informadas en cada build; audio < 1 ms por frame.
- Relojes 500/222 MHz: los sube el usuario con PSVshell (avisar de calor y desgaste). El juego sí pide él solo el máximo oficial, 444/222 (decisión del usuario, 06-12).
- Logs de rendimiento con [CPU-bound]/[GPU-bound]/[VMEM-bound]/[RAM-bound]/[bandwidth-bound] y la causa.
- Nunca decir "funciona" sin haberlo visto en la Vita; mantener la lista ✅/🖥️/⬜ del roadmap.
- Ruta elegida (30-11): **runtime nativo** (sección 9 del roadmap). El aviso de CPU ya se dio: no repetirlo.
