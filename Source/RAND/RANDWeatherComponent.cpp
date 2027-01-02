// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDWeatherComponent.h"
#include "TimeComponent.h"
#include "RANDHUD.h"
#include "RANDPhoneWidget.h"
#include "RANDUIStyle.h"

#include "Engine/World.h"
#include "EngineUtils.h"

URANDWeatherComponent::URANDWeatherComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDWeatherComponent::BeginPlay()
{
	Super::BeginPlay();

	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		PowerHour = Clock->GetCurrentDay() * 24 + Clock->GetCurrentHour();
		Clock->OnMinutePassed.AddDynamic(this, &URANDWeatherComponent::HandleMinutePassed);
		Clock->OnHourPassed.AddDynamic(this, &URANDWeatherComponent::HandleHourPassed);
	}

	SetEskomStage(FMath::RandRange(0, 8));
}

void URANDWeatherComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnMinutePassed.RemoveDynamic(this, &URANDWeatherComponent::HandleMinutePassed);
		Clock->OnHourPassed.RemoveDynamic(this, &URANDWeatherComponent::HandleHourPassed);
	}

	Super::EndPlay(EndPlayReason);
}

void URANDWeatherComponent::HandleMinutePassed(int32 Day, int32 Hour, int32 /*Minute*/)
{
	if (Day * 24 + Hour == PowerHour) return;
	if (Hour == 0 && Day == PowerHour / 24 + 1) SetEskomStage(FMath::RandRange(0, 8)); // a new day, a new stage, before its first block is worked out
	PowerHour = Day * 24 + Hour;
	UpdatePower(Day, Hour);
}

void URANDWeatherComponent::HandleHourPassed(int32 Day, int32 Hour)
{
	HandleMinutePassed(Day, Hour, 0);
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

void URANDWeatherComponent::SetWeather(EWeatherState NewState)
{
	if (NewState == CurrentWeather)
	{
		return;
	}

	const EWeatherState OldState = CurrentWeather;
	CurrentWeather = NewState;
	OnWeatherChanged.Broadcast(OldState, NewState);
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
	const bool bOut = Held == INDEX_NONE ? IsOutageAt(Day, Hour) : Held == 0;
	if (bOut != bPowerOut)
	{
		bPowerOut = bOut;
		OnLoadSheddingChanged.Broadcast(EskomStage);
		ARANDHUD::Notify(this, bOut ? TEXT("The power is off. So are the cameras.") : TEXT("The power is back."), bOut ? RANDUI::Gold : RANDUI::Paper);
	}
	else if (!bOut && Held == INDEX_NONE && Phone && Hour % 2 == 1 && Hour != 23 && IsOutageAt(Day, Hour + 1))
	{
		Phone->ReceiveMessage(TEXT("City Power"), FText::FromString(FString::Printf(TEXT("Stage %d load shedding. Marshalltown is off from %02d:00 to %02d:00."), EskomStage, (Hour + 1) % 24, (Hour + 3) % 24)));
	}
}

void URANDWeatherComponent::HoldPower(int32 How)
{
	Held = How;
	if (const URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) UpdatePower(Clock->GetCurrentDay(), Clock->GetCurrentHour());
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
