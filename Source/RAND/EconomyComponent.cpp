// Copyright Fortitudo Studio. All Rights Reserved.

#include "EconomyComponent.h"
#include "TimeComponent.h"

URANDEconomyComponent::URANDEconomyComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDEconomyComponent::BeginPlay()
{
	Super::BeginPlay();

	Balance = StartingBalance;
	Time = URANDTimeComponent::Get(this);
}

void URANDEconomyComponent::AddFunds(float Amount, const FString& Source, bool bInLedger)
{
	if (Amount <= 0.0f)
	{
		return;
	}

	Balance += Amount;
	if (bInLedger) RecordTransaction(Amount, Source, /*bIsCredit=*/true);
	OnBalanceChanged.Broadcast(Balance, Amount);
}

bool URANDEconomyComponent::DeductFunds(float Amount, const FString& Reason)
{
	if (Amount <= 0.0f)
	{
		return false;
	}
	if (Balance < Amount)
	{
		return false; // Insufficient funds — no-op.
	}

	Balance -= Amount;
	RecordTransaction(Amount, Reason, /*bIsCredit=*/false);
	OnBalanceChanged.Broadcast(Balance, -Amount);
	return true;
}

void URANDEconomyComponent::LoadState(float InBalance, const TArray<FRANDTransaction>& InLog)
{
	const float OldBalance = Balance;
	Balance = InBalance;
	TransactionLog = InLog;
	OnBalanceChanged.Broadcast(Balance, Balance - OldBalance);
}

void URANDEconomyComponent::RecordTransaction(float Amount, const FString& Source, bool bIsCredit)
{
	FRANDTransaction& Entry = TransactionLog.AddDefaulted_GetRef();
	Entry.Amount = Amount;
	Entry.Source = Source;
	Entry.bIsCredit = bIsCredit;

	// Stamp with in-game time; leaves 0/0/0 if the clock isn't available.
	if (URANDTimeComponent* Clock = Time.Get())
	{
		Entry.Day = Clock->GetCurrentDay();
		Entry.Hour = Clock->GetCurrentHour();
		Entry.Minute = Clock->GetCurrentMinute();
	}
}
