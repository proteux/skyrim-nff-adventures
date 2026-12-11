using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;

var data = @"C:\Program Files (x86)\Steam\steamapps\common\Skyrim Special Edition\Data";
using var skyrim = SkyrimMod.CreateFromBinaryOverlay(Path.Combine(data, "Skyrim.esm"), SkyrimRelease.SkyrimSE);
using var esp = SkyrimMod.CreateFromBinaryOverlay(Path.Combine(data, "NFFAdventures.esp"), SkyrimRelease.SkyrimSE);

void DumpKeyword(IPackageGetter p)
{
    if (!p.Data.TryGetValue(0, out var d) || d is not IPackageDataLocationGetter loc) {
        Console.WriteLine($"{p.EditorID}: no loc");
        return;
    }
    if (loc.Location is not LocationTargetRadius r || r.Target is not LocationKeyword kw) {
        Console.WriteLine($"{p.EditorID}: target={loc.Location?.GetType().Name}");
        return;
    }
    Console.WriteLine($"{p.EditorID}: radius={r.Radius} targetType=LocationKeyword");
    foreach (var prop in kw.GetType().GetProperties())
        Console.WriteLine($"  .{prop.Name}={prop.GetValue(kw)}");
}

foreach (var edid in new[] { "defaultTravelToLinkCustom01", "BardSongsBardSpotTravel", "nffa_DepartTravel" })
{
    IPackageGetter? p = edid.StartsWith("nffa")
        ? esp.Packages.FirstOrDefault(x => x.EditorID == edid)
        : skyrim.Packages.FirstOrDefault(x => x.EditorID == edid);
    if (p == null) { Console.WriteLine($"missing {edid}"); continue; }
    DumpKeyword(p);
}

int n = 0;
foreach (var q in skyrim.Quests.Where(q => q.Priority >= 90).OrderByDescending(q => q.Priority))
{
    foreach (var a in q.Aliases.Where(a => a.PackageData.Count > 0).Take(1))
    {
        var packKey = a.PackageData[0];
        var pack = skyrim.Packages.FirstOrDefault(p => p.FormKey == packKey.FormKey);
        Console.WriteLine($"pri={q.Priority} {q.EditorID} aliasPkg={packKey} ownerQuest={pack?.OwnerQuest} flags={pack?.Flags}");
        if (++n >= 8) break;
    }
    if (n >= 8) break;
}
