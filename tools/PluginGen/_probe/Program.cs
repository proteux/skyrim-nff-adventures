using Mutagen.Bethesda.Skyrim;

Console.WriteLine("QuestAlias.Flag:");
foreach (var n in Enum.GetNames(typeof(QuestAlias.Flag)))
    Console.WriteLine("  " + n + "=" + Convert.ToInt64(Enum.Parse(typeof(QuestAlias.Flag), n)));
