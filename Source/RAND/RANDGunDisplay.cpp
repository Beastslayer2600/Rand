// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDGunDisplay.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCombatComponent.h"
#include "RANDHUD.h"
#include "RANDInventoryComponent.h"
#include "RANDProperty.h"
#include "RANDUIStyle.h"
#include "EconomyComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

ARANDGunDisplay::ARANDGunDisplay()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.4f;
	Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
	SetRootComponent(Reach);
	Reach->SetBoxExtent(FVector(25.0f, 35.0f, 25.0f));
	Reach->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Reach->SetCollisionResponseToAllChannels(ECR_Overlap);
	Reach->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Reach->SetGenerateOverlapEvents(true);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Reach);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCullDistance(6000.0f);
}

void ARANDGunDisplay::BeginPlay()
{
	Super::BeginPlay();
	if (UStaticMesh* Model = RANDGuns::LoadMesh(Gun))
	{
		// Centred, whatever its own origin.
		Mesh->SetStaticMesh(Model);
		Mesh->SetRelativeLocation(-Model->GetBounds().Origin);
	}
	Tick(0.0f);
}

void ARANDGunDisplay::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsWall()) return;
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const URANDCombatComponent* Combat = Player ? Player->GetCombatComponent() : nullptr;
	Mesh->SetVisibility(Combat && ARANDProperty::IsHis(this, HouseName) && Combat->EverHad(Gun));
}

FText ARANDGunDisplay::GetInteractionPrompt_Implementation() const
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const URANDCombatComponent* Combat = Player ? Player->GetCombatComponent() : nullptr;
	const FRANDGunInfo& Info = RANDGuns::Info(Gun);
	const bool bHas = Combat && Combat->Has(Gun);
	FString Line;
	if (!IsWall())
	{
		Line = bHas ? FString::Printf(TEXT("[E]  %d rounds for the %s, %s"), Info.AmmoRounds, *FString(Info.Name).ToLower(), *ARANDHUD::Rand(Info.AmmoPrice))
			: FString::Printf(TEXT("[E]  %s, %s"), Info.Name, *ARANDHUD::Rand(Info.Price));
	}
	else if (!ARANDProperty::IsHis(this, HouseName)) Line = FString::Printf(TEXT("Space for: %s. The house is for sale."), *FString(Info.Name).ToLower());
	else if (bHas) Line = TEXT("[E]  Fill up on rounds");
	else if (Combat && Combat->EverHad(Gun)) Line = FString::Printf(TEXT("[E]  Take the %s"), *FString(Info.Name).ToLower());
	else Line = FString::Printf(TEXT("Space for: %s. The rank sells them."), *FString(Info.Name).ToLower());
	return FText::FromString(Line);
}

bool ARANDGunDisplay::CanInteract_Implementation(const AActor*) const { return true; }

void ARANDGunDisplay::OnInteract_Implementation(AActor* Interactor)
{
	ARANDCharacter* Player = Cast<ARANDCharacter>(Interactor);
	URANDCombatComponent* Combat = Player ? Player->GetCombatComponent() : nullptr;
	if (!Combat) return;
	const FRANDGunInfo& Info = RANDGuns::Info(Gun);
	const bool bHas = Combat->Has(Gun);
	if (IsWall())
	{
		if (!ARANDProperty::IsHis(this, HouseName)) return;
		if (bHas)
		{
			Combat->Restock();
			Combat->Select(Gun);
			URANDAudio::Play(this, ERANDSound::GunReload);
			ARANDHUD::Notify(this, TEXT("Every gun full, and a box over."), RANDUI::Good);
		}
		else if (Combat->EverHad(Gun))
		{
			Combat->Give(Gun);
			if (Gun == ERANDGun::Pistol) Player->GetInventoryComponent()->AddItem(ERANDItem::Sidearm);
		}
		return;
	}

	URANDEconomyComponent* Money = Player->GetEconomyComponent();
	const float Price = bHas ? Info.AmmoPrice : Info.Price;
	if (Money->GetBalance() < Price)
	{
		ARANDHUD::Notify(this, FString::Printf(TEXT("You are %s short."), *ARANDHUD::Rand(Price - Money->GetBalance())), RANDUI::Bad);
		return;
	}
	ARANDHUD* HUD = ARANDHUD::Get(this);
	if (!bHas && HUD && !HUD->Confirm(FName(Info.Name), FString::Printf(TEXT("E again: buy the %s for %s. No papers, no questions."), *FString(Info.Name).ToLower(), *ARANDHUD::Rand(Price)))) return;
	if (!Money->DeductFunds(Price, FString::Printf(TEXT("%s%s"), Info.Name, bHas ? TEXT(", rounds") : TEXT("")))) return;
	Combat->Give(Gun);
	if (Gun == ERANDGun::Pistol && !bHas) Player->GetInventoryComponent()->AddItem(ERANDItem::Sidearm);
	if (!bHas) ARANDHUD::Banner(this, Info.Name, TEXT("Right mouse to aim. Wheel to change guns, H to put it away."), RANDUI::Gold);
}
