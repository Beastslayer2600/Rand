// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BusinessManager.h"
#include "EconomyComponent.h"
#include "RANDCareerComponent.h"
#include "RANDCharacter.h"
#include "RANDPhoneWidget.h"
#include "WantedComponent.h"

/** Small sentences both campaign directors are written in. */
namespace RANDStory
{
	inline void Send(const UObject* Ctx, const TCHAR* Who, const TCHAR* Text)
	{
		if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(Ctx)) Phone->ReceiveMessage(Who, FText::FromString(Text));
	}

	inline FRANDMessageOption Reply(const TCHAR* Label, const TCHAR* Id, float Cost = 0.0f)
	{
		FRANDMessageOption O;
		O.Label = FText::FromString(Label);
		O.ActionId = Id;
		O.Cost = Cost;
		return O;
	}

	inline void Ask(const UObject* Ctx, const TCHAR* Who, const TCHAR* Text, const TArray<FRANDMessageOption>& Options)
	{
		if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(Ctx)) Phone->ReceiveMessageWithOptions(Who, FText::FromString(Text), Options);
	}

	/** The phone only offers what he can afford, so this normally succeeds. */
	inline bool Pay(const ARANDCharacter* Player, float Amount, const TCHAR* What)
	{
		if (!Player->GetEconomyComponent()->DeductFunds(Amount, What)) return false;
		Player->GetCareerComponent()->Record(What, Amount);
		return true;
	}

	inline bool Owns(const ARANDCharacter* Player, const TCHAR* Business)
	{
		return Player && Player->GetBusinessManager()->GetBusinesses().ContainsByPredicate([Business](const FRANDBusiness& B) { return B.BusinessName == Business; });
	}

	inline void Open(const ARANDCharacter* Player, const TCHAR* Name, ERANDBusinessType Type, float PerHour, float Heat)
	{
		FRANDBusiness B;
		B.BusinessName = Name;
		B.BusinessType = Type;
		B.PassiveIncomePerHour = PerHour;
		B.HeatGenerationRate = Heat;
		Player->GetBusinessManager()->AddBusiness(B);
	}

	inline void Hawks(const ARANDCharacter* Player, float Delta)
	{
		UWantedComponent* W = Player->GetWantedComponent();
		if (Delta > 0.0f) W->AddHeat(EAgency::Hawks, Delta);
		else W->SetHeat(EAgency::Hawks, FMath::Max(0.0f, W->GetRawHeat(EAgency::Hawks) + Delta));
	}

	inline bool HawksHaveHim(const ARANDCharacter* Player) { return Player->GetWantedComponent()->GetHeatLevel(EAgency::Hawks) >= EHeatLevel::Burned; }

	inline const TCHAR* Corridor = TEXT("Corridor Logistics (Park Station)");
	inline const TCHAR* Yard = TEXT("City Deep Bonded Store");
	inline const TCHAR* PonteFloor = TEXT("Ponte, Berea floor");
}
