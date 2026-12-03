using Mutagen.Bethesda.Skyrim;
using Mutagen.Bethesda.Plugins;
var mod = new SkyrimMod(ModKey.FromFileName("NFFAdventures.esp"), SkyrimRelease.SkyrimSE);
foreach (var p in typeof(SkyrimMod).GetProperties().Where(p => p.Name.Contains("Color") || p.Name.Contains("Colors")).OrderBy(p => p.Name))
  Console.WriteLine($"{p.Name} : {p.PropertyType}");
