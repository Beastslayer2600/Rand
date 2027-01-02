// Copyright Fortitudo Studio. All Rights Reserved.

// "veld": the country between the towns, and what he drives through it. Leaves the highway and drives into
// a town across the fields, climbs a mine dump, looks for walls nobody sees, crashes in the ways that used
// to kill him, takes the train with his car, and has everything done to the one-off in his own garage.

#include "RANDPlaytest.h"
#include "Components/SkeletalMeshComponent.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDGarage.h"
#include "RANDHome.h"
#include "RANDNavigator.h"
#include "RANDNPCSpawner.h"
#include "RANDProperty.h"
#include "RANDRoads.h"
#include "RANDShopWidget.h"
#include "RANDStation.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "WantedComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"

void URANDPlaytest::VeldLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	APlayerController* PC = World->GetFirstPlayerController();
	if (!Andre || !PC) return;
	LabTime += FApp::GetDeltaTime();
	UHealthComponent* Health = Andre->GetHealthComponent();
	const auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	const bool bStart = bLabFresh;
	bLabFresh = false;
	static TWeakObjectPtr<ARANDVehicle> Ride, Other;
	static float Top, Peak;
	static int32 Turn;

	/** Where he sets off, which way, how fast already, for how long, and what has to be true by then. */
	struct FLeg { const TCHAR* What; FVector From; float Yaw, Speed, Seconds; double Far, Climb; };
	static const FLeg Legs[] = {
		{ TEXT("off the M1 to the east and across the veld"), FVector(139500.0, -225000.0, 60.0), 20.0f, 1500.0f, 9.0f, 12000.0, 0.0 },
		{ TEXT("from the N1 along the farm track"), FVector(74000.0, -385000.0, 60.0), 209.0f, 1500.0f, 9.0f, 12000.0, 0.0 },
		{ TEXT("into Sandton from the fields in the east"), FVector(119000.0, -240000.0, 60.0), 180.0f, 1200.0f, 5.0f, 5000.0, 0.0 },
		{ TEXT("out of the old town to the west"), FVector(-38500.0, -3600.0, 60.0), 180.0f, 1000.0f, 7.0f, 7000.0, 0.0 },
		{ TEXT("up a mine dump"), FVector(130000.0, -133000.0, 60.0), -90.0f, 1700.0f, 7.0f, 4000.0, 1200.0 } };

	switch (Lab)
	{
	case 0:
	{
		if (LabTime < 1.5f) { bLabFresh = true; break; }
		for (TActorIterator<ARANDNPCSpawner> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTraffic> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) It->Destroy();
		// Straight lines over open country, a metre up: nothing out there may stop a car without being seen.
		int32 Unseen = 0, Lines = 0;
		FString Where;
		for (double Y = -700000.0; Y < 60000.0; Y += 9000.0)
		{
			for (double X = Y < -62000.0 ? -60000.0 : -60000.0; X < (Y < -62000.0 ? 222000.0 : 55000.0); X += 9000.0)
			{
				for (const FVector& Leap : { FVector(8900.0, 0.0, 0.0), FVector(0.0, 8900.0, 0.0) })
				{
					TArray<FHitResult> Hits;
					const FVector A(X, Y, 1400.0); // over the roofs of houses; a wall nobody sees is 30 m high
					if (Y < -62000.0 && Y + Leap.Y > -60500.0 && X > 60000.0) continue; // the corner of the world
					++Lines;
					World->LineTraceMultiByObjectType(Hits, A, A + Leap, FCollisionObjectQueryParams(ECC_WorldStatic));
					for (const FHitResult& One : Hits) if (One.GetActor() && One.GetActor()->IsHidden() && !URANDHomeComponent::IsHisGround(this, One.ImpactPoint) && FVector::Dist2D(One.ImpactPoint, FVector(3600.0, 19000.0, 0.0)) > 9500.0)
					{
						++Unseen;
						Where = One.ImpactPoint.ToCompactString();
					}
				}
			}
		}
		Check(Unseen == 0, FString::Printf(TEXT("%d lines across the map meet %d walls that nobody sees %s"), Lines, Unseen, *Where));
		Health->Heal(200.0f);
		Turn = 0;
		Go();
		break;
	}
	case 1: // drives
	{
		if (Turn >= UE_ARRAY_COUNT(Legs)) { Hold(EKeys::W, false); if (Ride.IsValid()) { Ride->ExitVehicle(); Ride->Destroy(); } Go(); break; }
		const FLeg& Leg = Legs[Turn];
		if (bStart)
		{
			if (!Ride.IsValid())
			{
				Ride = ARANDVehicle::Create(World, RANDCars::Offroader, FLinearColor::Gray, FTransform(FRotator(0.0f, Leg.Yaw, 0.0f), Leg.From));
				if (!Ride.IsValid()) { Check(false, TEXT("there is a car to drive")); Lab = 99; break; }
				Andre->TeleportTo(Leg.From + FVector(0.0, 300.0, 100.0), FRotator::ZeroRotator, false, true);
				Ride->bOwned = true;
				Ride->OnInteract_Implementation(Andre);
			}
			Hold(EKeys::W, false);
			Ride->Repair();
			Ride->PlaceAt(Leg.From, Leg.Yaw);
			Health->Heal(200.0f);
			Ride->GetMesh()->SetPhysicsLinearVelocity(FRotator(0.0f, Leg.Yaw, 0.0f).Vector() * Leg.Speed);
			Top = 0.0f;
			Peak = static_cast<float>(Leg.From.Z);
		}
		Hold(EKeys::W, LabTime > 0.2f);
		Top = FMath::Max(Top, Ride->GetSpeedKmh());
		Peak = FMath::Max(Peak, static_cast<float>(Ride->GetActorLocation().Z));
		if (LabTime < Leg.Seconds) break;
		const double Far = FVector::Dist2D(Ride->GetActorLocation(), Leg.From);
		Check(Andre->GetVehicle() == Ride.Get() && Far > Leg.Far && Peak > Leg.Climb && Ride->GetActorLocation().Z > -50.0, FString::Printf(TEXT("%s: %.0f m in %.0f s, top %.0f km/h, %.0f m up, health %.0f"), Leg.What, Far / 100.0, LabTime, Top, Peak / 100.0f, Health->GetHealth()));
		++Turn;
		LabTime = 0.0f;
		bLabFresh = true;
		break;
	}
	case 2: // crashes: 0 a car that appears inside his, 1 head on at 120, 2 a parked car at 120, 3 a wall at 180
	{
		static const TCHAR* const What[] = { TEXT("a car that turns up inside his, both rolling at 50 km/h"), TEXT("head on, each doing 100 km/h"), TEXT("into a parked car at 120 km/h"), TEXT("into a house wall at 180 km/h") };
		if (Turn >= 4 + static_cast<int32>(UE_ARRAY_COUNT(Legs))) { if (Ride.IsValid()) { Ride->ExitVehicle(); Ride->Destroy(); } if (Other.IsValid()) Other->Destroy(); Go(); break; }
		const int32 Kind = Turn - static_cast<int32>(UE_ARRAY_COUNT(Legs));
		const FVector Spot(20000.0, -320000.0 - 30000.0, 45.0), Road(130000.0, -236000.0, 45.0);
		if (bStart)
		{
			if (Ride.IsValid()) { Ride->ExitVehicle(); Ride->Destroy(); }
			if (Other.IsValid()) Other->Destroy();
			Health->Heal(200.0f);
			static const double Apart[] = { 330.0, 2600.0, 2000.0, 0.0 };
			const FVector At = Kind == 3 ? FVector(155000.0, -364000.0 - 3000.0, 45.0) : Road;
			const float Yaw = Kind == 3 ? -90.0f : 90.0f;
			Ride = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor::Red, FTransform(FRotator(0.0f, Yaw, 0.0f), At));
			if (Kind < 3) Other = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor::Blue, FTransform(FRotator(0.0f, Kind == 0 ? 90.0f : -90.0f, 0.0f), At + FVector(0.0, Apart[Kind], 0.0)));
			if (!Ride.IsValid()) { Check(false, TEXT("there is a car to crash")); Lab = 99; break; }
			Ride->bOwned = true;
			Andre->TeleportTo(At + FVector(300.0, 0.0, 100.0), FRotator::ZeroRotator, false, true);
			Ride->OnInteract_Implementation(Andre);
			Top = 0.0f;
			LabHits = 0;
		}
		static const float Mine[] = { 1389.0f, 2778.0f, 3333.0f, 5000.0f }, His[] = { 1250.0f, -2778.0f, 0.0f, 0.0f };
		if (LabHits == 0 && LabTime > 0.4f)
		{
			LabHits = 1;
			Ride->GetMesh()->SetPhysicsLinearVelocity(Ride->GetActorForwardVector() * Mine[Kind]);
			if (Kind < 3 && Other.IsValid()) Other->GetMesh()->SetPhysicsLinearVelocity(FVector(0.0, His[Kind], 0.0));
		}
		if (LabTime > 0.5f) Top = FMath::Max3(Top, Ride->GetSpeedKmh(), Kind < 3 && Other.IsValid() ? Other->GetSpeedKmh() : 0.0f);
		if (LabTime < 4.0f) break;
		const float Left = Health->GetHealth(), Fast = FMath::Max(FMath::Abs(Mine[Kind]), FMath::Abs(His[Kind])) * 0.036f;
		Check(Left >= (Kind == 0 ? 95.0f : 38.0f) && Top < Fast * 1.25f + 8.0f, FString::Printf(TEXT("%s: health %.0f, and nothing went faster than %.0f km/h"), What[Kind], Left, Top));
		Check(Kind == 0 || Left < 99.5f, FString::Printf(TEXT("%s: it does hurt"), What[Kind]));
		++Turn;
		LabTime = 0.0f;
		bLabFresh = true;
		break;
	}
	case 3: // the train
	{
		TArray<ARANDStation*> All;
		for (TActorIterator<ARANDStation> It(World); It; ++It) All.Add(*It);
		if (bStart)
		{
			Turn = 0;
			Check(All.Num() == 3, FString::Printf(TEXT("%d stations"), All.Num()));
			if (All.Num() < 2) { Lab = 99; break; }
			Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 0.0f);
			Andre->TeleportTo(All[0]->GetStep(), FRotator::ZeroRotator, false, true);
			FVector2D Along;
			const FVector2D Kerb = URANDNavigatorComponent::OnStreet(FVector2D(All[0]->GetStep()), &Along);
			Ride = ARANDVehicle::Create(World, RANDCars::Hatch, FLinearColor::Green, FTransform(FVector(Kerb, 60.0)));
			if (Ride.IsValid()) Ride->bOwned = true;
		}
		if (LabTime < 1.5f) break;
		ARANDStation* From = All[Turn % All.Num()];
		ARANDStation* To = All[(Turn + 1) % All.Num()];
		if (LabHits != 77)
		{
			LabHits = 77;
			TArray<FRANDOffer> Offers;
			From->FillList(Offers);
			FRANDOffer* One = Offers.FindByPredicate([To](const FRANDOffer& Offer) { return Offer.Name.StartsWith(To->StationName + TEXT(", and")); });
			FString Said;
			const bool bGone = One && One->Blocked.IsEmpty() && One->Take(Said);
			Check(bGone, FString::Printf(TEXT("the train from %s to %s, with the car, for %.0f rand%s"), *From->StationName, *To->StationName, One ? One->Price : 0.0f, One && !One->Blocked.IsEmpty() ? *(TEXT(": ") + One->Blocked) : TEXT("")));
			break;
		}
		if (LabTime < 4.0f) break;
		{
			const double Off = FVector::Dist2D(Andre->GetActorLocation(), To->GetStep()), CarOff = Ride.IsValid() ? FVector::Dist2D(Ride->GetActorLocation(), To->GetActorLocation()) : 99999.0;
			const double Z = Andre->GetActorLocation().Z;
			const FVector2D Kerb = Ride.IsValid() ? FVector2D(Ride->GetActorLocation()) : FVector2D::ZeroVector;
			const int32 Street = FRANDRoads::Get().Nearest(Kerb);
			FVector2D Along;
			const double Mid = FVector2D::Distance(Kerb, URANDNavigatorComponent::OnStreet(Kerb, &Along));
			Check(Off < 300.0 && Z > 90.0 && Z < 150.0 && CarOff < 3500.0 && Street != INDEX_NONE && Mid < FRANDRoads::Get().Roads[Street].Half, FString::Printf(TEXT("%s: he stands %.0f cm from the steps at height %.0f, his car %.0f m away and %.0f cm from the middle of the road"), *To->StationName, Off, Z, CarOff / 100.0, Mid));
		}
		++Turn;
		LabTime = 0.0f;
		LabHits = 0;
		if (Turn >= All.Num()) { if (Ride.IsValid()) Ride->Destroy(); Go(); }
		break;
	}
	case 4: // his own garage
	{
		ARANDProperty* House = nullptr;
		for (TActorIterator<ARANDProperty> It(World); It; ++It) if (It->PropertyName == URANDHomeComponent::House) House = *It;
		if (!House) { Check(false, TEXT("there is a house")); Lab = 99; break; }
		if (bStart)
		{
			Andre->GetEconomyComponent()->AddFunds(9000000.0f, TEXT("Test"));
			House->bIsOwned = true;
			Andre->TeleportTo(FVector(3600.0 - 3300.0, 19000.0 - 1200.0, 118.0), FRotator::ZeroRotator, false, true);
		}
		if (LabTime < 14.0f) break;
		ARANDVehicle* One = nullptr;
		int32 Count = 0;
		for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (It->Model == RANDCars::Egoli) { One = *It; ++Count; }
		const URANDHomeComponent* Home = URANDHomeComponent::Get(this);
		Check(Count == 1 && One->bOwned && One->bKept && Home->InGarage(One->GetActorLocation()) && One->Work.Rims == 1, FString::Printf(TEXT("%d Egoli GT in his garage, his, with gold rims"), Count));
		if (!One) { Lab = 99; break; }
		TArray<UStaticMeshComponent*> Shapes;
		One->GetComponents(Shapes);
		Check(Shapes.ContainsByPredicate([](const UStaticMeshComponent* Shape) { return Shape->GetStaticMesh() && Shape->GetStaticMesh()->GetName() == TEXT("SM_Car_Egoli"); }), TEXT("it has a body of its own"));
		Ride = One;
		Andre->TeleportTo(One->GetActorLocation() + One->GetActorRightVector() * 190.0 + FVector(0.0, 0.0, 80.0), FRotator::ZeroRotator, false, true);
		One->OnInteract_Implementation(Andre);
		Go();
		break;
	}
	case 5:
	{
		if (LabTime < 1.0f) break;
		ARANDVehicle* One = Ride.Get();
		if (!One || Andre->GetVehicle() != One) { Check(false, TEXT("he sits in it")); Lab = 99; break; }
		if (LabHits != 78) { LabHits = 78; Tap(EKeys::T); break; }
		if (LabTime < 1.6f) break;
		URANDShopWidget* List = URANDShopWidget::Get(this);
		Check(RANDGarage::CanWorkHere(*One) && List, TEXT("T in the garage opens the list for the car"));
		if (List) List->Close();
		// Everything on every page, once.
		const int32 Engine = One->EngineStage;
		int32 Had = 0, Refused = 0;
		FString Which;
		for (int32 p = 0; p < RANDGarage::Bonnet; ++p) // what lies under the bonnet has a test of its own: tune
		{
			const TSharedRef<int32> Page = MakeShared<int32>(p);
			TArray<FRANDOffer> Offers;
			RANDGarage::Fill(*One, Page, Offers);
			for (int32 i = 0; i < Offers.Num(); ++i)
			{
				TArray<FRANDOffer> Now;
				*Page = p;
				RANDGarage::Fill(*One, Page, Now);
				if (!Now[i].Blocked.IsEmpty()) continue;
				FString Said;
				if (Now[i].Take(Said)) ++Had; else { ++Refused; Which = Now[i].Name; }
			}
		}
		Check(Had > 60 && Refused == 0, FString::Printf(TEXT("%d things done to it, %d refused %s"), Had, Refused, *Which));
		Check(One->EngineStage == Engine + 1 && One->Work.Brakes == 1 && One->Work.Springs == 1 && One->Work.Cage == 1 && One->Work.Nitrous == 1 && One->TyreStage == 1, TEXT("engine, nitrous, tyres, brakes, suspension and cage went up a stage"));
		One->Work = FRANDCarWork();
		One->Work.Brakes = One->Work.Springs = One->Work.Cage = One->Work.Nitrous = 3;
		One->Work.Finish = One->Work.Stripe = One->Work.Rims = One->Work.Tint = One->Work.Neon = One->Work.Plate = 2;
		One->Work.Wing = 2;
		One->Work.bKit = One->Work.bScoop = true;
		One->ApplyTuning();
		One->ApplyWork();
		// How many of its bits there are, for this and for every other kind of car.
		const auto Bits = [](const ARANDVehicle& Of)
		{
			TArray<UStaticMeshComponent*> Meshes;
			Of.GetComponents(Meshes);
			int32 Out = 0;
			for (const UStaticMeshComponent* Mesh : Meshes) Out += Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetName().StartsWith(TEXT("SM_Part_"));
			return Out;
		};
		Check(Bits(*One) == 3, FString::Printf(TEXT("%d parts bolted on of 3"), Bits(*One)));
		const FRANDSavedCar Saved = One->Describe();
		Check(Saved.Work.Wing == 2 && Saved.Work.Plate == 2 && Saved.Work.bScoop && Saved.Work.Nitrous == 3, TEXT("all of it goes into the save"));
		FString Bare;
		for (int32 m = 0; m < RANDCars::Num; ++m)
		{
			FRANDSavedCar Like = Saved;
			Like.Model = m;
			Like.MapName = NAME_None;
			Like.At = FTransform(FVector(20000.0, -420000.0, 60.0));
			ARANDVehicle* Copy = ARANDVehicle::Restore(World, Like);
			if (!Copy || Copy->Work.Wing != 2 || Copy->Work.Cage != 3 || Bits(*Copy) < 2) Bare += FString::Printf(TEXT(" %s (%d)"), RANDCars::Info(m).Title, Copy ? Bits(*Copy) : -1);
			if (Copy) Copy->Destroy();
		}
		Check(Bare.IsEmpty(), FString::Printf(TEXT("every kind of car comes back from the save with its parts%s"), *Bare));
		// And out on the N1 with the bottle open.
		One->PlaceAt(FVector(139300.0, -262000.0, 45.0), 90.0f);
		Top = 0.0f;
		Go();
		break;
	}
	case 6:
	{
		ARANDVehicle* One = Ride.Get();
		if (!One) { Lab = 99; break; }
		Hold(EKeys::W, LabTime > 0.5f);
		Hold(EKeys::LeftShift, LabTime > 2.0f && LabTime < 4.0f);
		if (LabTime > 2.3f && LabTime < 2.5f) Top = One->IsBoosting() ? 1.0f : Top;
		if (LabTime < 5.0f) break;
		Hold(EKeys::W, false);
		Hold(EKeys::LeftShift, false);
		Check(Top > 0.5f && One->GetSpeedKmh() > 90.0f && One->GetBoost() < One->GetBoostFull(), FString::Printf(TEXT("nitrous: %.0f km/h after %.1f s, %.1f of %.1f s left"), One->GetSpeedKmh(), LabTime, One->GetBoost(), One->GetBoostFull()));
		One->ExitVehicle();
		Andre->TeleportTo(FVector(3600.0 - 900.0, 19000.0 - 2300.0, 118.0), FRotator::ZeroRotator, false, true);
		Go();
		break;
	}
	case 7:
		if (LabTime < 6.0f) break;
		Check(Ride.IsValid() && URANDHomeComponent::Get(this)->InGarage(Ride->GetActorLocation()), TEXT("left far away, it is back in the garage when he comes home"));
		Go();
		break;
	case 8: // and the police, where there is no road
	{
		const FVector Field(20000.0, -400000.0, 60.0);
		UWantedComponent* Heat = Andre->GetWantedComponent();
		if (bStart)
		{
			const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
			const FVector Pin = Navigator->Reachable(FVector2D(Field)), Hill = Navigator->Reachable(FVector2D(130000.0, -146000.0)), Beyond = Navigator->Reachable(FVector2D(-90000.0, -400000.0));
			Check(FVector::Dist2D(Pin, Field) < 10.0 && Hill.Z > 2000.0 && !FVector2D(Beyond).Equals(FVector2D(-90000.0, -400000.0), 10.0) && URANDCity::InWorld(FVector2D(Beyond)), FString::Printf(TEXT("a pin in the veld stays there (%.0f cm off), one on a hill is %.0f m up, one beyond the fence comes back to the road at %s"), FVector::Dist2D(Pin, Field), Hill.Z / 100.0, *Beyond.ToCompactString()));
			Other = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor::White, FTransform(FRotator(0.0f, 180.0f, 0.0f), Field));
			if (!Other.IsValid()) { Check(false, TEXT("there is a car")); Lab = 99; break; }
			Other->bOwned = true;
			Andre->TeleportTo(Field + FVector(0.0, 300.0, 60.0), FRotator::ZeroRotator, false, true);
			Other->OnInteract_Implementation(Andre);
			Health->bInvulnerable = true;
			Heat->SetHeat(EAgency::SAPS, 45.0f);
			Top = Peak = 1.0e7f;
			LabHits = 0;
		}
		// He stands for the first of them, then sets off across the grass and lets them try to keep up.
		float Near = 1.0e7f;
		for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (It->Model == RANDCars::Police) Near = FMath::Min(Near, static_cast<float>(FVector::Dist2D(It->GetActorLocation(), Andre->GetActorLocation())));
		if (LabHits == 0)
		{
			Heat->Spotted(Andre->GetActorLocation());
			if (Near > 4000.0f && LabTime < 70.0f) break;
			Check(Near <= 4000.0f, FString::Printf(TEXT("a police car finds him in the middle of a field after %.0f s, %.0f m off"), LabTime, Near / 100.0f));
			LabHits = 1;
			LabTime = 0.0f;
			break;
		}
		Hold(EKeys::W, LabTime < 12.0f && Andre->GetVehicle() && Andre->GetVehicle()->GetSpeedKmh() < 75.0f);
		if (LabTime > 6.0f && LabTime < 12.0f) Top = FMath::Min(Top, Near);
		if (LabTime < 12.0f) break;
		Hold(EKeys::W, false);
		Check(Top < 9000.0f, FString::Printf(TEXT("across the veld at 75 km/h they stay with him: %.0f m at the closest"), Top / 100.0f));
		Go();
		break;
	}
	case 9: // shut in between a car that waits for him and a pole
	{
		const FVector Field(20000.0, -396000.0, 60.0);
		static TWeakObjectPtr<AActor> Pole;
		static FVector Stood;
		if (bStart)
		{
			Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 0.0f);
			if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle();
			FHitResult Ground;
			World->LineTraceSingleByObjectType(Ground, Field + FVector(0.0, 0.0, 3000.0), Field - FVector(0.0, 0.0, 3000.0), FCollisionObjectQueryParams(ECC_WorldStatic));
			Stood = Ground.ImpactPoint + FVector(0.0, 0.0, 100.0);
			Andre->TeleportTo(Stood, FRotator::ZeroRotator, false, true);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			LabProp = World->SpawnActor<ARANDTrafficCar>(ARANDTrafficCar::StaticClass(), Ground.ImpactPoint + FVector(140.0, 0.0, 0.0), FRotator(0.0f, 90.0f, 0.0f), Params);
			LabHits = 0;
		}
		World->GetFirstPlayerController()->SetControlRotation(FRotator::ZeroRotator);
		Hold(EKeys::W, true);
		if (LabHits == 0)
		{
			if (LabTime < 4.0f) break;
			Check(LabProp.IsValid() && Andre->GetActorLocation().X - Stood.X < 60.0, FString::Printf(TEXT("leaning on a car for 4 s does not take him through it (%.0f cm)"), Andre->GetActorLocation().X - Stood.X));
			AStaticMeshActor* Post = World->SpawnActor<AStaticMeshActor>(Andre->GetActorLocation() - FVector(46.0, 0.0, 0.0), FRotator::ZeroRotator);
			Post->SetMobility(EComponentMobility::Movable);
			Post->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Post->SetActorScale3D(FVector(0.15, 0.15, 3.0));
			Pole = Post;
			LabHits = 1;
			LabTime = 0.0f;
			break;
		}
		if (LabTime < 7.0f) break;
		Hold(EKeys::W, false);
		Check(Andre->GetActorLocation().X - Stood.X > 200.0, FString::Printf(TEXT("shut in between a car and a pole he gets out: %.0f cm in 7 s"), Andre->GetActorLocation().X - Stood.X));
		if (Pole.IsValid()) Pole->Destroy();
		if (LabProp.IsValid()) LabProp->Destroy();
		Lab = 99;
		break;
	}
	default:
		LetGo();
		Step = 11;
		StepTime = 0.0f;
		break;
	}
}
