Scriptname Quest extends Form Hidden

; Form provides RegisterForCrosshairRef / OnCrosshairRefChange via SKSE.

Function RegisterForSingleUpdateGameTime(float afInterval) native
bool Function SetStage(int stage) native
int Function GetStage() native
Alias Function GetAlias(int aiAliasID) native
bool Function IsRunning() native
bool Function Start() native
Function Stop() native
bool Function IsObjectiveCompleted(int aiObjective) native
bool Function IsObjectiveDisplayed(int aiObjective) native
Function SetObjectiveCompleted(int aiObjective, bool abCompleted = true) native
Function SetObjectiveDisplayed(int aiObjective, bool abDisplayed = true, bool abForce = false) native
Function CompleteAllObjectives() native
Function CompleteQuest() native
Function Reset() native
