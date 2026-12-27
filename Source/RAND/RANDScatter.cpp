// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDScatter.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"

namespace
{
	constexpr double BackAfter = 40.0, BackBeyond = 6500.0;
	/** Under the 40 kg that the crash model takes for litter: it flies off the bonnet without bending it. */
	constexpr float FlyingMass = 32.0f;
}

ARANDScatter::ARANDScatter()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 3.0f;
	Parts = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Parts"));
	SetRootComponent(Parts);
	Parts->SetMobility(EComponentMobility::Static);
	Parts->SetGenerateOverlapEvents(false);
}

void ARANDScatter::Fill(UStaticMesh* Mesh, UMaterialInterface* Skin, const TArray<FTransform>& Where, float Cull, bool bSolid, bool bShadow)
{
	FillNumbered(Mesh, Where, TArray<float>(), Cull, bSolid, bShadow, false);
	if (Skin) Parts->SetMaterial(0, Skin);
}

void ARANDScatter::FillNumbered(UStaticMesh* Mesh, const TArray<FTransform>& Where, const TArray<float>& Numbers, float Cull, bool bSolid, bool bShadow, bool bLoose)
{
	bCanFly = bLoose;
	Parts->SetStaticMesh(Mesh);
	Parts->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
	Parts->SetCanEverAffectNavigation(bSolid);
	Parts->SetCastShadow(bShadow);
	Parts->SetCullDistances(static_cast<int32>(Cull * 0.85f), static_cast<int32>(Cull));
	Parts->ClearInstances();
	const int32 Each = Where.Num() > 0 ? Numbers.Num() / Where.Num() : 0;
	Parts->SetNumCustomDataFloats(Each);
	Parts->AddInstances(Where, false, true);
	for (int32 i = 0; Each > 0 && i < Where.Num(); ++i) Parts->SetCustomData(i, TArrayView<const float>(&Numbers[i * Each], Each), false);
	Parts->BuildTreeIfOutdated(false, true);
	MarkPackageDirty();
}

void ARANDScatter::Knock(int32 Index, const FVector& Velocity)
{
	FGone One;
	if (!bCanFly || !Parts->GetInstanceTransform(Index, One.At, true)) return;
	const int32 Each = Parts->NumCustomDataFloats;
	if (Each > 0 && Parts->PerInstanceSMCustomData.IsValidIndex((Index + 1) * Each - 1)) One.Numbers = TArray<float>(&Parts->PerInstanceSMCustomData[Index * Each], Each);
	One.Since = GetWorld()->GetTimeSeconds();
	Parts->RemoveInstance(Index);
	Gone.Add(One);
	SetActorTickEnabled(true);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Flying = GetWorld()->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), One.At, Params);
	if (!Flying) return;
	UStaticMeshComponent* Body = Flying->GetStaticMeshComponent();
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetStaticMesh(Parts->GetStaticMesh());
	for (int32 i = 0; i < Parts->GetNumMaterials(); ++i) Body->SetMaterial(i, Parts->GetMaterial(i));
	Body->SetCanEverAffectNavigation(false);
	Body->SetCollisionProfileName(TEXT("PhysicsActor"));
	Body->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetSimulatePhysics(true);
	Body->SetMassOverrideInKg(NAME_None, FlyingMass);
	const float Speed = Velocity.Size();
	const FVector Aside = FVector(-Velocity.Y, Velocity.X, 0.0).GetSafeNormal() * FMath::FRandRange(-0.25f, 0.25f) * Speed;
	Body->SetPhysicsLinearVelocity(Velocity * FMath::FRandRange(0.85f, 1.10f) + Aside + FVector(0.0, 0.0, FMath::Min(520.0f, 90.0f + Speed * 0.22f)));
	Body->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::Min(540.0f, Speed * 0.5f));
	Flying->SetLifeSpan(18.0f);
	URANDAudio::Play(this, ERANDSound::Steel, One.At.GetLocation(), FMath::Clamp(Speed / 1400.0f, 0.25f, 0.9f));
}

void ARANDScatter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = Gone.Num() - 1; i >= 0; --i)
	{
		if (Now - Gone[i].Since < BackAfter || (Him && FVector::Dist2D(Him->GetActorLocation(), Gone[i].At.GetLocation()) < BackBeyond)) continue;
		const int32 Index = Parts->AddInstance(Gone[i].At, true);
		if (Gone[i].Numbers.Num() > 0) Parts->SetCustomData(Index, Gone[i].Numbers, true);
		Gone.RemoveAtSwap(i);
	}
	if (Gone.IsEmpty()) SetActorTickEnabled(false);
}
