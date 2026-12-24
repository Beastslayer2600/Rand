// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDProperty.h"
#include "RANDCharacter.h"
#include "EconomyComponent.h"
#include "BusinessManager.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "TimeComponent.h"
#include "RANDSaveGameManager.h"
#include "RANDGameMode.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "RANDHUD.h"
#include "RANDUIStyle.h"
#include "Kismet/GameplayStatics.h"

namespace { constexpr float GameHoursPerMonth = 30.0f * 24.0f; }

ARANDProperty::ARANDProperty()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PropertyMesh"));
	SetRootComponent(Mesh);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded()) Mesh->SetStaticMesh(CubeMesh.Object);
	Mesh->SetRelativeScale3D(FVector(3.0f, 3.0f, 4.0f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionResponseToAllChannels(ECR_Overlap);
	Mesh->SetGenerateOverlapEvents(true);
}

FText ARANDProperty::GetInteractionPrompt_Implementation() const
{
	if (bIsOwned) return NSLOCTEXT("RANDProperty", "Rest", "[E]  Rest here: heal, cool off, save");
	return FText::FromString(FString::Printf(TEXT("[E]  Buy %s for %s   (rent %s an hour)"), *PropertyName, *ARANDHUD::Rand(PurchasePrice), *ARANDHUD::Rand(GetRentPerHour())));
}

float ARANDProperty::GetRentPerHour() const { return RentPerHour > 0.0f ? RentPerHour : MonthlyRentalIncome / GameHoursPerMonth; }

bool ARANDProperty::CanInteract_Implementation(const AActor*) const { return true; }

void ARANDProperty::OnInteract_Implementation(AActor* Interactor)
{
	ARANDCharacter* Buyer = Cast<ARANDCharacter>(Interactor);
	if (!Buyer) return;

	if (bIsOwned)
	{
		if (Buyer->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted)
		{
			ARANDHUD::Notify(this, TEXT("Not with the police behind you. Lose them first."), RANDUI::Bad);
			return;
		}
		const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
		const int32 Now = Clock ? Clock->GetCurrentDay() * 24 + Clock->GetCurrentHour() : 0;
		if (Now == RestedAt)
		{
			ARANDHUD::Notify(this, TEXT("You have only just rested. Give it an hour."), RANDUI::Dim);
			return;
		}
		RestedAt = Now;
		if (UHealthComponent* Health = Buyer->GetHealthComponent()) Health->Revive();
		if (UWantedComponent* Wanted = Buyer->GetWantedComponent())
		{
			Wanted->SetHeat(EAgency::SAPS, FMath::Max(0.f, Wanted->GetRawHeat(EAgency::SAPS) - 20.f));
		}
		ARANDHUD::Notify(this, TEXT("Rested. The street has forgotten a little."), RANDUI::Good);
		if (ARANDGameMode* GM = Cast<ARANDGameMode>(UGameplayStatics::GetGameMode(this)))
		{
			if (URANDSaveGameManager* Save = GM->GetSaveManager()) Save->SaveGame(true);
		}
		return;
	}

	URANDEconomyComponent* Economy = Buyer->GetEconomyComponent();
	if (!Economy) return;
	// One of these doors is where a mission sends him for wors. A building is not bought by accident.
	ARANDHUD* HUD = ARANDHUD::Get(this);
	if (HUD && Economy->GetBalance() >= PurchasePrice && !HUD->Confirm(FName(*PropertyName), FString::Printf(TEXT("E again: buy %s for %s."), *PropertyName, *ARANDHUD::Rand(PurchasePrice)))) return;
	if (!Economy->DeductFunds(PurchasePrice, FString::Printf(TEXT("Property: %s"), *PropertyName)))
	{
		ARANDHUD::Notify(this, FString::Printf(TEXT("You are %s short."), *ARANDHUD::Rand(PurchasePrice - Economy->GetBalance())), RANDUI::Bad);
		return;
	}
	ARANDHUD::Banner(this, PropertyName, TEXT("It's yours. You can rest here."), RANDUI::Gold);

	bIsOwned = true;
	OwnerName = Buyer->GetName();
	if (URANDBusinessManager* Businesses = Buyer->GetBusinessManager())
	{
		FRANDBusiness Business;
		Business.BusinessName = PropertyName;
		Business.BusinessType = ERANDBusinessType::Legitimate;
		Business.PassiveIncomePerHour = GetRentPerHour();
		Business.HeatGenerationRate = 0.0f;
		Business.bIsActive = true;
		Businesses->AddBusiness(Business);
	}
	OnPurchased.Broadcast(Buyer);
}
