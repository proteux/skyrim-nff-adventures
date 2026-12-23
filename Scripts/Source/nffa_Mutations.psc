Scriptname nffa_Mutations Hidden
{Follower mutations, for other mods. See MUTATION-PACKS.md. Compile against this file; don't include it in your mod.
Ids are full ids: a built-in name such as "ScarFace", or "yourpack:YourMutation".

Mod events, sent with the follower as sender and the id in strArg:
  NFFA_MutationGained(String asEvent, String asId, Float afTier, Form akFollower)
  NFFA_MutationLost(String asEvent, String asId, Float afTier, Form akFollower)
afTier is the mission's tier, or 0 when it wasn't a mission.}

; Goes up when functions are added. 0 without NFF Adventures' DLL.
Int Function GetVersion() Global Native

; Whether that mutation is loaded. False when its pack is missing or switched off.
Bool Function IsKnown(String asId) Global Native

Bool Function HasMutation(Actor akFollower, String asId) Global Native

String[] Function GetMutations(Actor akFollower) Global Native

; True if they got it. Only followers of Nether's Follower Framework can. abTellPlayer = False skips the talk.
Bool Function AddMutation(Actor akFollower, String asId, Bool abTellPlayer = True) Global Native

; True if they had it. Never removes VampireReal or WereReal.
Bool Function RemoveMutation(Actor akFollower, String asId) Global Native

; Why AddMutation would refuse, for your log. Empty when it wouldn't.
String Function WhyNot(Actor akFollower, String asId) Global Native
