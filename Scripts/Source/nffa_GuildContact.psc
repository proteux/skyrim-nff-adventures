Scriptname nffa_GuildContact extends Actor

; Sera Halden. Intro dialogue grants the board lesser power (nffa_IntroFragment).
; Asking about missions opens the board (nffa_OpenBoardFragment).
; Haul: activate or "Let's settle the haul" opens the Order Haul chest (all pending runs combined).
; Take everything to finish, or "Sell the rest" to liquidate leftovers.
; Both lines only show while nffa_HaulReady is 1 (set by the DLL while a haul waits).

nffa_MainQuest Property MainQuest Auto
