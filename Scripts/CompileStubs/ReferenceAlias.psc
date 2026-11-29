Scriptname ReferenceAlias extends Alias Hidden

; Compile-only stub for the vanilla script, which is not in the local source folder.

ObjectReference Function GetReference() native

Actor Function GetActorReference() native

Function ForceRefTo(ObjectReference akNewRef) native

Function Clear() native

Event OnPlayerLoadGame()
EndEvent

Event OnInit()
EndEvent
