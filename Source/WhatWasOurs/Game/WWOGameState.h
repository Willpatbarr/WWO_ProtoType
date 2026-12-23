#pragma once

// What every player needs to know about the match, replicated from the host: the wave status line
// ("WAVE 3 / 8 • 12 enemies left", "ARENA CLEARED"...) the game mode writes each frame.
// Also relays a few gameplay visuals the host makes (lightning, discharges) so everyone sees them.

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/NetSerialization.h"
#include "Weapons/WWOGrenade.h"
#include "WWOGameState.generated.h"

UCLASS()
class WHATWASOURS_API AWWOGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	// Players in GS who aren't bots (a bot has a player state too). 0 for null. Every machine can ask.
	static int32 PeopleIn(const AGameStateBase* GS);
	UPROPERTY(Replicated) FString StatusLine;
	UPROPERTY(Replicated) FLinearColor StatusColor = FLinearColor::White;
	// PvP (team deathmatch): set by the host when the match is PvP; both teams' kills.
	UPROPERTY(Replicated) bool bPvP = false;
	UPROPERTY(Replicated) TArray<int32> TeamScores;
	UPROPERTY(Replicated) bool bMatchOver = false; // the PvP match ended: every machine shows the scoreboard (UWWOScoreboard)
	UPROPERTY(Replicated) int8 MatchWinner = -1;   // the team that won it (-1: a draw)
	// FootRace (Game/WWOFootRaceRules.h): each team's breach energy (empty in other modes), and what it
	// takes to enter the hub (the host's setting, here so every HUD can mark it).
	UPROPERTY(Replicated) TArray<float> BreachEnergy;
	UPROPERTY(Replicated) float BreachThreshold = 0.f;
	// While a team's breachers are still in the hub on the pool they opened a door with: that pool is
	// frozen (BreachFrozen), and what the team earns goes to BreachNext, its next breach. DoorsOpen: each
	// team's doors opened so far (0 to FWWOFootRaceRules::DoorCount).
	UPROPERTY(Replicated) TArray<float> BreachNext;
	UPROPERTY(Replicated) TArray<bool> BreachFrozen;
	UPROPERTY(Replicated) TArray<int32> DoorsOpen;
	// Each team's pool when its current breach began (0: not breaching): the HUD's race track bar.
	UPROPERTY(Replicated) TArray<float> BreachStart;
	// Each team's boss: its health as a share of full (-1: not spawned yet), and the seconds left in its
	// damage window (0: the shield is up).
	UPROPERTY(Replicated) TArray<float> BossHealth;
	UPROPERTY(Replicated) TArray<float> BossWindow;
	// Each team's boss core: 0 none, 1 in the hub, 2 carried, 3 dropped.
	UPROPERTY(Replicated) TArray<uint8> CoreState;
	// Each team's hijack window: the server time (GetServerWorldTimeSeconds) the other team's hub doorway
	// closes to it again (0: closed).
	UPROPERTY(Replicated) TArray<float> HijackUntil;
	// FootRace's lobby (FWWOFootRaceRules: before the host starts the race): on while it is open, and the
	// bots the host has chosen for each team (UWWOFootRaceLobby shows them; the host's choice counts).
	UPROPERTY(Replicated) bool bLobby = false;
	UPROPERTY(Replicated) TArray<int32> LobbyBots;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// The kill feed: "killer > killee" lines, newest last. The host reports each credited kill
	// (ReportKill) and every machine keeps its own short list for the HUD to draw. How is the
	// method of death, for when the feed says it (nothing sets or shows it yet).
	struct FKillLine
	{
		FString Killer, Victim;
		int32 KillerTeam = -1, VictimTeam = -1;
		FName How;        // NAME_None: a plain kill; KillPrecision: the killing hit was a precision (head) hit
		int32 Points = 1; // what it added to the killer's team's score
		bool bMine = false; // this machine's own player got it (the HUD's "Kill +1" by the reticle)
		double At = 0.0; // real seconds (FPlatformTime) it arrived
	};
	TArray<FKillLine> KillFeed;
	static const FName KillPrecision;
	// How for a line that isn't a kill: "<Killer> <Victim>", the Victim field holding what happened
	// (FootRace: "breached", "opened Door 2"). Reported with no killer state and 0 points.
	static const FName KillEvent;
	void ReportEvent(const FString& Who, int32 Team, const FString& What) { ReportKill(nullptr, Who, Team, What, -1, KillEvent, 0); }
	static constexpr int32 KillPoints = 1; // team score for a kill, and for a precision kill
	static constexpr int32 PrecisionKillPoints = 2;
	void ReportKill(const class AWWOPlayerState* KillerState, const FString& Killer, int32 KillerTeam, const FString& Victim, int32 VictimTeam, FName How, int32 Points);

	// Spawn here and, from the host, on everyone else's screen too. Skip: a player whose own
	// machine already showed it (its predicted punch), so it isn't drawn twice there.
	static void Bolt(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Color, float Lifetime,
		AActor* FromActor = nullptr, AActor* ToActor = nullptr);
	static void Blast(UWorld* World, const FWWOGrenadeLook& Look, const FVector& Center, float RadiusM, AActor* Ignore = nullptr);
	static void Text(UWorld* World, const FString& Words, const FVector& At, const FLinearColor& Color); // "BLINDED", "SLOWED"
	static void Sound(UWorld* World, FName Event, const FVector& At, float Volume = 1.f); // a Sounds.json event, heard on every machine
	static void Poison(AActor* Target, float DamagePerSecond, float Seconds); // the host's poison (its looks and numbers everywhere)
	static void Tracer(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Color);
	static void Shockwave(UWorld* World, const FVector& At, const FLinearColor& Color, float RadiusM, float Seconds);
	static void Discharge(UWorld* World, AActor* Target, const FVector& Impact, const FVector& Away, const FLinearColor& Color,
		int32 Arcs, float RadiusM, float Lifetime, AActor* Skip = nullptr);

private:
	// Each relay above draws (or plays) its thing here, then, on a listen-server host, sends it to the others
	// through its multicast: this is the game state to send it through, or null when there is no one to tell.
	static AWWOGameState* HostRelay(UWorld* World);
	UFUNCTION(NetMulticast, Reliable) void MulticastKill(const class AWWOPlayerState* KillerState, const FString& Killer, int8 KillerTeam, const FString& Victim, int8 VictimTeam, FName How, uint8 Points);
	UFUNCTION(NetMulticast, Reliable) void MulticastBlast(const FWWOGrenadeLook& Look, FVector_NetQuantize Center, float RadiusM);
	UFUNCTION(NetMulticast, Unreliable) void MulticastSound(FName Event, FVector_NetQuantize At, float Volume);
	UFUNCTION(NetMulticast, Unreliable) void MulticastText(const FString& Words, FVector_NetQuantize At, FLinearColor Color);
	UFUNCTION(NetMulticast, Reliable) void MulticastPoison(AActor* Target, float DamagePerSecond, float Seconds);
	UFUNCTION(NetMulticast, Unreliable) void MulticastTracer(FVector_NetQuantize From, FVector_NetQuantize To, FLinearColor Color);
	UFUNCTION(NetMulticast, Unreliable) void MulticastShockwave(FVector_NetQuantize At, FLinearColor Color, float RadiusM, float Seconds);
	UFUNCTION(NetMulticast, Unreliable) void MulticastBolt(FVector_NetQuantize From, FVector_NetQuantize To, FLinearColor Color, float Lifetime, AActor* FromActor, AActor* ToActor);
	UFUNCTION(NetMulticast, Unreliable) void MulticastDischarge(AActor* Target, FVector_NetQuantize Impact, FVector_NetQuantizeNormal Away, FLinearColor Color,
		int32 Arcs, float RadiusM, float Lifetime, AActor* Skip);
};
