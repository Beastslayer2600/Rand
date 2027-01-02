// Copyright Fortitudo Studio. All Rights Reserved.

// "chase": the police in cars. How soon the first one is there, whether they keep up without
// driving into every wall, an arrest on foot and one at the wheel, how he loses them and what
// they remember of him, and the street they close once they have had enough. The four parts do not
// need each other: -RANDChase=foot, road, memory or block runs one of them alone.

#include "RANDPlaytest.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDGameMode.h"
#include "RANDPursuitDriver.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "RANDWantedResponseComponent.h"
#include "WantedComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"

namespace
{
	URANDPursuitDriver* NearestPolice(const URANDWantedResponseComponent& Desk, const FVector& To, float& OutAway)
	{
		URANDPursuitDriver* Best = nullptr;
		OutAway = 1.0e9f;
		for (URANDPursuitDriver* One : Desk.GetCars())
		{
			if (!One->GetCar() || One->IsLeaving()) continue;
			const float Away = static_cast<float>(FVector::Dist2D(One->GetCar()->GetActorLocation(), To));
			if (Away < OutAway) { OutAway = Away; Best = One; }
		}
		return Best;
	}

	/** Once round the middle of town, a street at a time. */
	const FVector2D ChaseRing[] = { FVector2D(-25200, -10800), FVector2D(18000, -10800), FVector2D(18000, 3600), FVector2D(-10800, 3600), FVector2D(-10800, -3600), FVector2D(25200, -3600), FVector2D(25200, -18000), FVector2D(-25200, -18000) };
	/** And one long straight there and back, for the closed street. */
	const FVector2D ChaseStraight[] = { FVector2D(-34400, -10800), FVector2D(34400, -10800), FVector2D(34400, -3600), FVector2D(-34400, -3600) };
}

void URANDPlaytest::ChaseLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	const ARANDGameMode* GM = World->GetAuthGameMode<ARANDGameMode>();
	URANDWantedResponseComponent* Desk = GM ? GM->GetWantedResponse() : nullptr;
	if (!Andre || !Desk) return;
	UWantedComponent* Heat = Andre->GetWantedComponent();
	const float Dt = FApp::GetDeltaTime();
	LabTime += Dt;
	const bool bStart = bLabFresh;
	bLabFresh = false;
	static FString Part;
	static int32 LastOfPart = 99;
	if (bStart && Lab == 0 && FParse::Value(FCommandLine::Get(), TEXT("-RANDChase="), Part))
	{
		Lab = Part == TEXT("road") ? 2 : Part == TEXT("memory") ? 4 : Part == TEXT("block") ? 8 : Part == TEXT("lose") ? 10 : 0;
		LastOfPart = Part == TEXT("road") ? 3 : Part == TEXT("memory") ? 7 : Part == TEXT("block") ? 9 : Part == TEXT("lose") ? 13 : 1;
	}
	const auto Go = [this]() { Lab = Lab == LastOfPart ? 99 : Lab + 1; LabTime = 0.0f; bLabFresh = true; };

	static float FirstAt, Near90, Counted, WorstStuck, Closest, BackUp, Slow, TopPolice, BalanceWas;
	static int32 Corner, Most, Crashes, ArrestsWas, Callers;
	static bool bCounting = false;
	if (!bCounting)
	{
		bCounting = true;
		Heat->OnCaller.AddLambda([]() { ++Callers; });
	}
	static bool bDied;
	bDied |= Andre->GetHealthComponent()->IsDead();
	static TWeakObjectPtr<ARANDVehicle> Getaway;

	// Fast, down the middle, and never mind the paint.
	const auto Race = [&](TConstArrayView<FVector2D> Ring, float TopKmh)
	{
		const ARANDVehicle* Mine = Andre->GetVehicle();
		if (!Mine) return;
		const FVector2D At(Mine->GetActorLocation());
		const float Kmh = Mine->GetSpeedKmh();
		if (FVector2D::Distance(At, Ring[Corner]) < 1000.0) Corner = (Corner + 1) % Ring.Num();
		const FVector2D From = Ring[(Corner + Ring.Num() - 1) % Ring.Num()], To = Ring[Corner], Then = Ring[(Corner + 1) % Ring.Num()];
		const FVector2D Way = (To - From).GetSafeNormal();
		const double Left = (To - At) | Way, Ahead = 520.0 + Kmh * 8.0;
		const FVector2D Aim = Left > Ahead ? From + Way * (((At - From) | Way) + Ahead) : To + (Then - To).GetSafeNormal() * (Ahead - Left);
		const FVector Local = Mine->GetActorTransform().InverseTransformPosition(FVector(Aim, Mine->GetActorLocation().Z));
		float Angle = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)));
		float Want = FMath::Min(TopKmh, 25.0f + static_cast<float>(FMath::Sqrt(FMath::Max(0.0, Left - 800.0))) * 0.80f);
		if (FMath::Abs(Angle) > 28.0f) Want = FMath::Min(Want, 26.0f);
		Slow = Kmh < 5.0f && BackUp <= 0.0f ? Slow + Dt : 0.0f;
		if (Slow > 1.6f) { Slow = 0.0f; BackUp = 1.5f; ++Crashes; }
		const bool bBack = BackUp > 0.0f;
		BackUp -= Dt;
		if (bBack) Angle = -Angle;
		Key(EKeys::W, !bBack && Kmh < Want);
		Key(EKeys::S, bBack || Kmh > Want + 7.0f);
		const float Turn = FMath::Clamp(Angle / 20.0f, -1.0f, 1.0f), Phase = FMath::Frac(Total * 5.0f);
		Key(EKeys::D, Turn > 0.08f && Phase < FMath::Abs(Turn));
		Key(EKeys::A, Turn < -0.08f && Phase < FMath::Abs(Turn));
	};
	const auto HandsOff = [this]() { for (const FKey& K : { EKeys::W, EKeys::S, EKeys::A, EKeys::D }) Key(K, false); };
	const auto IntoCar = [&](int32 Model, const FLinearColor& Paint, const FVector& At, float Yaw)
	{
		HandsOff();
		if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle();
		Andre->TeleportTo(At + FVector(0.0, 0.0, 120.0) + FRotationMatrix(FRotator(0.0f, Yaw, 0.0f)).GetUnitAxis(EAxis::Y) * 260.0, FRotator(0.0f, Yaw, 0.0f), false, true);
		Getaway = ARANDVehicle::Create(World, Model, Paint, FTransform(FRotator(0.0f, Yaw, 0.0f), At));
		if (!Getaway.IsValid()) return;
		Getaway->bOwned = true; // not a theft on top of it
		Getaway->OnInteract_Implementation(Andre);
	};
	const auto Calm = [&]() { Heat->ClearHeat(EAgency::SAPS); Desk->Reset(); Andre->GetHealthComponent()->Heal(1000.0f); };

	const FVector Him = Andre->GetVehicle() ? Andre->GetVehicle()->GetActorLocation() : Andre->GetActorLocation();
	float Away = 0.0f;
	URANDPursuitDriver* Police = NearestPolice(*Desk, Him, Away);

	switch (Lab)
	{
	case 0: // on foot, standing still: how soon, and what then
		if (bStart)
		{
			Calm();
			Andre->TeleportTo(FVector(0.0, -9750.0, 110.0), FRotator::ZeroRotator, false, true);
			FirstAt = 0.0f;
			bDied = false;
			ArrestsWas = Andre->GetTimesArrested();
			BalanceWas = Andre->GetEconomyComponent()->GetBalance();
			Heat->SetHeat(EAgency::SAPS, 48.0f);
			Check(Heat->IsChased() && !Heat->IsHunted(), TEXT("wanted: it has been called in, and nobody is there yet"));
			return;
		}
		// This is about the cars: whoever walks a beat round here has the day off.
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->NPCType == ENPCType::Police && !Desk->Has(*It)) It->Destroy();
		if (FirstAt <= 0.0f && Police && Away < 4500.0f)
		{
			FirstAt = LabTime;
			Check(LabTime > 6.0f && LabTime < 34.0f && Police->GetCar()->IsSirenOn(), FString::Printf(TEXT("the first car is with him after %.0f s, lights on"), LabTime));
		}
		if (Heat->GetRawHeat(EAgency::SAPS) <= 0.0f)
		{
			Check(FirstAt > 0.0f && Andre->GetTimesArrested() == ArrestsWas + 1 && !bDied && Andre->GetEconomyComponent()->GetBalance() < BalanceWas, FString::Printf(TEXT("they get out and arrest him where he stands, %.0f s after that"), LabTime - FirstAt));
			Go();
		}
		else if (LabTime > 75.0f)
		{
			Check(false, FString::Printf(TEXT("arrested on foot within 75 s (car %.0f m away, %d officers on foot, move %d)"), Away / 100.0f, Desk->CountOnFoot(), Police ? static_cast<int32>(Police->GetMove()) : -1));
			Go();
		}
		return;
	case 1: // and they go home
		if (LabTime < 40.0f && (Desk->GetCars().Num() > 0 || Desk->CountOnFoot() > 0)) return;
		Check(Desk->GetCars().Num() == 0 && Desk->CountOnFoot() == 0, FString::Printf(TEXT("afterwards they are gone: %d cars, %d on foot after %.0f s"), Desk->GetCars().Num(), Desk->CountOnFoot(), LabTime));
		Go();
		return;
	case 2: // a chase round the middle of town
		if (bStart)
		{
			Calm();
			IntoCar(RANDCars::Sedan, FLinearColor(0.62f, 0.62f, 0.60f), FVector(-23800.0, -10800.0, 60.0), 0.0f);
			Corner = 1;
			Near90 = Counted = WorstStuck = BackUp = Slow = TopPolice = 0.0f;
			Closest = 1.0e9f;
			Most = Crashes = Callers = 0;
			FirstAt = 0.0f;
			Andre->GetHealthComponent()->bInvulnerable = true;
			Heat->SetHeat(EAgency::SAPS, 68.0f);
			Check(Andre->GetVehicle() != nullptr, TEXT("he is in a getaway car"));
			return;
		}
		if (!Andre->GetVehicle()) { Check(false, TEXT("he stays in the car")); Go(); return; }
		Race(ChaseRing, 78.0f);
		if (Heat->IsChased() && Heat->GetRawHeat(EAgency::SAPS) < 60.0f) Heat->SetHeat(EAgency::SAPS, 68.0f);
		{
			int32 After = 0;
			for (const URANDPursuitDriver* One : Desk->GetCars()) After += One->IsInAction() && !One->IsLeaving() && !One->IsStanding() && One->GetCrew() > 0;
			Most = FMath::Max(Most, After);
		}
		if (FMath::FloorToInt32(LabTime / 10.0f) != FMath::FloorToInt32((LabTime - Dt) / 10.0f)) Say(FString::Printf(TEXT("%.0f s: heat %.0f, %s, hidden %.0f s, he does %.0f km/h, %d callers; %d cars, the nearest %.0f m off, move %d, crew %d"), LabTime, Heat->GetRawHeat(EAgency::SAPS),
			!Heat->IsHunted() ? TEXT("called in") : Heat->IsSeen() ? TEXT("seen") : TEXT("looked for"), Heat->GetHiddenFor(), Andre->GetVehicle()->GetSpeedKmh(), Callers, Desk->GetCars().Num(), Away / 100.0f, Police ? static_cast<int32>(Police->GetMove()) : -1, Police ? Police->GetCrew() : -1));
		if (FirstAt <= 0.0f)
		{
			if (Police && Away < 5000.0f) FirstAt = LabTime;
			if (LabTime < 45.0f) return;
			if (FirstAt <= 0.0f) FirstAt = 45.0f;
		}
		Counted += Dt;
		if (Away < 9000.0f) Near90 += Dt;
		Closest = FMath::Min(Closest, Away);
		for (const URANDPursuitDriver* One : Desk->GetCars())
		{
			WorstStuck = FMath::Max(WorstStuck, One->GetStuckFor());
			if (One->GetCar()) TopPolice = FMath::Max(TopPolice, One->GetCar()->GetSpeedKmh());
		}
		if (LabTime < FirstAt + 70.0f) return;
		Check(FirstAt < 40.0f, FString::Printf(TEXT("in a car: the first one is on him after %.0f s"), FirstAt));
		Check(Near90 / Counted > 0.55f, FString::Printf(TEXT("they keep up: within 90 m for %.0f%% of the time, %.0f m at best, %.0f km/h at most"), 100.0f * Near90 / Counted, Closest / 100.0f, TopPolice));
		Check(Closest < 900.0f, FString::Printf(TEXT("they get to him (%.1f m between the middles)"), Closest / 100.0f));
		Check(WorstStuck < 4.0f, FString::Printf(TEXT("none of them stands pushing at something for long (%.1f s at worst)"), WorstStuck));
		Check(Most >= 2 && Most <= URANDWantedResponseComponent::CarsAtManhunt + 1, FString::Printf(TEXT("%d cars at once at a manhunt; he was stopped %d times"), Most, Crashes));
		Check(Heat->IsChased(), TEXT("they do not lose heart while they can see him"));
		Go();
		return;
	case 3: // stops at the wheel
		if (bStart)
		{
			HandsOff();
			BackUp = 0.0f;
		}
		Key(EKeys::SpaceBar, true);
		if (BackUp >= 0.0f)
		{
			// Whoever he bumps into on the way to a stop is not what this is about.
			BackUp += Dt;
			if (Andre->GetVehicle() && Andre->GetVehicle()->GetSpeedKmh() > 3.0f && BackUp < 6.0f) return;
			BackUp = -1.0f;
			LabTime = Dt;
			Andre->GetHealthComponent()->bInvulnerable = false;
			Heat->SetHeat(EAgency::SAPS, 45.0f);
			Heat->Spotted(Him); // they have seen him stop
			BalanceWas = Andre->GetEconomyComponent()->GetBalance();
			ArrestsWas = Andre->GetTimesArrested();
			bDied = false;
		}
		if (FMath::FloorToInt32(LabTime / 3.0f) != FMath::FloorToInt32((LabTime - Dt) / 3.0f)) Say(FString::Printf(TEXT("%.0f s: heat %.0f, %s, hidden %.0f s; nearest police %.0f m, move %d, crew %d, sees him %d, stuck %.1f; %d cars, %d on foot"), LabTime, Heat->GetRawHeat(EAgency::SAPS),
			!Heat->IsHunted() ? TEXT("called in") : Heat->IsSeen() ? TEXT("seen") : TEXT("looked for"), Heat->GetHiddenFor(), Away / 100.0f, Police ? static_cast<int32>(Police->GetMove()) : -1, Police ? Police->GetCrew() : -1, Police ? Police->SeesHim() : 0, Police ? Police->GetStuckFor() : 0.0f, Desk->GetCars().Num(), Desk->CountOnFoot()));
		if (Heat->GetRawHeat(EAgency::SAPS) > 0.0f && LabTime < 60.0f) return;
		Key(EKeys::SpaceBar, false);
		Check(Andre->GetTimesArrested() == ArrestsWas + 1 && !bDied && !Andre->GetVehicle() && Andre->GetEconomyComponent()->GetBalance() < BalanceWas, FString::Printf(TEXT("standing still at the wheel they take him out of it: %.0f s, heat %.0f, %d on foot%s, arrested %d times, %s"), LabTime, Heat->GetRawHeat(EAgency::SAPS), Desk->CountOnFoot(), bDied ? TEXT(", shot") : TEXT(""), Andre->GetTimesArrested() - ArrestsWas, Andre->GetVehicle() ? TEXT("still in the car") : TEXT("out of the car")));
		Go();
		return;
	case 4: // seen in a white car; then somewhere else in a blue one
		if (bStart)
		{
			Calm();
			Andre->GetHealthComponent()->bInvulnerable = true;
			IntoCar(RANDCars::Sedan, FLinearColor(0.62f, 0.62f, 0.60f), FVector(-3600.0, -30000.0, 60.0), 90.0f);
			Heat->SetHeat(EAgency::SAPS, 45.0f);
			return;
		}
		if (LabTime < 4.0f) return;
		Check(Heat->FitsDescription() && Heat->Describe().Contains(TEXT("sedan")), FString::Printf(TEXT("the call goes out: '%s'"), *Heat->Describe()));
		Desk->Reset();
		IntoCar(RANDCars::Hatch, FLinearColor(0.02f, 0.07f, 0.24f), FVector(25200.0, 14400.0, 60.0), 90.0f);
		Check(!Heat->FitsDescription(), TEXT("another car of another colour does not fit it"));
		Go();
		return;
	case 5: // out of sight until they give up
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->NPCType == ENPCType::Police && !Desk->Has(*It)) It->Destroy(); // at the window anybody would know him
		if (Heat->IsChased() && LabTime < 90.0f) return;
		Check(!Heat->IsChased() && LabTime > 8.0f && LabTime < 75.0f, FString::Printf(TEXT("out of sight they give up after %.0f s (heat %.0f)"), LabTime, Heat->GetRawHeat(EAgency::SAPS)));
		Check(Heat->IsRemembered(), TEXT("but they have not forgotten"));
		Go();
		return;
	case 6: // an officer two metres from the window, first the wrong car, then the right one
	case 7:
	{
		const bool bRight = Lab == 7;
		if (bStart)
		{
			Desk->Reset();
			if (bRight) IntoCar(RANDCars::Sedan, FLinearColor(0.62f, 0.62f, 0.60f), FVector(25200.0, 14400.0, 60.0), 90.0f);
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->NPCType == ENPCType::Police) It->Destroy();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			const FVector Kerb = Andre->GetVehicle() ? Andre->GetVehicle()->GetActorLocation() + FVector(950.0, 300.0, 100.0) : Him;
			ARANDCharacter_NPC* One = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Kerb, FRotator::ZeroRotator, Params);
			if (One) One->SetIdentity(TEXT("SAPS Constable"), ENPCType::Police, false);
			LabProp = One;
			return;
		}
		if (LabTime < 5.0f && !(bRight && Heat->IsChased())) return;
		Check(Heat->IsChased() == bRight, FString::Printf(TEXT("%s (heat %.0f after %.1f s)"), bRight ? TEXT("back in the car they are looking for, the officer knows it") : TEXT("an officer at the kerb lets the blue one go by"), Heat->GetRawHeat(EAgency::SAPS), LabTime));
		if (LabProp.IsValid()) LabProp->Destroy();
		Go();
		return;
	}
	case 8: // everything they have
		if (bStart)
		{
			Calm();
			Andre->GetHealthComponent()->bInvulnerable = true;
			IntoCar(RANDCars::Supercar, FLinearColor(0.34f, 0.02f, 0.02f), FVector(-33000.0, -10800.0, 60.0), 0.0f);
			Corner = 1;
			BackUp = Slow = 0.0f;
			Crashes = 0;
			LabSpeed = static_cast<float>(Desk->GetRoadblocks());
			// This is about the street they close: he must not wreck the car on ordinary traffic on the way there.
			for (TActorIterator<ARANDTraffic> It(World); It; ++It) It->Destroy();
			for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) It->Destroy();
			for (TActorIterator<ARANDTaxi> It(World); It; ++It) if (!It->ActorHasTag(TEXT("Parked"))) It->Destroy();
			Heat->SetHeat(EAgency::SAPS, 100.0f);
			return;
		}
		Race(ChaseStraight, 72.0f);
		if (Heat->GetRawHeat(EAgency::SAPS) < 96.0f) Heat->SetHeat(EAgency::SAPS, 100.0f);
		// This is about the closed street: they always know where he is, but nobody gets near enough to box him in.
		Heat->Spotted(Him);
		for (URANDPursuitDriver* One : Desk->GetCars()) if (!One->IsStanding() && One->GetCar() && FVector::Dist2D(One->GetCar()->GetActorLocation(), Him) < 5000.0) One->Retire();
		if (Desk->GetRoadblocks() == static_cast<int32>(LabSpeed) && LabTime < 120.0f) return;
		{
			int32 Across = 0;
			float Ahead = 0.0f;
			for (const URANDPursuitDriver* One : Desk->GetCars())
			{
				if (!One->IsStanding() || !One->GetCar()) continue;
				++Across;
				Ahead = static_cast<float>(FVector::Dist2D(One->GetCar()->GetActorLocation(), Him));
			}
			Check(Across >= 1 && Ahead > 9000.0f, FString::Printf(TEXT("they close the street in front of him: %d cars across it, %.0f m ahead, after %.0f s"), Across, Ahead / 100.0f, LabTime));
		}
		Go();
		return;
	case 9: // and through it, or round it
		Race(ChaseStraight, 72.0f);
		if (LabTime < 25.0f) return;
		HandsOff();
		Check(Andre->GetVehicle() != nullptr, FString::Printf(TEXT("he gets past it (stopped %d times on the way)"), Crashes));
		Calm();
		Go();
		return;
	case 10: // on foot, and he runs for it: four times, from four places
	case 11:
	case 12:
	case 13:
	{
		static const FVector2D From[] = { FVector2D(0.0, -9750.0), FVector2D(5600.0, 4250.0), FVector2D(-9800.0, -2600.0), FVector2D(18900.0, -9750.0) };
		static float RanAt, NextSay;
		static int32 Away4;
		if (bStart)
		{
			Calm();
			LetGo();
			if (Lab == 10) Away4 = 0;
			Andre->TeleportTo(FVector(From[Lab - 10], 110.0), FRotator::ZeroRotator, false, true);
			ArrestsWas = Andre->GetTimesArrested();
			bDied = false;
			RanAt = -1.0f;
			NextSay = 0.0f;
			FleeTo = FVector::ZeroVector;
			Heat->SetHeat(EAgency::SAPS, 45.0f);
			return;
		}
		int32 Men = 0;
		float Near = 1.0e7f;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->NPCType == ENPCType::Police) { ++Men; Near = FMath::Min(Near, static_cast<float>(FVector::Dist2D(It->GetActorLocation(), Andre->GetActorLocation()))); }
		if (RanAt < 0.0f)
		{
			if (Near > 1500.0f && LabTime < 60.0f) return;
			RanAt = LabTime;
		}
		const float Ran = LabTime - RanAt;
		const bool bTaken = bDied || Andre->GetTimesArrested() > ArrestsWas, bGone = !bTaken && !Heat->IsChased();
		if (Ran > NextSay)
		{
			NextSay += 10.0f;
			Say(FString::Printf(TEXT("ran %.0f s: heat %.0f, hidden %.0f s, %d officers, nearest %.0f m, %d cars, at %s"), Ran, Heat->GetRawHeat(EAgency::SAPS), Heat->GetHiddenFor(), Men, Near / 100.0f, Desk->GetCars().Num(), *Andre->GetActorLocation().ToCompactString()));
		}
		if (!bTaken && !bGone && Ran < 150.0f) { RunFromPolice(Dt); return; }
		LetGo();
		Away4 += bGone;
		Say(FString::Printf(TEXT("RUN %d: %s after %.0f s"), Lab - 9, bGone ? TEXT("got away") : bTaken ? TEXT("taken") : TEXT("still chased"), Ran));
		if (Lab == 13) Check(Away4 >= 3, FString::Printf(TEXT("a man who runs for it on foot gets away from them %d times out of 4"), Away4));
		Go();
		return;
	}
	default:
		HandsOff();
		if (bStart) { Calm(); return; }
		Check(Desk->GetCars().Num() == 0, TEXT("a new life starts without them"));
		Step = 11;
		return;
	}
}
