// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDPursuitDriver.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDGameMode.h"
#include "RANDHome.h"
#include "RANDHUD.h"
#include "RANDNavigator.h"
#include "RANDRoads.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "RANDWantedResponseComponent.h"
#include "WantedComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
	constexpr float CloseBy = 4500.0f, GetOutWithin = 1900.0f, ThinkEvery = 0.2f;

	/** Out of a hundred, by how much they want him: follow, get in front, ram. */
	struct FOdds { int32 Follow, Block; float Fastest; };
	FOdds OddsFor(EHeatLevel Level)
	{
		return Level >= EHeatLevel::Burned ? FOdds{ 20, 30, 3700.0f } : Level == EHeatLevel::Manhunt ? FOdds{ 35, 40, 3300.0f } : FOdds{ 60, 40, 2900.0f };
	}

	/** Where he will be by the time somebody this far off could be there, if he carries on. */
	FVector2D LeadOn(const FVector2D& At, const FVector2D& V, double Away) { return At + V * FMath::Clamp(Away / 3000.0, 0.0, 3.5); }

	const AActor* BodyOf(const ARANDCharacter& Him) { return Him.GetVehicle() ? static_cast<const AActor*>(Him.GetVehicle()) : &Him; }
}

URANDPursuitDriver* URANDPursuitDriver::Send(UWorld* World, const FTransform& At, float Speed)
{
	ARANDVehicle* Car = ARANDVehicle::Create(World, RANDCars::Police, RANDCars::PickPaint(RANDCars::Police), At);
	if (!Car)
	{
		UE_LOG(LogTemp, Warning, TEXT("URANDPursuitDriver: no police car could be put at %s."), *At.GetLocation().ToCompactString());
		return nullptr;
	}
	Car->TheftHeat = 40.0f;
	Car->SetDriven(true);
	Car->SetSiren(true);
	Car->GetMesh()->SetPhysicsLinearVelocity(Car->GetActorForwardVector() * Speed);
	URANDPursuitDriver* Driver = NewObject<URANDPursuitDriver>(Car, TEXT("Driver"));
	Driver->Car = Car;
	Driver->RegisterComponent();
	return Driver;
}

URANDPursuitDriver* URANDPursuitDriver::Stand(UWorld* World, const FTransform& At)
{
	URANDPursuitDriver* Driver = Send(World, At, 0.0f);
	if (!Driver) return nullptr;
	Driver->StandFor = 45.0f;
	Driver->GetOut(1);
	return Driver;
}

namespace
{
	/** His now. When he leaves it somewhere it is cleared away like any other car he took. */
	void HandOver(ARANDVehicle* Car)
	{
		for (TActorIterator<ARANDTraffic> It(Car->GetWorld()); It; ++It) It->Adopt(Car);
	}
}

bool URANDPursuitDriver::IsInAction() const
{
	if (!Car) return false;
	if (Crew > 0 || BoardFor > 0.0f) return true;
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const double Reach = Him && Him->GetVehicle() ? 2500.0 : 6500.0; // nobody runs down a car
	return Him && OnFoot.ContainsByPredicate([Him, Reach](const TWeakObjectPtr<ARANDCharacter_NPC>& One)
	{
		return One.IsValid() && !One->GetHealthComponent()->IsDead() && !One->IsLeaving() && FVector::Dist2D(One->GetActorLocation(), Him->GetActorLocation()) < Reach;
	});
}

void URANDPursuitDriver::Retire()
{
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : OnFoot)
	{
		if (!One.IsValid()) continue;
		One->Ride = nullptr;
		One->WalkOff();
	}
	OnFoot.Reset();
	ARANDVehicle* Mine = Car;
	Car = nullptr;
	if (Mine && !Mine->GetDriver())
	{
		Mine->Destroy();
		return;
	}
	if (Mine) HandOver(Mine);
	DestroyComponent();
}

void URANDPursuitDriver::GiveUp()
{
	// Wedged for good. Nobody sees it go, and the desk sends another.
	if (!Car->WasRecentlyRendered(1.0f)) Retire();
}

void URANDPursuitDriver::Leave()
{
	if (Move == ERANDMove::Leave || !Car) return;
	Move = ERANDMove::Leave;
	Age = 0.0f;
	Path.Reset();
	Car->SetSiren(false);
	// Back the way they came: any crossing well away from him.
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const FVector2D From = Him ? FVector2D(Him->GetActorLocation()) : FVector2D(Car->GetActorLocation());
	double Best = -1.0;
	const FRANDRoads& Net = FRANDRoads::Get();
	TArray<int32> Roads;
	Net.Near(From, 26000.0, Roads);
	for (int32 Try = 0; Try < 14 && Roads.Num() > 0; ++Try)
	{
		const FVector2D At = Net.Junctions[Net.Roads[Roads[FMath::RandHelper(Roads.Num())]].B].At;
		const double Score = FMath::Min(FVector2D::Distance(At, From), 26000.0) - 0.3 * FVector2D::Distance(At, FVector2D(Car->GetActorLocation()));
		if (Score > Best) { Best = Score; SearchAt = At; }
	}
}

bool URANDPursuitDriver::CanSee(const AActor& Body, float Away) const
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const UWantedComponent* Heat = Him ? Him->GetWantedComponent() : nullptr;
	if (!Heat) return false;
	const float Range = Heat->SightRange() * (Him->GetVehicle() ? 1.9f : 1.3f) * (Heat->FitsDescription() ? 1.0f : 0.25f);
	if (Away > Range) return false;
	const FVector Eyes = Car->GetActorLocation() + FVector(0.0, 0.0, 125.0), There = Body.GetActorLocation() + FVector(0.0, 0.0, 70.0);
	// Close by they would see him in the mirrors.
	if (Away > 1800.0f && (Car->GetActorForwardVector() | (There - Eyes).GetSafeNormal()) < 0.1f) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PoliceCarSight), false, Car);
	Params.AddIgnoredActor(&Body);
	Params.AddIgnoredActor(Him);
	return !GetWorld()->LineTraceTestByObjectType(Eyes, There, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

void URANDPursuitDriver::PickMove(const UWantedComponent& Heat)
{
	const FOdds Odds = OddsFor(Heat.GetHeatLevel(EAgency::SAPS));
	const int32 Roll = FMath::RandHelper(100);
	Move = Roll < Odds.Follow ? ERANDMove::Follow : Roll < Odds.Follow + Odds.Block ? ERANDMove::Block : ERANDMove::Ram;
	MoveFor = FMath::FRandRange(3.0f, 5.0f);
}

void URANDPursuitDriver::Think(ARANDCharacter& Him)
{
	UWantedComponent* Heat = Him.GetWantedComponent();
	const AActor* Body = BodyOf(Him);
	const FVector Me = Car->GetActorLocation(), There = Body->GetActorLocation();
	const float Away = static_cast<float>(FVector::Dist2D(Me, There));
	const bool bChase = Heat->IsChased() && !Him.GetHealthComponent()->IsDead() && !URANDHomeComponent::IsSafe(this);
	const bool bLook = !Car->WasRecentlyRendered(1.0f);

	if (Move == ERANDMove::Leave)
	{
		// Out again already?
		if (bChase && Crew > 0)
		{
			Move = ERANDMove::Drive;
			Car->SetSiren(true);
		}
		else if (bLook && (Away > 5500.0f || Age > 90.0f))
		{
			Retire();
			return;
		}
	}
	else if (!bChase)
	{
		StandFor = 0.0f;
		if (Crew == 0 && BoardFor <= 0.0f) CallBack();
		if (BoardFor <= 0.0f) Leave();
	}
	else if (bLook && Away > 21000.0f && FVector::Dist2D(Me, Heat->GetLastKnown()) > 21000.0)
	{
		Retire(); // he is long gone; somebody nearer takes over
		return;
	}

	// They have been where he is said to be for a while, and nobody has seen him: no more help from the public.
	NearFor = bChase && IsInAction() && FVector::Dist2D(Me, Heat->GetLastKnown()) < 4500.0 ? NearFor + ThinkEvery : 0.0f;
	if (NearFor > 4.0f) Heat->SetHunted();
	bSees = bChase && Crew > 0 && CanSee(*Body, Away);
	if (bSees) Heat->Spotted(There);

	if (BoardFor > 0.0f)
	{
		Board();
		return;
	}
	if (Crew == 0)
	{
		if (StandFor > 0.0f)
		{
			// Across the street until he has gone by, or somebody says he went another way.
			StandFor -= ThinkEvery;
			bHePassed |= Away < 2200.0f;
			if (bHePassed && Away > 3200.0f) StandFor = 0.0f;
			return;
		}
		if (bChase && !bWreck && Him.GetVehicle() && Away > 3000.0f) CallBack();
		return;
	}
	// On its roof, or dead: the rest of the way is on foot.
	OverFor = Car->GetActorUpVector().Z < 0.35 ? OverFor + ThinkEvery : 0.0f;
	if (OverFor > 1.6f || Car->GetEngineHealth() < 0.03f)
	{
		bWreck = true;
		GetOut(Crew);
		return;
	}
	if (Move == ERANDMove::Leave) return;

	const bool bStanding = Body->GetVelocity().Size2D() < 280.0f;
	StillFor = bStanding && Away < GetOutWithin && Car->GetVelocity().Size2D() < 260.0f ? StillFor + ThinkEvery : 0.0f;
	if (StillFor > (Him.GetVehicle() ? 1.5f : 0.35f))
	{
		GetOut(Crew);
		return;
	}

	if (!Heat->IsSeen())
	{
		// To where he was last seen or is said to be, as fast as they can; then on the way he was going, and then somewhere about there.
		const FVector2D Known(Heat->GetLastKnown()), Going(Heat->GetLastWay());
		if (Move != ERANDMove::Search || FVector2D::Distance(Known, SearchFrom) > 1200.0)
		{
			Move = ERANDMove::Search;
			SearchFrom = Known;
			SearchAt = LeadOn(Known, Going, FVector2D::Distance(FVector2D(Me), Known));
			bHurry = true;
		}
		else if (FVector2D::Distance(FVector2D(Me), SearchAt) < 1700.0)
		{
			const FVector2D Spot = Known + (bHurry && Going.Size() > 400.0 ? Going.GetSafeNormal() * FMath::FRandRange(7000.0f, 11000.0f)
				: FVector2D(1.0, 0.0).GetRotated(FMath::FRandRange(0.0f, 360.0f)) * Heat->GetSearchRadius() * FMath::FRandRange(0.35f, 0.95f));
			bHurry = false;
			SearchAt = URANDNavigatorComponent::OnStreet(Spot);
		}
		return;
	}
	if (!Him.GetVehicle()) { Move = Away < CloseBy ? ERANDMove::Stop : ERANDMove::Drive; return; }
	MoveFor -= ThinkEvery;
	if (Away > CloseBy) Move = ERANDMove::Drive;
	else if (Move == ERANDMove::Drive || Move == ERANDMove::Search || Move == ERANDMove::Stop || MoveFor <= 0.0f) PickMove(*Heat);
}

void URANDPursuitDriver::Aim(const ARANDCharacter& Him, FVector2D& OutAt, float& OutSpeed) const
{
	const UWantedComponent* Heat = Him.GetWantedComponent();
	const AActor* Body = BodyOf(Him);
	const FVector2D Me(Car->GetActorLocation()), There(Body->GetActorLocation()), V(Body->GetVelocity());
	const float Away = static_cast<float>(FVector2D::Distance(Me, There)), His = static_cast<float>(V.Size());
	OutSpeed = OddsFor(Heat->GetHeatLevel(EAgency::SAPS)).Fastest;
	if (Move == ERANDMove::Leave) OutSpeed = 1200.0f;
	else if (Move == ERANDMove::Search && !bHurry) OutSpeed = 1500.0f;
	if (!bDirect || Move == ERANDMove::Drive || Move == ERANDMove::Search || Move == ERANDMove::Leave)
	{
		FollowPath(OutAt, OutSpeed);
		if (Move == ERANDMove::Stop) OutSpeed = FMath::Min(OutSpeed, FMath::Sqrt(2.0f * 600.0f * FMath::Max(0.0f, Away - 1000.0f)));
		return;
	}

	const FVector2D Way = His > 200.0f ? V / His : FVector2D(Body->GetActorForwardVector()).GetSafeNormal(), Right(-Way.Y, Way.X);
	const float AheadOf = static_cast<float>((Me - There) | Way);
	switch (Move)
	{
	case ERANDMove::Stop:
		OutAt = There;
		OutSpeed = FMath::Min(OutSpeed, FMath::Sqrt(2.0f * 600.0f * FMath::Max(0.0f, Away - 950.0f)));
		break;
	case ERANDMove::Block:
		if (AheadOf > 450.0f)
		{
			// In front of him already: across his bows, and slower than he is.
			OutAt = There + Way * (AheadOf + 700.0f + His * 0.4f);
			OutSpeed = FMath::Min(OutSpeed, His * (AheadOf < 1500.0f ? 0.55f : 0.8f));
		}
		else
		{
			OutAt = There + Way * (900.0f + His * 0.5f) + Right * (((Me - There) | Right) >= 0.0 ? 370.0f : -370.0f);
			OutSpeed = FMath::Min(OutSpeed + 300.0f, His + 1000.0f);
		}
		break;
	case ERANDMove::Ram:
	{
		const float When = FMath::Clamp(Away / FMath::Max(700.0f, static_cast<float>(Car->GetVelocity().Size2D())), 0.0f, 0.9f);
		OutAt = There + V * When;
		// From behind it is the corner of the boot that turns a car round.
		if (AheadOf < -250.0f && Away < 1100.0f) OutAt = There - Way * 120.0f + Right * (((Me - There) | Right) >= 0.0 ? 130.0f : -130.0f) + V * 0.15f;
		OutSpeed = FMath::Min(OutSpeed + 300.0f, FMath::Max(1100.0f, His + 900.0f));
		break;
	}
	default:
		OutAt = There - Way * FMath::Min(350.0f, Away * 0.3f) + V * 0.25f;
		OutSpeed = FMath::Clamp(His + (Away - 1150.0f) * 1.3f, 0.0f, OutSpeed);
		break;
	}
}

void URANDPursuitDriver::GetOut(int32 HowMany)
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	URANDWantedResponseComponent* Desk = GM ? GM->GetWantedResponse() : nullptr;
	const EHeatLevel Level = Him ? Him->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) : EHeatLevel::Wanted;
	const FVector Base = Car->GetActorLocation(), Right = FRotationMatrix(FRotator(0.0f, Car->GetActorRotation().Yaw, 0.0f)).GetUnitAxis(EAxis::Y);
	OnFoot.RemoveAll([](const TWeakObjectPtr<ARANDCharacter_NPC>& One) { return !One.IsValid(); });
	for (int32 i = 0; i < HowMany; ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		ARANDCharacter_NPC* One = GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Base + Right * (i % 2 ? -190.0 : 190.0) + FVector(0.0, 0.0, 105.0), FRotator(0.0f, Car->GetActorRotation().Yaw, 0.0f), Params);
		if (!One) continue;
		One->SetIdentity(TEXT("SAPS Constable"), ENPCType::Police, FMath::RandBool());
		One->LanguageGroup = ELanguageGroup::English;
		// Long guns only once they have given up on taking him alive.
		if (Level >= EHeatLevel::Burned) One->Carries = i % 2 ? ERANDGun::Shotgun : ERANDGun::Rifle;
		OnFoot.Add(One);
		if (Desk) Desk->Adopt(One);
	}
	Crew = 0;
	Path.Reset();
	Car->DriveBy(0.0f, 0.0f, 0.0f, false);
	Car->SetDriven(false);
}

void URANDPursuitDriver::CallBack()
{
	if (Crew > 0 || BoardFor > 0.0f || !Car || Car->GetDriver()) return;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : OnFoot)
	{
		const double Walk = One.IsValid() ? FVector::Dist2D(One->GetActorLocation(), Car->GetActorLocation()) : 1.0e9;
		if (Walk > 9000.0 || One->GetHealthComponent()->IsDead()) continue;
		One->Ride = Car;
		BoardFor = FMath::Max(BoardFor, 5.0f + static_cast<float>(Walk) / 420.0f);
	}
}

void URANDPursuitDriver::Board()
{
	BoardFor -= ThinkEvery;
	int32 Coming = 0;
	for (int32 i = OnFoot.Num() - 1; i >= 0; --i)
	{
		ARANDCharacter_NPC* One = OnFoot[i].Get();
		if (!One || One->GetHealthComponent()->IsDead())
		{
			OnFoot.RemoveAt(i);
			continue;
		}
		if (!One->Ride.IsValid()) continue;
		if (FVector::Dist2D(One->GetActorLocation(), Car->GetActorLocation()) < 430.0)
		{
			One->Destroy();
			OnFoot.RemoveAt(i);
			++Inside;
		}
		else ++Coming;
	}
	if (Coming > 0 && BoardFor > 0.0f) return;
	BoardFor = 0.0f;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : OnFoot) if (One.IsValid()) One->Ride = nullptr; // too far off: on foot, then
	if (Inside == 0 || Car->GetDriver()) return;
	Crew = Inside;
	Inside = 0;
	StillFor = 0.0f;
	Car->SetDriven(true);
}

void URANDPursuitDriver::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Car || !Him) return;
	if (Car->GetDriver())
	{
		// He has taken it. Its crew walks from here.
		for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : OnFoot) if (One.IsValid()) One->Ride = nullptr;
		Car->SetSiren(false);
		HandOver(Car);
		Car = nullptr;
		DestroyComponent();
		return;
	}
	Age += DeltaTime;
	ThinkIn -= DeltaTime;
	if (ThinkIn <= 0.0f)
	{
		ThinkIn = ThinkEvery;
		Think(*Him);
		if (!Car) return;
	}
	if (Crew == 0) return;

	const AActor* Body = BodyOf(*Him);
	const FVector2D Me(Car->GetActorLocation());
	const bool bKnown = Him->GetWantedComponent()->IsSeen() && Move != ERANDMove::Leave && Move != ERANDMove::Search;
	const FVector2D There(Body->GetActorLocation());
	const double Away = FVector2D::Distance(Me, There);
	const FVector2D Goal = !bKnown ? SearchAt : Away > CloseBy ? LeadOn(There, FVector2D(Body->GetVelocity()), Away) : There;
	if (PlanTo(Goal, DeltaTime))
	{
		// Straight at him, once there is nothing but air in between.
		bDirect = false;
		// Or across the veld after him: back to the tar and round is no way to follow anybody.
		const auto IsOffRoad = [](const FVector2D& At)
		{
			const FRANDRoads& Net = FRANDRoads::Get();
			FVector2D On = At;
			const int32 Road = Net.Nearest(At, &On);
			return Road == INDEX_NONE || FVector2D::Distance(At, On) > Net.Roads[Road].Half + 1000.0;
		};
		if (bKnown && (FVector2D::Distance(Me, Goal) < CloseBy || (FVector2D::Distance(Me, Goal) < 40000.0 && (IsOffRoad(There) || IsOffRoad(Me)))))
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(PoliceDirect), false, Car);
			Params.AddIgnoredActor(Body);
			Params.AddIgnoredActor(Him);
			const FVector From = Car->GetActorLocation() + FVector(0.0, 0.0, 85.0), To = Body->GetActorLocation() * FVector(1.0, 1.0, 0.0) + FVector(0.0, 0.0, From.Z);
			FHitResult Wall;
			bDirect = !GetWorld()->SweepSingleByObjectType(Wall, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(70.0f), Params);
			// The way there is straight as well, unless a wall is close: then by the road after all.
			if (IsOffRoad(There) && (bDirect || Wall.Distance > 2500.0f)) Path = { Me, Goal };
		}
	}
	FVector2D At = Goal;
	float Speed = 0.0f;
	Aim(*Him, At, Speed);
	Steer(At, Speed, DeltaTime, bKnown ? Body : nullptr); // on its way home it drives round him like round anybody else
}
