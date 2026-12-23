// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDOptions.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/ConfigCacheIni.h"

static const TCHAR* const RANDOptionsSection = TEXT("RAND");

FRANDOptions& FRANDOptions::Get()
{
	static FRANDOptions Options;
	static bool bLoaded = false;
	if (!bLoaded && GConfig)
	{
		bLoaded = true;
		GConfig->GetFloat(RANDOptionsSection, TEXT("Volume"), Options.Volume, GGameUserSettingsIni);
		GConfig->GetFloat(RANDOptionsSection, TEXT("Sensitivity"), Options.Sensitivity, GGameUserSettingsIni);
		GConfig->GetBool(RANDOptionsSection, TEXT("InvertY"), Options.bInvertY, GGameUserSettingsIni);
	}
	return Options;
}

void FRANDOptions::Save() const
{
	GConfig->SetFloat(RANDOptionsSection, TEXT("Volume"), Volume, GGameUserSettingsIni);
	GConfig->SetFloat(RANDOptionsSection, TEXT("Sensitivity"), Sensitivity, GGameUserSettingsIni);
	GConfig->SetBool(RANDOptionsSection, TEXT("InvertY"), bInvertY, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FRANDOptions::SetQuality(int32 Level)
{
	UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!Settings) return;
	const float Scales[] = { 60.0f, 72.0f, 85.0f, 100.0f };
	Level = FMath::Clamp(Level, 0, 3);
	Settings->SetOverallScalabilityLevel(Level);
	Settings->SetResolutionScaleValueEx(Scales[Level]);
	Settings->ApplySettings(false);
}

int32 FRANDOptions::GetQuality()
{
	const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	return Settings ? FMath::Clamp(Settings->GetShadowQuality(), 0, 3) : 1;
}

void FRANDOptions::PickQualityOnce()
{
	bool bPicked = false;
	GConfig->GetBool(RANDOptionsSection, TEXT("QualityPicked"), bPicked, GGameUserSettingsIni);
	if (bPicked) return;
	GConfig->SetBool(RANDOptionsSection, TEXT("QualityPicked"), true, GGameUserSettingsIni);
	SetQuality(GRHIAdapterName.Contains(TEXT("Intel")) && !GRHIAdapterName.Contains(TEXT("Arc")) ? 1 : 2);
}
