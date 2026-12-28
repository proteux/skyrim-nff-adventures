using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Binary.Parameters;
using Mutagen.Bethesda.Plugins.Records;
using Mutagen.Bethesda.Skyrim;
using Noggog;
using System.Buffers.Binary;

// PluginGen --scrub-pex <files>: hide the Windows username and PC name PapyrusCompiler writes into every .pex.
// PluginGen --check-pex <files>: fail if any file has not been scrubbed.
if (args.Length > 0 && args[0] is "--scrub-pex" or "--check-pex")
    return ScrubPex(args[1..], checkOnly: args[0] == "--check-pex");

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

// Followers with pendingTalks — gates TopLevel reveal openers.
var wantsWordFac = new Faction(Key(0x850), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_WantsWordFac",
    Name = "NFF Adventures Wants a Word",
};
var wantsWordFacKey = wantsWordFac.FormKey;

// 1 while a returned team's haul waits to be settled (set by the DLL) — gates Settle / Sell.
var haulReadyGlobal = new GlobalShort(Key(0x89A), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_HaulReady",
    Data = 0,
};
var haulReadyKey = haulReadyGlobal.FormKey;

// Old tag for portrait clones, no longer added: on 1.7 it landed on the follower's base record.
// Kept so the DLL can clean it off saves that have it (CleanLegacyCloneFaction).
var portraitCloneFac = new Faction(Key(0x876), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_PortraitCloneFac",
    Name = "NFF Adventures Portrait Clone",
};

// Female EncBandit Nord as a base; her face parts are set explicitly further down.
var template = skyrimMod.Npcs.FirstOrDefault(n => n.EditorID == "EncBandit01Melee1HNordF")
    ?? throw new InvalidOperationException("Missing EncBandit01Melee1HNordF in Skyrim.esm");
// Fresh FormID so older PlaceActorAtMe unique instances from load-spawn experiments don't block her.
var starterNpc = template.Duplicate(Key(0x820));
starterNpc.EditorID = "nffa_StarterNpc";
starterNpc.Name = "Sera Halden";
starterNpc.Template.Clear();
starterNpc.Configuration.TemplateFlags = 0;
starterNpc.Configuration.Flags &= ~(NpcConfiguration.Flag.Respawn
    | NpcConfiguration.Flag.Invulnerable
    | NpcConfiguration.Flag.IsGhost
    | NpcConfiguration.Flag.Summonable);
starterNpc.Configuration.Flags |= NpcConfiguration.Flag.Female
    | NpcConfiguration.Flag.Essential
    | NpcConfiguration.Flag.Unique;
// Bandit template carries OppositeGenderAnims / loop flags — drop them for a normal woman.
starterNpc.Configuration.Flags &= ~(NpcConfiguration.Flag.OppositeGenderAnims
    | NpcConfiguration.Flag.LoopedScript
    | NpcConfiguration.Flag.LoopedAudio
    | NpcConfiguration.Flag.BleedoutOverride);
// Levels with the player like other followers (never below 10); the bandit's negative offsets are gone.
starterNpc.Configuration.Level = new PcLevelMult { LevelMult = 1f };
starterNpc.Configuration.CalcMinLevel = 10;
starterNpc.Configuration.CalcMaxLevel = 0;
starterNpc.Configuration.HealthOffset = 50;
starterNpc.Configuration.MagickaOffset = 50;
starterNpc.Configuration.StaminaOffset = 50;
starterNpc.Configuration.BleedoutOverride = 0;
starterNpc.Weight = 100f;
starterNpc.Factions.Clear();
starterNpc.Items?.Clear();
starterNpc.VirtualMachineAdapter = null;
// Bandit leftovers: loot list, damage-nerf perk, bandit class and its fallback package list.
starterNpc.DeathItem.Clear();
starterNpc.Perks?.Clear();
starterNpc.DefaultPackageList.Clear();
var warriorClass = skyrimMod.Classes.FirstOrDefault(c => c.EditorID == "CombatWarrior1H")
    ?? throw new InvalidOperationException("Missing CombatWarrior1H in Skyrim.esm");
starterNpc.Class.SetTo(warriorClass.FormKey);
// Idles around her spot in the Bannered Mare instead of standing frozen, like vanilla followers.
starterNpc.Packages.Clear();
starterNpc.Packages.Add(new FormLink<IPackageGetter>(SkyrimForm(0x1B217))); // DefaultSandboxEditorLocation512
// BoardTalkFac + vanilla follower factions (same layout as Lydia) so DialogueFollower / NFF can hire her.
// FormIDs: PotentialFollower 5C84D, CurrentFollower 5C84E (DismissedFollower is 5C84C — do not swap).
starterNpc.Factions.Add(new RankPlacement
{
    Faction = new FormLink<IFactionGetter>(boardTalkFacKey),
    Rank = 0,
});
starterNpc.Factions.Add(new RankPlacement
{
    Faction = new FormLink<IFactionGetter>(SkyrimForm(0x19809)), // PotentialMarriageFaction
    Rank = 0,
});
starterNpc.Factions.Add(new RankPlacement
{
    Faction = new FormLink<IFactionGetter>(SkyrimForm(0x5C84D)), // PotentialFollowerFaction
    Rank = 0,
});
starterNpc.Factions.Add(new RankPlacement
{
    Faction = new FormLink<IFactionGetter>(SkyrimForm(0x5C84E)), // CurrentFollowerFaction
    Rank = -1,
});
starterNpc.Configuration.DispositionBase = 75;
// FemaleNord has no vanilla follower lines of its own (only Mjoll's), so Sera gets copies: see AddSeraLines.
starterNpc.Voice.SetTo(SkyrimForm(0x13AE7)); // FemaleNord
starterNpc.AIData ??= new AIData();
starterNpc.AIData.Aggression = Aggression.Unaggressive;
starterNpc.AIData.Confidence = Confidence.Average;
starterNpc.AIData.Assistance = Assistance.HelpsAllies;
starterNpc.AIData.Mood = Mood.Neutral;

// Ally with the player so the Follow-me topic appears without a prior friendship quest.
var seraPlayerRela = new Relationship(Key(0x822), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_SeraPlayerRelationship",
    Rank = Relationship.RankType.Ally,
};
seraPlayerRela.Parent.SetTo(starterNpc.FormKey);
seraPlayerRela.Child.SetTo(SkyrimForm(0x7)); // Player

// Sera's follower lines. Vanilla follower dialogue is split by voice type, and FemaleNord has only
// Mjoll's lines, which check that the speaker is her: recruiting (DialogueFavorGenericFollowBranchTopic)
// and every DialogueFollower topic (wait, follow, trade, favors, part ways, hellos). RDO and the like
// widen Mjoll's lines to the voice type, which hid this. Sera gets a copy of each that checks for her
// and shares Mjoll's line, so it plays her audio and runs the vanilla fragment; no vanilla line is
// overridden. Mjoll's idle chatter (HirelingIdles) is hers alone and is left out.
// FormIDs live in saves: the recruit pair keeps 89B-89C, the rest take 8A0 up in topic and line order.
const uint mjollId = 0x1336B;
var seraFollowerTopics = new List<DialogTopic>();
uint nextSeraLineId = 0x8A0;
void AddSeraLines(IDialogTopicGetter vanillaTopic, Func<IDialogResponsesGetter, uint> lineId)
{
    var topic = vanillaTopic.DeepCopy();
    var mjollLines = topic.Responses
        .Where(r => r.Conditions.Select(c => c.Data).OfType<IGetIsIDConditionDataGetter>()
            .Any(d => d.Object.Link.FormKey == SkyrimForm(mjollId)))
        .OrderBy(r => r.FormKey.ID)
        .ToList();
    topic.Responses.Clear();
    foreach (var shared in mjollLines)
    {
        var info = shared.Duplicate(Key(lineId(shared)));
        info.EditorID = $"nffa_Sera_{vanillaTopic.EditorID ?? vanillaTopic.FormKey.ID.ToString("X6")}_{shared.FormKey.ID:X6}";
        foreach (var isMjoll in info.Conditions.Select(c => c.Data).OfType<GetIsIDConditionData>()
                     .Where(d => d.Object.Link.FormKey == SkyrimForm(mjollId)))
            isMjoll.Object.Link.SetTo(starterNpc.FormKey);
        info.Responses.Clear();
        info.ResponseData.SetTo(shared.FormKey);
        info.PreviousDialog.Clear();
        topic.Responses.Add(info);
    }
    if (topic.Responses.Count > 0)
        seraFollowerTopics.Add(topic);
}

var recruitTopic = skyrimMod.DialogTopics.First(t => t.FormKey == SkyrimForm(0xB0EE6));
AddSeraLines(recruitTopic, shared => shared.FormKey.ID switch
{
    0xFE6F6 => 0x89B, // no follower yet
    0xFE6F7 => 0x89C, // already has one
    _ => throw new InvalidOperationException($"Unexpected Mjoll recruit line {shared.FormKey}"),
});
if (seraFollowerTopics.Single().Responses.Count != 2)
    throw new InvalidOperationException("Mjoll's recruit lines (FE6F6, FE6F7) not found");

var dialogueFollower = SkyrimForm(0x750BA);
var hirelingIdles = SkyrimForm(0x55DEB);
foreach (var t in skyrimMod.DialogTopics
             .Where(t => t.Quest.FormKey == dialogueFollower && t.FormKey != hirelingIdles)
             .OrderBy(t => t.FormKey.ID))
    AddSeraLines(t, _ => nextSeraLineId++);
const int seraFollowerLineCount = 17;
if (nextSeraLineId - 0x8A0 != seraFollowerLineCount)
    throw new InvalidOperationException(
        $"Expected {seraFollowerLineCount} Mjoll follower lines, found {nextSeraLineId - 0x8A0}: Skyrim.esm changed, so check the FormIDs");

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

// Her hair is KS Hairdo's Fontana Di Trevi, bundled under our own paths (data/meshes/NFFAdventures/Sera,
// data/textures/NFFAdv_Sera) so her CK FaceGen is exported with it and there is no dependency. KS allows
// its hairs in free follower and NPC mods, with credit. Not playable, so RaceMenu doesn't list a copy.
HeadPart MakeSeraHairPart(uint id, string editorId, string model, string tri, HeadPart.TypeEnum type,
    HeadPart.Flag flags, uint validRaces)
{
    var part = new HeadPart(Key(id), SkyrimRelease.SkyrimSE)
    {
        EditorID = editorId,
        Name = "Fontana Di Trevi",
        Model = new Model { File = model },
        Flags = flags,
        Type = type,
    };
    part.Parts.Add(new Part { PartType = Part.PartTypeEnum.Tri, FileName = tri });
    part.ValidRaces.SetTo(SkyrimForm(validRaces));
    return part;
}
var seraHairScalp = MakeSeraHairPart(0x8B3, "nffa_SeraHairScalp", @"NFFAdventures\Sera\straightscalpHUMAN.nif",
    @"NFFAdventures\Sera\straightscalpHUMAN.tri", HeadPart.TypeEnum.Misc,
    HeadPart.Flag.Female | HeadPart.Flag.IsExtraPart, 0x0A8023);
var seraHairline = MakeSeraHairPart(0x8B2, "nffa_SeraHairline", @"NFFAdventures\Sera\FontanaDiTreviHL.nif",
    @"NFFAdventures\Sera\FontanaDiTrevi.tri", HeadPart.TypeEnum.Misc,
    HeadPart.Flag.Female | HeadPart.Flag.IsExtraPart, 0x0A803F);
var seraHair = MakeSeraHairPart(0x8B1, "nffa_SeraHair", @"NFFAdventures\Sera\FontanaDiTrevi.nif",
    @"NFFAdventures\Sera\FontanaDiTrevi.tri", HeadPart.TypeEnum.Hair, HeadPart.Flag.Female, 0x0F5BDF);
seraHair.ExtraParts.Add(new FormLink<IHeadPartGetter>(seraHairScalp.FormKey));  // KS's order
seraHair.ExtraParts.Add(new FormLink<IHeadPartGetter>(seraHairline.FormKey));

// The rest of her face is vanilla.
string[] seraHeadParts =
[
    "FemaleEyesHumanLightBlue",  // 0x7291C
    "FemaleBrowsHuman04",
    "MarksFemaleHumanoid02LeftGash", // left cheek scar (0xE4E30)
];
starterNpc.HeadParts.Clear();
foreach (var edid in seraHeadParts)
{
    var part = skyrimMod.HeadParts.FirstOrDefault(h => h.EditorID == edid)
        ?? throw new InvalidOperationException($"Missing head part {edid} in Skyrim.esm");
    starterNpc.HeadParts.Add(new FormLink<IHeadPartGetter>(part.FormKey));
}
starterNpc.HeadParts.Insert(0, new FormLink<IHeadPartGetter>(seraHair.FormKey));

// Persistent ACHR inside the Bannered Mare (interior overrides are reliable; WhiterunWorld
// TopCell ACHRs do not show up in the exterior). No PlaceActorAtMe / MoveTo on load.
var seraRef = new PlacedNpc(Key(0x821), SkyrimRelease.SkyrimSE);
seraRef.Base.SetTo(starterNpc.FormKey);
seraRef.Placement = new Placement
{
    // Common room, near the fire — clear of Hulda/Saadia spawn points.
    Position = new P3Float(180f, 80f, 64f),
    Rotation = new P3Float(0f, 0f, 3.14f),
};
seraRef.MajorFlags |= PlacedNpc.MajorFlag.Persistent;
// The Bannered Mare override is a full copy of the Skyrim.esm CELL record (name, flags, lighting,
// ownership, music, encounter zone, ...) so loading this plugin does not blank any of it.
// Only the CELL itself is copied: the original's placed refs / navmesh stay in Skyrim.esm and are
// not re-declared here; only Sera's persistent ACHR is added.
var banneredMareKey = SkyrimForm(0x1605E);
var (banneredMareOriginal, banneredBlockNumber, banneredSubBlockNumber) = FindInteriorCell(skyrimMod, banneredMareKey);
var banneredMare = banneredMareOriginal.DeepCopy();
banneredMare.Persistent.Clear();
banneredMare.Temporary.Clear();
banneredMare.NavigationMeshes.Clear();
banneredMare.Persistent.Add(seraRef);
Console.WriteLine($"Bannered Mare {banneredMare.FormKey} copied from Skyrim.esm (block {banneredBlockNumber}, sub-block {banneredSubBlockNumber})");

// Interior cell groups, keyed by block then sub-block (last two decimal digits of the FormID, as the CK writes them).
var interiorBlocks = new Dictionary<int, CellBlock>();
var interiorSubBlocks = new Dictionary<(int Block, int Sub), CellSubBlock>();
void AddInteriorCell(Cell cell, int blockNumber, int subBlockNumber)
{
    if (!interiorBlocks.TryGetValue(blockNumber, out var block))
    {
        block = new CellBlock { BlockNumber = blockNumber, GroupType = GroupTypeEnum.InteriorCellBlock };
        interiorBlocks[blockNumber] = block;
    }
    if (!interiorSubBlocks.TryGetValue((blockNumber, subBlockNumber), out var sub))
    {
        sub = new CellSubBlock { BlockNumber = subBlockNumber, GroupType = GroupTypeEnum.InteriorCellSubBlock };
        interiorSubBlocks[(blockNumber, subBlockNumber)] = sub;
        block.SubBlocks.Add(sub);
    }
    sub.Cells.Add(cell);
}
AddInteriorCell(banneredMare, banneredBlockNumber, banneredSubBlockNumber);
Console.WriteLine($"Sera ACHR {seraRef.FormKey} in Bannered Mare");

// Holding cell: an empty interior with one persistent XMarkerHeading. Papyrus/SKSE parks stored
// followers at the marker (resolved by local id 0x831 in NFFAdventures.esp).
var holdingCell = new Cell(Key(0x830), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_HoldingCell",
    Name = "NFF Adventures Holding",
    Flags = Cell.Flag.IsInteriorCell | Cell.Flag.CantTravelFromHere,
};
var holdingMarker = new PlacedObject(Key(0x831), SkyrimRelease.SkyrimSE);
holdingMarker.Base.SetTo(SkyrimForm(0x34)); // XMarkerHeading
holdingMarker.EditorID = "nffa_HoldingMarker";
holdingMarker.Placement = new Placement
{
    Position = new P3Float(0f, 0f, 0f),
    Rotation = new P3Float(0f, 0f, 0f),
};
holdingMarker.MajorRecordFlagsRaw |= 0x400; // Persistent
holdingCell.Persistent.Add(holdingMarker);

// Haul ledger chest — remote container opened via Sera dialogue (not her actor inventory).
var chestTemplate = skyrimMod.Containers.FirstOrDefault(c => c.EditorID == "Chest")
    ?? skyrimMod.Containers.FirstOrDefault(c => (c.EditorID ?? "").Contains("Chest", StringComparison.OrdinalIgnoreCase))
    ?? throw new InvalidOperationException("No Chest CONT found in Skyrim.esm");
var haulChestBase = chestTemplate.Duplicate(Key(0x848));
haulChestBase.EditorID = "nffa_HaulChest";
haulChestBase.Name = "Order Haul";
haulChestBase.Items?.Clear();
haulChestBase.VirtualMachineAdapter = null;
var haulChestRef = new PlacedObject(Key(0x849), SkyrimRelease.SkyrimSE);
haulChestRef.Base.SetTo(haulChestBase.FormKey);
haulChestRef.EditorID = "nffa_HaulChestRef";
haulChestRef.Placement = new Placement
{
    Position = new P3Float(64f, 0f, 0f),
    Rotation = new P3Float(0f, 0f, 0f),
};
haulChestRef.MajorRecordFlagsRaw |= 0x400; // Persistent
holdingCell.Persistent.Add(haulChestRef);
// 0x830 = 2096 decimal: block 6, sub-block 9.
AddInteriorCell(holdingCell, 6, 9);
Console.WriteLine($"Holding cell {holdingCell.FormKey} marker {holdingMarker.FormKey}");
Console.WriteLine($"Haul chest {haulChestBase.FormKey} ref {haulChestRef.FormKey}");

// Priority 60 so TopLevel topics compete with follower frameworks (NFF uses high priorities too).
var quest = new Quest(Key(0x801), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_MainQuest",
    Name = "NFF Adventures",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 60,
    NextAliasID = 2,
};

QuestStage MakeStage(ushort index, string journal, QuestStage.Flag? flags = null, bool completeQuest = false)
{
    var stage = new QuestStage { Index = index };
    if (flags is { } f)
        stage.Flags = f;
    var entry = new QuestLogEntry { Entry = journal };
    if (completeQuest)
        entry.Flags = QuestLogEntry.Flag.CompleteQuest;
    stage.LogEntries.Add(entry);
    return stage;
}

// No journal entry until the courier delivers Sera's letter (nffa_MainQuest.SyncInvite sets stage 5).
quest.Stages.Add(new QuestStage { Index = 0, Flags = QuestStage.Flag.StartUpStage });
quest.Stages.Add(MakeStage(5,
    "A courier brought me a letter from Sera Halden. She's at the Bannered Mare in Whiterun, and wants to talk about putting my followers to work."));
quest.Stages.Add(MakeStage(10,
    "Sera unlocked Adventures: Missions. I should open the board with that lesser power, or by asking the guild master about missions."));
quest.Stages.Add(MakeStage(20,
    "The board is open. I need to pick a contract, assign one to three available followers, and send them out."));
quest.Stages.Add(MakeStage(30,
    "A team is in the field - or already back. When they return, I should talk to the guild master to trade the haul and sell the rest."));
quest.Stages.Add(MakeStage(40,
    "I've got the hang of the Order's ledger. Sera keeps the books for hauls. The lesser power opens the board anytime.",
    completeQuest: true));

var objMeet = new QuestObjective
{
    Index = 0,
    DisplayText = "Talk to Sera Halden at the Bannered Mare",
};
objMeet.Targets.Add(new QuestObjectiveTarget { AliasID = 1 });
quest.Objectives.Add(objMeet);
quest.Objectives.Add(new QuestObjective
{
    Index = 10,
    DisplayText = "Open Adventures: Missions",
});
quest.Objectives.Add(new QuestObjective
{
    Index = 20,
    DisplayText = "Start a mission with 1-3 followers",
});
var objSettle = new QuestObjective
{
    Index = 30,
    DisplayText = "Settle the haul with Sera",
};
objSettle.Targets.Add(new QuestObjectiveTarget { AliasID = 1 });
quest.Objectives.Add(objSettle);

// Sera's invitation. nffa_MainQuest gives it to the vanilla courier by this FormID.
var inviteLetter = skyrimMod.Books.First(b => b.FormKey == SkyrimForm(0x05224A)).Duplicate(Key(0x898)); // DBEntranceLetter
inviteLetter.EditorID = "nffa_InviteLetter";
inviteLetter.Name = "Letter from Sera Halden";
inviteLetter.VirtualMachineAdapter = null;
inviteLetter.BookText = GuildSeal() + string.Join("\n",
    "<font face='$HandwrittenFont' size='20'>To the one everybody seems to be following,",
    "",
    "Word is you've a home of your own now, and more companions than you can take into one fight. That's good steel sitting by the fire.",
    "",
    "I keep the ledger for the Adventurer's Guild. We have contracts all over Skyrim, and not enough people to send. Yours could earn their keep while you see to the big threats.",
    "",
    "If that interests you, come and find me at the Bannered Mare in Whiterun.",
    "",
    "- Sera Halden</font>");

var playerAlias = new QuestAlias
{
    Name = "PlayerAlias",
    ID = 0,
    Type = QuestAlias.TypeEnum.Reference,
    Flags = QuestAlias.Flag.AllowReserved,
};
playerAlias.ForcedReference.SetTo(SkyrimForm(0x14));
quest.Aliases.Add(playerAlias);

var seraAlias = new QuestAlias
{
    Name = "SeraAlias",
    ID = 1,
    Type = QuestAlias.TypeEnum.Reference,
    Flags = QuestAlias.Flag.AllowReserved | QuestAlias.Flag.AllowDead | QuestAlias.Flag.AllowDisabled,
};
// Specific reference to the placed ACHR — UniqueActor fill alone won't track until she's loaded.
seraAlias.ForcedReference.SetTo(seraRef.FormKey);
quest.Aliases.Add(seraAlias);

var openEffect = MakePowerEffect(Key(0x802), "nffa_OpenEffect", "Adventures: Missions");
var openPower = MakePower(Key(0x803), "nffa_OpenPower", "Adventures: Missions",
    "Opens the NFF Adventures mission board (Magelight). Talk to Sera Halden first.", openEffect);

var portraitEffect = MakePowerEffect(Key(0x832), "nffa_PortraitEffect", "Adventures: Photo Booth");
var portraitPower = MakePower(Key(0x833), "nffa_PortraitPower", "Adventures: Photo Booth",
    "Open the photo booth for the target under your reticle, or take a shot if the booth is already open.", portraitEffect);

// Boon abilities: Constant Effect + FX Persist Hit Shader (vanilla EFSH). Local IDs fixed for Apply.cpp.
var (divineFavorFx, divineFavorAb) = MakePersistShaderAbility(
    Key(0x840), Key(0x841), "nffa_DivineFavor", "Divine Favor", 0x04E220); // HealMysticFXS
var (arcaneAttunedFx, arcaneAttunedAb) = MakePersistShaderAbility(
    Key(0x842), Key(0x843), "nffa_ArcaneAttuned", "Arcane Attuned", 0x0ABF08); // AbsorbBlueFXS
var (shadowSoftFx, shadowSoftAb) = MakePersistShaderAbility(
    Key(0x844), Key(0x845), "nffa_ShadowSoft", "Shadow Soft", 0x0C5EF7); // GhostFXShaderNightingale
var (woodswalkerFx, woodswalkerAb) = MakePersistShaderAbility(
    Key(0x846), Key(0x847), "nffa_Woodswalker", "Woodswalker", 0x0ABF07); // AbsorbGreenFXS

// Vice abilities, synced by ViceApply.cpp. Local IDs fixed there.
var (withdrawalFxs, withdrawalAb) = MakeStatAbility(Key(0x891), "nffa_Withdrawal", "Withdrawal",
    (Key(0x890), ActorValue.StaminaRateMult, -50), (Key(0x896), ActorValue.SpeedMult, -10));
var (highFxs, highAb) = MakeStatAbility(Key(0x893), "nffa_SkoomaHigh", "Skooma High",
    (Key(0x892), ActorValue.StaminaRateMult, 100), (Key(0x897), ActorValue.SpeedMult, 15));

// Hair tint ColorForms — RGB must match mutations.json hairTint + HairTintApply.cpp table.
var hairTintBlood = MakeHairTint(Key(0x870), "nffa_HairTintBlood", "NFFA Hair Blood", 0x5A, 0x0C, 0x14);
var hairTintHag = MakeHairTint(Key(0x871), "nffa_HairTintHag", "NFFA Hair Hag", 0x7A, 0x7A, 0x5A);
var hairTintAsh = MakeHairTint(Key(0x872), "nffa_HairTintAsh", "NFFA Hair Ash", 0xB8, 0xB8, 0xC0);
var hairTintDaedra = MakeHairTint(Key(0x873), "nffa_HairTintDaedra", "NFFA Hair Daedra", 0x3A, 0x14, 0x58);
var hairTintDark = MakeHairTint(Key(0x874), "nffa_HairTintDark", "NFFA Hair Dark", 0x3C, 0x24, 0x14);

// Map-marker track for Sera — started/hidden from Magelight History toggle (not SEQ).
var trackQuest = new Quest(Key(0x834), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_TrackSera",
    Name = "Find Sera Halden",
    Priority = 30,
    NextAliasID = 1,
};
trackQuest.Stages.Add(MakeStage(0, "Sera Halden keeps the Order's books. Find her when you need to settle a haul.",
    QuestStage.Flag.StartUpStage));
var trackObj = new QuestObjective
{
    Index = 0,
    DisplayText = "Find Sera Halden",
};
trackObj.Targets.Add(new QuestObjectiveTarget { AliasID = 0 });
trackQuest.Objectives.Add(trackObj);
var trackAlias = new QuestAlias
{
    Name = "SeraAlias",
    ID = 0,
    Type = QuestAlias.TypeEnum.Reference,
    Flags = QuestAlias.Flag.AllowReserved | QuestAlias.Flag.AllowDead | QuestAlias.Flag.AllowDisabled,
};
trackAlias.ForcedReference.SetTo(seraRef.FormKey);
trackQuest.Aliases.Add(trackAlias);
trackQuest.VirtualMachineAdapter = new QuestAdapter { Version = 5, ObjectFormat = 2 };
trackQuest.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_TrackSera",
    Flags = ScriptEntry.Flag.Local,
});

// Talk-required returns — ForceRef aliases filled at runtime from pendingTalks.
// Start-game-enabled (SEQ) and left running: Stop/Start blanks markers and alias names.
var talkQuest = new Quest(Key(0x851), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_TalkFollowers",
    Name = "A Word with Your Followers",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 40,
    NextAliasID = 8,
    Type = Quest.TypeEnum.Misc,
};
talkQuest.Stages.Add(MakeStage(0,
    "Someone came back from a contract changed. They want a word when I'm ready.",
    QuestStage.Flag.StartUpStage));
for (uint aliasId = 0; aliasId < 8; aliasId++)
{
    var talkAlias = new QuestAlias
    {
        Name = $"TalkFollower{aliasId}",
        ID = aliasId,
        Type = QuestAlias.TypeEnum.Reference,
        // Optional empty slots; StoresText so <Alias=...> shows the follower's name.
        Flags = QuestAlias.Flag.Optional | QuestAlias.Flag.AllowReserved
            | QuestAlias.Flag.AllowDead | QuestAlias.Flag.AllowDisabled
            | QuestAlias.Flag.StoresText,
    };
    talkQuest.Aliases.Add(talkAlias);
    var talkObj = new QuestObjective
    {
        Index = (ushort)aliasId,
        DisplayText = $"Talk to <Alias=TalkFollower{aliasId}>",
    };
    talkObj.Targets.Add(new QuestObjectiveTarget { AliasID = (int)aliasId });
    talkQuest.Objectives.Add(talkObj);
}
talkQuest.VirtualMachineAdapter = new QuestAdapter { Version = 5, ObjectFormat = 2 };
talkQuest.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_TalkFollowers",
    Flags = ScriptEntry.Flag.Local,
});

// Manual roster track (History-style map pins). Cap 3 — ST WorkerTracking pattern.
var rosterTrackQuest = new Quest(Key(0x860), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_TrackFollowers",
    Name = "Track Followers",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 35,
    NextAliasID = 3,
    Type = Quest.TypeEnum.Misc,
};
rosterTrackQuest.Stages.Add(MakeStage(0,
    "Followers marked on the Adventures Board roster.",
    QuestStage.Flag.StartUpStage));
for (uint aliasId = 0; aliasId < 3; aliasId++)
{
    var rosterAlias = new QuestAlias
    {
        Name = $"TrackFollower{aliasId}",
        ID = aliasId,
        Type = QuestAlias.TypeEnum.Reference,
        Flags = QuestAlias.Flag.Optional | QuestAlias.Flag.AllowReserved
            | QuestAlias.Flag.AllowDead | QuestAlias.Flag.AllowDisabled
            | QuestAlias.Flag.StoresText,
    };
    rosterTrackQuest.Aliases.Add(rosterAlias);
    var rosterObj = new QuestObjective
    {
        Index = (ushort)aliasId,
        DisplayText = $"Tracked: <Alias=TrackFollower{aliasId}>",
    };
    rosterObj.Targets.Add(new QuestObjectiveTarget { AliasID = (int)aliasId });
    rosterTrackQuest.Objectives.Add(rosterObj);
}
rosterTrackQuest.VirtualMachineAdapter = new QuestAdapter { Version = 5, ObjectFormat = 2 };
rosterTrackQuest.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_TrackFollowers",
    Flags = ScriptEntry.Flag.Local,
});

var questKey = quest.FormKey;

// Intro (stage 5 only, Sera): explains the system, teaches powers, then unlocks the board.
// Gate on BoardTalkFac (on her base) like the other Sera topics — GetIsAliasRef was silently
// failing in dialogue, so the journal objective never advanced.
var introTopic = MakeTopic(Key(0x809), "nffa_IntroTopic", "I heard you know of some additional work that needs to be done?");
introTopic.Priority = 90; // Sit above NFF follower clutter so the quest line is easy to spot.
var introInfo = MakeInfo(Key(0x80A), "nffa_Intro_0",
    "I did. I keep the Order's ledger. I have contracts for your companions while you handle the big threats.",
    extraLines:
    [
        "That's what Adventures are: pick a job from the board, assign one to three people who are free, pay for their supplies, and send them out.",
        "Their odds ride on level, skills, and the gear they wear. When they return, settle the haul with me: take what you want, or ask me to sell the rest.",
        "I'll teach you two spells. Adventures: Missions opens the board. Adventures: Photo Booth captures faces for the roster.",
        "Use Missions when you're ready. Ask me anytime if you want the ledger again, and you're welcome to hire me if you'd rather keep the desk somewhere else.",
    ]);
// MakeInfo already adds BoardTalkFac; gate on the letter having arrived and the tutorial not yet unlocked.
introInfo.Conditions.Add(StageDone(questKey, 5));
introInfo.Conditions.Add(StageNotDone(questKey, 10));
introTopic.Responses.Add(introInfo);
// Asked before the letter: hint at what she is waiting for. No script, so it unlocks nothing.
var introEarlyInfo = MakeInfo(Key(0x899), "nffa_IntroEarly_0",
    "There's work, but not for someone on their own. Get yourself a home, and at least two companions to fill it.",
    extraLines: ["When you have, I'll hear about it. Watch for a courier."]);
introEarlyInfo.Conditions.Add(StageNotDone(questKey, 5));
introEarlyInfo.Conditions.Add(StageNotDone(questKey, 10));
introTopic.Responses.Add(introEarlyInfo);
LinkResponseChain(introTopic);

var introBranch = new DialogBranch(Key(0x808), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_IntroBranch",
    Quest = quest.ToLink(),
    StartingTopic = introTopic.ToNullableLink(),
    Flags = DialogBranch.Flag.TopLevel,
    Category = DialogBranch.CategoryType.Player,
};
introTopic.Branch = introBranch.ToNullableLink();

// Open board (after unlock): guild master only (BoardTalkFac synced at runtime).
// Priority stack for the post-unlock trio: Settle → Sell → Missions (higher first in the list).
var openBoardTopic = MakeTopic(Key(0x806), "nffa_OpenBoardTopic", "Let's see what missions are available.");
openBoardTopic.Priority = 50;
var openBoardInfo = MakeInfo(Key(0x807), "nffa_OpenBoard_0", "Of course - here's the ledger.");
openBoardInfo.Conditions.Add(StageDone(questKey, 10));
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

// Settle haul: deposit into Order Haul chest + open it (guild master / BoardTalkFac).
var openHaulTopic = MakeTopic(Key(0x811), "nffa_OpenHaulTopic", "Let's settle the haul.");
openHaulTopic.Priority = 52;
var openHaulInfo = MakeInfo(Key(0x812), "nffa_OpenHaul_0", "Here's the Order's haul chest. Take what you need.");
openHaulInfo.Conditions.Add(StageDone(questKey, 10));
openHaulInfo.Conditions.Add(GlobalIs(haulReadyKey, 1));
openHaulTopic.Responses.Add(openHaulInfo);
LinkResponseChain(openHaulTopic);

var openHaulBranch = new DialogBranch(Key(0x810), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_OpenHaulBranch",
    Quest = quest.ToLink(),
    StartingTopic = openHaulTopic.ToNullableLink(),
    Flags = DialogBranch.Flag.TopLevel,
    Category = DialogBranch.CategoryType.Player,
};
openHaulTopic.Branch = openHaulBranch.ToNullableLink();

// Sell remaining haul items for gold.
var sellHaulTopic = MakeTopic(Key(0x814), "nffa_SellHaulTopic", "Sell the rest of the haul.");
sellHaulTopic.Priority = 51;
var sellHaulInfo = MakeInfo(Key(0x815), "nffa_SellHaul_0", "I'll convert what's left and settle the books.");
sellHaulInfo.Conditions.Add(StageDone(questKey, 10));
sellHaulInfo.Conditions.Add(GlobalIs(haulReadyKey, 1));
sellHaulTopic.Responses.Add(sellHaulInfo);
LinkResponseChain(sellHaulTopic);

var sellHaulBranch = new DialogBranch(Key(0x813), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_SellHaulBranch",
    Quest = quest.ToLink(),
    StartingTopic = sellHaulTopic.ToNullableLink(),
    Flags = DialogBranch.Flag.TopLevel,
    Category = DialogBranch.CategoryType.Player,
};
sellHaulTopic.Branch = sellHaulBranch.ToNullableLink();

// Skip practice (Sera, stages 20–30). BoardTalkFac from MakeInfo — same gate as other Sera lines.
var skipTopic = MakeTopic(Key(0x80C), "nffa_SkipTopic", "I've got the idea - let's move on.");
var skipInfo = MakeInfo(Key(0x80D), "nffa_Skip_0", "Fair enough. The board's yours whenever you need it.");
skipInfo.Conditions.Add(StageDone(questKey, 20));
skipInfo.Conditions.Add(StageNotDone(questKey, 40));
skipTopic.Responses.Add(skipInfo);
LinkResponseChain(skipTopic);

var skipBranch = new DialogBranch(Key(0x80B), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_SkipBranch",
    Quest = quest.ToLink(),
    StartingTopic = skipTopic.ToNullableLink(),
    Flags = DialogBranch.Flag.TopLevel,
    Category = DialogBranch.CategoryType.Player,
};
skipTopic.Branch = skipBranch.ToNullableLink();

// WantsWord reveal openers (followers with pendingTalks). Shared fragment delivers Catalog prose.
(DialogTopic topic, DialogBranch branch) MakeTalkTopic(
    FormKey topicKey, FormKey infoKey, FormKey branchKey, string editorStem, string playerLine, string ack)
{
    var topic = new DialogTopic(topicKey, SkyrimRelease.SkyrimSE)
    {
        EditorID = $"{editorStem}Topic",
        Name = playerLine,
        Quest = talkQuest.ToNullableLink(),
        Category = DialogTopic.CategoryEnum.Topic,
        Subtype = DialogTopic.SubtypeEnum.Custom,
        SubtypeName = new RecordType("CUST"),
        Priority = 55,
    };
    var info = new DialogResponses(infoKey, SkyrimRelease.SkyrimSE)
    {
        EditorID = $"{editorStem}_0",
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
        Text = ack,
    });
    info.Conditions.Add(InFaction(wantsWordFacKey));
    topic.Responses.Add(info);
    LinkResponseChain(topic);
    var branch = new DialogBranch(branchKey, SkyrimRelease.SkyrimSE)
    {
        EditorID = $"{editorStem}Branch",
        Quest = talkQuest.ToLink(),
        StartingTopic = topic.ToNullableLink(),
        Flags = DialogBranch.Flag.TopLevel,
        Category = DialogBranch.CategoryType.Player,
    };
    topic.Branch = branch.ToNullableLink();
    return (topic, branch);
}

// One TopLevel opener — multiple pending reveals are delivered together after this ack.
var (talkTopicWord, talkTopicWordBranch) = MakeTalkTopic(Key(0x852), Key(0x855), Key(0x858), "nffa_TalkWord",
    "You look like you wanted a word.",
    "I did. Better from me than from rumor.");

var questLink = new FormLink<ISkyrimMajorRecordGetter>(quest.FormKey);
var powerLink = new FormLink<ISkyrimMajorRecordGetter>(openPower.FormKey);
var portraitPowerLink = new FormLink<ISkyrimMajorRecordGetter>(portraitPower.FormKey);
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
        new ScriptObjectProperty { Name = "PortraitPower", Flags = ScriptProperty.Flag.Edited, Object = portraitPowerLink },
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

portraitEffect.VirtualMachineAdapter = new VirtualMachineAdapter { Version = 5, ObjectFormat = 2 };
portraitEffect.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
{
    Name = "nffa_PortraitEffect",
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

AttachTopicScript(introTopic, "nffa_IntroFragment", questLink);
introEarlyInfo.VirtualMachineAdapter = null;
AttachTopicScript(openBoardTopic, "nffa_OpenBoardFragment", questLink);
AttachTopicScript(openHaulTopic, "nffa_OpenHaulFragment", questLink);
AttachTopicScript(sellHaulTopic, "nffa_SellHaulFragment", questLink);
AttachTopicScript(skipTopic, "nffa_SkipFragment", questLink);
AttachTalkRevealScript(talkTopicWord);

mod.HeadParts.Add(seraHair);
mod.HeadParts.Add(seraHairline);
mod.HeadParts.Add(seraHairScalp);
mod.Npcs.Add(starterNpc);
mod.Books.Add(inviteLetter);
mod.Containers.Add(haulChestBase);
mod.Relationships.Add(seraPlayerRela);
foreach (var block in interiorBlocks.OrderBy(kv => kv.Key).Select(kv => kv.Value))
    mod.Cells.Records.Add(block);
mod.Quests.Add(quest);
mod.Quests.Add(trackQuest);
mod.Quests.Add(talkQuest);
mod.Quests.Add(rosterTrackQuest);
mod.MagicEffects.Add(openEffect);
mod.MagicEffects.Add(portraitEffect);
mod.MagicEffects.Add(divineFavorFx);
mod.MagicEffects.Add(arcaneAttunedFx);
mod.MagicEffects.Add(shadowSoftFx);
mod.MagicEffects.Add(woodswalkerFx);
foreach (var viceFx in withdrawalFxs.Concat(highFxs))
    mod.MagicEffects.Add(viceFx);
mod.Spells.Add(withdrawalAb);
mod.Spells.Add(highAb);
mod.Spells.Add(openPower);
mod.Spells.Add(portraitPower);
mod.Spells.Add(divineFavorAb);
mod.Spells.Add(arcaneAttunedAb);
mod.Spells.Add(shadowSoftAb);
mod.Spells.Add(woodswalkerAb);
mod.Colors.Add(hairTintBlood);
mod.Colors.Add(hairTintHag);
mod.Colors.Add(hairTintAsh);
mod.Colors.Add(hairTintDaedra);
mod.Colors.Add(hairTintDark);
// Depart send-off: high-priority quest aliases own a Travel pack so NFF sandbox cannot steal AI.
// Duplicate vanilla defaultTravelToLinkCustom01 (LinkCustom01) — null-keyword Location never walks.
// Runtime ForceRef's the walker and points LinkCustom01 at a temp door/zone marker.
var travelTemplatePack = skyrimMod.Packages.FirstOrDefault(p => p.FormKey.ID == 0x0235E0)
    ?? throw new InvalidOperationException("Missing defaultTravelToLinkCustom01 (0x0235E0) in Skyrim.esm");
var departTravel = travelTemplatePack.Duplicate(Key(0x880));
departTravel.EditorID = "nffa_DepartTravel";
departTravel.Flags = Package.Flag.MustComplete
    | Package.Flag.PreferredSpeed
    | Package.Flag.ContinueIfPcNear;
departTravel.PreferredSpeed = Package.Speed.Walk;
if (departTravel.Data.TryGetValue(0, out var departLocData) && departLocData is PackageDataLocation departLoc)
{
    departLoc.Name = "Place to Travel";
    if (departLoc.Location is LocationTargetRadius departRadius)
    {
        departRadius.Radius = 160;
        // Keep LocationKeyword.Link = LinkCustom01 from the vanilla template.
    }
}

// Priority 100 — above NFF / DA02-style alias packages (~90–96) so the walk sticks.
var departQuest = new Quest(Key(0x881), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_DepartQuest",
    Name = "NFF Adventures Depart",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 100,
    NextAliasID = 9,
};
departTravel.OwnerQuest.SetTo(departQuest.FormKey);
for (uint slot = 0; slot < 9; slot++)
{
    var walker = new QuestAlias
    {
        Name = $"DepartWalker{slot}",
        ID = slot,
        Type = QuestAlias.TypeEnum.Reference,
        Flags = QuestAlias.Flag.Optional
            | QuestAlias.Flag.AllowReserved
            | QuestAlias.Flag.AllowDead
            | QuestAlias.Flag.AllowDisabled,
    };
    walker.PackageData.Add(new FormLink<IPackageGetter>(departTravel.FormKey));
    departQuest.Aliases.Add(walker);
}
Console.WriteLine($"Depart travel package {departTravel.FormKey}");
Console.WriteLine($"Depart quest {departQuest.FormKey} priority {departQuest.Priority} slots {departQuest.Aliases.Count}");

// Alcohol habit bedtime: aliases own a Sleep pack (filled/cleared by ViceApply.cpp). Priority sits above
// NFF's home quest (98) and leave at an inn (99), or guests with the habit never go to bed. It shares 100 with the
// depart walk: TickVices empties the slot of anyone on a mission, so the two only meet for a moment.
// Vanilla pack with no door locks and no trespass warning.
var bedPack = (skyrimMod.Packages.FirstOrDefault(p => p.FormKey.ID == 0x10F6A0)
    ?? throw new InvalidOperationException("Missing DefaultSleepAnytimeNoLockNoWarn (0x10F6A0) in Skyrim.esm"))
    .Duplicate(Key(0x894));
bedPack.EditorID = "nffa_ViceSleep";
if (!bedPack.Data.TryGetValue(0, out var bedLocData) || bedLocData is not PackageDataLocation bedLoc)
    throw new InvalidOperationException("Sleep package has no location data at index 0");
// Vanilla searches around the editor location, which followers have long left.
bedLoc.Location = new LocationTargetRadius
{
    Target = new LocationFallback { Type = LocationTargetRadius.LocationType.NearSelf },
    Radius = 4096,
};
var bedQuest = new Quest(Key(0x895), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_ViceBedQuest",
    Name = "NFF Adventures Bedtime",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 100,
    NextAliasID = 8,
};
bedPack.OwnerQuest.SetTo(bedQuest.FormKey);
for (uint slot = 0; slot < 8; slot++)
{
    var sleeper = new QuestAlias
    {
        Name = $"Sleeper{slot}",
        ID = slot,
        Type = QuestAlias.TypeEnum.Reference,
        Flags = QuestAlias.Flag.Optional
            | QuestAlias.Flag.AllowReserved
            | QuestAlias.Flag.AllowDead
            | QuestAlias.Flag.AllowDisabled,
    };
    sleeper.PackageData.Add(new FormLink<IPackageGetter>(bedPack.FormKey));
    bedQuest.Aliases.Add(sleeper);
}

// Leave at an inn: aliases own a Sandbox pack around the inn's marker (filled/cleared by Vacation.cpp, which
// links each guest to the marker with LinkCustom02). NFF's home quest has priority 98 and wins over anything lower:
// guests ran off home. Keep this above it, and below bedtime and the depart walk (100).
var innPack = (skyrimMod.Packages.FirstOrDefault(p => p.FormKey.ID == 0x0DD837)
    ?? throw new InvalidOperationException("Missing DefaultSandboxLinkCustom02512 (0x0DD837) in Skyrim.esm"))
    .Duplicate(Key(0x8C0));
innPack.EditorID = "nffa_InnSandbox";
if (innPack.Data.Values.OfType<PackageDataLocation>().Single().Location is not LocationTargetRadius innRadius)
    throw new InvalidOperationException("Sandbox package has no location radius");
innRadius.Radius = 800; // keeps LocationKeyword.Link = LinkCustom02 from the vanilla template
var innQuest = new Quest(Key(0x8C1), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_InnQuest",
    Name = "NFF Adventures Leave",
    Flags = Quest.Flag.StartGameEnabled,
    Priority = 99,
    NextAliasID = 12,
};
innPack.OwnerQuest.SetTo(innQuest.FormKey);
for (uint slot = 0; slot < 12; slot++)
{
    var guest = new QuestAlias
    {
        Name = $"Guest{slot}",
        ID = slot,
        Type = QuestAlias.TypeEnum.Reference,
        Flags = QuestAlias.Flag.Optional
            | QuestAlias.Flag.AllowReserved
            | QuestAlias.Flag.AllowDead
            | QuestAlias.Flag.AllowDisabled,
    };
    guest.PackageData.Add(new FormLink<IPackageGetter>(innPack.FormKey));
    innQuest.Aliases.Add(guest);
}

// "This round's on me": for guests who haven't had one on this leave (Vacation.cpp keeps the faction, and the
// price is Stamina.h's kRoundGold). One of four answers, picked at random.
const int roundGold = 50;
var innGuestFac = new Faction(Key(0x8C2), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_InnGuestFac",
    Name = "NFF Adventures Inn Guest",
};
var roundTopic = MakeTopic(Key(0x8C3), "nffa_RoundTopic", $"This round's on me. ({roundGold} gold)");
roundTopic.Quest.SetTo(innQuest);
roundTopic.Priority = 56;
string[] roundLines =
[
    "Now that's what I call leave. Sit down, sit down.",
    "You're buying? Then I'm feeling better already.",
    "One more of these and I might even miss the road.",
    "Don't tell Sera. She'll have me back on the ledger by morning.",
];
for (var i = 0; i < roundLines.Length; i++)
{
    var info = MakeInfo(Key(0x8C5 + (uint)i), $"nffa_Round_{i}", roundLines[i]);
    info.Flags!.Flags |= DialogResponses.Flag.Random;
    if (i == roundLines.Length - 1)
        info.Flags.Flags |= DialogResponses.Flag.RandomEnd;
    info.Conditions.Clear();
    info.Conditions.Add(InFaction(innGuestFac.FormKey));
    info.Conditions.Add(PlayerHasGold(roundGold));
    roundTopic.Responses.Add(info);
}
LinkResponseChain(roundTopic);
AttachTalkRevealScript(roundTopic, "nffa_BuyRoundFragment");
var roundBranch = new DialogBranch(Key(0x8C4), SkyrimRelease.SkyrimSE)
{
    EditorID = "nffa_RoundBranch",
    Quest = innQuest.ToLink(),
    StartingTopic = roundTopic.ToNullableLink(),
    Flags = DialogBranch.Flag.TopLevel,
    Category = DialogBranch.CategoryType.Player,
};
roundTopic.Branch = roundBranch.ToNullableLink();

AddCures();
AddCursedWeapons();

mod.Factions.Add(innGuestFac);
mod.Factions.Add(boardTalkFac);
mod.Factions.Add(wantsWordFac);
mod.Factions.Add(portraitCloneFac);
mod.Globals.Add(haulReadyGlobal);
mod.Packages.Add(departTravel);
mod.Quests.Add(departQuest);
mod.Packages.Add(bedPack);
mod.Quests.Add(bedQuest);
mod.Packages.Add(innPack);
mod.Quests.Add(innQuest);
mod.DialogTopics.Add(introTopic);
mod.DialogTopics.Add(openBoardTopic);
mod.DialogTopics.Add(openHaulTopic);
mod.DialogTopics.Add(sellHaulTopic);
mod.DialogTopics.Add(skipTopic);
mod.DialogTopics.Add(talkTopicWord);
mod.DialogTopics.Add(roundTopic);
foreach (var t in seraFollowerTopics)
    mod.DialogTopics.Add(t);
mod.DialogBranches.Add(introBranch);
mod.DialogBranches.Add(openBoardBranch);
mod.DialogBranches.Add(openHaulBranch);
mod.DialogBranches.Add(sellHaulBranch);
mod.DialogBranches.Add(skipBranch);
mod.DialogBranches.Add(talkTopicWordBranch);
mod.DialogBranches.Add(roundBranch);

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

// Fingerprint of everything the CK bakes into Sera's FaceGen. build.sh ships the staged FaceGen only
// while it matches; a stale one would give her the dark-face bug.
var faceHashPath = Path.Combine(outputDir, "NFFAdventures.sera-face.hash");
File.WriteAllText(faceHashPath, FaceHash(starterNpc) + "\n");
Console.WriteLine($"Sera face hash {File.ReadAllText(faceHashPath).Trim()}");

var seqDir = Path.Combine(outputDir, "Seq");
Directory.CreateDirectory(seqDir);
var seqPath = Path.Combine(seqDir, "NFFAdventures.seq");
// SEQ ids are file-relative: the top byte is our own index, after the masters. Without it they point
// into Skyrim.esm, and dialogue is missing until the player saves and reloads.
var seqPrefix = (uint)mod.ModHeader.MasterReferences.Count << 24;
using (var seq = File.Create(seqPath))
using (var writer = new BinaryWriter(seq))
{
    writer.Write(seqPrefix | quest.FormKey.ID);
    writer.Write(seqPrefix | talkQuest.FormKey.ID);
    writer.Write(seqPrefix | rosterTrackQuest.FormKey.ID);
    writer.Write(seqPrefix | departQuest.FormKey.ID);
    writer.Write(seqPrefix | bedQuest.FormKey.ID);
    writer.Write(seqPrefix | innQuest.FormKey.ID);
    // Vanilla start-game quests we add lines to; Skyrim.esm is index 0.
    foreach (var vanillaQuest in seraFollowerTopics.Select(t => t.Quest.FormKey).Distinct().OrderBy(k => k.ID))
        if (skyrimMod.Quests.First(q => q.FormKey == vanillaQuest).Flags.HasFlag(Quest.Flag.StartGameEnabled))
            writer.Write(vanillaQuest.ID);
}
Console.WriteLine($"Wrote {seqPath}");

using var check = SkyrimMod.CreateFromBinaryOverlay(outputPath, SkyrimRelease.SkyrimSE);
Console.WriteLine($"Flags {check.ModHeader.Flags} light {check.IsSmallMaster}");
Console.WriteLine($"Topics {check.DialogTopics.Count} branches {check.DialogBranches.Count} factions {check.Factions.Count}");
foreach (var record in check.EnumerateMajorRecords())
    Console.WriteLine($"  {record.FormKey.ID:X6} {record.EditorID}");

return 0;

static int ScrubPex(string[] files, bool checkOnly)
{
    if (files.Length == 0)
    {
        Console.Error.WriteLine("No .pex files given");
        return 1;
    }
    foreach (var file in files)
    {
        var bytes = File.ReadAllBytes(file);
        if (bytes.Length < 18 || BinaryPrimitives.ReadUInt32BigEndian(bytes) != 0xFA57C0DE)
        {
            Console.Error.WriteLine($"Not a Skyrim .pex: {file}");
            return 1;
        }
        var pos = 16;
        Span<byte> Next()
        {
            var length = BinaryPrimitives.ReadUInt16BigEndian(bytes.AsSpan(pos));
            var text = bytes.AsSpan(pos + 2, length);
            pos += 2 + length;
            return text;
        }
        Next(); // source file name
        for (var i = 0; i < 2; i++)
        {
            var text = Next();
            if (!checkOnly)
                text.Fill((byte)'-');
            else if (text.ContainsAnyExcept((byte)'-'))
            {
                Console.Error.WriteLine($"Username or PC name still in {file}");
                return 1;
            }
        }
        if (!checkOnly)
            File.WriteAllBytes(file, bytes);
    }
    Console.WriteLine($"{(checkOnly ? "Checked" : "Scrubbed")} {files.Length} .pex");
    return 0;
}

// The NPC fields a FaceGen export depends on, as one SHA-256.
string FaceHash(Npc npc)
{
    // Same number formatting on every PC, or the hash would change with the locale.
    System.Globalization.CultureInfo.CurrentCulture = System.Globalization.CultureInfo.InvariantCulture;
    var sb = new System.Text.StringBuilder();
    sb.AppendLine($"race {npc.Race.FormKey} female {npc.Configuration.Flags.HasFlag(NpcConfiguration.Flag.Female)}");
    sb.AppendLine($"weight {npc.Weight} height {npc.Height} lighting {npc.TextureLighting}");
    sb.AppendLine($"hairColor {npc.HairColor.FormKeyNullable} headTexture {npc.HeadTexture.FormKeyNullable}");
    sb.AppendLine($"headParts {string.Join(",", npc.HeadParts.Select(h => h.FormKey.ToString()))}");
    if (npc.FaceMorph is { } m)
        sb.AppendLine($"morph {m.NoseLongVsShort} {m.NoseUpVsDown} {m.JawUpVsDown} {m.JawNarrowVsWide} {m.JawForwardVsBack} " +
            $"{m.CheeksUpVsDown} {m.CheeksForwardVsBack} {m.EyesUpVsDown} {m.EyesInVsOut} {m.BrowsUpVsDown} {m.BrowsInVsOut} " +
            $"{m.BrowsForwardVsBack} {m.LipsUpVsDown} {m.LipsInVsOut} {m.ChinNarrowVsWide} {m.ChinUpVsDown} " +
            $"{m.ChinUnderbiteVsOverbite} {m.EyesForwardVsBack}");
    if (npc.FaceParts is { } p)
        sb.AppendLine($"faceParts {p.Nose} {p.Eyes} {p.Mouth}");
    foreach (var t in npc.TintLayers)
        sb.AppendLine($"tint {t.Index} {t.Color} {t.InterpolationValue} {t.Preset}");
    var bytes = System.Security.Cryptography.SHA256.HashData(System.Text.Encoding.UTF8.GetBytes(sb.ToString()));
    return Convert.ToHexString(bytes).ToLowerInvariant();
}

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

// Finds an interior CELL in the Skyrim.esm overlay and the block / sub-block numbers it sits in.
(ICellGetter Item, int Block, int SubBlock) FindInteriorCell(ISkyrimModGetter skyrim, FormKey cellKey)
{
    foreach (var block in skyrim.Cells.Records)
        foreach (var sub in block.SubBlocks)
            foreach (var cell in sub.Cells)
                if (cell.FormKey == cellKey)
                    return (cell, block.BlockNumber, sub.BlockNumber);
    throw new InvalidOperationException($"Cell {cellKey} not found in Skyrim.esm");
}

ColorRecord MakeHairTint(FormKey key, string editorId, string name, byte r, byte g, byte b)
{
    return new ColorRecord(key, SkyrimRelease.SkyrimSE)
    {
        EditorID = editorId,
        Name = name,
        Color = System.Drawing.Color.FromArgb(255, r, g, b),
        Playable = false,
    };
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

// Constant Ability whose Hit Shader is a vanilla EffectShader. FX Persist keeps the membrane
// while the ability stays on the actor (AddSpell from Apply.cpp). No casting art/light.
(MagicEffect Fx, Spell Ab) MakePersistShaderAbility(
    FormKey fxKey, FormKey abKey, string editorIdStem, string name, uint skyrimEfshFormId)
{
    var fx = new MagicEffect(fxKey, SkyrimRelease.SkyrimSE)
    {
        EditorID = editorIdStem + "Fx",
        Name = name,
        Flags = MagicEffect.Flag.NoMagnitude | MagicEffect.Flag.NoArea | MagicEffect.Flag.HideInUI
            | MagicEffect.Flag.FXPersist | MagicEffect.Flag.NoDuration,
        BaseCost = 0,
        CastType = CastType.ConstantEffect,
        TargetType = TargetType.Self,
        CastingSoundLevel = SoundLevel.Silent,
        HitShader = new FormLink<IEffectShaderGetter>(SkyrimForm(skyrimEfshFormId)),
        Archetype = new MagicEffectArchetype
        {
            Type = MagicEffectArchetype.TypeEnum.Script,
            ActorValue = ActorValue.None,
        },
    };
    var ab = new Spell(abKey, SkyrimRelease.SkyrimSE)
    {
        EditorID = editorIdStem + "Ab",
        Name = name,
        Description = "",
        Type = SpellType.Ability,
        CastType = CastType.ConstantEffect,
        TargetType = TargetType.Self,
        ChargeTime = 0,
    };
    ab.Effects.Add(new Effect
    {
        BaseEffect = fx.ToNullableLink(),
        Data = new EffectData { Magnitude = 0, Area = 0, Duration = 0 },
    });
    return (fx, ab);
}

// Hidden constant ability that shifts actor values while it is on the actor (negative = detrimental).
(List<MagicEffect> Fxs, Spell Ab) MakeStatAbility(
    FormKey abKey, string editorIdStem, string name, params (FormKey Key, ActorValue Value, float Amount)[] stats)
{
    var ab = new Spell(abKey, SkyrimRelease.SkyrimSE)
    {
        EditorID = editorIdStem + "Ab",
        Name = name,
        Description = "",
        Type = SpellType.Ability,
        CastType = CastType.ConstantEffect,
        TargetType = TargetType.Self,
        ChargeTime = 0,
    };
    var fxs = new List<MagicEffect>();
    foreach (var (key, value, amount) in stats)
    {
        var flags = MagicEffect.Flag.Recover | MagicEffect.Flag.NoArea | MagicEffect.Flag.HideInUI
            | MagicEffect.Flag.NoDuration;
        if (amount < 0)
            flags |= MagicEffect.Flag.Detrimental;
        var fx = new MagicEffect(key, SkyrimRelease.SkyrimSE)
        {
            EditorID = $"{editorIdStem}{value}Fx",
            Name = name,
            Flags = flags,
            BaseCost = 0,
            CastType = CastType.ConstantEffect,
            TargetType = TargetType.Self,
            CastingSoundLevel = SoundLevel.Silent,
            Archetype = new MagicEffectArchetype
            {
                Type = MagicEffectArchetype.TypeEnum.ValueModifier,
                ActorValue = value,
            },
        };
        fxs.Add(fx);
        ab.Effects.Add(new Effect
        {
            BaseEffect = fx.ToNullableLink(),
            Data = new EffectData { Magnitude = Math.Abs(amount), Area = 0, Duration = 0 },
        });
    }
    return (fxs, ab);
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

DialogResponses MakeInfo(FormKey key, string editorId, string text, string[]? extraLines = null)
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
    byte responseNumber = 1;
    info.Responses.Add(new DialogResponse
    {
        ResponseNumber = responseNumber++,
        Emotion = Emotion.Neutral,
        EmotionValue = 50,
        Text = text,
    });
    if (extraLines is not null)
    {
        foreach (var line in extraLines)
        {
            info.Responses.Add(new DialogResponse
            {
                ResponseNumber = responseNumber++,
                Emotion = Emotion.Neutral,
                EmotionValue = 50,
                Text = line,
            });
        }
    }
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

// Our own cures for R&R trips, one per "cures" row with a recipe in mutations.json. Five records per slot, at
// 0x8D0 + 5*slot: effect, item, cooking recipe, note, known (0x8D0-0x91F are kept for 16 slots). Slots are in
// saves, and src/mutation/Cures.h derives the same ids: change neither. A bad row stops the build.
// The guild's seal, stamped in the top right corner of a page. Made by tools/gen_book_seal.py; books
// load PNGs, not DDS. The text goes straight after it: a line break there would leave an empty line.
static string GuildSeal() =>
    "<p align='right'><img src='img://Textures/Interface/Books/NFFAdventures/Seal.png' height='100' width='100'></p>";

void AddCures()
{
    var path = args.Length > 1
        ? args[1]
        : Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "..",
            "data", "SKSE", "Plugins", "NFFAdventures", "mutations.json"));
    using var json = System.Text.Json.JsonDocument.Parse(File.ReadAllText(path),
        new System.Text.Json.JsonDocumentOptions { CommentHandling = System.Text.Json.JsonCommentHandling.Skip });
    var bowl = skyrimMod.Ingestibles.First(i => i.FormKey == SkyrimForm(0x0F431E));   // FoodVegetableSoup
    var bottle = skyrimMod.Ingestibles.First(i => i.FormKey == SkyrimForm(0x03EADF)); // RestoreHealth03
    var noteTemplate = skyrimMod.Books.First(b => b.FormKey == SkyrimForm(0x10F786));  // a vanilla recipe note
    var used = new HashSet<uint>();
    foreach (var row in json.RootElement.GetProperty("cures").EnumerateArray())
    {
        if (!row.TryGetProperty("recipe", out var recipe))
            continue;
        var name = row.GetProperty("name").GetString()!;
        var slot = recipe.GetProperty("slot").GetUInt32();
        if (slot >= 16 || !used.Add(slot))
            throw new InvalidOperationException($"{name}: slot {slot} is taken or not in 0-15");
        var helps = recipe.GetProperty("helps").GetString()!;
        var inBowl = recipe.GetProperty("look").GetString() switch
        {
            "bowl" => true,
            "bottle" => false,
            var look => throw new InvalidOperationException($"{name}: look \"{look}\" is not bowl or bottle"),
        };
        var stem = "nffa_Cure" + new string(name.Where(char.IsAsciiLetter).ToArray());
        var id = 0x8D0 + slot * 5;

        // A small real effect, so that eating it is not wasted; the cure itself only happens on a trip.
        var effect = new MagicEffect(Key(id), SkyrimRelease.SkyrimSE)
        {
            EditorID = stem + "Effect",
            Name = name,
            Description = $"Restores <mag> points of Stamina. Packed for an R&R trip, it cures {helps}.",
            Archetype = new MagicEffectArchetype(MagicEffectArchetype.TypeEnum.ValueModifier) { ActorValue = ActorValue.Stamina },
            CastType = CastType.FireAndForget,
            TargetType = TargetType.Self,
            Flags = MagicEffect.Flag.NoDuration | MagicEffect.Flag.NoArea,
        };
        var item = (inBowl ? bowl : bottle).Duplicate(Key(id + 1));
        item.EditorID = stem;
        item.Name = name;
        item.Value = 150;
        item.Flags |= Ingestible.Flag.NoAutoCalc;
        item.Effects.Clear();
        item.Effects.Add(new Effect
        {
            BaseEffect = effect.ToNullableLink<IMagicEffectGetter>(),
            Data = new EffectData { Magnitude = 25, Duration = 0, Area = 0 },
        });

        var known = new GlobalShort(Key(id + 4), SkyrimRelease.SkyrimSE) { EditorID = stem + "Known", Data = 0 };

        var cook = new ConstructibleObject(Key(id + 2), SkyrimRelease.SkyrimSE)
        {
            EditorID = stem + "Recipe",
            CreatedObjectCount = 1,
            Items = [],
        };
        cook.CreatedObject.SetTo(item.FormKey);
        cook.WorkbenchKeyword.SetTo(SkyrimForm(0x0A5CB3)); // CraftingCookpot
        cook.Conditions.Add(GlobalIs(known.FormKey, 1));
        var lines = new List<string>();
        foreach (var part in recipe.GetProperty("ingredients").EnumerateArray())
        {
            var partName = part.GetProperty("name").GetString()!;
            var form = SkyrimForm(Convert.ToUInt32(part.GetProperty("form").GetString(), 16));
            var count = part.GetProperty("count").GetInt32();
            if (count < 1 || skyrimMod.Ingredients.All(i => i.FormKey != form))
                throw new InvalidOperationException($"{name}: {partName} ({form}) is not an ingredient of Skyrim.esm");
            var entry = new ContainerEntry { Item = new ContainerItem { Count = count } };
            entry.Item.Item.SetTo(form);
            cook.Items.Add(entry);
            lines.Add($"{partName}{(count > 1 ? $" x{count}" : "")}");
        }
        if (lines.Count == 0)
            throw new InvalidOperationException($"{name}: no ingredients");

        var note = noteTemplate.Duplicate(Key(id + 3));
        note.EditorID = stem + "Note";
        note.Name = $"Recipe: {name}";
        note.Description = null;
        note.VirtualMachineAdapter = null;
        note.Value = 0;
        // Sized to fit one page (about 500 high); anything more turns to a second one.
        const string gap = "<font size='9'> </font>";
        note.BookText = GuildSeal() + string.Join("\n",
        [
            $"<font face='$HandwrittenFont' size='18'>{name}",
            gap,
            .. lines,
            gap,
            "Cook it slowly in any cooking pot.",
            gap,
            $"Good for {helps}. It wants rest to work: pack it when you send someone on an R&R trip.</font>",
        ]);

        mod.MagicEffects.Add(effect);
        mod.Ingestibles.Add(item);
        mod.ConstructibleObjects.Add(cook);
        mod.Books.Add(note);
        mod.Globals.Add(known);
        Console.WriteLine($"Cure slot {slot}: {name}");
    }
}

// Whoever carries one of these has the Cursed Trophy mutation. Saves store the ids, so add new ones at the end. Keep
// in step with kCursedWeapons in src/mutation/State.h.
void AddCursedWeapons()
{
    // Vanilla weapon, vanilla enchantment, charge.
    (string Name, uint Weapon, uint Enchantment, ushort Charge)[] weapons =
    [
        ("The Quiet Hunger", 0x0139A9, 0x0AA15A, 1500),   // glass sword, absorb 10 health
        ("Whisper-in-Sleep", 0x0139A6, 0x05B468, 700),    // glass dagger, fear
        ("Last Light", 0x0139A5, 0x045D4B, 800),          // glass bow, 20 frost
        ("Widow's Oath", 0x0139B1, 0x0AA15B, 2300),       // ebony sword, absorb 15 health
        ("Grudgekeeper", 0x0139AB, 0x045C2D, 1000),       // ebony war axe, 20 fire
        ("The Long Regret", 0x0139AF, 0x0AA164, 900),     // ebony greatsword, absorb 25 stamina
        ("Mourner's Call", 0x0139AD, 0x05B463, 900),      // ebony bow, soul trap
        ("Oathbreaker's Due", 0x0139B9, 0x0AA15C, 3200),  // daedric sword, absorb 20 health
        ("The Hollow Bell", 0x0139B8, 0x05B457, 1200),    // daedric mace, 50 magicka damage
        ("Red Arrears", 0x0139B4, 0x045C30, 1300),        // daedric battleaxe, 25 fire
    ];
    for (var i = 0; i < weapons.Length; i++)
    {
        var (name, vanilla, enchantment, charge) = weapons[i];
        if (skyrimMod.ObjectEffects.All(e => e.FormKey != SkyrimForm(enchantment)))
            throw new InvalidOperationException($"{name}: no enchantment {enchantment:X6} in Skyrim.esm");
        var weapon = skyrimMod.Weapons.First(w => w.FormKey == SkyrimForm(vanilla)).Duplicate(Key(0x920 + (uint)i));
        weapon.EditorID = "nffa_Cursed" + new string(name.Where(char.IsAsciiLetter).ToArray());
        weapon.Name = name;
        weapon.ObjectEffect.SetTo(SkyrimForm(enchantment));
        weapon.EnchantmentAmount = charge;
        (weapon.Keywords ??= []).Add(SkyrimForm(0x0C27BD)); // MagicDisallowEnchanting: can't be disenchanted
        mod.Weapons.Add(weapon);
    }
}

ConditionFloat GlobalIs(FormKey global, float value)
{
    var data = new GetGlobalValueConditionData { RunOnType = Condition.RunOnType.Subject };
    data.Global = new FormLinkOrIndex<IGlobalGetter>(data, global);
    return new ConditionFloat
    {
        CompareOperator = CompareOperator.EqualTo,
        ComparisonValue = value,
        Data = data,
    };
}

ConditionFloat StageDone(FormKey questForm, int stage)
{
    var data = new GetStageDoneConditionData
    {
        RunOnType = Condition.RunOnType.Subject,
        Stage = stage,
    };
    data.Quest = new FormLinkOrIndex<IQuestGetter>(data, questForm);
    return new ConditionFloat
    {
        CompareOperator = CompareOperator.EqualTo,
        ComparisonValue = 1,
        Data = data,
    };
}

ConditionFloat StageNotDone(FormKey questForm, int stage)
{
    var data = new GetStageDoneConditionData
    {
        RunOnType = Condition.RunOnType.Subject,
        Stage = stage,
    };
    data.Quest = new FormLinkOrIndex<IQuestGetter>(data, questForm);
    return new ConditionFloat
    {
        CompareOperator = CompareOperator.EqualTo,
        ComparisonValue = 0,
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

ConditionFloat PlayerHasGold(int amount)
{
    var data = new GetItemCountConditionData { RunOnType = Condition.RunOnType.Reference };
    data.Reference.SetTo(SkyrimForm(0x14)); // PlayerRef
    data.ItemOrList = new FormLinkOrIndex<IItemOrListGetter>(data, SkyrimForm(0xF)); // Gold001
    return new ConditionFloat
    {
        CompareOperator = CompareOperator.GreaterThanOrEqualTo,
        ComparisonValue = amount,
        Data = data,
    };
}

void AttachTalkRevealScript(DialogTopic topic, string scriptName = "nffa_TalkRevealFragment")
{
    foreach (var info in topic.Responses)
    {
        info.VirtualMachineAdapter = new DialogResponsesAdapter { Version = 5, ObjectFormat = 2 };
        info.VirtualMachineAdapter.Scripts.Add(new ScriptEntry
        {
            Name = scriptName,
            Flags = ScriptEntry.Flag.Local,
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
