// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDVeldGrass.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"

ARANDVeldGrass::ARANDVeldGrass()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ARANDVeldGrass::SetGround(const TArray<uint8>& InBits, int32 InAcross, FVector2D InCorner, float InSide)
{
	Bits = InBits;
	Across = InAcross;
	Corner = InCorner;
	Side = InSide;
	MarkPackageDirty();
}

void ARANDVeldGrass::BeginPlay()
{
	Super::BeginPlay();
	// Thick near by, thin further out.
	Layers = { { 420.0f, 16, 3, 0.45f, 0.95f, {} }, { 1000.0f, 24, 4, 0.7f, 1.5f, {} } };
	for (int32 i = 0; i < Layers.Num(); ++i)
	{
		FLayer& Layer = Layers[i];
		Layer.Has.Init(FIntPoint(MAX_int32, MAX_int32), Layer.N * Layer.N);
		const TCHAR* const Path = i == 0 ? TEXT("/Game/RAND/City/Trees/SM_Veld2") : TEXT("/Game/RAND/City/Trees/SM_Veld1");
		UStaticMesh* Mesh = FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, Path) : nullptr;
		UInstancedStaticMeshComponent* Part = NewObject<UInstancedStaticMeshComponent>(this);
		Part->SetupAttachment(RootComponent);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->RegisterComponent();
		TArray<FTransform> None;
		None.Init(FTransform(FQuat::Identity, FVector(0.0, 0.0, -5000.0), FVector(0.001)), Layer.N * Layer.N * Layer.Each);
		Part->AddInstances(None, false, true);
		Parts.Add(Part);
	}
}

bool ARANDVeldGrass::Grows(const FVector2D& At) const
{
	const int32 X = FMath::FloorToInt32((At.X - Corner.X) / Side), Y = FMath::FloorToInt32((At.Y - Corner.Y) / Side);
	if (X < 0 || X >= Across || Y < 0) return false;
	const int32 Bit = X + Y * Across;
	return Bits.IsValidIndex(Bit >> 3) && (Bits[Bit >> 3] >> (Bit & 7) & 1) != 0;
}

void ARANDVeldGrass::Lay(int32 Index, const FVector2D& Middle)
{
	FLayer& Layer = Layers[Index];
	UInstancedStaticMeshComponent* Part = Parts[Index];
	const int32 N = Layer.N;
	const FIntPoint First(FMath::RoundToInt32(Middle.X / Layer.Cell) - N / 2, FMath::RoundToInt32(Middle.Y / Layer.Cell) - N / 2);
	bool bAny = false;
	TArray<FTransform> Tufts;
	for (int32 y = First.Y; y < First.Y + N; ++y)
	{
		for (int32 x = First.X; x < First.X + N; ++x)
		{
			// Every cell has one place in the list that it shares with those N further on.
			const int32 Slot = (x % N + N) % N + (y % N + N) % N * N;
			if (Layer.Has[Slot] == FIntPoint(x, y)) continue;
			Layer.Has[Slot] = FIntPoint(x, y);
			FRandomStream Seed(static_cast<int32>(HashCombineFast(GetTypeHash(x * 73856093), GetTypeHash(y * 19349663 + Index))));
			// Some places have hardly any, as it is.
			const float Thick = 0.55f + 0.6f * FMath::PerlinNoise2D(FVector2D(x, y) * Layer.Cell / 5200.0);
			Tufts.Reset();
			for (int32 k = 0; k < Layer.Each; ++k)
			{
				const FVector2D At((x + Seed.FRand()) * Layer.Cell, (y + Seed.FRand()) * Layer.Cell);
				const float Size = Seed.FRandRange(Layer.Small, Layer.Large), Yaw = Seed.FRandRange(0.0f, 360.0f);
				const bool bGrows = Seed.FRand() < Thick && Grows(At);
				Tufts.Add(bGrows ? FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(At, 0.0), FVector(Size)) : FTransform(FQuat::Identity, FVector(At, -5000.0), FVector(0.001)));
			}
			Part->BatchUpdateInstancesTransforms(Slot * Layer.Each, Tufts, true, false, true);
			bAny = true;
		}
	}
	if (bAny) Part->MarkRenderStateDirty();
}

void ARANDVeldGrass::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Eye || Bits.IsEmpty()) return;
	// A little ahead of him: nobody sees what is behind.
	for (int32 i = 0; i < Layers.Num(); ++i) Lay(i, FVector2D(Eye->GetCameraLocation()) + FVector2D(Eye->GetCameraRotation().Vector().GetSafeNormal2D()) * Layers[i].Cell * Layers[i].N * 0.3);
}
