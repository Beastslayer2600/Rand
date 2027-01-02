// Copyright Fortitudo Studio. All Rights Reserved.

// "tune": every car, and a few built in the workshop, against the clock on the runway of the airfield:
// to 100, to a stop, and round in a circle. No two may drive alike, and money spent has to show.

#include "RANDPlaytest.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDGarage.h"
#include "RANDShopWidget.h"
#include "RANDTune.h"
#include "RANDVehicle.h"
#include "RANDVehicleWheels.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/App.h"

void URANDPlaytest::TuneLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	LabTime += FApp::GetDeltaTime();
	struct FBuild { FString Name; int32 Model; FRANDCarWork Work; };
	struct FTimes { FString Name; float Hundred = 99.0f, Top = 0.0f, Metres = 0.0f, Turn = 0.0f, Slide = 0.0f; };
	static TArray<FBuild> Builds;
	static TArray<FTimes> Times;
	static int32 Phase;
	static FVector From;
	static float Yaw, Spun;
	if (Lab == 0)
	{
		Builds.Reset();
		Times.Reset();
		for (int32 m = 0; m < RANDCars::Num; ++m) Builds.Add({ RANDCars::Info(m).Title, m, FRANDCarWork() });
		const auto Build = [&](const TCHAR* Name, int32 Model, TFunctionRef<void(FRANDCarWork&)> Do) { FBuild& One = Builds.AddDefaulted_GetRef(); One.Name = Name; One.Model = Model; Do(One.Work); };
		Build(TEXT("Hatch, 2.0 turbo"), RANDCars::Hatch, [](FRANDCarWork& W) { W.Swap = 2; });
		Build(TEXT("Classic, blown V8, all four"), RANDCars::Classic, [](FRANDCarWork& W) { W.Swap = 8; W.Drive = 3; W.Gearbox = 3; W.Brakes = 3; W.TuneSprings = 1; });
		Build(TEXT("Coupe, big turbo"), RANDCars::Coupe, [](FRANDCarWork& W) { W.bForged = true; W.Turbo = 2; });
		Build(TEXT("Coupe, loose tail"), RANDCars::Coupe, [](FRANDCarWork& W) { W.TuneBalance = -2; });
		Build(TEXT("Coupe, calm tail"), RANDCars::Coupe, [](FRANDCarWork& W) { W.TuneBalance = 2; });
		Andre->GetHealthComponent()->bInvulnerable = true;
		Lab = 1;
		bLabFresh = true;
	}
	const int32 At = Lab - 1;
	if (At < Builds.Num())
	{
		const FBuild& Build = Builds[At];
		if (bLabFresh)
		{
			bLabFresh = false;
			LabTime = 0.0f;
			Phase = 0;
			if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle();
			if (Car.IsValid()) Car->Destroy();
			const FVector Start(140000.0, -364000.0, 70.0);
			Andre->TeleportTo(Start + FVector(0.0, 300.0, 80.0), FRotator::ZeroRotator, false, true);
			Car = ARANDVehicle::Create(World, Build.Model, FLinearColor::White, FTransform(Start));
			Car->bOwned = true;
			Car->Work = Build.Work;
			Car->Rebuild();
			Times.AddDefaulted_GetRef().Name = Build.Name;
			return;
		}
		if (!Car.IsValid()) { Check(false, Build.Name + TEXT(" is still there")); Lab = 999; return; }
		FTimes& Now = Times.Last();
		const float Kmh = Car->GetSpeedKmh();
		if (Phase == 0)
		{
			if (LabTime < 2.0f) return;
			if (!Andre->GetVehicle()) { Car->OnInteract_Implementation(Andre); return; }
			Phase = 1;
			LabTime = 0.0f;
			From = Car->GetActorLocation();
		}
		if (Phase == 1)
		{
			Key(EKeys::W, true);
			if (Kmh >= 100.0f && Now.Hundred > 98.0f) Now.Hundred = LabTime;
			Now.Top = FMath::Max(Now.Top, Kmh);
			if (LabTime < 13.0f && FVector::Dist2D(Car->GetActorLocation(), From) < 42000.0) return;
			Key(EKeys::W, false);
			Phase = 2;
			// All of them from the same hundred.
			Car->GetMesh()->SetPhysicsLinearVelocity(Car->GetActorForwardVector() * 100.0 / 0.036);
			From = Car->GetActorLocation();
			LabTime = 0.0f;
			return;
		}
		if (Phase == 2)
		{
			Key(EKeys::S, Kmh > 4.0f);
			if (Kmh > 4.0f && LabTime < 12.0f) return;
			Key(EKeys::S, false);
			Now.Metres = FVector::Dist2D(Car->GetActorLocation(), From) / 100.0f;
			Phase = 3;
			LabTime = 0.0f;
			Spun = 0.0f;
			// Round in a circle on the grass beside the runway is no measure: turn on the tar, at the speed a robot is taken.
			Car->PlaceAt(FVector(160000.0, -364000.0, 60.0), 0.0f);
			return;
		}
		if (LabTime < 1.2f) { Yaw = Car->GetActorRotation().Yaw; return; }
		// Foot down and full lock, for three seconds: who runs wide, and whose tail comes round.
		Key(EKeys::W, true);
		Key(EKeys::D, LabTime > 2.4f);
		const float Facing = Car->GetActorRotation().Yaw;
		Spun += FMath::Abs(FRotator::NormalizeAxis(Facing - Yaw));
		Yaw = Facing;
		if (Kmh > 12.0f) Now.Slide = FMath::Max(Now.Slide, static_cast<float>(FMath::Abs(FRotator::NormalizeAxis(Car->GetVelocity().Rotation().Yaw - Facing))));
		if (LabTime < 5.0f) return;
		Key(EKeys::W, false);
		Key(EKeys::D, false);
		Now.Turn = Spun;
		Say(FString::Printf(TEXT("%-28s 0-100 %5.1f s  %4.0f km/h in 13 s  100-0 in %3.0f m  turned %4.0f, tail out %3.0f  %s"), *Now.Name, Now.Hundred, Now.Top, Now.Metres, Now.Turn, Now.Slide, *RANDTune::Sheet(*Car)));
		Check(Now.Top > 95.0f && Now.Metres > 15.0f && Now.Metres < 90.0f && Now.Turn > 60.0f && Car->GetActorUpVector().Z > 0.8f, Now.Name + TEXT(" goes, stops, turns and stays on its wheels"));
		++Lab;
		bLabFresh = true;
		return;
	}
	if (At == Builds.Num())
	{
		FString Alike;
		for (int32 i = 0; i < RANDCars::Num; ++i) for (int32 j = i + 1; j < RANDCars::Num; ++j)
		{
			if ((i == RANDCars::Coupe || j == RANDCars::Coupe) && (i == RANDCars::Police || j == RANDCars::Police)) continue; // one is the other with a light on it
			const FTimes& A = Times[i], & B = Times[j];
			const int32 Differ = (RANDTune::Of(i, FRANDCarWork(), 0).Drive != RANDTune::Of(j, FRANDCarWork(), 0).Drive) + (FMath::Abs(A.Hundred - B.Hundred) > 0.7f) + (FMath::Abs(A.Top - B.Top) > 4.0f) + (FMath::Abs(A.Metres - B.Metres) > 2.0f) + (FMath::Abs(A.Turn - B.Turn) > 8.0f) + (FMath::Abs(A.Slide - B.Slide) > 4.0f);
			if (Differ < 2) Alike += A.Name + TEXT(" = ") + B.Name + TEXT("; ");
		}
		Check(Alike.IsEmpty(), FString::Printf(TEXT("no two cars drive alike %s"), *Alike));
		const auto T = [&](const TCHAR* Name) -> const FTimes& { return *Times.FindByPredicate([Name](const FTimes& One) { return One.Name == Name; }); };
		Check(T(TEXT("Hatch, 2.0 turbo")).Top > T(TEXT("Hatchback")).Top + 8.0f, TEXT("a turbo engine makes the hatchback quicker"));
		Check(T(TEXT("Classic, blown V8, all four")).Hundred < T(TEXT("Old classic")).Hundred * 0.7f, TEXT("a blown V8 makes the old classic a good deal quicker"));
		Check(T(TEXT("Coupe, big turbo")).Top > T(TEXT("Coupe")).Top + 6.0f, TEXT("the big turbo shows at the top"));
		Check(T(TEXT("Coupe, loose tail")).Slide > T(TEXT("Coupe, calm tail")).Slide + 3.0f, FString::Printf(TEXT("the balance can be felt: tail out %.0f loose, %.0f calm"), T(TEXT("Coupe, loose tail")).Slide, T(TEXT("Coupe, calm tail")).Slide));
		++Lab;
		bLabFresh = true;
		return;
	}
	if (At == Builds.Num() + 1)
	{
		// The workshop: what it refuses, what it takes along, and the save.
		if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle();
		if (Car.IsValid()) Car->Destroy();
		Car = ARANDVehicle::Create(World, RANDCars::Hatch, FLinearColor::White, FTransform(FVector(150000.0, -364000.0, 70.0)));
		const auto Row = [&](int32 Page, const TCHAR* Name) { TArray<FRANDOffer> Out; RANDGarage::Fill(*Car, MakeShared<int32>(Page), Out); const FRANDOffer* One = Out.FindByPredicate([Name](const FRANDOffer& O) { return O.Name.Contains(Name); }); return One ? *One : FRANDOffer(); };
		// Which wheels are driven is each car's own affair, whatever was made after it.
		const auto Drives = [](const ARANDVehicle* One) { const URANDWheels* Move = One ? Cast<URANDWheels>(One->GetVehicleMovement()) : nullptr; return !Move ? TEXT("nothing") : Move->IsDriven(0) && Move->IsDriven(2) ? TEXT("all") : Move->IsDriven(0) ? TEXT("front") : Move->IsDriven(2) ? TEXT("rear") : TEXT("none"); };
		ARANDVehicle* A = ARANDVehicle::Create(World, RANDCars::Coupe, FLinearColor::White, FTransform(FVector(170000.0, -364000.0, 70.0)));
		ARANDVehicle* B = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor::White, FTransform(FVector(176000.0, -364000.0, 70.0)));
		ARANDVehicle* C = ARANDVehicle::Create(World, RANDCars::SUV, FLinearColor::White, FTransform(FVector(182000.0, -364000.0, 70.0)));
		Check(FString(Drives(A)) == TEXT("rear") && FString(Drives(B)) == TEXT("front") && FString(Drives(C)) == TEXT("all") && FString(Drives(Car.Get())) == TEXT("front"), FString::Printf(TEXT("side by side a coupe drives its %s wheels, a sedan its %s, an SUV %s of them"), Drives(A), Drives(B), Drives(C)));
		for (ARANDVehicle* One : { A, B, C }) if (One) One->Destroy();
		int32 Placed = 0, Old = 0;
		for (TActorIterator<ARANDVehicle> It(World); It; ++It) { ++Placed; Old += !Cast<URANDWheels>(It->GetVehicleMovement()); }
		Check(Old == 0, FString::Printf(TEXT("%d cars in the world, %d of them with the old running gear"), Placed, Old));
		FString Said;
		Check(!Row(RANDGarage::Bonnet, TEXT("supercharged")).Blocked.IsEmpty(), TEXT("a big V8 does not go under a hatchback's bonnet"));
		Check(!Row(RANDGarage::Bonnet, TEXT("Big single")).Blocked.IsEmpty(), TEXT("a big turbo wants forged pistons first"));
		Row(RANDGarage::Bonnet, TEXT("Forged")).Take(Said);
		const FRANDOffer Big = Row(RANDGarage::Bonnet, TEXT("Big single"));
		Check(Big.Blocked.IsEmpty() && Big.Take(Said) && Car->Work.Turbo == 2, FString::Printf(TEXT("then it goes in. %s"), *Said));
		Car->EngineStage = 2;
		Row(RANDGarage::Bonnet, TEXT("2.0 turbo four")).Take(Said);
		Check(Car->Work.Swap == 2 && Car->Work.Turbo == 0 && !Car->Work.bForged && Car->EngineStage == 0, FString::Printf(TEXT("an engine swap takes the old one's parts with it. %s"), *Said));
		Row(RANDGarage::Driveline, TEXT("all four")).Take(Said);
		Row(RANDGarage::Setup, TEXT("shorter")).Take(Said);
		FRANDSavedCar Saved = Car->Describe();
		Saved.At = FTransform(FVector(155000.0, -364000.0, 60.0));
		ARANDVehicle* Again = ARANDVehicle::Restore(World, Saved);
		Check(Again && RANDTune::Sheet(*Again) == RANDTune::Sheet(*Car) && Again->Work.TuneGearing == 1 && Again->Work.Drive == 3, FString::Printf(TEXT("and it comes back out of the save: %s"), *(Again ? RANDTune::Sheet(*Again) : FString())));
		if (Again) Again->Destroy();
		if (Car.IsValid()) Car->Destroy();
		++Lab;
		return;
	}
	LetGo();
	Andre->GetHealthComponent()->bInvulnerable = false;
	Step = 11;
	StepTime = 0.0f;
}
