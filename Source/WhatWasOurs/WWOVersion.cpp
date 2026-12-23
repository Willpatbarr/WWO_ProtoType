#include "WWOVersion.h"
#include "WWOBuildCommit.h"
#include "WWOSwitches.h"
#include "WhatWasOurs.h"
#include "Misc/NetworkVersion.h"

namespace WWOVersion
{
	const FString& Build()
	{
		static const FString Version = []
		{
			FString Fake;
			if (WWOSwitches::Value(TEXT("WWOFakeBuild="), Fake) && !Fake.IsEmpty()) return Fake;
			return FString(WWO_BUILD_COMMIT);
		}();
		return Version;
	}

	void ApplyToNetwork()
	{
		// The engine's own network version (engine and protocol versions, the project version from the
		// project settings) with this build mixed in. Through the override, not SetProjectVersion: the
		// engine sets the project version again from the project settings after this module starts.
		FNetworkVersion::GetLocalNetworkVersionOverride.BindLambda([]
		{
			return HashCombine(FNetworkVersion::GetLocalNetworkVersion(false), GetTypeHash(Build()));
		});
		FNetworkVersion::InvalidateNetworkChecksum();
		UE_LOG(LogWWO, Display, TEXT("Build %s (network version %u, git commit %s)"), *Build(), FNetworkVersion::GetLocalNetworkVersion(), WWO_BUILD_GIT_COMMIT);
	}
}
