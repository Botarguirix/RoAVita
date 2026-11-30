// Estadisticas de recursos de Rivals of Aether (no extrae contenido del juego)
using System.Linq;
using UndertaleModLib.Models;
EnsureDataLoaded();
var g = Data.GeneralInfo;
Console.WriteLine($"juego {g.DisplayName?.Content} ventana {g.DefaultWindowWidth}x{g.DefaultWindowHeight} bc {g.BytecodeVersion}");
Console.WriteLine($"objetos {Data.GameObjects.Count} salas {Data.Rooms.Count} sprites {Data.Sprites.Count} scripts {Data.Scripts.Count} sonidos {Data.Sounds.Count} fuentes {Data.Fonts.Count} shaders {Data.Shaders.Count} fondos {Data.Backgrounds.Count}");
long rgba = 0; int big=0;
foreach (var t in Data.EmbeddedTextures) { var i = t.TextureData.Image; rgba += (long)i.Width * i.Height * 4; if (i.Width>=2048) big++; }
Console.WriteLine($"paginas {Data.EmbeddedTextures.Count} (>=2048: {big}) RGBA total {rgba/1048576.0:F1} MiB");
Console.WriteLine($"audio embebido {Data.EmbeddedAudio.Sum(a => (long)a.Data.Length)/1048576.0:F1} MiB en {Data.EmbeddedAudio.Count}");
Console.WriteLine($"code={(Data.Code == null ? -1 : Data.Code.Count)} funcs={(Data.Functions == null ? -1 : Data.Functions.Count)}");
foreach (var e in Data.Extensions) { Console.WriteLine($"ext {e.Name.Content}"); foreach (var f in e.Files) Console.WriteLine($"   {f.Filename.Content} funciones={f.Functions.Count}"); }
foreach (var s in Data.Shaders) Console.WriteLine($"shader {s.Name.Content} fragLen={s.GLSL_ES_Fragment?.Content.Length}");
var views = Data.Rooms.GroupBy(r => r.Views.Count>0 && r.Views[0].Enabled ? $"{r.Views[0].ViewWidth}x{r.Views[0].ViewHeight}->{r.Views[0].PortWidth}x{r.Views[0].PortHeight} @{r.Speed}" : $"sin vista {r.Width}x{r.Height} @{r.Speed}");
foreach (var v in views.OrderByDescending(v => v.Count()).Take(6)) Console.WriteLine($"vista {v.Key}: {v.Count()} salas");
Console.WriteLine($"instancias max por sala {Data.Rooms.Max(r => r.GameObjects.Count)}, tiles max {Data.Rooms.Max(r => r.Tiles.Count)}");
var ag = Data.AudioGroups; Console.WriteLine($"grupos audio {ag.Count}");
