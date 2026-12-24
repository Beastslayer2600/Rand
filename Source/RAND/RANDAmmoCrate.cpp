// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDAmmoCrate.h"
#include "RANDHUD.h"
#include "RANDUIStyle.h"
#include "RANDCharacter.h"
#include "EconomyComponent.h"
#include "RANDCombatComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

ARANDAmmoCrate::ARANDAmmoCrate()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded()) Mesh->SetStaticMesh(Cube.Object);
	Mesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 0.4f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionResponseToAllChannels(ECR_Overlap);
	Mesh->SetGenerateOverlapEvents(true);
}

FText ARANDAmmoCrate::GetInteractionPrompt_Implementation() const
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const FRANDGunInfo& Info = RANDGuns::Info(Player ? Player->GetCombatComponent()->GetGun() : ERANDGun::Pistol);
	return FText::FromString(FString::Printf(TEXT("[E]  Buy %d rounds for the %s, %s"), Info.AmmoRounds, *FString(Info.Name).ToLower(), *ARANDHUD::Rand(Info.AmmoPrice)));
}

bool ARANDAmmoCrate::CanInteract_Implementation(const AActor*) const { return true; }

void ARANDAmmoCrate::OnInteract_Implementation(AActor* Interactor)
{
	ARANDCharacter* Player = Cast<ARANDCharacter>(Interactor);
	if (!Player || !Player->GetEconomyComponent() || !Player->GetCombatComponent()) return;
	if (!Player->GetCombatComponent()->HasAny())
	{
		ARANDHUD::Notify(this, TEXT("\"For what gun, my friend?\""), RANDUI::Paper);
		return;
	}
	if (!Player->GetEconomyComponent()->DeductFunds(RANDGuns::Info(Player->GetCombatComponent()->GetGun()).AmmoPrice, TEXT("Street ammo")))
	{
		ARANDHUD::Notify(this, TEXT("Not enough money."), RANDUI::Bad);
		return;
	}
	Player->GetCombatComponent()->AddReserve(RANDGuns::Info(Player->GetCombatComponent()->GetGun()).AmmoRounds);
}
