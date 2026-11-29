Scriptname ObjectReference extends Form Hidden

string Function GetDisplayName() native

int Function GetItemCount(Form akItem) native

int Function GetNumItems() native

Form Function GetNthForm(int index) native

bool Function Is3DLoaded() native

bool Function IsInInterior() native

bool Function IsDisabled() native

Location Function GetCurrentLocation() native

Function AddItem(Form akItem, int aiCount = 1, bool abSilent = false) native

Function RemoveAllItems(ObjectReference akTransferTo = None, bool abKeepOwnership = false, bool abRemoveQuestItems = false) native

ObjectReference Function PlaceAtMe(Form akFormToPlace, int aiCount = 1, bool abForcePersist = false, bool abInitiallyDisabled = false) native

Actor Function PlaceActorAtMe(ActorBase akActorToPlace, int aiLevelMod = 4, EncounterZone akZone = None) native

Function MoveTo(ObjectReference akTarget, float afXOffset = 0.0, float afYOffset = 0.0, float afZOffset = 0.0, bool abMatchRotation = true) native

float Function GetDistance(ObjectReference akOther) native

bool Function IsDeleted() native

ObjectReference[] Function FindAllReferencesOfType(Form akObjectToFind, float afRadius) native

Function Disable(bool abFadeOut = false) native

Function Enable(bool abFadeIn = false) native
