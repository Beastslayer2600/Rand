// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCrowd.h"
#include "RANDRoads.h"
#include "HealthComponent.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDNPCSpawner.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"

namespace
{
	/** Nobody appears nearer than this, nor nearer than CrowdSeen where he is looking. */
	constexpr double CrowdNear = 3200.0, CrowdSeen = 7500.0, CrowdFar = 9500.0, CrowdGone = 13000.0;

	/** Out of a hundred: criminals, police. The rest are only going somewhere. */
	struct FMix { int32 Crooks, Police; };
	FMix MixOf(ERANDArea Area)
	{
		switch (Area)
		{
		case ERANDArea::Hillbrow: return { 22, 8 };
		case ERANDArea::CityDeep: return { 14, 4 };
		case ERANDArea::Fordsburg: return { 8, 6 };
		case ERANDArea::Parktown:
		case ERANDArea::Highveld: return { 0, 8 };
		case ERANDArea::Sandton: return { 3, 10 };
		case ERANDArea::Centurion: return { 3, 6 };
		default: return { 6, 8 };
		}
	}
}

URANDCrowd::URANDCrowd()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // it may remove cars and people: never while the physics is using them
	PrimaryComponentTick.TickInterval = 0.5f;
}

URANDCrowd* URANDCrowd::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetCrowd() : nullptr;
}

EDistrict URANDCrowd::DistrictOf(ERANDArea Area)
{
	switch (Area)
	{
	case ERANDArea::Hillbrow: return EDistrict::Hillbrow;
	case ERANDArea::Maboneng: return EDistrict::Maboneng;
	case ERANDArea::CityDeep: return EDistrict::ParkStation;
	case ERANDArea::Parktown:
	case ERANDArea::Sandton:
	case ERANDArea::Centurion:
	case ERANDArea::Highveld: return EDistrict::Arcadia;
	default: return EDistrict::MarshallTown;
	}
}

int32 URANDCrowd::Count() const
{
	int32 Out = 0;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : People) Out += One.IsValid() && !One->GetHealthComponent()->IsDead();
	return Out;
}

bool URANDCrowd::AddOne(const FVector& Him, const FVector& Way, bool bArrived)
{
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Nav) return false;
	// Somewhere on the pavement along a street near him, rather further on if he is driving.
	const FVector2D About(Him + Way);
	const FVector2D Off = FVector2D(1.0, 0.0).GetRotated(FMath::FRandRange(0.0f, 360.0f)) * FMath::FRandRange(bArrived ? 900.0 : CrowdNear, CrowdFar);
	const FVector2D Near = About + Off;
	const FRANDRoads& Net = FRANDRoads::Get();
	FVector2D On, Along;
	double Gone = 0.0;
	const int32 Road = Net.Nearest(Near, &On, &Gone, 9000.0);
	if (Road == INDEX_NONE || Net.Roads[Road].Kind == ERANDRoad::Highway) return false;
	Net.PointAt(Road, Gone, &Along);
	const double Kerb = (FMath::RandBool() ? 1.0 : -1.0) * (Net.Roads[Road].Half + FMath::FRandRange(180.0f, 420.0f));
	const FVector2D Spot = On + FVector2D(-Along.Y, Along.X) * Kerb;
	const double Away = FVector2D::Distance(Spot, FVector2D(Him));
	if (Away < (bArrived ? 900.0 : CrowdNear) || Away > CrowdGone - 1000.0 || URANDCity::InGarden(Spot) || FRANDRoads::TownAt(Spot) == ERANDTown::Highway) return false;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && PC->PlayerCameraManager && Away < CrowdSeen && !bArrived)
	{
		const FVector2D Look(PC->PlayerCameraManager->GetCameraRotation().Vector());
		if ((Look.GetSafeNormal() | (Spot - FVector2D(Him)).GetSafeNormal()) > 0.45) return false;
	}
	FNavLocation Ground;
	if (!Nav->ProjectPointToNavigation(FVector(Spot, 40.0), Ground, FVector(150.0f, 150.0f, 120.0f))) return false;
	const ERANDArea Here = URANDCity::AreaAt(Spot);
	const FMix Mix = MixOf(Here);
	const int32 Roll = FMath::RandHelper(100);
	ARANDCharacter_NPC* One = ARANDNPCSpawner::Spawn(GetWorld(), Ground.Location + FVector(0.0f, 0.0f, 100.0f), DistrictOf(Here), Roll < Mix.Crooks ? 2 : Roll < Mix.Crooks + Mix.Police ? 1 : 0);
	if (!One) return false;
	People.Add(One);
	return true;
}

void URANDCrowd::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ARANDCharacter* Andre = ARANDCharacter::Get(this);
	if (!Andre) return;
	const FVector Him = Andre->GetVehicle() ? Andre->GetVehicle()->GetActorLocation() : Andre->GetActorLocation();

	// Which part of town, once he has been in it for a moment: the borders run down the middle of streets.
	const ERANDArea Now = URANDCity::AreaAt(FVector2D(Him));
	EnteringFor = Now == Entering ? EnteringFor + DeltaTime : 0.0f;
	Entering = Now;
	if (Now != Area && EnteringFor > 2.5f)
	{
		Area = Now;
		ARANDHUD::Notify(this, URANDCity::AreaName(Area), RANDUI::Gold);
	}

	for (int32 i = People.Num() - 1; i >= 0; --i)
	{
		ARANDCharacter_NPC* One = People[i].Get();
		if (One && !One->GetHealthComponent()->IsDead())
		{
			const double Away = FVector::Dist2D(One->GetActorLocation(), Him);
			if (Away < CrowdGone || One->IsHostile() || (Away < CrowdGone * 1.6 && One->WasRecentlyRendered(1.0f))) continue;
			One->Destroy();
		}
		People.RemoveAtSwap(i);
	}
	const bool bArrived = FVector::Dist2D(Him, Was) > 6000.0;
	Was = Him;
	// The people of Marshalltown are there already.
	if (FMath::Max(FMath::Abs(Him.X), FMath::Abs(Him.Y)) < 13000.0) return;
	const FVector Way = Andre->GetVehicle() ? (Andre->GetVehicle()->GetVelocity() * 2.5).GetClampedToMaxSize(5000.0) : FVector::ZeroVector;
	int32 Added = 0;
	for (int32 Try = 0; Try < (bArrived ? 60 : 6) && Added < (bArrived ? Wanted : 2) && People.Num() < Wanted; ++Try) Added += AddOne(Him, Way, bArrived);
}
