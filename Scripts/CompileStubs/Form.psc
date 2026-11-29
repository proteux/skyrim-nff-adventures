Scriptname Form Hidden

string Function GetName() native

int Function GetFormID() native

Function RegisterForMenu(string menuName) native

Function RegisterForCrosshairRef() native

Function UnregisterForCrosshairRef() native

Function RegisterForSleep() native

Function UnregisterForSleep() native

Function RegisterForSingleUpdate(float afInterval) native

Event OnUpdate()
EndEvent

Event OnInit()
EndEvent

Event OnPlayerLoadGame()
EndEvent

Event OnMenuOpen(string menuName)
EndEvent

Event OnCrosshairRefChange(ObjectReference akRef)
EndEvent

Event OnSleepStart(float afSleepStartTime, float afDesiredSleepEndTime)
EndEvent

Event OnSleepStop(bool abInterrupted)
EndEvent
