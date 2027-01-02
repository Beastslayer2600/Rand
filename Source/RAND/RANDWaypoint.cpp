// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDWaypoint.h"
#include "RANDCharacter.h"
#include "RANDMissionManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ARANDWaypoint::ARANDWaypoint()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	// The parcel is the root: it also gives the interaction sphere something to find.
	Parcel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Parcel"));
	SetRootComponent(Parcel);
	Parcel->SetStaticMesh(Cube.Object);
	Parcel->SetWorldScale3D(FVector(0.5f, 0.35f, 0.3f));
	Parcel->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Parcel->SetCollisionResponseToAllChannels(ECR_Overlap);
	Parcel->SetGenerateOverlapEvents(true);

	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
	Beam->SetupAttachment(Parcel);
	Beam->SetStaticMesh(Tube.Object);
	Beam->SetUsingAbsoluteScale(true);
	Beam->SetRelativeScale3D(FVector(0.35f, 0.35f, 30.0f));
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
}

ARANDWaypoint* ARANDWaypoint::Place(const UObject* WorldContext, FName Where, const FString& Prompt, const FLinearColor& Color)
{
	UWorld* World = WorldContext->GetWorld();
	const ARANDCharacter* Player = ARANDCharacter::Get(WorldContext);
	if (!World || !Player) return nullptr;
	FTransform At(FRotator::ZeroRotator, Player->GetActorLocation() + Player->GetActorForwardVector() * 2500.0f);
	if (const AActor* Spot = URANDMissionManager::FindPlace(WorldContext, Where)) At = FTransform(Spot->GetActorRotation(), Spot->GetActorLocation());
	return PlaceAt(WorldContext, At, Prompt, Color);
}

ARANDWaypoint* ARANDWaypoint::PlaceAt(const UObject* WorldContext, FTransform At, const FString& Prompt, const FLinearColor& Color)
{
	UWorld* World = WorldContext->GetWorld();
	if (!World) return nullptr;
	FHitResult Ground;
	if (World->LineTraceSingleByObjectType(Ground, At.GetLocation() + FVector(0, 0, 50), At.GetLocation() - FVector(0, 0, 800), FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		At.SetLocation(Ground.ImpactPoint + FVector(0.0f, 0.0f, 16.0f));
	}
	ARANDWaypoint* Point = World->SpawnActor<ARANDWaypoint>(StaticClass(), At);
	if (!Point) return nullptr;
	Point->PromptText = Prompt;
	Point->Parcel->SetVisibility(!Prompt.IsEmpty(), false);
	UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat"));
	if (UMaterialInstanceDynamic* Light = Point->Beam->CreateDynamicMaterialInstance(0, Flat))
	{
		Light->SetVectorParameterValue(TEXT("Color"), Color);
		Light->SetScalarParameterValue(TEXT("Glow"), 3.0f);
	}
	if (UMaterialInstanceDynamic* Box = Point->Parcel->CreateDynamicMaterialInstance(0, Flat)) Box->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.30f, 0.19f, 0.09f));
	return Point;
}

void ARANDWaypoint::Reach()
{
	if (bReached) return;
	bReached = true;
	SetActorHiddenInGame(true);
	SetLifeSpan(0.5f);
	OnReached.Broadcast();
}

void ARANDWaypoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player || !PromptText.IsEmpty()) return;
	const FVector Apart = Player->GetActorLocation() - GetActorLocation();
	if (Apart.Size2D() < Radius && FMath::Abs(Apart.Z) < 500.0f) Reach();
}

FText ARANDWaypoint::GetInteractionPrompt_Implementation() const { return FText::FromString(TEXT("[E]  ") + PromptText); }
bool ARANDWaypoint::CanInteract_Implementation(const AActor*) const { return !bReached && !PromptText.IsEmpty(); }
void ARANDWaypoint::OnInteract_Implementation(AActor*) { Reach(); }
