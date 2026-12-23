// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDSARSComponent.h"
#include "RANDGameMode.h"
#include "RANDCharacter.h"
#include "EconomyComponent.h"
#include "WantedComponent.h"
#include "TimeComponent.h"
#include "RANDPhoneWidget.h"
#include "RANDHUD.h"
#include "RANDUIStyle.h"
#include "Kismet/GameplayStatics.h"

URANDSARSComponent::URANDSARSComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

URANDSARSComponent* URANDSARSComponent::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}
	if (UWorld* World = WorldContext->GetWorld())
	{
		if (ARANDGameMode* GM = World->GetAuthGameMode<ARANDGameMode>())
		{
			return GM->GetSARSComponent();
		}
	}
	return nullptr;
}

void URANDSARSComponent::BeginPlay()
{
	Super::BeginPlay();

	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnHourPassed.AddDynamic(this, &URANDSARSComponent::HandleHourPassed);
		Clock->OnDayPassed.AddDynamic(this, &URANDSARSComponent::HandleDayPassed);
	}
}

float URANDSARSComponent::GetBill() const
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	return Player ? FMath::Max(1000.0f, Player->GetEconomyComponent()->GetBalance() * FilingRate) : 0.0f;
}

bool URANDSARSComponent::FileReturn()
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player)
	{
		return false;
	}
	URANDEconomyComponent* Econ = Player->GetEconomyComponent();
	if (!Econ)
	{
		return false;
	}

	if (bFiledThisWeek)
	{
		ARANDHUD::Notify(this, TEXT("Already filed for this week."), RANDUI::Paper);
		return false;
	}
	const float Bill = GetBill();
	if (!Econ->DeductFunds(Bill, TEXT("SARS, provisional return")))
	{
		ARANDHUD::Notify(this, FString::Printf(TEXT("You can't cover the %s assessment."), *ARANDHUD::Rand(Bill)), RANDUI::Bad);
		return false;
	}

	bInvestigationActive = false;
	bFiledThisWeek = true;
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		LastFiledDay = Clock->GetCurrentDay();
	}

	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this))
	{
		Phone->ReceiveMessage(TEXT("SARS eFiling"),
			FText::FromString(FString::Printf(TEXT("Return received. Assessment: %s"), *ARANDHUD::Rand(Bill))));
	}
	return true;
}

void URANDSARSComponent::HandleHourPassed(int32 /*Day*/, int32 /*Hour*/)
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player)
	{
		return;
	}

	URANDEconomyComponent* Econ = Player->GetEconomyComponent();
	if (!Econ)
	{
		return;
	}

	if (Econ->GetBalance() >= FilingThresholdZAR && !bFiledThisWeek)
	{
		if (!bInvestigationActive)
		{
			bInvestigationActive = true;
			if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this))
			{
				Phone->ReceiveMessage(TEXT("SARS eFiling"),
					NSLOCTEXT("RANDSARS", "Notice",
						"Notice of audit. File a provisional return (F7) or we escalate to the Hawks."));
			}
		}

		if (UWantedComponent* Wanted = Player->GetWantedComponent())
		{
			Wanted->AddHeat(EAgency::Hawks, InvestigationHeatPerHour);
		}
	}
}

void URANDSARSComponent::HandleDayPassed(int32 Day)
{
	InflationMultiplier += DailyInflationStep;
	OnInflationChanged.Broadcast(InflationMultiplier);

	if (LastFiledDay > 0 && (Day - LastFiledDay) >= 7)
	{
		bFiledThisWeek = false;
	}
}

void URANDSARSComponent::LoadState(float InMultiplier, bool bInvestigating, bool bInFiled, int32 InFiledDay)
{
	bFiledThisWeek = bInFiled;
	LastFiledDay = InFiledDay;
	InflationMultiplier = FMath::Max(1.0f, InMultiplier);
	bInvestigationActive = bInvestigating;
}
