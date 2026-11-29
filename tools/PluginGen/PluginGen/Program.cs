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

// Soft-dep marker: Papyrus adds NFF stored followers at runtime; Sera has it on her base.
var boardTalkFac = new Faction(Key(0x804), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_BoardTalkFac",
    Name = "NFF Adventures Board Talk",
};
var boardTalkFacKey = boardTalkFac.FormKey;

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
starterNpc.Factions.Add(new RankPlacement
{
    Faction = new FormLink<IFactionGetter>(boardTalkFacKey),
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

// Priority 60 so TopLevel topics compete with follower frameworks (NFF uses high priorities too).
var quest = new Quest(Key(0x801), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_MainQuest",
    Name = "NFF Adventures",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 60,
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

var openBoardTopic = MakeTopic(Key(0x806), "nffa_OpenBoardTopic", "Let's see what missions are available.");
var openBoardInfo = MakeInfo(Key(0x807), "nffa_OpenBoard_0", "Of course — here's the ledger.");
openBoardTopic.Responses.Add(openBoardInfo);
LinkResponseChain(openBoardTopic);

var openBoardBranch = new DialogBranch(Key(0x805), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_OpenBoardBranch",
    Quest = quest.ToLink(),
    StartingTopic = openBoardTopic.ToNullableLink(),
    Flags = DialogBranch.Flag.TopLevel,
    Category = DialogBranch.CategoryType.Player,
};
openBoardTopic.Branch = openBoardBranch.ToNullableLink();

var questLink = new FormLink<ISkyrimMajorRecordGetter>(quest.FormKey);
var powerLink = new FormLink<ISkyrimMajorRecordGetter>(openPower.FormKey);
var starterBaseLink = new FormLink<ISkyrimMajorRecordGetter>(starterNpc.FormKey);
var boardTalkObjLink = new FormLink<ISkyrimMajorRecordGetter>(boardTalkFac.FormKey);

quest.VirtualMachineAdapter = new QuestAdapter { Version = 5, ObjectFormat = 2 };
quest.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_MainQuest",
    Flags = ScriptEntry.Flag.Local,
    Properties = new ExtendedList<ScriptProperty>
    {
        new ScriptObjectProperty { Name = "OpenPower", Flags = ScriptProperty.Flag.Edited, Object = powerLink },
        new ScriptObjectProperty { Name = "StarterNpcBase", Flags = ScriptProperty.Flag.Edited, Object = starterBaseLink },
        new ScriptObjectProperty { Name = "BoardTalkFac", Flags = ScriptProperty.Flag.Edited, Object = boardTalkObjLink },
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

AttachTopicScript(openBoardTopic, "nffa_OpenBoardFragment", questLink);

mod.Npcs.Add(starterNpc);
mod.Quests.Add(quest);
mod.MagicEffects.Add(openEffect);
mod.Spells.Add(openPower);
mod.Factions.Add(boardTalkFac);
mod.DialogTopics.Add(openBoardTopic);
mod.DialogBranches.Add(openBoardBranch);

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
// Mutagen omits null previous-info links and DIAL TIFC counts; NFF/CK always write both.
InsertZeroPreviousInfo(outputPath);
InsertTopicInfoCounts(outputPath);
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
Console.WriteLine($"Topics {check.DialogTopics.Count} branches {check.DialogBranches.Count} factions {check.Factions.Count}");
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
    // Duration 0: a timed script effect is written into the save and re-fires
    // OnEffectStart on load (board popped open by itself, then crashed).
    sp.Effects.Add(new Effect
    {
        BaseEffect = fx.ToNullableLink(),
        Data = new EffectData { Magnitude = 0, Area = 0, Duration = 0 },
    });
    return sp;
}

DialogTopic MakeTopic(FormKey key, string editorId, string name)
{
    return new DialogTopic(key, SkyrimRelease.SkyrimSE)
    {
        EditorID = editorId,
        Name = name,
        Quest = quest.ToNullableLink(),
        Category = DialogTopic.CategoryEnum.Topic,
        Subtype = DialogTopic.SubtypeEnum.Custom,
        // SNAM. Subtype enum Custom alone writes zeros and crashes topic load.
        SubtypeName = new RecordType("CUST"),
        Priority = 50,
    };
}

DialogResponses MakeInfo(FormKey key, string editorId, string text)
{
    var info = new DialogResponses(key, SkyrimRelease.SkyrimSE)
    {
        EditorID = editorId,
        Flags = new DialogResponseFlags
        {
            Flags = DialogResponses.Flag.ForceSubtitle | DialogResponses.Flag.NoLipFile,
            ResetHours = 0,
        },
        FavorLevel = FavorLevel.None,
    };
    info.PreviousDialog.SetToNull();
    info.Responses.Add(new DialogResponse
    {
        ResponseNumber = 1,
        Emotion = Emotion.Neutral,
        EmotionValue = 50,
        Text = text,
    });
    info.Conditions.Add(InFaction(boardTalkFacKey));
    return info;
}

void LinkResponseChain(DialogTopic topic)
{
    DialogResponses? prev = null;
    foreach (var info in topic.Responses)
    {
        if (prev == null)
            info.PreviousDialog.SetToNull();
        else
            info.PreviousDialog.SetTo(prev);
        prev = info;
    }
}

ConditionFloat InFaction(FormKey faction)
{
    var data = new GetInFactionConditionData { RunOnType = Condition.RunOnType.Subject };
    data.Faction = new FormLinkOrIndex<IFactionGetter>(data, faction);
    return new ConditionFloat
    {
        CompareOperator = CompareOperator.EqualTo,
        ComparisonValue = 1,
        Data = data,
    };
}

void AttachTopicScript(DialogTopic topic, string scriptName, FormLink<ISkyrimMajorRecordGetter> questLink)
{
    foreach (var info in topic.Responses)
    {
        info.VirtualMachineAdapter = new DialogResponsesAdapter { Version = 5, ObjectFormat = 2 };
        info.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
        {
            Name = scriptName,
            Flags = ScriptEntry.Flag.Local,
            Properties = new ExtendedList<ScriptProperty>
            {
                new ScriptObjectProperty { Name = "MainQuest", Flags = ScriptProperty.Flag.Edited, Object = questLink },
            },
        });
        info.VirtualMachineAdapter.ScriptFragments = new ScriptFragments
        {
            ExtraBindDataVersion = 2,
            FileName = scriptName,
            OnEnd = new ScriptFragment
            {
                ExtraBindDataVersion = 1,
                ScriptName = scriptName,
                FragmentName = "Fragment_0",
            },
        };
    }
}

void InsertZeroPreviousInfo(string path)
{
    var data = File.ReadAllBytes(path).ToList();
    WalkRecords(data, 0, data.Count, PatchInfoPrevious);
    File.WriteAllBytes(path, data.ToArray());
}

void InsertTopicInfoCounts(string path)
{
    var data = File.ReadAllBytes(path).ToList();
    WalkRecords(data, 0, data.Count, PatchDialInfoCount);
    File.WriteAllBytes(path, data.ToArray());
}

int WalkRecords(List<byte> data, int start, int end, Func<List<byte>, int, int, int> patch)
{
    var added = 0;
    var i = start;
    while (i + 24 <= end)
    {
        var type = System.Text.Encoding.ASCII.GetString(data.GetRange(i, 4).ToArray());
        var size = BitConverter.ToInt32(data.GetRange(i + 4, 4).ToArray());
        if (type == "GRUP")
        {
            var inner = WalkRecords(data, i + 24, i + size, patch);
            if (inner > 0)
            {
                var newSize = BitConverter.GetBytes(size + inner);
                for (var b = 0; b < 4; b++)
                    data[i + 4 + b] = newSize[b];
            }
            added += inner;
            end += inner;
            i += size + inner;
            continue;
        }

        var patched = patch(data, i, size);
        if (patched > 0)
        {
            added += patched;
            end += patched;
            size += patched;
        }
        i += 24 + size;
    }
    return added;
}

int PatchInfoPrevious(List<byte> data, int recordStart, int size)
{
    var type = System.Text.Encoding.ASCII.GetString(data.GetRange(recordStart, 4).ToArray());
    if (type != "INFO")
        return 0;

    var body = recordStart + 24;
    var j = body;
    var bodyEnd = body + size;
    var insertAt = body;
    var hasPrevious = false;
    while (j + 6 <= bodyEnd)
    {
        var sub = System.Text.Encoding.ASCII.GetString(data.GetRange(j, 4).ToArray());
        var subSize = BitConverter.ToUInt16(data.GetRange(j + 4, 2).ToArray());
        if (sub == "ENAM")
            insertAt = j + 6 + subSize;
        if (sub == "PNAM")
            hasPrevious = true;
        j += 6 + subSize;
    }
    if (hasPrevious)
        return 0;

    byte[] previous = [0x50, 0x4E, 0x41, 0x4D, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00];
    data.InsertRange(insertAt, previous);
    var newSize = BitConverter.GetBytes(size + previous.Length);
    for (var b = 0; b < 4; b++)
        data[recordStart + 4 + b] = newSize[b];
    return previous.Length;
}

int PatchDialInfoCount(List<byte> data, int recordStart, int size)
{
    var type = System.Text.Encoding.ASCII.GetString(data.GetRange(recordStart, 4).ToArray());
    if (type != "DIAL")
        return 0;

    var body = recordStart + 24;
    var j = body;
    var bodyEnd = body + size;
    var insertAt = bodyEnd;
    var hasTifc = false;
    while (j + 6 <= bodyEnd)
    {
        var sub = System.Text.Encoding.ASCII.GetString(data.GetRange(j, 4).ToArray());
        var subSize = BitConverter.ToUInt16(data.GetRange(j + 4, 2).ToArray());
        if (sub == "SNAM")
            insertAt = j + 6 + subSize;
        if (sub == "TIFC")
            hasTifc = true;
        j += 6 + subSize;
    }
    if (hasTifc)
        return 0;

    var afterDial = recordStart + 24 + size;
    var infoCount = 0;
    if (afterDial + 24 <= data.Count)
    {
        var nextType = System.Text.Encoding.ASCII.GetString(data.GetRange(afterDial, 4).ToArray());
        if (nextType == "GRUP")
        {
            var grupSize = BitConverter.ToInt32(data.GetRange(afterDial + 4, 4).ToArray());
            infoCount = CountInfos(data, afterDial + 24, afterDial + grupSize);
        }
    }

    byte[] tifc =
    [
        0x54, 0x49, 0x46, 0x43,
        0x04, 0x00,
        ..BitConverter.GetBytes(infoCount),
    ];
    data.InsertRange(insertAt, tifc);
    var newSize = BitConverter.GetBytes(size + tifc.Length);
    for (var b = 0; b < 4; b++)
        data[recordStart + 4 + b] = newSize[b];
    return tifc.Length;
}

int CountInfos(List<byte> data, int start, int end)
{
    var count = 0;
    var i = start;
    while (i + 24 <= end)
    {
        var type = System.Text.Encoding.ASCII.GetString(data.GetRange(i, 4).ToArray());
        var size = BitConverter.ToInt32(data.GetRange(i + 4, 4).ToArray());
        if (type == "GRUP")
        {
            count += CountInfos(data, i + 24, i + size);
            i += size;
            continue;
        }
        if (type == "INFO")
            count++;
        i += 24 + size;
    }
    return count;
}
