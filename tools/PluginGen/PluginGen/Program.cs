using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Binary.Parameters;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;

var outputPath = args.Length > 0
    ? args[0]
    : Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "..", "dist", "NFFAdventures.esp"));

var modKey = ModKey.FromFileName("NFFAdventures.esp");
var skyrimKey = ModKey.FromFileName("Skyrim.esm");

var mod = new SkyrimMod(modKey, SkyrimRelease.SkyrimSE);
FormKey Key(uint id) => new(modKey, id);
FormKey SkyrimForm(uint id) => new(skyrimKey, id);

var starterNpc = new Npc(Key(0x800), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_StarterNpc",
    Name = "Sera of the Ledger",
    Configuration = new NpcConfiguration
    {
        Flags = NpcConfiguration.Flag.Essential | NpcConfiguration.Flag.Unique,
        Level = new NpcLevel { Level = 15 },
    },
};
// Nord race (default facegen-safe)
starterNpc.Race.SetTo(SkyrimForm(0x013746)); // NordRace

var quest = new Quest(Key(0x801), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_MainQuest",
    Name = "NFF Adventures",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 55,
};
quest.Stages.Add(new QuestStage { Index = 0, Flags = QuestStage.Flag.StartUpStage });
quest.Stages.Add(new QuestStage { Index = 10 }); // tutorial done

var playerAlias = new QuestAlias
{
    Name = "PlayerAlias",
    ID = 0,
    Type = QuestAlias.TypeEnum.Reference,
    Flags = QuestAlias.Flag.AllowReserved,
};
playerAlias.ForcedReference.SetTo(SkyrimForm(0x14)); // PlayerRef
quest.Aliases.Add(playerAlias);

var openEffect = MakePowerEffect(Key(0x802), "nffa_OpenEffect", "Adventures Board");
var openPower = MakePower(Key(0x803), "nffa_OpenPower", "Adventures Board",
    "Opens the NFF Adventures mission board (Magelight). Complete the tutorial with Sera first.", openEffect);

var questLink = new FormLink<ISkyrimMajorRecordGetter>(quest.FormKey);
var powerLink = new FormLink<ISkyrimMajorRecordGetter>(openPower.FormKey);
var starterLink = new FormLink<ISkyrimMajorRecordGetter>(starterNpc.FormKey);

quest.VirtualMachineAdapter = new QuestAdapter { Version = 5, ObjectFormat = 2 };
quest.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_MainQuest",
    Flags = ScriptEntry.Flag.Local,
    Properties = new Noggog.ExtendedList<ScriptProperty>
    {
        new ScriptObjectProperty { Name = "OpenPower", Flags = ScriptProperty.Flag.Edited, Object = powerLink },
        new ScriptObjectProperty { Name = "StarterNpcBase", Flags = ScriptProperty.Flag.Edited, Object = starterLink },
    },
});
quest.VirtualMachineAdapter.Aliases.Add(new QuestFragmentAlias
{
    Version = 5,
    ObjectFormat = 2,
    Property = new ScriptObjectProperty
    {
        Name = "",
        Alias = 0,
        Flags = ScriptProperty.Flag.Edited,
        Object = questLink,
    },
    Scripts = new Noggog.ExtendedList<ScriptEntry>
    {
        new ScriptEntry
        {
            Name = "nffa_PlayerAlias",
            Flags = ScriptEntry.Flag.Local,
        },
    },
});

openEffect.VirtualMachineAdapter = new VirtualMachineAdapter { Version = 5, ObjectFormat = 2 };
openEffect.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_OpenEffect",
    Flags = ScriptEntry.Flag.Local,
});

starterNpc.VirtualMachineAdapter = new VirtualMachineAdapter { Version = 5, ObjectFormat = 2 };
starterNpc.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_GuildContact",
    Flags = ScriptEntry.Flag.Local,
    Properties = new Noggog.ExtendedList<ScriptProperty>
    {
        new ScriptObjectProperty { Name = "MainQuest", Flags = ScriptProperty.Flag.Edited, Object = questLink },
    },
});

mod.Npcs.Add(starterNpc);
mod.Quests.Add(quest);
mod.MagicEffects.Add(openEffect);
mod.Spells.Add(openPower);

mod.ModHeader.Author = "white";
mod.ModHeader.Description =
    "NFF Adventures: Magelight mission board for Nether's Follower Framework. Soft LotD rewards.";
mod.ModHeader.MasterReferences.Clear();
mod.ModHeader.MasterReferences.Add(new MasterReference { Master = skyrimKey });
mod.IsSmallMaster = true;

var outputDir = Path.GetDirectoryName(outputPath)!;
Directory.CreateDirectory(outputDir);
mod.WriteToBinary(outputPath, new BinaryWriteParameters
{
    MastersListContent = MastersListContentOption.NoCheck,
});
Console.WriteLine($"Wrote {outputPath}");

var seqDir = Path.Combine(outputDir, "Seq");
Directory.CreateDirectory(seqDir);
var seqPath = Path.Combine(seqDir, "NFFAdventures.seq");
using (var seq = File.Create(seqPath))
using (var writer = new BinaryWriter(seq))
{
    writer.Write(quest.FormKey.ID);
}
Console.WriteLine($"Wrote {seqPath}");

using var check = SkyrimMod.CreateFromBinaryOverlay(outputPath, SkyrimRelease.SkyrimSE);
Console.WriteLine($"Flags {check.ModHeader.Flags} light {check.IsSmallMaster}");
foreach (var record in check.EnumerateMajorRecords())
    Console.WriteLine($"  {record.FormKey.ID:X6} {record.EditorID}");

MagicEffect MakePowerEffect(FormKey key, string editorId, string name)
{
    return new MagicEffect(key, SkyrimRelease.SkyrimSE)
    {
        EditorID = editorId,
        Name = name,
        Flags = MagicEffect.Flag.NoMagnitude | MagicEffect.Flag.NoArea | MagicEffect.Flag.HideInUI,
        BaseCost = 0,
        CastType = CastType.FireAndForget,
        TargetType = TargetType.Self,
        CastingSoundLevel = SoundLevel.Normal,
        HitShader = new FormLink<IEffectShaderGetter>(SkyrimForm(0x012FD9)),
        CastingArt = new FormLink<IArtObjectGetter>(SkyrimForm(0x01C859)),
        HitEffectArt = new FormLink<IArtObjectGetter>(SkyrimForm(0x03F1B4)),
        CastingLight = new FormLink<ILightGetter>(SkyrimForm(0x03F1B5)),
        Archetype = new MagicEffectArchetype
        {
            Type = MagicEffectArchetype.TypeEnum.Script,
            ActorValue = ActorValue.None,
        },
        Sounds = new Noggog.ExtendedList<MagicEffectSound>
        {
            new() { Type = MagicEffect.SoundType.Charge, Sound = new FormLink<ISoundDescriptorGetter>(SkyrimForm(0x056622)) },
            new() { Type = MagicEffect.SoundType.Release, Sound = new FormLink<ISoundDescriptorGetter>(SkyrimForm(0x03F361)) },
        },
    };
}

Spell MakePower(FormKey key, string editorId, string name, string description, MagicEffect fx)
{
    var sp = new Spell(key, SkyrimRelease.SkyrimSE)
    {
        EditorID = editorId,
        Name = name,
        Description = description,
        Type = SpellType.LesserPower,
        CastType = CastType.FireAndForget,
        TargetType = TargetType.Self,
        ChargeTime = 1,
    };
    sp.Effects.Add(new Effect
    {
        BaseEffect = fx.ToNullableLink(),
        Data = new EffectData { Magnitude = 0, Area = 0, Duration = 2 },
    });
    return sp;
}
