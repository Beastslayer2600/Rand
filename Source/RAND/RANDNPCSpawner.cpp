// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDNPCSpawner.h"
#include "RANDCharacter_NPC.h"
#include "Engine/World.h"
#include "NavigationSystem.h"

namespace
{
	const TCHAR* CivilianNames[] = {
		TEXT("Lerato"), TEXT("Thabo"), TEXT("Nomsa"), TEXT("Pieter"),
		TEXT("Ayanda"), TEXT("Jabu"), TEXT("Karabo"), TEXT("Sibusiso"),
		TEXT("Refilwe"), TEXT("Andile"), TEXT("Fatima"), TEXT("Johan"),
		TEXT("Annelie")
	};
	const TCHAR* PoliceNames[] = { TEXT("Constable Dlamini"), TEXT("Sgt. van Wyk"), TEXT("Constable Molefe") };
	const TCHAR* CriminalNames[] = { TEXT("Bra T"), TEXT("Shorty"), TEXT("Mavuso") };
}

ARANDNPCSpawner::ARANDNPCSpawner()
{
	PrimaryActorTick.bCanEverTick = false;
	// Without a root an actor has no location, and every crowd spawned at the map origin.
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	NPCClass = ARANDCharacter_NPC::StaticClass();
}

void ARANDNPCSpawner::BeginPlay()
{
	Super::BeginPlay();
	SpawnNPCs();
}

void ARANDNPCSpawner::SpawnNPCs()
{
	UWorld* World = GetWorld();
	if (!World || !NPCClass) return;

	int32 Civ = CivilianCount;
	int32 Cop = PoliceCount;
	int32 Crook = CriminalCount;
	if (Civ + Cop + Crook <= 0 && SpawnCount > 0)
	{
		Civ = SpawnCount;
	}

	const FVector Origin = GetActorLocation();
	for (int32 i = 0; i < Civ; ++i) SpawnOne(Origin, 0);
	for (int32 i = 0; i < Cop; ++i) SpawnOne(Origin, 1);
	for (int32 i = 0; i < Crook; ++i) SpawnOne(Origin, 2);
}

ARANDCharacter_NPC* ARANDNPCSpawner::SpawnOne(const FVector& Origin, uint8 TypeIndex)
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
	const float Dist = SpawnRadius * FMath::Sqrt(FMath::FRand());
	FVector Location = Origin + FVector(Dist * FMath::Cos(Angle), Dist * FMath::Sin(Angle), 0.0f);
	if (UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(World))
	{
		// Keeps people on the pavement instead of inside a building.
		FNavLocation Spot;
		if (Nav->GetRandomReachablePointInRadius(Origin, SpawnRadius, Spot)) Location = Spot.Location + FVector(0.0f, 0.0f, 100.0f);
	}
	return Spawn(World, Location, District, TypeIndex, NPCClass, this);
}

ARANDCharacter_NPC* ARANDNPCSpawner::Spawn(UWorld* World, const FVector& Location, EDistrict District, uint8 TypeIndex, TSubclassOf<ARANDCharacter_NPC> Class, AActor* Owner)
{
	const FRotator Rotation(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);
	FActorSpawnParameters Params;
	Params.Owner = Owner;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	ARANDCharacter_NPC* NPC = World->SpawnActor<ARANDCharacter_NPC>(Class ? *Class : ARANDCharacter_NPC::StaticClass(), Location, Rotation, Params);
	if (!NPC) return nullptr;

	NPC->AssignLanguageFromDistrict(District);
	switch (TypeIndex)
	{
	case 1:  NPC->SetIdentity(PoliceNames[FMath::RandRange(0, 2)], ENPCType::Police, FMath::RandBool()); break;
	case 2:  NPC->SetIdentity(CriminalNames[FMath::RandRange(0, 2)], ENPCType::Criminal, false); break;
	default:
		{
			const int32 Who = FMath::RandHelper(UE_ARRAY_COUNT(CivilianNames));
			const bool bWoman = Who == 0 || Who == 2 || Who == 4 || Who == 6 || Who == 8 || Who == 10 || Who == 12; // Lerato, Nomsa, Ayanda, Karabo, Refilwe, Fatima, Annelie
			NPC->SetIdentity(CivilianNames[Who], ENPCType::Civilian, bWoman);
			break;
		}
	}
	return NPC;
}
