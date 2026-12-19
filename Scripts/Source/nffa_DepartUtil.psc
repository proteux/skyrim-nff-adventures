Scriptname nffa_DepartUtil Hidden
{Empties nffa_DepartQuest walker slots for C++. CommonLib's ForceRefTo(nullptr) is a no-op, and a
follower left in a slot keeps the priority-100 Travel package and never sandboxes again.
Takes Form / ObjectReference so C++ can pack the arguments.}

Function ClearSlot(Form akQuest, Int aiSlot, ObjectReference akWalker) Global
	Quest q = akQuest as Quest
	If !q || !akWalker
		Return
	EndIf
	ReferenceAlias slot = q.GetAlias(aiSlot) as ReferenceAlias
	; Runs a little after C++ asked: only clear the walker it meant.
	If !slot || slot.GetReference() != akWalker
		Return
	EndIf
	slot.Clear()
	Actor walker = akWalker as Actor
	If walker
		walker.EvaluatePackage()
	EndIf
EndFunction
