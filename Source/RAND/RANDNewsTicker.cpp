// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDNewsTicker.h"
#include "RANDCharacter.h"
#include "WantedComponent.h"
#include "TimeComponent.h"
#include "RANDPhoneWidget.h"
#include "Kismet/GameplayStatics.h"

URANDNewsTicker::URANDNewsTicker()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDNewsTicker::BeginPlay()
{
	Super::BeginPlay();
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnHourPassed.AddDynamic(this, &URANDNewsTicker::HandleHourPassed);
	}
}

void URANDNewsTicker::HandleHourPassed(int32, int32 Hour)
{
	if (Hour % 3 != 0) return;
	Broadcast();
}

void URANDNewsTicker::Broadcast()
{
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	if (!Phone) return;
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	const UWantedComponent* Heat = Player ? Player->GetWantedComponent() : nullptr;
	if (!Heat) return;
	const EHeatLevel Street = Heat->GetHeatLevel(EAgency::SAPS), Paper = Heat->GetHeatLevel(EAgency::Hawks), Rank = Heat->GetHeatLevel(EAgency::Rivals);

	// Only what happened: gunfire is street heat, the Hawks are paper, the corridor is the other rank.
	FString Line;
	if (Street >= EHeatLevel::Burned) Line = TEXT("BREAKING: SAPS issues shoot-on-sight bulletin for a Marshalltown businessman.");
	else if (Street >= EHeatLevel::Wanted) Line = TEXT("702: Police all over the CBD this hour. SAPS asking for dashcam.");
	else if (Paper >= EHeatLevel::Manhunt) Line = TEXT("eNCA: Hawks widen their Tshwane tender probe. Arrests expected.");
	else if (Rank >= EHeatLevel::Wanted) Line = TEXT("SABC: Taxi associations trade threats over the Pretoria corridor.");
	else if (Paper >= EHeatLevel::Wanted) Line = TEXT("Business Day: Hawks confirm a file on Tshwane tenders. Names withheld.");
	else if (Paper >= EHeatLevel::Noticed) Line = TEXT("Business Day: Tender committee irregularities in Tshwane. Names withheld.");
	else Line = TEXT("SABC: Another quiet day in the CBD. Taxi associations deny a corridor war.");
	if (Line == Last) return; // old news
	Last = Line;
	Phone->ReceiveMessage(TEXT("News 24"), FText::FromString(Line));
}
