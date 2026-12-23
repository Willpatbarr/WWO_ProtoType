#pragma once

// The build's version: an id of the source it was built from (WhatWasOurs.Build.cs writes it at
// build time), e.g. "3f9a0c1": a commit that only changes Tools/ or docs/ keeps it, and "-dirty"
// follows when Source/ had uncommitted changes. At startup it is mixed into the engine's network version
// (FNetworkVersion::GetLocalNetworkVersionOverride), so the engine itself refuses a joiner whose build differs
// from the host's: the joiner lands back on the launch screen with "a different version" in the
// status line (UWWONetSubsystem::OnNetworkFailure). Everyone has to play the same build: Mac and
// Windows builds for a play session must come from the same source (the same commit, or commits that
// differ only in Tools/ and docs/, such as the Windows release branch's release.txt).
// The title screen shows it bottom right, and the Multiplayer page's status line has it.
// -WWOFakeBuild=<text>: pretend to be another build (testing the refusal).

#include "CoreMinimal.h"

namespace WWOVersion
{
	const FString& Build();
	void ApplyToNetwork(); // the game module's startup calls it, before any connection
}
