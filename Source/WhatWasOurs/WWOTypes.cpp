#include "WWOTypes.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

namespace
{
	bool GGameStream = false;   // set only by the regression scenarios
	FRandomStream GGameRandom;
}

void WWO::SeedGameRandom(int32 Seed)
{
	GGameStream = true;
	GGameRandom.Initialize(Seed);
}

float WWO::FRand() { return GGameStream ? GGameRandom.FRand() : FMath::FRand(); }
float WWO::FRandRange(float Min, float Max) { return GGameStream ? GGameRandom.FRandRange(Min, Max) : FMath::FRandRange(Min, Max); }
int32 WWO::RandRange(int32 Min, int32 Max) { return GGameStream ? GGameRandom.RandRange(Min, Max) : FMath::RandRange(Min, Max); }

bool WWO::IsOnline(const AActor* Actor)
{
	return Actor && Actor->GetNetMode() != NM_Standalone;
}

bool WWO::IsOnline(const UWorld* World)
{
	return World && World->GetNetMode() != NM_Standalone;
}

bool WWO::IsJoiner(const AActor* Actor)
{
	return Actor && Actor->GetNetMode() == NM_Client;
}

bool WWO::IsJoiner(const UWorld* World)
{
	return World && World->GetNetMode() == NM_Client;
}

bool WWO::IsOnlineHost(const AActor* Actor)
{
	return Actor && Actor->GetNetMode() == NM_ListenServer;
}

bool WWO::IsOnlineHost(const UWorld* World)
{
	return World && World->GetNetMode() == NM_ListenServer;
}


FActorSpawnParameters WWO::AlwaysSpawn(AActor* Owner)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.Owner = Owner;
	return Params;
}

FActorSpawnParameters WWO::AlwaysSpawnDeferred(AActor* Owner)
{
	FActorSpawnParameters Params = AlwaysSpawn(Owner);
	Params.bDeferConstruction = true;
	return Params;
}
