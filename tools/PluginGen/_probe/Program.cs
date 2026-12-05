using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Skyrim;

var path = args[0];
using var mod = SkyrimMod.CreateFromBinaryOverlay(path, SkyrimRelease.SkyrimSE);
foreach (var topic in mod.DialogTopics.Where(t => (t.EditorID ?? "").Contains("Intro") || (t.EditorID ?? "").Contains("Skip")))
{
    Console.WriteLine($"DIAL {topic.EditorID} name={topic.Name} prio={topic.Priority}");
    foreach (var info in topic.Responses)
    {
        foreach (var r in info.Responses)
            Console.WriteLine($"  R{r.ResponseNumber}: {r.Text}");
        foreach (var c in info.Conditions)
        {
            var d = c.Data;
            var cmp = c is IConditionFloatGetter cf ? $"{cf.CompareOperator} {cf.ComparisonValue}" : "?";
            Console.WriteLine($"  COND {cmp} {d.GetType().Name}");
        }
    }
}
