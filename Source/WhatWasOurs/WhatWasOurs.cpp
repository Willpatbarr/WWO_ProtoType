#include "WhatWasOurs.h"
#include "Modules/ModuleManager.h"

#include "WWOVersion.h"

class FWhatWasOursModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FDefaultGameModuleImpl::StartupModule();
		WWOVersion::ApplyToNetwork(); // a joiner on another build is refused (WWOVersion.h)
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FWhatWasOursModule, WhatWasOurs, "WhatWasOurs");

DEFINE_LOG_CATEGORY(LogWWO);
