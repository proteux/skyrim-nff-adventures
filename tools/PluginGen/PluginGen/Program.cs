using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Binary.Parameters;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;
using Noggog;

var outputPath = args.Length > 0
    ? args[0]
    : Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "..", "dist", "NFFAdventures.esp"));

var skyrimData = Environment.GetEnvironmentVariable("SKYRIM_DIR");
skyrimData = string.IsNullOrWhiteSpace(skyrimData)
    ? @"C:\Program Files (x86)\Steam\steamapps\common\Skyrim Special Edition\Data"
    : Path.Combine(skyrimData, "Data");
var skyrimEsmPath = Path.Combine(skyrimData, "Skyrim.esm");
if (!File.Exists(skyrimEsmPath))
    throw new FileNotFoundException($"Skyrim.esm not found at {skyrimEsmPath}");

var modKey = ModKey.FromFileName("NFFAdventures.esp");
var skyrimKey = ModKey.FromFileName("Skyrim.esm");
var mod = new SkyrimMod(modKey, SkyrimRelease.SkyrimSE);
FormKey Key(uint id) => new(modKey, id);
FormKey SkyrimForm(uint id) => new(skyrimKey, id);

using var skyrimMod = SkyrimMod.CreateFromBinaryOverlay(skyrimEsmPath, SkyrimRelease.SkyrimSE);

// Female EncBandit Nord — same base as Training Dummy females (RaceMenu FaceGen layered on).
var template = skyrimMod.Npcs.FirstOrDefault(n => n.EditorID == "EncBandit01Melee1HNordF")
    ?? throw new InvalidOperationException("Missing EncBandit01Melee1HNordF in Skyrim.esm");
var starterNpc = template.Duplicate(Key(0x800));
starterNpc.EditorID = "nffa_StarterNpc";
starterNpc.Name = "Sera of the Ledger";
starterNpc.Template.Clear();
starterNpc.Configuration.TemplateFlags = 0;
starterNpc.Configuration.Flags &= ~(NpcConfiguration.Flag.Respawn
    | NpcConfiguration.Flag.Invulnerable
    | NpcConfiguration.Flag.IsGhost
    | NpcConfiguration.Flag.Summonable);
starterNpc.Configuration.Flags |= NpcConfiguration.Flag.Female
    | NpcConfiguration.Flag.Essential
    | NpcConfiguration.Flag.Unique;
starterNpc.Configuration.Level = new NpcLevel { Level = 10 };
starterNpc.Configuration.CalcMinLevel = 0;
starterNpc.Configuration.CalcMaxLevel = 0;
starterNpc.Weight = 100f;
starterNpc.Factions.Clear();
starterNpc.Packages.Clear();
starterNpc.Items?.Clear();
starterNpc.VirtualMachineAdapter = null;
starterNpc.Factions.Add(new RankPlacement
{
    Faction = new FormLink<IFactionGetter>(SkyrimForm(0x5C84E)), // PotentialFollowerFaction
    Rank = 0,
});
starterNpc.AIData ??= new AIData();
starterNpc.AIData.Aggression = Aggression.Unaggressive;
starterNpc.AIData.Confidence = Confidence.Average;
starterNpc.AIData.Assistance = Assistance.HelpsAllies;
starterNpc.AIData.Mood = Mood.Neutral;

// Prefer the simplest farm outfits (poor civilian clothes).
string[] farmPrefs =
[
    "FarmClothesOutfit01",
    "FarmClothesOutfit02",
    "FarmClothesOutfit03",
    "ClothesFarm",
];
var farmOutfit = farmPrefs
    .Select(id => skyrimMod.Outfits.FirstOrDefault(o => o.EditorID == id))
    .FirstOrDefault(o => o is not null)
    ?? skyrimMod.Outfits.FirstOrDefault(o => (o.EditorID ?? "").StartsWith("FarmClothesOutfit", StringComparison.OrdinalIgnoreCase));
if (farmOutfit is null)
    throw new InvalidOperationException("No FarmClothesOutfit* found in Skyrim.esm");
starterNpc.DefaultOutfit.SetTo(farmOutfit.FormKey);
KeepSkinToneTintsOnly(starterNpc, skyrimMod);
Console.WriteLine($"Outfit {farmOutfit.EditorID} ({farmOutfit.FormKey})");

var quest = new Quest(Key(0x801), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_MainQuest",
    Name = "NFF Adventures",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 55,
};
quest.Stages.Add(new QuestStage { Index = 0, Flags = QuestStage.Flag.StartUpStage });
quest.Stages.Add(new QuestStage { Index = 10 });

var playerAlias = new QuestAlias
{
    Name = "PlayerAlias",
    ID = 0,
    Type = QuestAlias.TypeEnum.Reference,
    Flags = QuestAlias.Flag.AllowReserved,
};
playerAlias.ForcedReference.SetTo(SkyrimForm(0x14));
quest.Aliases.Add(playerAlias);

var openEffect = MakePowerEffect(Key(0x802), "nffa_OpenEffect", "Adventures Board");
var openPower = MakePower(Key(0x803), "nffa_OpenPower", "Adventures Board",
    "Opens the NFF Adventures mission board (Magelight). Complete the tutorial with Sera first.", openEffect);

var questLink = new FormLink<ISkyrimMajorRecordGetter>(quest.FormKey);
var powerLink = new FormLink<ISkyrimMajorRecordGetter>(openPower.FormKey);
var starterBaseLink = new FormLink<ISkyrimMajorRecordGetter>(starterNpc.FormKey);

quest.VirtualMachineAdapter = new QuestAdapter { Version = 5, ObjectFormat = 2 };
quest.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_MainQuest",
    Flags = ScriptEntry.Flag.Local,
    Properties = new ExtendedList<ScriptProperty>
    {
        new ScriptObjectProperty { Name = "OpenPower", Flags = ScriptProperty.Flag.Edited, Object = powerLink },
        new ScriptObjectProperty { Name = "StarterNpcBase", Flags = ScriptProperty.Flag.Edited, Object = starterBaseLink },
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
    Scripts = new ExtendedList<ScriptEntry>
    {
        new ScriptEntry { Name = "nffa_PlayerAlias", Flags = ScriptEntry.Flag.Local },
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
    Properties = new ExtendedList<ScriptProperty>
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

void KeepSkinToneTintsOnly(Npc npc, ISkyrimModGetter skyrim)
{
    if (npc.TintLayers is not { Count: > 0 } layers)
        return;
    var race = skyrim.Races.FirstOrDefault(r => r.FormKey == npc.Race.FormKey);
    if (race is null)
        return;
    var female = npc.Configuration.Flags.HasFlag(NpcConfiguration.Flag.Female);
    var head = female ? race.HeadData?.Female : race.HeadData?.Male;
    if (head is null)
        return;
    var skinIndexes = head.TintMasks
        .Where(m => m.MaskType == TintAssets.TintMaskType.SkinTone && m.Index is not null)
        .Select(m => m.Index!.Value)
        .ToHashSet();
    layers.RemoveAll(l => l.Index is not { } idx || !skinIndexes.Contains(idx));
}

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
        Sounds = new ExtendedList<MagicEffectSound>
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
