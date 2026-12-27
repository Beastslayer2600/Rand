// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDProperty.h"
#include "RANDHome.h"
#include "RANDCharacter.h"
#include "EconomyComponent.h"
#include "BusinessManager.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "TimeComponent.h"
#include "RANDSaveGameManager.h"
#include "RANDGameMode.h"
#include "RANDVehicle.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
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
	Board = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Board"));
	Board->SetupAttachment(Mesh);
	Board->SetUsingAbsoluteScale(true);
	Board->SetRelativeLocationAndRotation(FVector(0.0f, -60.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f));
	Board->SetHorizontalAlignment(EHTA_Center);
	Board->SetVerticalAlignment(EVRTA_TextCenter);
	Board->SetWorldSize(19.0f);
	Board->SetTextRenderColor(FColor(250, 240, 220));
	Board->SetVisibility(false);
}

void ARANDProperty::BeginPlay()
{
	Super::BeginPlay();
	SignAt = GetActorLocation();
	if (!RestOffset.IsZero())
	{
		Board->SetText(FText::FromString(FString::Printf(TEXT("FOR SALE\n%s\n%s"), *PropertyName, *ARANDHUD::Rand(PurchasePrice))));
		if (UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat")))
		{
			if (UMaterialInstanceDynamic* Paint = Mesh->CreateDynamicMaterialInstance(0, Flat)) Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.30f, 0.025f, 0.02f));
		}
	}
	SetOwned(bIsOwned);
}

void ARANDProperty::SetOwned(bool bHis)
{
	bIsOwned = bHis;
	if (!RestOffset.IsZero())
	{
		SetActorLocation(bHis ? SignAt + RestOffset : SignAt);
		Mesh->SetVisibility(!bHis);
		Board->SetVisibility(!bHis);
	}
	const FName Tag(*PropertyName);
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->ActorHasTag(Tag)) It->bOwned = bHis;
}

void ARANDProperty::SetBed(bool bThere, const FVector& Where)
{
	bBed = bThere;
	RestOffset = Where - GetDoor();
	if (bIsOwned) SetActorLocation(Where);
}

bool ARANDProperty::IsHis(const UObject* WorldContext, const FString& Name)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || Name.IsEmpty()) return false;
	for (TActorIterator<ARANDProperty> It(World); It; ++It) if (It->PropertyName == Name) return It->bIsOwned;
	return false;
}

FText ARANDProperty::GetInteractionPrompt_Implementation() const
{
	if (bIsOwned) return NSLOCTEXT("RANDProperty", "Rest", "[E]  Rest here: heal, cool off, save");
	if (bPlot) return FText::FromString(FString::Printf(TEXT("[E]  Buy this ground for %s, and build on it"), *ARANDHUD::Rand(PurchasePrice)));
	if (GetRentPerHour() < 1.0f) return FText::FromString(FString::Printf(TEXT("[E]  Buy %s for %s"), *PropertyName, *ARANDHUD::Rand(PurchasePrice)));
	return FText::FromString(FString::Printf(TEXT("[E]  Buy %s for %s   (rent %s an hour)"), *PropertyName, *ARANDHUD::Rand(PurchasePrice), *ARANDHUD::Rand(GetRentPerHour())));
}

float ARANDProperty::GetRentPerHour() const { return RentPerHour > 0.0f ? RentPerHour : MonthlyRentalIncome / GameHoursPerMonth; }

bool ARANDProperty::CanInteract_Implementation(const AActor*) const { return !bIsOwned || bBed; }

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
		const ARANDGameMode* Mode = GetWorld()->GetAuthGameMode<ARANDGameMode>();
		if (Buyer->IsUnderRivalFire() || (Mode && Mode->GetSaveManager()->AreRivalsAfterHim()))
		{
			ARANDHUD::Notify(this, TEXT("Not while somebody is after you."), RANDUI::Bad);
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
		if (URANDHomeComponent* Home = URANDHomeComponent::Get(this); Home && PropertyName == URANDHomeComponent::House) Home->HandleRested(*Buyer);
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
	ARANDHUD::Banner(this, PropertyName, bPlot ? TEXT("It's yours. The plans are inside the gate, on the left.") : RestOffset.IsZero() ? TEXT("It's yours. You can rest here.") : TEXT("It's yours. The bed, the car in the garage, and the range out back."), RANDUI::Gold);

	SetOwned(true);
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
