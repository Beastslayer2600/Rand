// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDDriver.h"
#include "RANDCrashSim.h"
#include "RANDNavigator.h"
#include "RANDRoads.h"
#include "RANDVehicle.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float DriverWheelbase = 264.0f;
	/** What the tyres hold sideways and what the brakes do, cm/s2, with something in hand. */
	constexpr float DriverGrip = 820.0f, DriverBraking = 700.0f;
}

URANDDriver::URANDDriver()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // it may remove cars and people: never while the physics is using them
}

bool URANDDriver::PlanTo(const FVector2D& Goal, float DeltaTime)
{
	PathIn -= DeltaTime;
	if (PathIn > 0.0f && FVector2D::Distance(Goal, PathGoal) < 900.0) return false;
	PathIn = 0.7f;
	PathGoal = Goal;
	Path = URANDNavigatorComponent::Plan(FVector2D(Car->GetActorLocation()), Goal, FVector2D(Car->GetActorForwardVector()));
	return true;
}

void URANDDriver::FollowPath(FVector2D& OutAt, float& OutSpeed) const
{
	const FVector2D Me(Car->GetActorLocation());
	const float Speed = static_cast<float>(Car->GetVelocity().Size2D());
	const float Ahead = FMath::Clamp(420.0f + Speed * 0.50f, 520.0f, 1700.0f);
	if (Path.Num() < 2)
	{
		OutAt = PathGoal;
		OutSpeed = FMath::Min(OutSpeed, 900.0f);
		return;
	}

	// Where on the way it is, then a bit further on; and every corner in between says how fast.
	int32 Leg = 0;
	double Nearest = 1.0e12, On = 0.0;
	for (int32 i = 0; i + 1 < Path.Num(); ++i)
	{
		const FVector2D P = FMath::ClosestPointOnSegment2D(Me, Path[i], Path[i + 1]);
		if (const double D = FVector2D::Distance(P, Me); D < Nearest) { Nearest = D; Leg = i; On = FVector2D::Distance(Path[i], P); }
	}
	double Left = Ahead, Gone = -On;
	OutAt = Path.Last();
	bool bFound = false;
	for (int32 i = Leg; i + 1 < Path.Num(); ++i)
	{
		const FVector2D Way = (Path[i + 1] - Path[i]).GetSafeNormal();
		const double Long = FVector2D::Distance(Path[i], Path[i + 1]), From = i == Leg ? On : 0.0;
		if (!bFound && Long - From >= Left)
		{
			// The first and last bit are off the street: no lane there.
			float Side = i == 0 || i + 2 >= Path.Num() ? 0.0f : Lane;
			const FRANDRoads& Net = FRANDRoads::Get();
			const int32 Road = Net.Nearest(Path[i] + Way * (From + Left), nullptr, nullptr, 500.0);
			if (Road != INDEX_NONE && Net.Roads[Road].Kind == ERANDRoad::Highway) Side = FMath::Max(Side, 655.0f);
			OutAt = Path[i] + Way * (From + Left) + FVector2D(Way.Y, -Way.X) * Side;
			bFound = true;
		}
		Left -= Long - From;
		Gone += Long;
		if (i + 2 >= Path.Num()) break;
		const float Turn = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<float>(Way | (Path[i + 2] - Path[i + 1]).GetSafeNormal()), -1.0f, 1.0f)));
		const float Corner = FMath::Lerp(3600.0f, 860.0f, FMath::Clamp(Turn / 80.0f, 0.0f, 1.0f)) * Nerve;
		OutSpeed = FMath::Min(OutSpeed, FMath::Sqrt(Corner * Corner + 2.0f * DriverBraking * Nerve * FMath::Max(0.0f, static_cast<float>(Gone) - 750.0f)));
		if (Gone > 9000.0) break;
	}
}

float URANDDriver::FindWayRound(const FVector2D& Way, float Reach, const AActor* Quarry) const
{
	const FVector From = Car->GetActorLocation() + FVector(0.0, 0.0, 72.0);
	const FVector2D Right(-Way.Y, Way.X);
	FCollisionObjectQueryParams Things(ECC_Vehicle);
	for (const ECollisionChannel Kind : { ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_PhysicsBody }) Things.AddObjectTypesToQuery(Kind);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DriverWay), false, Car);
	if (Quarry) Params.AddIgnoredActor(Quarry);
	float Best = 0.0f, Furthest = -1.0f;
	for (const float Off : { 0.0f, 250.0f, -250.0f, 430.0f, -430.0f })
	{
		const FVector To = From + FVector(Way * Reach + Right * Off, 0.0);
		TArray<FHitResult> Hits;
		GetWorld()->SweepMultiByObjectType(Hits, From, To, FRotator(0.0, (To - From).Rotation().Yaw, 0.0).Quaternion(), Things, FCollisionShape::MakeBox(FVector(25.0f, 104.0f, 38.0f)), Params);
		float Free = Reach;
		for (const FHitResult& Hit : Hits)
		{
			// Triggers and prompts are not in the way.
			if (Hit.GetComponent() && Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Vehicle) == ECR_Block) Free = FMath::Min(Free, Hit.Distance);
		}
		if (Free > Furthest + 60.0f) { Furthest = Free; Best = Off; }
		if (Free >= Reach) break;
	}
	return Best;
}

FString URANDDriver::Tell() const
{
	return FString::Printf(TEXT("%s yaw %.0f, %.0f km/h, goal %s, %d points, next %s, aside %.0f, stick %.1f, backing %.1f, stuck %d times"), *FVector2D(Car->GetActorLocation()).ToString(), Car->GetActorRotation().Yaw,
		Car->GetVelocity().Size2D() * 0.036, *PathGoal.ToString(), Path.Num(), Path.Num() > 1 ? *Path[1].ToString() : TEXT("-"), Aside, LastStick, Backing, TimesStuck);
}

void URANDDriver::Steer(const FVector2D& At, float Speed, float DeltaTime, const AActor* Quarry)
{
	const FVector2D Me(Car->GetActorLocation());
	const float Mine = static_cast<float>(Car->GetVelocity() | Car->GetActorForwardVector());

	// Nose against something: back out with the wheels turned the other way.
	if (Backing > 0.0f)
	{
		Backing -= DeltaTime;
		Car->DriveBy(0.0f, 1.0f, -LastStick, false);
		return;
	}
	StuckFor = Speed > 300.0f && FMath::Abs(Mine) < 90.0f ? StuckFor + DeltaTime : 0.0f;
	FreeFor = Mine > 500.0f ? FreeFor + DeltaTime : 0.0f;
	if (FreeFor > 4.0f) TimesStuck = 0;
	if (StuckFor > 1.3f)
	{
		StuckFor = 0.0f;
		Backing = FMath::FRandRange(1.0f, 1.7f);
		if (FMath::Abs(LastStick) < 0.3f) LastStick = FMath::RandBool() ? 1.0f : -1.0f;
		if (++TimesStuck >= 5)
		{
			TimesStuck = 0;
			GiveUp();
			if (!Car) return;
		}
	}

	const FVector2D Way = (At - Me).GetSafeNormal();
	LookIn -= DeltaTime;
	if (LookIn <= 0.0f)
	{
		LookIn = 0.13f;
		Aside = FindWayRound(Way, FMath::Clamp(static_cast<float>(FVector2D::Distance(At, Me)), 500.0f, 520.0f + FMath::Max(0.0f, Mine) * 0.7f), Quarry);
	}
	const FVector2D To = At + FVector2D(-Way.Y, Way.X) * Aside;
	const FVector Local = Car->GetActorTransform().InverseTransformPosition(FVector(To, Car->GetActorLocation().Z));
	const float Angle = static_cast<float>(FMath::Atan2(Local.Y, Local.X)), Far = FMath::Max(260.0f, static_cast<float>(FVector2D(Local).Size()));

	// Pure pursuit: the arc from here through that point, and the wheel angle that drives it.
	const float Bend = 2.0f * FMath::Sin(Angle) / Far;
	float Stick = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(DriverWheelbase * Bend)) / FMath::Max(3.0f, Car->GetSteerLimit()), -1.0f, 1.0f);
	const bool bBehind = FMath::Abs(Angle) > 1.75f;
	if (bBehind) Stick = Angle >= 0.0f ? 1.0f : -1.0f;
	Speed = FMath::Min(Speed, FMath::Sqrt(DriverGrip * Nerve / FMath::Max(1.0e-5f, FMath::Abs(Bend))));
	if (bBehind) Speed = FMath::Min(Speed, 750.0f);
	if (Aside != 0.0f) Speed = FMath::Min(Speed, 2100.0f * Nerve);
	LastStick = Stick;

	const float Short = Speed - Mine;
	const float Gas = Short > 0.0f ? FMath::Clamp(Short / 260.0f, 0.12f, 1.0f) : 0.0f;
	const float Brake = Short < -140.0f && Mine > 60.0f ? FMath::Clamp(-Short / 700.0f, 0.15f, 1.0f) : 0.0f;
	// Round in its own length, for the ones that overshoot.
	const bool bSpin = Nerve > 0.9f && FMath::Abs(Angle) > 1.5f && Mine > 650.0f && Mine < 1700.0f;
	Car->DriveBy(bSpin ? 0.0f : Gas, bSpin ? 0.0f : Brake, Stick, bSpin);
}

// --- Somebody with somewhere to go ------------------------------------------

URANDTrip* URANDTrip::Send(UWorld* World, int32 Model, const FLinearColor& Paint, const FTransform& From, const TArray<FStop>& InStops, float Kmh, bool bHurry)
{
	ARANDVehicle* Body = ARANDVehicle::Create(World, Model, Paint, From);
	if (!Body)
	{
		UE_LOG(LogTemp, Warning, TEXT("URANDTrip: no car could be put at %s."), *From.GetLocation().ToCompactString());
		return nullptr;
	}
	Body->SetDriven(true);
	URANDTrip* Trip = NewObject<URANDTrip>(Body, TEXT("Trip"));
	Trip->Car = Body;
	Trip->Stops = InStops;
	Trip->SetPace(Kmh, bHurry);
	Trip->RegisterComponent();
	return Trip;
}

void URANDTrip::SetPace(float Kmh, bool bHurry)
{
	Pace = Kmh / 0.036f;
	Lane = bHurry ? 0.0f : 330.0f;
	Nerve = bHurry ? 0.95f : 0.62f;
}

float URANDTrip::GetLeft() const
{
	double Out = 0.0;
	if (Path.Num() > 1 && Car)
	{
		Out += FVector2D::Distance(FVector2D(Car->GetActorLocation()), Path[1]);
		for (int32 i = 2; i < Path.Num(); ++i) Out += FVector2D::Distance(Path[i - 1], Path[i]);
	}
	for (int32 i = Stop + 1; i < Stops.Num(); ++i) Out += FMath::Abs(Stops[i].At.X - Stops[i - 1].At.X) + FMath::Abs(Stops[i].At.Y - Stops[i - 1].At.Y);
	return static_cast<float>(Out / 100.0);
}

void URANDTrip::Abandon()
{
	bBeaten = true;
	if (!Car || Car->GetDriver()) return;
	Car->DriveBy(0.0f, 0.0f, 0.0f, false);
	Car->SetDriven(false);
}

void URANDTrip::GetPast()
{
	HeldFor = 0.0f;
	FVector2D At = Stops[Stop].At;
	double Left = 1600.0;
	FVector2D From(Car->GetActorLocation()), Way(Car->GetActorForwardVector());
	for (int32 i = 1; i < Path.Num(); ++i)
	{
		const double Long = FVector2D::Distance(From, Path[i]);
		if (Long > 1.0) Way = (Path[i] - From) / Long;
		if (Long >= Left) { At = From + Way * Left + FVector2D(Way.Y, -Way.X) * Lane; break; }
		Left -= Long;
		From = Path[i];
	}
	UE_LOG(LogTemp, Display, TEXT("RAND: a trip stuck at %s goes on from %s"), *Car->GetActorLocation().ToCompactString(), *At.ToString());
	Car->PlaceAt(FVector(At, Car->GetActorLocation().Z + 15.0), static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X))));
	Replan();
}

void URANDTrip::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Car || bBeaten) return;
	const float Speed = static_cast<float>(Car->GetVelocity().Size2D());
	OverFor = Car->GetActorUpVector().Z < 0.35 ? OverFor + DeltaTime : 0.0f;
	HeldFor = !IsThere() && WaitFor <= 0.0f && Pace > 100.0f && Speed < 60.0f ? HeldFor + DeltaTime : FMath::Max(0.0f, HeldFor - DeltaTime * 2.0f);
	// Only somebody right up against it has stopped it. A taxi loading in front of it has not: then it finds a way past,
	// sooner when nobody is near enough to see how.
	const APawn* Him = UGameplayStatics::GetPlayerPawn(this, 0);
	const double Off = Him ? FVector::Dist2D(Him->GetActorLocation(), Car->GetActorLocation()) : 1.0e7;
	if (OverFor > 1.6f || Car->GetEngineHealth() < 0.05f || (HeldFor > 9.0f && Off < 750.0))
	{
		Abandon();
		return;
	}
	if (HeldFor > (Off > 3500.0 ? 5.0f : 10.0f)) GetPast();
	if (IsThere() || WaitFor > 0.0f)
	{
		Car->DriveBy(0.0f, Speed > 40.0f ? 0.6f : 0.0f, 0.0f, true);
		if (WaitFor <= 0.0f) return;
		WaitFor -= DeltaTime;
		if (WaitFor <= 0.0f) ++Stop;
		return;
	}
	const FVector2D Goal = Stops[Stop].At, Me(Car->GetActorLocation());
	const double Away = FVector2D::Distance(Goal, Me);
	if (Away < 420.0 && Speed < 260.0f)
	{
		if (Stops[Stop].Wait > 0.0f) WaitFor = Stops[Stop].Wait;
		else ++Stop;
		return;
	}
	PlanTo(Goal, DeltaTime);
	FVector2D At = Goal;
	float Want = Pace;
	FollowPath(At, Want);
	const bool bStops = Stops[Stop].Wait > 0.0f || Stop == Stops.Num() - 1;
	if (bStops) Want = FMath::Min(Want, FMath::Sqrt(2.0f * 420.0f * FMath::Max(0.0f, static_cast<float>(Away) - 260.0f)) + 90.0f);
	else if (Away < 900.0) { ++Stop; return; }
	Steer(At, Want, DeltaTime);
}
