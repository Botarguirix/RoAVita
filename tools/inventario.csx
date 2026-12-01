// Inventario de recursos de data.win para estimar VRAM/RAM en la Vita.
// Uso: UndertaleModCli load data.win -s tools/inventario.csx   (escribe en work/inventario/)
using System.IO;
using System.Linq;
using System.Text;

string outDir = Path.GetFullPath(Path.Combine(Environment.GetEnvironmentVariable("ROA_OUT") ?? "work/inventario"));
Directory.CreateDirectory(outDir);

// Texturas (paginas)
var sb = new StringBuilder("idx,width,height,format,bytes_comprimido\n");
for (int i = 0; i < Data.EmbeddedTextures.Count; i++)
{
    var t = Data.EmbeddedTextures[i];
    var img = t.TextureData.Image;
    sb.AppendLine($"{i},{img.Width},{img.Height},{img.Format},{img.ToSpan().Length}");
}
File.WriteAllText(Path.Combine(outDir, "texturas.csv"), sb.ToString());

// Sprites
sb = new StringBuilder("nombre,width,height,frames,textura_paginas\n");
foreach (var s in Data.Sprites)
{
    if (s == null) continue;
    var pages = string.Join(" ", s.Textures.Where(f => f?.Texture?.TexturePage != null)
        .Select(f => Data.EmbeddedTextures.IndexOf(f.Texture.TexturePage)).Distinct());
    sb.AppendLine($"{s.Name.Content},{s.Width},{s.Height},{s.Textures.Count},{pages}");
}
File.WriteAllText(Path.Combine(outDir, "sprites.csv"), sb.ToString());

// Sonidos
sb = new StringBuilder("nombre,archivo,grupo,embebido,flags,bytes_embebidos\n");
foreach (var s in Data.Sounds)
{
    if (s == null) continue;
    int bytes = s.AudioFile?.Data?.Length ?? 0;
    sb.AppendLine($"{s.Name.Content},{s.File?.Content},{s.AudioGroup?.Name?.Content},{s.AudioFile != null},{s.Flags},{bytes}");
}
File.WriteAllText(Path.Combine(outDir, "sonidos.csv"), sb.ToString());

// Salas y objetos (solo recuento)
File.WriteAllText(Path.Combine(outDir, "resumen.txt"),
    $"texturas {Data.EmbeddedTextures.Count}\nsprites {Data.Sprites.Count}\nsonidos {Data.Sounds.Count}\n" +
    $"salas {Data.Rooms.Count}\nobjetos {Data.GameObjects.Count}\nscripts {Data.Scripts.Count}\nfuentes {Data.Fonts.Count}\n" +
    $"grupos_audio {string.Join(" ", Data.AudioGroups.Select(g => g.Name.Content))}\n");
Console.WriteLine("inventario escrito en " + outDir);
