// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDWantedResponseComponent.h"
#include "BusinessManager.h"
#include "EngineUtils.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCity.h"
#include "RANDHUD.h"
#include "RANDHome.h"
#include "RANDNavigator.h"
#include "RANDPhoneWidget.h"
#include "RANDPursuitDriver.h"
#include "RANDRoads.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "TimeComponent.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDNPCAIController.h"
#include "WantedComponent.h"
#include "RANDLanguageTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "NavigationSystem.h"

namespace
{
	const FLinearColor RadioBlue(0.107f, 0.292f, 0.791f);

	FVector BodyAt(const ARANDCharacter& Him) { return Him.GetVehicle() ? Him.GetVehicle()->GetActorLocation() : Him.GetActorLocation(); }
	FVector BodySpeed(const ARANDCharacter& Him) { return Him.GetVehicle() ? Him.GetVehicle()->GetVelocity() : Him.GetVelocity(); }

	FString StreetOf(const FVector& At)
	{
		FVector2D Along;
		const FVector2D On = URANDNavigatorComponent::OnStreet(FVector2D(At), &Along);
		return URANDNavigatorComponent::StreetName(On, Along);
	}

	const TCHAR* HeadingOf(const FVector& V)
	{
		if (V.Size2D() < 250.0) return TEXT("");
		if (FMath::Abs(V.X) > FMath::Abs(V.Y)) return V.X > 0.0 ? TEXT(", going east") : TEXT(", going west");
		return V.Y > 0.0 ? TEXT(", going south") : TEXT(", going north");
	}

}

URANDWantedResponseComponent::URANDWantedResponseComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

float URANDWantedResponseComponent::ResponseSeconds(ERANDArea Area)
{
	// Some parts of town are worth hurrying to.
	switch (Area)
	{
	case ERANDArea::Marshalltown:
	case ERANDArea::Braamfontein:
	case ERANDArea::Parktown:
	case ERANDArea::Sandton:
	case ERANDArea::Highveld: return FMath::FRandRange(9.0f, 16.0f);
	default: return FMath::FRandRange(18.0f, 28.0f);
	}
}

void URANDWantedResponseComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(PulseTimer, this, &URANDWantedResponseComponent::Pulse, 1.0f, true, 1.0f);
		World->GetTimerManager().SetTimer(ArrestTimer, this, &URANDWantedResponseComponent::CheckArrest, 0.25f, true);
	}
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnHourPassed.AddDynamic(this, &URANDWantedResponseComponent::HandleHourPassed);
	}
}

void URANDWantedResponseComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DespawnAll();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PulseTimer);
		World->GetTimerManager().ClearTimer(ArrestTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void URANDWantedResponseComponent::BindToPlayer()
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	UWantedComponent* Wanted = Player ? Player->GetWantedComponent() : nullptr;
	if (!Wanted || Wanted->OnHeatChanged.IsAlreadyBound(this, &URANDWantedResponseComponent::HandleHeatChanged)) return;
	Wanted->OnHeatChanged.AddDynamic(this, &URANDWantedResponseComponent::HandleHeatChanged);
	Wanted->OnEscaped.AddUObject(this, &URANDWantedResponseComponent::HandleEscaped);
	Wanted->OnCaller.AddUObject(this, &URANDWantedResponseComponent::HandleCaller);
}

void URANDWantedResponseComponent::HandleHeatChanged(EAgency Agency, EHeatLevel OldLevel, EHeatLevel NewLevel)
{
	if (Agency != EAgency::SAPS) return;
	// Worse than it was called in as: whoever was still finishing his coffee drives now.
	if (NewLevel >= EHeatLevel::Manhunt && OldLevel < EHeatLevel::Manhunt) NextCar = FMath::Min(NextCar, GetWorld()->GetTimeSeconds() + 6.0);
	Pulse();
}

void URANDWantedResponseComponent::Hurry(float Seconds)
{
	NextCar = GetWorld()->GetTimeSeconds() + Seconds;
}

void URANDWantedResponseComponent::HandleEscaped()
{
	Radio(TEXT("All cars, stand down. He's gone."), true);
	ARANDHUD::Notify(this, TEXT("You lost them. They know what you look like: change something."), RANDUI::Good);
}

void URANDWantedResponseComponent::HandleCaller()
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him) return;
	Radio(FString::Printf(TEXT("%s again, %s%s. A caller says it's racing."), *Him->GetWantedComponent()->Describe(), *StreetOf(BodyAt(*Him)), HeadingOf(BodySpeed(*Him))), true);
	if (bToldToSlow) return;
	bToldToSlow = true;
	ARANDHUD::Notify(this, FString::Printf(TEXT("People ring in when that car races past. Under %.0f km/h nobody looks up."), UWantedComponent::RacingKmh), RANDUI::Gold);
}

void URANDWantedResponseComponent::Pulse()
{
	BindToPlayer();
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player || !Player->GetWantedComponent()) return;
	ActiveUnits.RemoveAll([](const TObjectPtr<ARANDCharacter_NPC>& Unit) { return !IsValid(Unit); });
	Cars.RemoveAll([](const TWeakObjectPtr<URANDPursuitDriver>& Car) { return !Car.IsValid(); });

	const EHeatLevel Level = Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS);
	// Behind his own walls they have nothing to do but go home.
	if (Level < EHeatLevel::Wanted || URANDHomeComponent::IsSafe(this) || Player->GetHealthComponent()->IsDead())
	{
		StandDown();
		return;
	}
	Dispatch(*Player, Level);
	FollowOnRadio(*Player);
}

void URANDWantedResponseComponent::StandDown()
{
	bCalledOut = bHadHim = false;
	FailedSince = 0.0;
	for (int32 i = ActiveUnits.Num() - 1; i >= 0; --i)
	{
		// The ones with a car near them walk back to it: their driver sees to that.
		if (ActiveUnits[i]->Ride.IsValid()) continue;
		ActiveUnits[i]->WalkOff();
		ActiveUnits.RemoveAt(i);
	}
}

void URANDWantedResponseComponent::Dispatch(const ARANDCharacter& Him, EHeatLevel Level)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bCalledOut)
	{
		bCalledOut = bHadHim = true;
		NextCar = Now + ResponseSeconds(URANDCity::AreaAt(FVector2D(BodyAt(Him)))) * (Level >= EHeatLevel::Manhunt ? 0.6f : 1.0f);
		NextBlock = Now + 40.0;
		FailedSince = 0.0;
		CarsSent = 0;
		Radio(FString::Printf(TEXT("%s, %s%s. Any car."), *Him.GetWantedComponent()->Describe(), *StreetOf(BodyAt(Him)), HeadingOf(BodySpeed(Him))), true);
	}

	const int32 Desired = Level >= EHeatLevel::Manhunt ? CarsAtManhunt : CarsAtWanted;
	int32 Chasing = 0;
	for (const TWeakObjectPtr<URANDPursuitDriver>& Car : Cars) Chasing += !Car->IsLeaving() && !Car->IsStanding() && Car->IsInAction();
	if (Chasing >= Desired) FullAt = Now;
	// A man on foot who has shaken off a crew has earned a start: without it the next one steps out in front of him.
	const bool bMore = Level >= EHeatLevel::Manhunt || Him.GetVehicle() || CarsSent < Desired || Now - FullAt > 40.0;
	// What the last lot left behind goes first, or the street fills up with empty cars.
	if (Chasing < Desired && Cars.Num() >= MostCars)
	{
		for (const TWeakObjectPtr<URANDPursuitDriver>& Car : Cars)
		{
			if (Car->IsInAction() || Car->IsStanding() || !Car->GetCar() || Car->GetCar()->WasRecentlyRendered(1.0f)) continue;
			Car->Retire();
			break;
		}
	}
	if (bMore && Chasing < Desired && Cars.Num() < MostCars && Now >= NextCar)
	{
		FTransform At;
		URANDPursuitDriver* Car = FindRoad(Him, 6500.0f, 12500.0f, Level >= EHeatLevel::Manhunt, At) ? URANDPursuitDriver::Send(GetWorld(), At, 900.0f) : nullptr;
		if (Car)
		{
			Cars.Add(Car);
			++CarsSent;
			NextCar = Now + (Chasing + 1 < Desired ? 6.0 : 14.0);
			FailedSince = 0.0;
		}
		else
		{
			if (FailedSince <= 0.0) FailedSince = Now;
			NextCar = Now + 1.5;
			// No street a car could come down: then on foot, round the corner.
			if (Now - FailedSince > 9.0 && ActiveUnits.Num() < 2)
			{
				if (ARANDCharacter_NPC* Unit = SpawnUnit(Him.GetWantedComponent()->GetLastKnown(), 2000.0f))
				{
					ActiveUnits.Add(Unit);
					Him.GetWantedComponent()->SetHunted();
				}
			}
		}
	}

	if (Level >= EHeatLevel::Burned && Now >= NextBlock && Him.GetVehicle() && BodySpeed(Him).Size2D() > 900.0 && Him.GetWantedComponent()->IsSeen())
	{
		const bool bClosed = CloseTheRoad(Him);
		NextBlock = Now + (bClosed ? FMath::FRandRange(75.0f, 90.0f) : 2.0f);
		if (bClosed)
		{
			++Roadblocks;
			Radio(FString::Printf(TEXT("%s is closed. Bring him to us."), *StreetOf(BodyAt(Him))), true);
		}
	}
}

bool URANDWantedResponseComponent::FindRoad(const ARANDCharacter& Him, float Nearest, float Furthest, bool bAhead, FTransform& Out) const
{
	const FVector There = Him.GetWantedComponent()->GetLastKnown(); // they come to where he is said to be
	const FVector2D At(There), V(BodySpeed(Him));
	const FVector2D Going = V.Size() > 400.0 ? V.GetSafeNormal() : FVector2D::ZeroVector;
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	FCollisionQueryParams NotHim(SCENE_QUERY_STAT(PoliceCarSeen), false, &Him);
	if (Him.GetVehicle()) NotHim.AddIgnoredActor(Him.GetVehicle());
	const FRANDRoads& Net = FRANDRoads::Get();
	TArray<int32> Roads;
	Net.Near(At, Furthest, Roads);
	Roads.RemoveAll([&Net](int32 R) { return Net.Roads[R].Kind == ERANDRoad::Drive || Net.Roads[R].Length < 2600.0; });
	double Best = -1.0e9;
	for (int32 Try = 0; Try < 60 && Roads.Num() > 0; ++Try)
	{
		const int32 Id = Roads[FMath::RandHelper(Roads.Num())];
		FVector2D Way;
		const FVector2D Middle = Net.PointAt(Id, FMath::FRandRange(1300.0, Net.Roads[Id].Length - 1300.0), &Way);
		const double Away = FVector2D::Distance(Middle, At);
		if (Away < Nearest || Away > Furthest) continue;
		// Nose towards him, on the left of the street.
		if (((At - Middle) | Way) < 0.0)
		{
			if (Net.Roads[Id].bOneWay) continue;
			Way = -Way;
		}
		const FVector Spot(Middle + FVector2D(Way.Y, -Way.X) * Net.Roads[Id].Lane, 40.0);
		if (Eye)
		{
			const FVector Roof = Spot + FVector(0.0, 0.0, 120.0), To = Roof - Eye->GetCameraLocation();
			if ((To.GetSafeNormal() | Eye->GetCameraRotation().Vector()) > 0.3 && !GetWorld()->LineTraceTestByObjectType(Eye->GetCameraLocation(), Roof, FCollisionObjectQueryParams(ECC_WorldStatic), NotHim)) continue;
		}
		const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)));
		if (GetWorld()->OverlapAnyTestByObjectType(Spot + FVector(0.0, 0.0, 55.0), FQuat(FRotator(0.0f, Yaw, 0.0f)), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), FCollisionShape::MakeBox(FVector(420.0f, 115.0f, 50.0f)))) continue;
		// Rather from behind him or out of a side street; to cut him off once it is a manhunt. And not all from one side.
		double Score = FMath::FRand() + (Going.IsZero() ? 0.0 : ((Middle - At).GetSafeNormal() | Going) * (bAhead ? 1.0 : -0.3));
		for (const TWeakObjectPtr<URANDPursuitDriver>& Car : Cars)
		{
			if (Car.IsValid() && Car->GetCar()) Score -= FMath::Max(0.0, 1.0 - FVector2D::Distance(FVector2D(Car->GetCar()->GetActorLocation()), Middle) / 6000.0);
		}
		if (Score <= Best) continue;
		Best = Score;
		Out = FTransform(FRotator(0.0f, Yaw, 0.0f), Spot);
	}
	if (Best > -1.0e8) return true;
	// Out in the veld: across the grass, from where he is not looking.
	FVector2D Tar = At;
	const int32 By = Net.Nearest(At, &Tar);
	if (FRANDRoads::TownAt(At) != ERANDTown::Highway || (By != INDEX_NONE && FVector2D::Distance(At, Tar) < Nearest)) return false;
	for (int32 Try = 0; Try < 30; ++Try)
	{
		const FVector2D Out2 = FVector2D(FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f).Vector()), Spot2 = At + Out2 * FMath::FRandRange(Nearest * 1.2f, Furthest);
		if (!URANDCity::InWorld(Spot2) || FRANDRoads::TownAt(Spot2) != ERANDTown::Highway) continue;
		const FVector Spot(Spot2, 45.0);
		if (Eye && ((Spot - Eye->GetCameraLocation()).GetSafeNormal() | Eye->GetCameraRotation().Vector()) > 0.3) continue;
		const FRotator Facing(0.0f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Out2.Y, -Out2.X))), 0.0f);
		FCollisionObjectQueryParams Things(FCollisionObjectQueryParams::AllObjects);
		if (GetWorld()->OverlapAnyTestByObjectType(Spot + FVector(0.0, 0.0, 105.0), FQuat(Facing), Things, FCollisionShape::MakeBox(FVector(420.0, 220.0, 70.0)), NotHim)) continue;
		Out = FTransform(Facing, Spot);
		return true;
	}
	return false;
}

bool URANDWantedResponseComponent::CloseTheRoad(const ARANDCharacter& Him)
{
	// Down the road he is on, the way he is going, as far as it runs without a corner.
	const FRANDRoads& Net = FRANDRoads::Get();
	const FVector2D At(BodyAt(Him)), Going = FVector2D(BodySpeed(Him)).GetSafeNormal();
	const int32 Road = Net.Running(URANDNavigatorComponent::OnStreet(At), Going);
	FVector2D On;
	double Along = 0.0;
	if (Road == INDEX_NONE || Net.Nearest(At, &On, &Along) == INDEX_NONE || FVector2D::Distance(On, At) > 900.0) return false;
	for (const double Ahead : { 13500.0, 15500.0, 12000.0, 17500.0 })
	{
		// Junction by junction: straight on, or not at all.
		int32 Now = Road;
		FVector2D Way;
		Net.PointAt(Now, Along, &Way);
		bool bUp = (Way | Going) >= 0.0;
		double From = Net.Nearest(At) == Road ? Along : 0.0, Left = Ahead;
		bool bThrough = true;
		while (bThrough && Left > (bUp ? Net.Roads[Now].Length - From : From))
		{
			Left -= bUp ? Net.Roads[Now].Length - From : From;
			const int32 J = bUp ? Net.Roads[Now].B : Net.Roads[Now].A;
			const FVector2D In = -Net.WayOut(Now, J);
			int32 Next = INDEX_NONE;
			for (const int32 R : Net.Junctions[J].Roads) if (R != Now && (Net.WayOut(R, J) | In) > 0.88) Next = R;
			bThrough = Next != INDEX_NONE;
			if (!bThrough) break;
			bUp = Net.Roads[Next].A == J;
			From = bUp ? 0.0 : Net.Roads[Next].Length;
			Now = Next;
		}
		const double Spot = bUp ? From + Left : From - Left;
		if (!bThrough || Spot < 1700.0 || Spot > Net.Roads[Now].Length - 1700.0) continue;
		int32 Placed = 0;
		const double Half = Net.Roads[Now].Half;
		for (int32 i = 0; i < 2; ++i)
		{
			FVector2D Along2;
			const FVector2D Mid = Net.PointAt(Now, Spot + i * 340.0, &Along2);
			// Across the whole road; on the highway across his side of the barrier: the left one, unless he is on it already, and on the wrong one.
			double Mine = bUp ? -1.0 : 1.0;
			if (Now == Road)
			{
				FVector2D Here;
				Net.PointAt(Road, Along, &Here);
				Mine = ((At - On) | FVector2D(-Here.Y, Here.X)) >= 0.0 ? 1.0 : -1.0;
			}
			const double Over = Net.Roads[Now].Kind == ERANDRoad::Highway ? Mine * (i ? 1000.0 : 480.0) : (i ? 0.40 : -0.40) * Half;
			const FVector Where(Mid + FVector2D(-Along2.Y, Along2.X) * Over, 40.0);
			const FTransform T(FRotator(0.0f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Along2.Y, Along2.X))) + 90.0f + (i ? 14.0f : -14.0f), 0.0f), Where);
			if (GetWorld()->OverlapAnyTestByObjectType(Where + FVector(0.0, 0.0, 55.0), T.GetRotation(), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), FCollisionShape::MakeBox(FVector(260.0f, 115.0f, 50.0f)))) continue;
			if (URANDPursuitDriver* Car = URANDPursuitDriver::Stand(GetWorld(), T))
			{
				Cars.Add(Car);
				++Placed;
			}
		}
		if (Placed) return true;
	}
	return false;
}

void URANDWantedResponseComponent::Radio(const FString& Words, bool bUrgent)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bUrgent && Now < NextRadio) return;
	NextRadio = Now + 9.0;
	ARANDHUD::Notify(this, FString(TEXT("Police radio: ")) + Words, RadioBlue);
}

void URANDWantedResponseComponent::FollowOnRadio(const ARANDCharacter& Him)
{
	const UWantedComponent* Heat = Him.GetWantedComponent();
	const bool bHave = Heat->GetHiddenFor() < 2.5f;
	if (bHave == bHadHim) return;
	bHadHim = bHave;
	if (bHave) Radio(FString::Printf(TEXT("There he is. %s%s."), *StreetOf(BodyAt(Him)), HeadingOf(BodySpeed(Him))));
	else Radio(FString::Printf(TEXT("We lost him. Last seen %s."), *StreetOf(Heat->GetLastKnown())));
}

void URANDWantedResponseComponent::Adopt(ARANDCharacter_NPC* One)
{
	if (One) ActiveUnits.AddUnique(One);
}

TArray<URANDPursuitDriver*> URANDWantedResponseComponent::GetCars() const
{
	TArray<URANDPursuitDriver*> Out;
	for (const TWeakObjectPtr<URANDPursuitDriver>& Car : Cars) if (Car.IsValid()) Out.Add(Car.Get());
	return Out;
}

int32 URANDWantedResponseComponent::CountOnFoot() const
{
	int32 Out = 0;
	for (const TObjectPtr<ARANDCharacter_NPC>& Unit : ActiveUnits) Out += IsValid(Unit) && !Unit->GetHealthComponent()->IsDead();
	return Out;
}

ARANDCharacter_NPC* URANDWantedResponseComponent::SpawnUnit(const FVector& Around, float Nearest)
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	// Reachable, not on top of him, round a corner or behind his back, and not all from the same side.
	FVector SpawnLoc = Around + FVector(SpawnRadius, 0.0f, 0.0f);
	FCollisionQueryParams NotHim(SCENE_QUERY_STAT(SpawnSeen), false, ARANDCharacter::Get(this));
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	float Best = -1.0f;
	if (UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(World))
	{
		for (int32 Try = 0; Try < 24; ++Try)
		{
			FNavLocation Result;
			if (!Nav->GetRandomReachablePointInRadius(Around, SpawnRadius * 2.0f, Result)) break;
			const FVector Spot = Result.Location + FVector(0.0f, 0.0f, 100.0f);
			if (FVector::Dist2D(Spot, Around) < Nearest) continue;
			const bool bSeen = Eye && ((Spot - Eye->GetCameraLocation()).GetSafeNormal() | Eye->GetCameraRotation().Vector()) > 0.5f
				&& !World->LineTraceTestByObjectType(Eye->GetCameraLocation(), Spot, FCollisionObjectQueryParams(ECC_WorldStatic), NotHim);
			float Score = bSeen ? 0.0f : 10.0f;
			float Apart = 2.0f;
			for (const ARANDCharacter_NPC* Other : ActiveUnits)
			{
				if (IsValid(Other)) Apart = FMath::Min(Apart, 1.0f - ((Other->GetActorLocation() - Around).GetSafeNormal2D() | (Spot - Around).GetSafeNormal2D()));
			}
			Score += Apart;
			if (Score > Best) { Best = Score; SpawnLoc = Spot; }
		}
	}

	// Nothing there that one could walk to by the book: open country. Then behind his back, or not at all.
	for (int32 Try = 0; Best < 0.0f && Try < 30; ++Try)
	{
		const FVector Spot = Around * FVector(1.0, 1.0, 0.0) + FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f).Vector() * FMath::FRandRange(Nearest * 1.3f, Nearest * 2.0f) + FVector(0.0, 0.0, 100.0);
		if (Eye && ((Spot - Eye->GetCameraLocation()).GetSafeNormal() | Eye->GetCameraRotation().Vector()) > 0.3f) continue;
		if (!URANDCity::InWorld(FVector2D(Spot)) || World->OverlapAnyTestByObjectType(Spot, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(60.0f))) continue;
		Best = 0.0f;
		SpawnLoc = Spot;
	}
	if (Best < 0.0f) return nullptr;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ARANDCharacter_NPC* Unit = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), SpawnLoc, FRotator::ZeroRotator, Params);
	if (!Unit) return nullptr;

	Unit->SetIdentity(TEXT("SAPS Constable"), ENPCType::Police, FMath::RandBool());
	Unit->LanguageGroup = ELanguageGroup::English;
	return Unit;
}

void URANDWantedResponseComponent::CheckArrest()
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	const ARANDVehicle* His = Player ? Player->GetVehicle() : nullptr;
	// In a car they have him once it stands still: then it is only a matter of opening the door.
	if (!Player || (His && His->GetVelocity().Size() > 280.0) || Player->GetHealthComponent()->IsDead() || URANDHomeComponent::IsSafe(this)
		|| Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) != EHeatLevel::Wanted)
	{
		HeldSeconds = 0.0f;
		return;
	}
	const FVector Him = BodyAt(*Player);
	const double Reach = His ? 330.0 : 180.0;
	ARANDCharacter_NPC* Officer = nullptr;
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It && !Officer; ++It)
	{
		if (It->NPCType == ENPCType::Police && !It->IsLeaving() && !It->Ride.IsValid() && !It->GetHealthComponent()->IsDead() && FVector::Dist(It->GetActorLocation(), Him) < Reach) Officer = *It;
	}
	if (!Officer)
	{
		HeldSeconds = FMath::Max(0.0f, HeldSeconds - 0.25f);
		return;
	}
	if (HeldSeconds == 0.0f)
	{
		ARANDHUD::Say(this, Officer, His ? TEXT("Out of the car! Out, out!") : TEXT("Hands! Let me see your hands!"));
		ARANDHUD::Notify(this, His ? TEXT("They have the door. Drive.") : TEXT("You are being arrested. Get away from them."), RANDUI::Bad);
	}
	HeldSeconds += 0.25f;
	if (HeldSeconds >= 3.0f)
	{
		HeldSeconds = 0.0f;
		Player->Arrest();
	}
}

void URANDWantedResponseComponent::HandleHourPassed(int32, int32)
{
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	if (!Player || !Phone) return;
	const EHeatLevel Hawks = Player->GetWantedComponent()->GetHeatLevel(EAgency::Hawks);
	if (Hawks < EHeatLevel::Manhunt) bHawksWarned = false;
	else if (!bHawksWarned)
	{
		bHawksWarned = true;
		Phone->ReceiveMessage(TEXT("Advocate Naidoo"), FText::FromString(TEXT("The Hawks are one signature away from you. If that bar fills up before we next close a matter, it's over. Go dark (F6) or let time pass quietly.")));
	}
	if (Hawks >= EHeatLevel::Manhunt && FMath::FRand() < 0.35f)
	{
		URANDBusinessManager* Biz = Player->GetBusinessManager();
		const bool bOpen = Biz->GetBusinesses().ContainsByPredicate([](const FRANDBusiness& B) { return B.bIsActive && B.BusinessType == ERANDBusinessType::Black; });
		if (bOpen && Biz->CloseFor(ERANDBusinessType::Black, 12) > 0)
		{
			ARANDHUD::Banner(this, TEXT("Raid"), TEXT("The Hawks sealed your store for 12 hours"), RANDUI::Bad);
		}
	}

	if (Player->GetWantedComponent()->GetHeatLevel(EAgency::Rivals) >= EHeatLevel::Wanted && !Player->GetVehicle() && !URANDHomeComponent::IsSafe(this) && FMath::FRand() < 0.4f)
	{
		SendEnforcers(Player->GetWantedComponent()->GetHeatLevel(EAgency::Rivals));
	}
}

TArray<TWeakObjectPtr<ARANDCharacter_NPC>> URANDWantedResponseComponent::SendCrew(EHeatLevel Level, const FVector& Around, float Seconds)
{
	TArray<TWeakObjectPtr<ARANDCharacter_NPC>> Out;
	static const ERANDGun Two[] = { ERANDGun::Pistol, ERANDGun::Pistol };
	static const ERANDGun Three[] = { ERANDGun::SMG, ERANDGun::Pistol, ERANDGun::Pistol };
	static const ERANDGun Four[] = { ERANDGun::Rifle, ERANDGun::SMG, ERANDGun::Shotgun, ERANDGun::Pistol };
	const TConstArrayView<ERANDGun> Guns = Level >= EHeatLevel::Burned ? TConstArrayView<ERANDGun>(Four) : Level == EHeatLevel::Manhunt ? TConstArrayView<ERANDGun>(Three) : TConstArrayView<ERANDGun>(Two);
	for (const ERANDGun Gun : Guns)
	{
		if (ARANDCharacter_NPC* Man = SpawnUnit(Around, 2000.0f))
		{
			Man->SetIdentity(TEXT("Rank enforcer"), ENPCType::Criminal, false);
			Man->bHunter = true;
			Man->HuntUntil = GetWorld()->GetTimeSeconds() + Seconds;
			Man->Carries = Gun;
			Out.Add(Man);
		}
	}
	return Out;
}

void URANDWantedResponseComponent::SendEnforcers(EHeatLevel Level)
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player) return;
	const int32 Came = SendCrew(Level, Player->GetActorLocation(), 75.0f).Num();
	const TCHAR* const Count = Came <= 2 ? TEXT("Two") : Came == 3 ? TEXT("Three") : TEXT("Four");
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this))
	{
		Phone->ReceiveMessage(TEXT("Bra Mike"), FText::FromString(FString::Printf(TEXT("%s boys from the other rank just asked where you are. They have guns under those jackets. I said I don't know you."), Count)));
	}
	ARANDHUD::Notify(this, FString::Printf(TEXT("%s armed men from the other rank are looking for you."), Count), RANDUI::Bad);
}

void URANDWantedResponseComponent::Reset()
{
	DespawnAll();
	HeldSeconds = 0.0f;
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
	{
		if (It->bHunter) It->Destroy();
		else It->CalmDown();
	}
}

void URANDWantedResponseComponent::DespawnAll()
{
	for (ARANDCharacter_NPC* Unit : ActiveUnits)
	{
		if (IsValid(Unit)) Unit->Destroy();
	}
	ActiveUnits.Reset();
	for (const TWeakObjectPtr<URANDPursuitDriver>& Car : Cars) if (Car.IsValid()) Car->Retire();
	Cars.Reset();
	bCalledOut = bHadHim = false;
}
