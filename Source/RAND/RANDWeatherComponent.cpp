// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDWeatherComponent.h"
#include "TimeComponent.h"
#include "RANDAudio.h"
#include "RANDHUD.h"
#include "RANDPhoneWidget.h"
#include "RANDUIStyle.h"

#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
	// Per-state height fog density and post-process look.
	struct FWeatherLook
	{
		float FogDensity;
		float Saturation;
		float ExposureBias;
	};

	FWeatherLook LookFor(EWeatherState State)
	{
		switch (State)
		{
		case EWeatherState::Overcast:     return { 0.030f, 0.90f, -0.30f };
		case EWeatherState::LightRain:    return { 0.050f, 0.85f, -0.50f };
		case EWeatherState::HeavyRain:    return { 0.080f, 0.80f, -0.80f };
		case EWeatherState::Thunderstorm: return { 0.120f, 0.70f, -1.00f };
		case EWeatherState::Clear:
		default:                          return { 0.020f, 1.00f,  0.00f };
		}
	}
}

URANDWeatherComponent::URANDWeatherComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDWeatherComponent::BeginPlay()
{
	Super::BeginPlay();

	CacheSceneActors();

	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnHourPassed.AddDynamic(this, &URANDWeatherComponent::HandleHourPassed);
		Clock->OnDayPassed.AddDynamic(this, &URANDWeatherComponent::HandleDayPassed);
	}

	// Roll today's load shedding and set the opening weather look.
	SetEskomStage(FMath::RandRange(0, 8));
	ApplyWeatherVisuals();
}

void URANDWeatherComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnHourPassed.RemoveDynamic(this, &URANDWeatherComponent::HandleHourPassed);
		Clock->OnDayPassed.RemoveDynamic(this, &URANDWeatherComponent::HandleDayPassed);
	}

	Super::EndPlay(EndPlayReason);
}

void URANDWeatherComponent::CacheSceneActors()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		Fog = *It;
		break;
	}

	// Prefer an unbound (level-wide) post-process volume.
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		PostProcess = *It;
		if (It->bUnbound)
		{
			break;
		}
	}
}

void URANDWeatherComponent::HandleHourPassed(int32 Day, int32 Hour)
{
	UpdatePower(Day, Hour);
	const bool bStormWindow = (Hour >= StormWindowStartHour && Hour < StormWindowEndHour);

	if (bStormWindow && FMath::FRand() < AfternoonStormChance)
	{
		SetWeather(EWeatherState::Thunderstorm);
	}
	else
	{
		// Outside the window, or the roll missed: the storm eases off.
		SetWeather(DecayedState(CurrentWeather));
	}
}

void URANDWeatherComponent::HandleDayPassed(int32 /*Day*/)
{
	SetEskomStage(FMath::RandRange(0, 8));
}

void URANDWeatherComponent::SetWeather(EWeatherState NewState)
{
	if (NewState == CurrentWeather)
	{
		return;
	}

	const EWeatherState OldState = CurrentWeather;
	CurrentWeather = NewState;
	ApplyWeatherVisuals();
	if (NewState == EWeatherState::Thunderstorm) URANDAudio::Play(this, ERANDSound::Thunder);
	OnWeatherChanged.Broadcast(OldState, NewState);
}

void URANDWeatherComponent::ApplyWeatherVisuals()
{
	const FWeatherLook Look = LookFor(CurrentWeather);

	if (AExponentialHeightFog* FogActor = Fog.Get())
	{
		if (UExponentialHeightFogComponent* FogComp = FogActor->GetComponent())
		{
			FogComp->SetFogDensity(Look.FogDensity);
		}
	}

	if (APostProcessVolume* PPV = PostProcess.Get())
	{
		FPostProcessSettings& S = PPV->Settings;
		S.bOverride_ColorSaturation = true;
		S.ColorSaturation = FVector4(Look.Saturation, Look.Saturation, Look.Saturation, 1.0f);
		S.bOverride_AutoExposureBias = true;
		S.AutoExposureBias = Look.ExposureBias;
	}
}

void URANDWeatherComponent::SetEskomStage(int32 NewStage)
{
	const int32 Clamped = FMath::Clamp(NewStage, 0, 8);
	if (Clamped == EskomStage)
	{
		return;
	}

	EskomStage = Clamped;
	OnLoadSheddingChanged.Broadcast(EskomStage);
}

bool URANDWeatherComponent::IsOutageAt(int32 Day, int32 Hour) const
{
	// Twelve blocks a day, dealt out unevenly so that no two days are alike.
	return EskomStage > 0 && ((Hour / 2) * 7 + Day * 5 + 3) % 12 < (EskomStage + 1) / 2;
}

void URANDWeatherComponent::UpdatePower(int32 Day, int32 Hour)
{
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	const bool bOut = IsOutageAt(Day, Hour);
	if (bOut != bPowerOut)
	{
		bPowerOut = bOut;
		OnLoadSheddingChanged.Broadcast(EskomStage);
		ARANDHUD::Notify(this, bOut ? TEXT("The power is off. So are the cameras.") : TEXT("The power is back."), bOut ? RANDUI::Gold : RANDUI::Paper);
	}
	else if (!bOut && Phone && Hour % 2 == 1 && Hour != 23 && IsOutageAt(Day, Hour + 1))
	{
		Phone->ReceiveMessage(TEXT("City Power"), FText::FromString(FString::Printf(TEXT("Stage %d load shedding. Marshalltown is off from %02d:00 to %02d:00."), EskomStage, (Hour + 1) % 24, (Hour + 3) % 24)));
	}
}

EWeatherState URANDWeatherComponent::DecayedState(EWeatherState State)
{
	switch (State)
	{
	case EWeatherState::Thunderstorm: return EWeatherState::HeavyRain;
	case EWeatherState::HeavyRain:    return EWeatherState::LightRain;
	case EWeatherState::LightRain:    return EWeatherState::Overcast;
	case EWeatherState::Overcast:     return EWeatherState::Clear;
	case EWeatherState::Clear:
	default:                          return EWeatherState::Clear;
	}
}
