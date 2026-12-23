// Copyright Fortitudo Studio. All Rights Reserved.

#include "BusinessManager.h"
#include "EconomyComponent.h"
#include "TimeComponent.h"

#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "Engine/World.h"

URANDBusinessManager::URANDBusinessManager()
{
	// Income/heat accrual is timer-driven, not per-frame.
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDBusinessManager::BeginPlay()
{
	Super::BeginPlay();

	if (AActor* Owner = GetOwner())
	{
		Economy = Owner->FindComponentByClass<URANDEconomyComponent>();
		Wanted = Owner->FindComponentByClass<UWantedComponent>();
	}

	// Prefer the authoritative game clock: accrue one slice per in-game minute.
	Time = URANDTimeComponent::Get(this);
	if (URANDTimeComponent* Clock = Time.Get())
	{
		Clock->OnMinutePassed.AddDynamic(this, &URANDBusinessManager::HandleGameMinute);
	}
	else if (UWorld* World = GetWorld())
	{
		// No clock in this world — fall back to a private real-time timer.
		const float Interval = FMath::Max(0.01f, RealSecondsPerGameMinute);
		World->GetTimerManager().SetTimer(AccrualTimer, this,
			&URANDBusinessManager::TickPassiveIncome, Interval, /*bLoop=*/true);
	}
}

void URANDBusinessManager::HandleGameMinute(int32 /*Day*/, int32 /*Hour*/, int32 Minute)
{
	if (Minute == 0)
	{
		for (FRANDBusiness& B : Businesses)
		{
			if (B.ClosedHours > 0 && --B.ClosedHours == 0) B.bIsActive = true;
		}
	}
	TickPassiveIncome();
}

void URANDBusinessManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URANDTimeComponent* Clock = Time.Get())
	{
		Clock->OnMinutePassed.RemoveDynamic(this, &URANDBusinessManager::HandleGameMinute);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AccrualTimer);
	}

	Super::EndPlay(EndPlayReason);
}

void URANDBusinessManager::AddBusiness(const FRANDBusiness& Business)
{
	// One of each: a reload can put the same offer in front of him twice.
	if (!Businesses.ContainsByPredicate([&Business](const FRANDBusiness& B) { return B.BusinessName == Business.BusinessName; })) Businesses.Add(Business);
}

int32 URANDBusinessManager::CloseFor(ERANDBusinessType Type, int32 Hours)
{
	int32 Shut = 0;
	for (FRANDBusiness& B : Businesses)
	{
		if (B.BusinessType != Type) continue;
		B.bIsActive = false;
		B.ClosedHours = FMath::Max(B.ClosedHours, Hours);
		++Shut;
	}
	return Shut;
}

bool URANDBusinessManager::RemoveBusiness(const FString& BusinessName)
{
	const int32 Index = Businesses.IndexOfByPredicate(
		[&BusinessName](const FRANDBusiness& B) { return B.BusinessName == BusinessName; });

	if (Index != INDEX_NONE)
	{
		Businesses.RemoveAt(Index);
		return true;
	}
	return false;
}

float URANDBusinessManager::GetTotalPassiveIncomePerHour() const
{
	float Total = 0.0f;
	for (const FRANDBusiness& B : Businesses)
	{
		if (B.bIsActive)
		{
			Total += B.PassiveIncomePerHour;
		}
	}
	return Total;
}

void URANDBusinessManager::TickPassiveIncome()
{
	// One call represents a single in-game minute: take 1/60th of the hourly rates.
	constexpr float MinuteFraction = 1.0f / 60.0f;

	float IncomeThisMinute = 0.0f;
	float BlackHeatThisMinute = 0.0f;

	for (const FRANDBusiness& B : Businesses)
	{
		if (!B.bIsActive)
		{
			continue;
		}

		IncomeThisMinute += B.PassiveIncomePerHour * MinuteFraction;

		if (B.BusinessType == ERANDBusinessType::Black)
		{
			BlackHeatThisMinute += B.HeatGenerationRate * MinuteFraction;
		}
	}

	if (IncomeThisMinute > 0.0f)
	{
		if (URANDEconomyComponent* Econ = Economy.Get())
		{
			Econ->AddFunds(IncomeThisMinute, TEXT("Business: passive income"), /*bInLedger=*/false);
		}
	}

	if (BlackHeatThisMinute > 0.0f)
	{
		if (UWantedComponent* Heat = Wanted.Get())
		{
			Heat->AddHeat(BlackTierHeatAgency, BlackHeatThisMinute);
		}
	}
}
