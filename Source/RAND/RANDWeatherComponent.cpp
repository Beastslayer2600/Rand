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
		Clock->OnHourPassed.AddDynamic(this, &URANDWeatherComponent::HandleHourPassed);
		Clock->OnDayPassed.AddDynamic(this, &URANDWeatherComponent::HandleDayPassed);
	}

	SetEskomStage(FMath::RandRange(0, 8));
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
