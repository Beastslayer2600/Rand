// Copyright Fortitudo Studio. All Rights Reserved.

// "towns": Sandton, Centurion and the highway. Drives a car's own box down every lane there is,
// asks whether every junction can be reached and left again, whether there is ground, pavement
// and a way into every shop, whether people and traffic turn up, whether the navigator finds the
// way there and back, and drives the highway himself.

#include "RANDPlaytest.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDGameMode.h"
#include "RANDLampLights.h"
#include "RANDNavigator.h"
#include "RANDPursuitDriver.h"
#include "RANDRoads.h"
#include "RANDShop.h"
#include "RANDSkyComponent.h"
#include "TimeComponent.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "RANDWeatherComponent.h"
#include "RANDWantedResponseComponent.h"
#include "WantedComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

namespace
{
	/** Something ahead in his lane, nearer than he can pull up in. */
	bool IsClosingOn(const AActor& Mine, const AActor& Other)
	{
		const FVector Away = Mine.GetActorTransform().InverseTransformPositionNoScale(Other.GetActorLocation());
		const float Closing = static_cast<float>((Mine.GetVelocity() - Other.GetVelocity()) | Mine.GetActorForwardVector());
		return Away.X > 0.0 && FMath::Abs(Away.Y) < 230.0 && Away.X < 900.0 + FMath::Max(Closing, 0.0f) * 0.5 + FMath::Square(FMath::Max(Closing, 0.0f)) / 1000.0;
	}

	/** The junction where two streets of these names meet. */
	int32 WhereMeet(const FRANDRoads& Net, const TCHAR* A, const TCHAR* B)
	{
		for (int32 j = 0; j < Net.Junctions.Num(); ++j)
		{
			bool bA = false, bB = false;
			for (const int32 R : Net.Junctions[j].Roads) { bA |= Net.Roads[R].Name == A; bB |= Net.Roads[R].Name == B; }
			if (bA && bB) return j;
		}
		return INDEX_NONE;
	}

	/** On the pavement a few metres from the corner of a junction. */
	FVector BesideJunction(const FRANDRoads& Net, int32 J)
	{
		const int32 R = Net.Junctions[J].Roads[0];
		const FVector2D Course = Net.WayOut(R, J);
		return FVector(Net.Junctions[J].At + Course * (Net.Back(R, J) + 700.0) + FVector2D(-Course.Y, Course.X) * (Net.Roads[R].Half + 230.0), 118.0);
	}

	/** Which junctions can be driven to from this one, or, backwards, from which it can be driven to. */
	int32 CountReach(const FRANDRoads& Net, int32 From, bool bBackwards, TSet<int32>& Out)
	{
		TArray<int32> Open{ From };
		Out.Add(From);
		while (Open.Num() > 0)
		{
			const int32 J = Open.Pop();
			for (const int32 R : Net.Junctions[J].Roads)
			{
				const int32 Next = Net.Other(R, J);
				if (!(bBackwards ? Net.CanEnter(R, Next) : Net.CanEnter(R, J)) || Out.Contains(Next)) continue;
				Out.Add(Next);
				Open.Add(Next);
			}
		}
		return Out.Num();
	}

	double LengthOf(const TArray<FVector2D>& Course)
	{
		double Sum = 0.0;
		for (int32 i = 1; i < Course.Num(); ++i) Sum += FVector2D::Distance(Course[i], Course[i - 1]);
		return Sum / 100.0;
	}
}

void URANDPlaytest::TownsLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	const ARANDGameMode* GM = World->GetAuthGameMode<ARANDGameMode>();
	if (!Andre || !GM) return;
	const FRANDRoads& Net = FRANDRoads::Get();
	const float Dt = FApp::GetDeltaTime();
	LabTime += Dt;
	const bool bStart = bLabFresh;
	bLabFresh = false;
	const auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	const auto InTowns = [&Net](int32 R) { return FRANDRoads::TownAt(Net.PointAt(R, Net.Roads[R].Length * 0.5)) != ERANDTown::Joburg; };
	static int32 Spot, Crashes;
	static float Top, Started;
	static TWeakObjectPtr<ARANDVehicle> Ride;
	static TMap<TWeakObjectPtr<AActor>, TPair<FVector, float>> Seen;

	switch (Lab)
	{
	case 0: // every lane, with a car's own box
	{
		if (LabTime < 2.0f) { bLabFresh = true; return; }
		Andre->GetHealthComponent()->bInvulnerable = true;
		FCollisionQueryParams Skip(SCENE_QUERY_STAT(TownLanes), false, Andre);
		for (TActorIterator<APawn> It(World); It; ++It) Skip.AddIgnoredActor(*It);
		for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) Skip.AddIgnoredActor(*It);
		for (TActorIterator<ARANDTaxi> It(World); It; ++It) Skip.AddIgnoredActor(*It);
		int32 Lanes = 0, Shut = 0, Told = 0, Holes = 0, Depths = 0;
		double Km = 0.0;
		for (int32 Id = 0; Id < Net.Roads.Num(); ++Id)
		{
			const FRANDRoad& R = Net.Roads[Id];
			if (!InTowns(Id)) continue;
			Km += R.Length / 100000.0;
			for (const double Side : { 1.0, -1.0 }) for (int32 k = 0; k < R.Lanes; ++k)
			{
				if (R.bOneWay && Side < 0.0) continue;
				++Lanes;
				const double Off = R.Lane - k * R.LaneWide;
				const auto At = [&](double Along)
				{
					FVector2D Course;
					const FVector2D On = Net.PointAt(Id, Along, &Course);
					return FVector(On + FVector2D(Course.Y, -Course.X) * Off * Side, 110.0);
				};
				bool bShut = false;
				for (double u = R.StopA; u + 50.0 < R.Length - R.StopB && !bShut; u += 900.0)
				{
					FHitResult Hit;
					const FVector From = At(u), To = At(FMath::Min(u + 900.0, R.Length - R.StopB));
					if (World->SweepSingleByChannel(Hit, From, To, FRotator(0.0, (To - From).Rotation().Yaw, 0.0).Quaternion(), ECC_Vehicle, FCollisionShape::MakeBox(FVector(60.0, 95.0, 60.0)), Skip))
					{
						bShut = true;
						if (++Told <= 14) Say(FString::Printf(TEXT("%s stands in %s at (%.0f, %.0f)"), *GetNameSafe(Hit.GetActor()), *R.Name, Hit.ImpactPoint.X, Hit.ImpactPoint.Y));
					}
					++Depths;
					FHitResult Floor;
					if (!World->LineTraceSingleByObjectType(Floor, From, From - FVector(0.0, 0.0, 400.0), FCollisionObjectQueryParams(ECC_WorldStatic), Skip) || FMath::Abs(Floor.ImpactPoint.Z) > 5.0) ++Holes;
				}
				Shut += bShut;
			}
		}
		Check(Lanes > 250 && Shut == 0, FString::Printf(TEXT("%d lanes on %.1f km of road, %d of them blocked"), Lanes, Km, Shut));
		Check(Holes == 0, FString::Printf(TEXT("flat tar under all of it (%d of %d places are not)"), Holes, Depths));

		// From the old town to every corner of the others and back again, the legal way.
		TSet<int32> There, Back;
		const int32 Home = Net.NearestJunction(FVector2D(0.0, 0.0));
		CountReach(Net, Home, false, There);
		CountReach(Net, Home, true, Back);
		int32 NoWay = 0, NoReturn = 0;
		for (int32 j = 0; j < Net.Junctions.Num(); ++j)
		{
			// The end of a one-way street that leaves the map is no place to come back from.
			const bool bLeaves = Net.Junctions[j].Roads.Num() == 1 && Net.Roads[Net.Junctions[j].Roads[0]].bOneWay;
			NoWay += !There.Contains(j) && !bLeaves;
			NoReturn += !Back.Contains(j) && !bLeaves;
		}
		Check(NoWay == 0 && NoReturn == 0, FString::Printf(TEXT("%d junctions: %d cannot be driven to, %d cannot be left again"), Net.Junctions.Num(), NoWay, NoReturn));
		Go();
		return;
	}
	case 1: // on foot
	{
		UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(World);
		int32 Places = 0, Bare = 0, Shops = 0, Cut = 0;
		for (int32 Id = 0; Id < Net.Roads.Num(); ++Id)
		{
			const FRANDRoad& R = Net.Roads[Id];
			if (!InTowns(Id) || R.Kind == ERANDRoad::Highway || R.Length < 4000.0) continue;
			for (const double Side : { 1.0, -1.0 })
			{
				FVector2D Course;
				const FVector2D On = Net.PointAt(Id, R.Length * 0.5, &Course);
				if (FRANDRoads::TownAt(On) == ERANDTown::Highway) continue;
				FNavLocation Out;
				++Places;
				Bare += !Nav || !Nav->ProjectPointToNavigation(FVector(On + FVector2D(-Course.Y, Course.X) * Side * (R.Half + 250.0), 20.0), Out, FVector(150.0, 150.0, 120.0));
			}
		}
		Check(Places > 150 && Bare * 20 < Places, FString::Printf(TEXT("%d stretches of pavement, %d of them nobody can walk on"), Places, Bare));
		for (TActorIterator<ARANDShop> It(World); It; ++It)
		{
			if (FRANDRoads::TownAt(FVector2D(It->GetActorLocation())) == ERANDTown::Joburg) continue;
			++Shops;
			for (const FVector& To : { It->GetTill(), It->GetShelf(0), It->GetShelf(2) })
			{
				const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, It->GetDoor(), To);
				if (!Path || !Path->IsValid() || Path->IsPartial()) { ++Cut; Say(FString::Printf(TEXT("cannot walk from the door of %s to (%.0f, %.0f)"), *It->ShopName, To.X, To.Y)); }
			}
		}
		Check(Shops == 9 && Cut == 0, FString::Printf(TEXT("%d shops, and a way in to every one (%d not)"), Shops, Cut));
		Spot = 0;
		Go();
		return;
	}
	case 2: // the navigator
	{
		const FVector2D Office(0.0, -1900.0);
		const int32 S = WhereMeet(Net, TEXT("Rivonia Road"), TEXT("West Street")), C = WhereMeet(Net, TEXT("Heuwel Avenue"), TEXT("Lenchen Avenue North"));
		Check(S != INDEX_NONE && C != INDEX_NONE, TEXT("Rivonia Road meets West Street, and Heuwel Avenue meets Lenchen Avenue"));
		if (S == INDEX_NONE || C == INDEX_NONE) { Step = 11; return; }
		const FVector2D Sandton = Net.Junctions[S].At + FVector2D(600.0, 0.0), Centurion = Net.Junctions[C].At + FVector2D(600.0, 0.0);
		const double Up = LengthOf(URANDNavigatorComponent::Plan(Office, Sandton, FVector2D(1.0, 0.0))), On = LengthOf(URANDNavigatorComponent::Plan(Sandton, Centurion, FVector2D(0.0, -1.0))), Down = LengthOf(URANDNavigatorComponent::Plan(Centurion, Office, FVector2D(0.0, 1.0)));
		Check(Up > 3500.0 && Up < 6500.0 && On > 3500.0 && On < 8000.0 && Down > 7000.0 && Down < 14000.0, FString::Printf(TEXT("the way to Sandton is %.1f km, on to Centurion %.1f, and home again %.1f"), Up / 1000.0, On / 1000.0, Down / 1000.0));
		Check(URANDNavigatorComponent::StreetName(Net.PointAt(Net.Junctions[S].Roads[0], Net.Roads[Net.Junctions[S].Roads[0]].Length * 0.5), Net.WayOut(Net.Junctions[S].Roads[0], S)) == Net.Roads[Net.Junctions[S].Roads[0]].Name, TEXT("streets are called what they are called"));
		int32 Wrong = 0;
		for (int32 i = 0; i < 300; ++i)
		{
			const int32 A = FMath::RandHelper(Net.Roads.Num()), B = FMath::RandHelper(Net.Roads.Num());
			const FVector2D From = Net.PointAt(A, Net.Roads[A].Length * 0.4), To = Net.PointAt(B, Net.Roads[B].Length * 0.6);
			const TArray<FVector2D> Course = URANDNavigatorComponent::Plan(From, To, FVector2D(1.0, 0.0));
			const double Straight = FVector2D::Distance(From, To) / 100.0, Long = LengthOf(Course);
			if (Course.Num() < 2 || !Course[0].Equals(From, 1.0) || !Course.Last().Equals(To, 1.0) || Long < Straight - 1.0 || Long > Straight * 3.5 + 2500.0) { if (++Wrong <= 5) Say(FString::Printf(TEXT("from %s to %s: %.0f m for %.0f m as the crow flies, %d points"), *Net.Roads[A].Name, *Net.Roads[B].Name, Long, Straight, Course.Num())); }
		}
		Check(Wrong == 0, FString::Printf(TEXT("300 ways between any two streets: %d make no sense"), Wrong));
		Go();
		return;
	}
	case 3: // people and traffic follow him there
	{
		struct FPlace { const TCHAR* A; const TCHAR* B; int32 People; };
		static const FPlace Places[] = { { TEXT("Rivonia Road"), TEXT("West Street"), 4 }, { TEXT("Harrow Road"), TEXT("Empire Place"), 2 }, { TEXT("Heuwel Avenue"), TEXT("Lenchen Avenue North"), 4 }, { TEXT("Kwikkie Crescent"), TEXT("Embankment Road"), 2 } };
		const int32 J = WhereMeet(Net, Places[Spot].A, Places[Spot].B);
		if (bStart)
		{
			if (J == INDEX_NONE) { Check(false, FString::Printf(TEXT("%s meets %s"), Places[Spot].A, Places[Spot].B)); Go(); return; }
			Andre->TeleportTo(BesideJunction(Net, J), FRotator::ZeroRotator, false, true);
			return;
		}
		if (LabTime < 14.0f) return;
		int32 People = 0, Driving = 0;
		const FVector Here = Andre->GetActorLocation();
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) People += FVector::Dist2D(It->GetActorLocation(), Here) < 9000.0;
		for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) Driving += It->Speed > 50.0f && FVector::Dist2D(It->GetActorLocation(), Here) < 16000.0;
		for (TActorIterator<ARANDTaxi> It(World); It; ++It) Driving += FVector::Dist2D(It->GetActorLocation(), Here) < 16000.0;
		Check(People >= Places[Spot].People && Driving >= 2, FString::Printf(TEXT("%s, %s at %s: %d people and %d cars about him"), *URANDCity::AreaName(URANDCity::AreaAt(FVector2D(Here))), Places[Spot].A, Places[Spot].B, People, Driving));
		Check(Here.Z > 60.0 && Here.Z < 160.0, FString::Printf(TEXT("he stands on the pavement (%.0f cm)"), Here.Z));
		if (++Spot < UE_ARRAY_COUNT(Places)) { LabTime = 0.0f; bLabFresh = true; return; }
		Go();
		return;
	}
	case 4: // does the traffic keep moving at the busiest crossing there is
	{
		if (bStart)
		{
			Seen.Reset();
			Andre->TeleportTo(BesideJunction(Net, WhereMeet(Net, TEXT("Rivonia Road"), TEXT("West Street"))), FRotator::ZeroRotator, false, true);
			return;
		}
		const auto Note = [&](AActor* Body)
		{
			TPair<FVector, float>& Last = Seen.FindOrAdd(Body, { Body->GetActorLocation(), LabTime });
			if (FVector::Dist2D(Last.Key, Body->GetActorLocation()) > 250.0) Last = { Body->GetActorLocation(), LabTime };
		};
		for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) if (It->Speed >= 0.0f && !It->IsHidden()) Note(*It);
		for (TActorIterator<ARANDTaxi> It(World); It; ++It) Note(*It);
		if (LabTime < 90.0f) return;
		int32 Drove = 0, Stuck = 0;
		for (const auto& [Body, Last] : Seen)
		{
			if (!Body.IsValid()) continue;
			const ARANDTraffic* Traffic = nullptr;
			for (TActorIterator<ARANDTraffic> It(World); It; ++It) Traffic = *It;
			if (!Traffic || !Traffic->IsDriving(Body.Get())) continue; // parked
			++Drove;
			if (LabTime - Last.Value > 55.0f) { ++Stuck; Say(FString::Printf(TEXT("%s has stood at (%.0f, %.0f) for %.0f s"), *Body->GetName(), Last.Key.X, Last.Key.Y, LabTime - Last.Value)); }
		}
		if (Stuck > 0)
		{
			const int32 J = WhereMeet(Net, TEXT("Rivonia Road"), TEXT("West Street"));
			for (TActorIterator<ARANDTraffic> It(World); It; ++It) for (const FString& Line : It->Describe()) if (Line.Contains(FString::Printf(TEXT("to junction %d "), J))) Say(Line);
		}
		Check(Drove >= 3 && Stuck == 0, FString::Printf(TEXT("a minute and a half at Rivonia and West: %d cars, %d of them stuck"), Drove, Stuck));
		Go();
		return;
	}
	case 5: // up the highway himself
	{
		const int32 Road = Net.Roads.IndexOfByPredicate([](const FRANDRoad& R) { return R.Kind == ERANDRoad::Highway; });
		const FRANDRoad& R = Net.Roads[Road];
		const auto Lane = [&](double Along) { FVector2D Course; const FVector2D On = Net.PointAt(Road, Along, &Course); return On + FVector2D(Course.Y, -Course.X) * 655.0; };
		if (bStart)
		{
			Andre->GetHealthComponent()->bInvulnerable = true;
			FVector2D Course;
			Net.PointAt(Road, 6000.0, &Course);
			const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Course.Y, Course.X)));
			const FVector At(Lane(6000.0), 60.0);
			Andre->TeleportTo(At + FVector(0.0, 0.0, 200.0), FRotator(0.0f, Yaw, 0.0f), false, true);
			Ride = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor(0.02f, 0.07f, 0.24f), FTransform(FRotator(0.0f, Yaw, 0.0f), At));
			if (Ride.IsValid()) { Ride->bOwned = true; Ride->OnInteract_Implementation(Andre); }
			Top = 0.0f;
			Crashes = 0;
			Check(Andre->GetVehicle() != nullptr, TEXT("he is in a car on the M1"));
			return;
		}
		const ARANDVehicle* Mine = Andre->GetVehicle();
		if (!Mine) { Check(false, TEXT("he stays in the car")); Go(); return; }
		double Along = 0.0;
		FVector2D On;
		Net.Nearest(FVector2D(Mine->GetActorLocation()), &On, &Along);
		const float Kmh = Mine->GetSpeedKmh();
		Top = FMath::Max(Top, Kmh);
		const FVector Local = Mine->GetActorTransform().InverseTransformPosition(FVector(Lane(Along + 900.0 + Kmh * 14.0), Mine->GetActorLocation().Z));
		const float Turn = FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X))) / 9.0f, -1.0f, 1.0f), Phase = FMath::Frac(Total * 5.0f);
		// He keeps his distance like anybody else.
		bool bBrake = false;
		for (TActorIterator<ARANDVehicle> It(World); It && !bBrake; ++It) bBrake = *It != Mine && IsClosingOn(*Mine, **It);
		for (TActorIterator<ARANDTrafficCar> It(World); It && !bBrake; ++It) bBrake = !It->IsHidden() && IsClosingOn(*Mine, **It);
		for (TActorIterator<ARANDTaxi> It(World); It && !bBrake; ++It) bBrake = IsClosingOn(*Mine, **It);
		Key(EKeys::W, Kmh < 118.0f && !bBrake);
		Key(EKeys::S, bBrake && Kmh > 8.0f);
		Key(EKeys::D, Turn > 0.08f && Phase < FMath::Abs(Turn));
		Key(EKeys::A, Turn < -0.08f && Phase < FMath::Abs(Turn));
		const bool bThere = Along > R.Length - 24000.0;
		if (LabTime < 170.0f && !bThere) return;
		for (const FKey& K : { EKeys::W, EKeys::S, EKeys::A, EKeys::D }) Key(K, false);
		Check(bThere && Top > 95.0f, FString::Printf(TEXT("%.1f km of the M1 in %.0f s, %.0f km/h at most, and there is Sandton"), (Along - 6000.0) / 100000.0, LabTime, Top));
		Check(Mine->GetEngineHealth() > 0.9f, FString::Printf(TEXT("the car is in one piece (%.0f%%)"), Mine->GetEngineHealth() * 100.0f));
		if (Ride.IsValid()) Ride->ExitVehicle();
		Go();
		return;
	}
	case 6: // the law is there too
		if (bStart)
		{
			Andre->TeleportTo(BesideJunction(Net, WhereMeet(Net, TEXT("Maude Street"), TEXT("West Street"))), FRotator::ZeroRotator, false, true);
			Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 45.0f);
			return;
		}
		{
			// The cars are what this is about: a constable on foot would have him in the cells before they come.
			TArray<ARANDCharacter_NPC*> OnFoot;
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->NPCType == ENPCType::Police && !It->Ride.IsValid()) OnFoot.Add(*It);
			for (ARANDCharacter_NPC* One : OnFoot) One->Destroy();
			bool bHere = false;
			for (const URANDPursuitDriver* One : GM->GetWantedResponse()->GetCars()) bHere |= One->GetCar() && FVector::Dist2D(One->GetCar()->GetActorLocation(), Andre->GetActorLocation()) < 4500.0;
			if (!bHere && LabTime < 60.0f) return;
			if (!bHere)
			{
				Say(FString::Printf(TEXT("he is at %s, heat %.0f"), *Andre->GetActorLocation().ToCompactString(), Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS)));
				for (const URANDPursuitDriver* One : GM->GetWantedResponse()->GetCars()) if (One->GetCar()) Say(FString::Printf(TEXT("a police car at %s, %.0f km/h"), *One->GetCar()->GetActorLocation().ToCompactString(), One->GetCar()->GetSpeedKmh()));
			}
			Check(bHere, FString::Printf(TEXT("a police car finds him in Sandton after %.0f s"), LabTime));
		}
		Andre->GetWantedComponent()->ClearAllHeat();
		GM->GetWantedResponse()->Reset();
		GM->GetWeatherComponent()->SetEskomStage(0); // not a night without power
		if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) Clock->SetTime(1, 21, 0);
		Go();
		return;
	case 7: // and the lights
		if (LabTime < 6.0f) return;
		{
			int32 Lit = 0, Heads = 0;
			for (TActorIterator<ARANDLampLights> It(World); It; ++It) { Lit += It->NumLit(); Heads += It->NumHeads(); }
			const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
			if (Lit < 4) Say(FString::Printf(TEXT("he is at %s, the camera at %s, night %.2f, power %s"), *Andre->GetActorLocation().ToCompactString(), Eye ? *Eye->GetCameraLocation().ToCompactString() : TEXT("-"), GM->GetSky()->GetNight(), GM->GetWeatherComponent()->IsLoadShedding() ? TEXT("off") : TEXT("on")));
			Check(Lit >= 4 && Heads > 900, FString::Printf(TEXT("at nine in the evening %d of %d street lamps burn round him"), Lit, Heads));
		}
		Go();
		return;
	default:
		Step = 11;
		return;
	}
}
