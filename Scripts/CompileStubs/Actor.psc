Scriptname Actor extends ObjectReference Hidden

ActorBase Function GetActorBase() native

int Function GetFactionRank(Faction akFaction) native

Function SetFactionRank(Faction akFaction, int aiRank) native

bool Function IsInFaction(Faction akFaction) native

Function AddToFaction(Faction akFaction) native

Function RemoveFromFaction(Faction akFaction) native

int Function GetRelationshipRank(Actor akOther) native

Function SetRelationshipRank(Actor akOther, int aiRank) native

bool Function IsInCombat() native

bool Function IsDead() native

Function EvaluatePackage() native

bool Function IsPlayerTeammate() native

bool Function IsBleedingOut() native

bool Function RemoveSpell(Spell akSpell) native

Function SetOutfit(Outfit akOutfit, bool abSleepOutfit = false) native

bool Function IsEquipped(Form akItem) native

bool Function AddSpell(Spell akSpell, bool abVerbose = true) native

bool Function HasSpell(Form akForm) native

Function EquipItem(Form akItem, bool abPreventRemoval = false, bool abSilent = false) native

Function UnequipItem(Form akItem, bool abPreventEquip = false, bool abSilent = false) native

Function QueueNiNodeUpdate() native

; Soft eye recolor (vampire-turn style). Lasts until 3D reloads — reapply from C++.
Function SetEyeTexture(TextureSet akNewTexture) native
