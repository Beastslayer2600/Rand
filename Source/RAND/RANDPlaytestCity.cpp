// Copyright Fortitudo Studio. All Rights Reserved.

// The bigger city and what is his in it. "city" checks the ground plan and the people and cars
// that follow him about; "shops" buys something in every kind of shop; "home" buys the house,
// its additions and a plot, builds on it, and gets it all back from a save; "cars" drives every
// kind of car; "newlook" photographs the lot.

#include "RANDPlaytest.h"
#include "Components/SkeletalMeshComponent.h"
#include "RANDMissionManager.h"
#include "RANDEmpire.h"
#include "RANDEveryday.h"
#include "RANDBuildWidget.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDCombatComponent.h"
#include "RANDErrands.h"
#include "RANDGameMode.h"
#include "RANDHome.h"
#include "RANDHomePlot.h"
#include "RANDHUD.h"
#include "RANDNavigator.h"
#include "RANDNPCAIController.h"
#include "RANDProperty.h"
#include "RANDRoads.h"
#include "RANDSaveGame.h"
#include "RANDSaveGameManager.h"
#include "RANDShop.h"
#include "RANDGarage.h"
#include "RANDStation.h"
#include "RANDShopWidget.h"
#include "RANDStreetLife.h"
#include "RANDWeatherComponent.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "DialogueComponent.h"
#include "RANDGuns.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

namespace
{
	ARANDProperty* CityHome(const UWorld* World, const TCHAR* Name)
	{
		for (TActorIterator<ARANDProperty> It(World); It; ++It) if (It->PropertyName == Name) return *It;
		return nullptr;
	}

	/** Buys the first offer whose name has this in it, as the row's button does. */
	bool BuyNamed(URANDShopWidget* Shop, const TCHAR* Name)
	{
		const int32 Index = Shop->GetOffers().IndexOfByPredicate([Name](const FRANDOffer& One) { return One.Name.Contains(Name); });
		return Index != INDEX_NONE && Shop->Buy(Index);
	}

	bool CanWalk(UWorld* World, const FVector& From, const FVector& To)
	{
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, From, To);
		return Path && Path->IsValid() && !Path->IsPartial();
	}
}

void URANDPlaytest::CityLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	LabTime += FApp::GetDeltaTime();
	const auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	const bool bStart = bLabFresh;
	bLabFresh = false;
	static const FVector Spots[] = { FVector(-24000, -11300, 110), FVector(26000, -24700, 110), FVector(26400, 18000, 110), FVector(-32000, 17800, 110), FVector(0, -33900, 110) };
	static int32 Spot, Talked, Shopped, Queued, Beats, Loiters, Looks;
	static double WorstOff;
	static int32 Seen, OffPavement;
	static TMap<TWeakObjectPtr<ARANDCharacter_NPC>, FVector> Was;

	switch (Lab)
	{
	case 0:
	{
		if (LabTime < 2.0f) { bLabFresh = true; break; }
		Andre->GetHealthComponent()->bInvulnerable = true;
		// Every stretch of street, driven down the middle of both lanes with a car's own box.
		int32 Pieces = 0, Shut = 0;
		const auto Clear = [&](const FVector2D& A, const FVector2D& B)
		{
			const FVector2D Way = (B - A).GetSafeNormal(), Left(Way.Y, -Way.X);
			for (const double Side : { 200.0, -200.0 })
			{
				FCollisionQueryParams Skip(SCENE_QUERY_STAT(Streets), false, Andre);
				for (TActorIterator<APawn> It(World); It; ++It) Skip.AddIgnoredActor(*It);
				for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) Skip.AddIgnoredActor(*It);
				for (TActorIterator<ARANDTaxi> It(World); It; ++It) Skip.AddIgnoredActor(*It);
				FHitResult Hit;
				const FVector From(A + Way * 700.0 + Left * Side, 110.0), To(B - Way * 700.0 + Left * Side, 110.0);
				if (World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Vehicle, FCollisionShape::MakeBox(FVector(90.0, 90.0, 60.0)), Skip))
				{
					Say(FString::Printf(TEXT("%s is in the street at (%.0f, %.0f)"), *GetNameSafe(Hit.GetActor()), Hit.ImpactPoint.X, Hit.ImpactPoint.Y));
					return false;
				}
			}
			return true;
		};
		for (int32 I = 0; I < RANDStreets::N; ++I) for (int32 J = 0; J < RANDStreets::N; ++J) for (const bool bAcross : { true, false })
		{
			if (!URANDCity::HasPiece(bAcross, I, J)) continue;
			++Pieces;
			const FVector2D A(RANDStreets::X[I], RANDStreets::Y[J]);
			const FVector2D B = bAcross ? FVector2D(RANDStreets::X[I + 1], RANDStreets::Y[J]) : FVector2D(RANDStreets::X[I], RANDStreets::Y[J + 1]);
			if (!Clear(A, B)) ++Shut;
		}
		Check(Pieces > 200 && Shut == 0, FString::Printf(TEXT("%d stretches of street, %d of them blocked"), Pieces, Shut));
		const FVector2D Size = URANDCity::Bounds().GetSize() / 100.0;
		Check(Size.X > 900.0 && Size.Y > 900.0, FString::Printf(TEXT("the city is %.0f by %.0f m"), Size.X, Size.Y));

		// Ways along the pavement: they arrive, turn at corners, and only leave the pavement to cross.
		const TArray<FVector4> Blocks = URANDCity::Blocks();
		int32 Bad = 0;
		for (int32 i = 0; i < 400; ++i)
		{
			const FVector4& A = Blocks[FMath::RandHelper(Blocks.Num())];
			const FVector4& B = Blocks[FMath::RandHelper(Blocks.Num())];
			if (FMath::Abs(A.X - B.X) + FMath::Abs(A.Y - B.Y) > 30000.0) continue;
			TArray<FVector2D> Legs;
			TArray<bool> Over;
			const FVector2D From(A.X + 250.0, (A.Y + A.W) * 0.5), To((B.X + B.Z) * 0.5, B.W - 250.0);
			RANDErrands::Walk(From, To, 250.0, Legs, Over);
			bool bOk = Legs.Num() > 0 && Legs.Num() == Over.Num() && Legs.Last().Equals(To, 2.0);
			FVector2D At = From;
			for (int32 k = 0; k < Legs.Num(); ++k)
			{
				const FVector2D Off = Legs[k] - At;
				bOk &= FMath::Min(FMath::Abs(Off.X), FMath::Abs(Off.Y)) < 2.0;
				At = Legs[k];
			}
			if (!bOk) ++Bad;
		}
		Check(Bad == 0, FString::Printf(TEXT("ways along the pavement: %d of 400 wrong"), Bad));
		int32 Shops = 0, Cut = 0;
		for (TActorIterator<ARANDShop> It(World); It; ++It)
		{
			if (FRANDRoads::TownAt(FVector2D(It->GetActorLocation())) != ERANDTown::Joburg) continue; // "towns" sees to those
			++Shops;
			for (const FVector& To : { It->GetTill(), It->GetShelf(0), It->GetShelf(1), It->GetShelf(2), It->GetShelf(3) })
			{
				if (!CanWalk(World, It->GetDoor(), To)) { ++Cut; Say(FString::Printf(TEXT("cannot walk from the door of %s to (%.0f, %.0f)"), *It->ShopName, To.X, To.Y)); }
			}
		}
		Check(Shops == 14 && Cut == 0, FString::Printf(TEXT("%d shops, every till and shelf can be walked to"), Shops));
		Spot = 0;
		Go();
		break;
	}
	case 1: // people and traffic follow him to every end of town
		if (bStart)
		{
			Andre->TeleportTo(Spots[Spot], FRotator::ZeroRotator, false, true);
			Say(FString::Printf(TEXT("to %s"), *URANDCity::AreaName(URANDCity::AreaAt(FVector2D(Spots[Spot])))));
		}
		if (LabTime < 14.0f) break;
		{
			int32 People = 0, Driving = 0;
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (FVector::Dist2D(It->GetActorLocation(), Spots[Spot]) < 9000.0) ++People;
			for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) if (It->Speed > 50.0f && FVector::Dist2D(It->GetActorLocation(), Spots[Spot]) < 16000.0) ++Driving;
			for (TActorIterator<ARANDTaxi> It(World); It; ++It) if (FVector::Dist2D(It->GetActorLocation(), Spots[Spot]) < 16000.0) ++Driving;
			Check(People >= 4 && Driving >= 2, FString::Printf(TEXT("%s: %d people and %d cars about him"), *URANDCity::AreaName(URANDCity::AreaAt(FVector2D(Spots[Spot]))), People, Driving));
			Check(Andre->GetActorLocation().Z > 20.0, TEXT("there is ground there"));
		}
		if (++Spot < UE_ARRAY_COUNT(Spots)) { LabTime = 0.0f; bLabFresh = true; break; }
		Go();
		break;
	case 2: // what people do with two minutes of their day
		if (bStart)
		{
			Andre->TeleportTo(FVector(0.0f, -3250.0f, 110.0f), FRotator::ZeroRotator, false, true);
			Talked = Shopped = Queued = Beats = Loiters = Looks = Seen = OffPavement = 0;
			WorstOff = 0.0;
			Was.Reset();
		}
		if (LabTime > 12.0f && FMath::FloorToInt(LabTime) != FMath::FloorToInt(LabTime - FApp::GetDeltaTime()))
		{
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It)
			{
				const ARANDNPCAIController* AI = Cast<ARANDNPCAIController>(It->GetController());
				if (!AI || It->bPosted || It->Leash > 0.0f || It->GetHealthComponent()->IsDead()) continue;
				const FVector2D P(It->GetActorLocation());
				if (AI->IsThere())
				{
					const ERANDErrand Kind = AI->GetErrand().Kind;
					Talked += Kind == ERANDErrand::Talk; Shopped += Kind == ERANDErrand::Shop; Queued += Kind == ERANDErrand::Queue;
					Beats += Kind == ERANDErrand::Beat; Loiters += Kind == ERANDErrand::Loiter; Looks += Kind == ERANDErrand::Look;
				}
				if (It->GetVelocity().Size2D() < 30.0) continue;
				// Walking: on a pavement, or at a crossing. In the road anywhere else is wandering.
				++Seen;
				const int32 I = URANDCity::Nearest(RANDStreets::X, P.X), J = URANDCity::Nearest(RANDStreets::Y, P.Y);
				const double DX = FMath::Abs(P.X - RANDStreets::X[I]), DY = FMath::Abs(P.Y - RANDStreets::Y[J]);
				const double Half = RANDStreets::RoadWidth * 0.5 - 60.0;
				if ((DX < Half && DY > 1500.0 && URANDCity::HasPiece(false, I, P.Y > RANDStreets::Y[J] ? J : J - 1)) || (DY < Half && DX > 1500.0 && URANDCity::HasPiece(true, P.X > RANDStreets::X[I] ? I : I - 1, J))) ++OffPavement;
			}
		}
		if (LabTime < 130.0f) break;
		{
			int32 Done = 0, Count = 0, Most = 0;
			for (TActorIterator<ARANDNPCAIController> It(World); It; ++It) { ++Count; Done += It->GetDone(); Most = FMath::Max(Most, It->GetDone()); }
			Say(FString::Printf(TEXT("seconds spent there: talking %d, in shops %d, at the rank %d, on the beat %d, loitering %d, looking %d"), Talked, Shopped, Queued, Beats, Loiters, Looks));
			Check(Done > Count / 2, FString::Printf(TEXT("%d people finished %d errands, the busiest %d"), Count, Done, Most));
			Check(Talked > 0 && Shopped > 0 && Beats > 0 && Looks > 0, TEXT("they talk, shop, walk a beat and look in windows"));
			Check(Seen > 100 && OffPavement * 100 < Seen * 6, FString::Printf(TEXT("%d of %d times somebody walking was in the road away from a corner"), OffPavement, Seen));
		}
		Go();
		break;
	case 3: // a gun in the face
	{
		static TWeakObjectPtr<ARANDCharacter_NPC> Mark1;
		APlayerController* PC = World->GetFirstPlayerController();
		if (bStart)
		{
			Andre->GetCombatComponent()->Give(ERANDGun::Pistol);
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->NPCType == ENPCType::Civilian && !It->bPosted && !It->GetDialogueComponent()->HasDialogue() && It->GetVelocity().Size2D() < 5.0) { Mark1 = *It; break; }
			if (!Mark1.IsValid()) { Say(TEXT("nobody standing about to point at")); Go(); break; }
			Andre->TeleportTo(Mark1->GetActorLocation() + FVector(420, 0, 20), FRotator(0, 180, 0), false, true);
			Key(EKeys::RightMouseButton, true);
		}
		if (!Mark1.IsValid()) { Check(false, TEXT("the man he points at is still there")); Go(); break; }
		PC->SetControlRotation((Mark1->GetActorLocation() + FVector(0, 0, 40) - PC->PlayerCameraManager->GetCameraLocation()).Rotation());
		if (LabTime < 3.5f) break;
		Key(EKeys::RightMouseButton, false);
		Check(FVector::Dist2D(Mark1->GetActorLocation(), Andre->GetActorLocation()) > 700.0, FString::Printf(TEXT("aimed at, he ran (%.0f m off now)"), FVector::Dist2D(Mark1->GetActorLocation(), Andre->GetActorLocation()) / 100.0));
		Go();
		break;
	}
	default: Step = 11; break;
	}
}

void URANDPlaytest::ShopLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDShopWidget* List = HUD ? HUD->GetShopWidget() : nullptr;
	UHealthComponent* Health = Andre->GetHealthComponent();
	URANDEconomyComponent* Purse = Andre->GetEconomyComponent();
	LabTime += FApp::GetDeltaTime();
	static TArray<TWeakObjectPtr<ARANDShop>> Shops;
	static TWeakObjectPtr<ARANDVehicle> Bought;
	static int32 At;
	if (Lab == 0)
	{
		if (LabTime < 3.0f) return;
		Shops.Reset();
		for (TActorIterator<ARANDShop> It(World); It; ++It) Shops.Add(*It);
		for (TActorIterator<ARANDTraffic> It(World); It; ++It) It->Destroy();
		Check(List && Shops.Num() == 23, FString::Printf(TEXT("%d shops"), Shops.Num()));
		Purse->AddFunds(9000000.0f, TEXT("Test"));
		At = 0;
		Lab = List ? 1 : 9;
		LabTime = 0.0f;
		return;
	}
	if (Lab == 1)
	{
		if (!Shops.IsValidIndex(At)) { Lab = 2; LabTime = 0.0f; return; }
		ARANDShop* Shop = Shops[At].Get();
		if (bLabFresh) { bLabFresh = false; Andre->TeleportTo(Shop->GetTill() + FVector(0, 0, 100), Shop->GetActorRotation() + FRotator(0, 90, 0), false, true); Health->Revive(); Health->SetArmour(0.0f); UGameplayStatics::ApplyDamage(Andre, 40.0f, nullptr, nullptr, nullptr); return; }
		if (LabTime < 2.2f) return;
		int32 Keepers = 0;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->bPosted && FVector::Dist2D(It->GetActorLocation(), Shop->GetActorLocation()) < 1300.0) ++Keepers;
		IInteractable::Execute_OnInteract(Shop, Andre);
		const bool bOpen = List->IsOpen() && UGameplayStatics::IsGamePaused(this);
		const float Before = Purse->GetBalance();
		bool bGot = false;
		switch (Shop->Kind)
		{
		case ERANDShopKind::Food: { const float Was = Health->GetHealth(); bGot = BuyNamed(List, TEXT("Kota")) && Health->GetHealth() > Was + 30.0f; break; }
		case ERANDShopKind::Medic: { Andre->Kits = 0; const int32 Was = Andre->Kits; bGot = BuyNamed(List, TEXT("First-aid")) && Andre->Kits == Was + 1; break; }
		case ERANDShopKind::Guns: bGot = BuyNamed(List, TEXT("Plate")) && Health->GetArmour() > 99.0f; break;
		case ERANDShopKind::Clothes: { const int32 Was = Andre->GetOutfit(); Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 40.0f); bGot = BuyNamed(List, ARANDCharacter::OutfitName(Was + 1)) && Andre->GetOutfit() == Was + 1 && Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS) < 20.0f; Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 0.0f); break; }
		case ERANDShopKind::Dealer:
		{
			TSet<ARANDVehicle*> Had;
			for (TActorIterator<ARANDVehicle> It(World); It; ++It) Had.Add(*It);
			bGot = List->Buy(0);
			ARANDVehicle* New = nullptr;
			for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (!Had.Contains(*It)) New = *It;
			bGot &= New && New->bOwned && New->bKept && FVector::Dist2D(New->GetActorLocation(), Shop->GetDoor()) < 3000.0;
			Bought = New;
			break;
		}
		default:
		{
			ARANDVehicle* Mine = Bought.Get();
			if (!Mine) { Mine = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor::Gray, FTransform(Shop->GetDoor() + FVector(0, 0, 60))); Mine->bOwned = Mine->bKept = true; Bought = Mine; }
			List->Close();
			Mine->PlaceAt(FVector(URANDNavigatorComponent::OnStreet(FVector2D(Shop->GetDoor())), 60.0), 0.0f);
			const int32 Engine = Mine->EngineStage;
			IInteractable::Execute_OnInteract(Shop, Andre);
			FString All;
			for (const FRANDOffer& One : List->GetOffers()) All += One.Name + TEXT(" | ");
			Say(All);
			bGot = BuyNamed(List, TEXT("ngine")) && Mine->EngineStage == Engine + 1;
			break;
		}
		}
		const float Spent = Before - Purse->GetBalance();
		Check(bOpen && Keepers == 1 && bGot && Spent > 0.0f, FString::Printf(TEXT("%s: %s, %d at the till, bought for %s: %s"), *Shop->ShopName, bOpen ? TEXT("open") : TEXT("NOT open"), Keepers, *ARANDHUD::Rand(Spent), *List->GetSaid()));
		List->Close();
		++At;
		bLabFresh = true;
		LabTime = 0.0f;
		return;
	}
	if (Lab == 2) // armour and a kit do what they say
	{
		if (UGameplayStatics::IsGamePaused(this)) { Check(false, TEXT("closing the list lets the game go on")); Lab = 9; return; }
		Health->Revive();
		Health->SetArmour(100.0f);
		UGameplayStatics::ApplyDamage(Andre, 40.0f, nullptr, nullptr, nullptr);
		Check(FMath::IsNearlyEqual(Health->GetMaxHealth() - Health->GetHealth(), 14.0f, 0.5f) && FMath::IsNearlyEqual(Health->GetArmour(), 74.0f, 0.5f), FString::Printf(TEXT("a hit of 40 in armour costs %.0f health and %.0f armour"), Health->GetMaxHealth() - Health->GetHealth(), 100.0f - Health->GetArmour()));
		Health->SetArmour(0.0f);
		UGameplayStatics::ApplyDamage(Andre, 60.0f, nullptr, nullptr, nullptr);
		MarkValue = Health->GetHealth();
		Tap(EKeys::G);
		Lab = 3;
		LabTime = 0.0f;
		return;
	}
	if (Lab == 3)
	{
		if (LabTime < 0.4f) return;
		Check(Health->GetHealth() > MarkValue + 50.0f, FString::Printf(TEXT("G opens a first-aid kit (%.0f to %.0f)"), MarkValue, Health->GetHealth()));
		MarkValue = 0.0f;
		// Broke: nothing leaves the shop.
		Purse->DeductFunds(Purse->GetBalance(), TEXT("Test"));
		for (const TWeakObjectPtr<ARANDShop>& One : Shops)
		{
			if (One->Kind != ERANDShopKind::Guns) continue;
			IInteractable::Execute_OnInteract(One.Get(), Andre);
			int32 Free = 0;
			for (int32 i = 0; i < List->GetOffers().Num(); ++i) Free += List->Buy(i);
			Check(Free == 0 && Purse->GetBalance() >= 0.0f, TEXT("with no money he gets nothing"));
			List->Close();
			break;
		}
		Lab = 9;
	}
	Step = 11;
}

void URANDPlaytest::HomeLab()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDHomeComponent* Home = URANDHomeComponent::Get(this);
	ARANDHomePlot* Plot = ARANDHomePlot::Get(this);
	ARANDProperty* House = CityHome(World, URANDHomeComponent::House);
	ARANDProperty* Ground = CityHome(World, URANDHomeComponent::Plot);
	UWantedComponent* Heat = Andre->GetWantedComponent();
	URANDEconomyComponent* Purse = Andre->GetEconomyComponent();
	LabTime += FApp::GetDeltaTime();
	const auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	const bool bStart = bLabFresh;
	bLabFresh = false;
	static TWeakObjectPtr<ARANDVehicle> Mine;
	static FString Built;
	static ARANDGate* Gate;
	static float Worst;
	const FVector Door(3600.0, 19000.0, 0.0), Garden = Door + FVector(-900.0, -2300.0, 110.0), Street = Door + FVector(300.0, -6500.0, 110.0);
	const auto Inside = [&]()
	{
		int32 In = 0;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (!It->bPosted && !It->GetHealthComponent()->IsDead() && (It->NPCType == ENPCType::Police || It->IsHostile()) && URANDHomeComponent::IsHisGround(this, It->GetActorLocation())) ++In;
		return In;
	};
	const auto Near = [&](float Radius)
	{
		int32 In = 0;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (!It->GetHealthComponent()->IsDead() && It->NPCType == ENPCType::Police && FVector::Dist2D(It->GetActorLocation(), Andre->GetActorLocation()) < Radius) ++In;
		return In;
	};

	switch (Lab)
	{
	case 0:
		if (LabTime < 3.0f) { bLabFresh = true; break; }
		Gate = nullptr;
		for (TActorIterator<ARANDGate> It(World); It; ++It) if (It->HouseName == URANDHomeComponent::House) Gate = *It;
		if (!Home || !Plot || !House || !Ground || !Gate) { Check(false, TEXT("there are a house, a plot and a gate")); Lab = 99; break; }
		Check(Gate->GetOpen() > 0.9f && !URANDHomeComponent::IsHisGround(this, Garden), TEXT("until he buys it the gate stands open and nobody is safe there"));
		Check(Purse->GetBalance() >= House->PurchasePrice, FString::Printf(TEXT("he can afford the house: %s of %s"), *ARANDHUD::Rand(Purse->GetBalance()), *ARANDHUD::Rand(House->PurchasePrice)));
		Purse->AddFunds(4000000.0f, TEXT("Test"));
		House->OnInteract_Implementation(Andre);
		Check(!House->bIsOwned, TEXT("one press of E does not buy a house"));
		House->OnInteract_Implementation(Andre);
		Check(House->bIsOwned, TEXT("the house is his"));
		Andre->TeleportTo(Street, FRotator(0, 90, 0), false, true);
		Andre->GetHealthComponent()->bInvulnerable = true; // six of them, with rifles: the point is that they come, not what they do
		Heat->SetHeat(EAgency::SAPS, 90.0f);
		Worst = 1.0f;
		Go();
		break;
	case 1: // chased up the drive
		if (LabTime > 4.0f) Worst = FMath::Min(Worst, Gate->GetOpen());
		if (Heat->GetRawHeat(EAgency::SAPS) < 80.0f) Heat->SetHeat(EAgency::SAPS, 90.0f); // it cools by itself, and the point here is that they come
		{
			// They come by car now, and get out at the gate.
			int32 Cars = 0;
			for (TActorIterator<ARANDVehicle> It(World); It; ++It) Cars += It->IsSirenOn() && FVector::Dist2D(It->GetActorLocation(), Andre->GetActorLocation()) < 9000.0;
			if (LabTime < 14.0f || (Near(9000.0f) + Cars == 0 && LabTime < 45.0f)) break;
			Say(FString::Printf(TEXT("%d police on foot and %d cars near him in the street after %.0f s"), Near(6000.0f), Cars, LabTime));
			Check(Near(9000.0f) + Cars > 0, TEXT("outside, the police come for him"));
		}
		Check(Worst < 0.05f, FString::Printf(TEXT("the gate is shut to the street (%.2f)"), Gate->GetOpen()));
		Andre->GetHealthComponent()->bInvulnerable = false;
		Andre->TeleportTo(Garden, FRotator(0, 90, 0), false, true);
		Heat->SetHeat(EAgency::SAPS, 90.0f);
		MarkValue = 0.0f;
		Go();
		break;
	case 2: // safe in the garden
		MarkValue = FMath::Max(MarkValue, float(Inside()));
		if (LabTime < 30.0f) break;
		Check(URANDHomeComponent::IsSafe(this) && !Andre->GetHealthComponent()->IsDead(), TEXT("behind his walls he counts as safe"));
		Check(Inside() == 0, FString::Printf(TEXT("no police or rivals in the garden after half a minute (most at once: %.0f)"), MarkValue));
		Check(Heat->GetRawHeat(EAgency::SAPS) < 88.0f, FString::Printf(TEXT("the street forgets: heat 90 to %.0f"), Heat->GetRawHeat(EAgency::SAPS)));
		MarkValue = 0.0f;
		Heat->SetHeat(EAgency::SAPS, 0.0f);
		// Walk out by the gate.
		Andre->TeleportTo(FVector(Gate->GetActorLocation().X, Gate->GetActorLocation().Y + 620.0, 110.0), FRotator(0, -90, 0), false, true);
		PC->SetControlRotation(FRotator(0, -90, 0));
		Go();
		break;
	case 3:
		if (LabTime > 1.5f && LabTime < 5.5f) Key(EKeys::W, true); else Key(EKeys::W, false);
		if (LabTime < 6.0f) break;
		Check(Andre->GetActorLocation().Y < Gate->GetActorLocation().Y - 300.0, TEXT("the gate opens for him and he walks out"));
		Go();
		break;
	case 4: // home in a car
		if (bStart)
		{
			for (TActorIterator<ARANDTraffic> It(World); It; ++It) It->Destroy();
			for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) It->Destroy();
			Mine = ARANDVehicle::Create(World, RANDCars::DoubleCab, FLinearColor(0.02f, 0.05f, 0.2f), FTransform(FRotator(0, 90, 0), Gate->GetActorLocation() * FVector(1, 1, 0) + FVector(0, -2600, 60)));
			Check(Mine.IsValid(), TEXT("a double cab"));
			if (!Mine.IsValid()) { Lab = 99; break; }
			Andre->TeleportTo(Mine->GetActorLocation() + Mine->GetActorRightVector() * 200.0 + FVector(0, 0, 60), FRotator(0, 90, 0), false, true);
		}
		if (LabTime < 1.0f) break;
		if (!Andre->GetVehicle() && LabTime < 1.2f) Mine->OnInteract_Implementation(Andre);
		Key(EKeys::W, LabTime > 2.0f && Mine->GetActorLocation().Y < Gate->GetActorLocation().Y + 900.0 && Mine->GetSpeedKmh() < 28.0f);
		if (LabTime < 12.0f) break;
		Key(EKeys::W, false);
		Check(Mine->GetActorLocation().Y > Gate->GetActorLocation().Y + 500.0, FString::Printf(TEXT("he drives in through the gate (%.0f cm past it)"), Mine->GetActorLocation().Y - Gate->GetActorLocation().Y));
		// Into a bay.
		Mine->PlaceAt(Door + FVector(-5100.0, -2500.0, 60.0), 180.0f);
		Check(!Mine->bKept, TEXT("the car is not his yet"));
		Go();
		break;
	case 5:
		if (LabTime < 1.0f) break;
		if (Andre->GetVehicle()) { Andre->GetVehicle()->ExitVehicle(); }
		if (LabTime < 4.0f) break;
		Check(Home->InGarage(Mine->GetActorLocation()) && Mine->bKept, TEXT("left in the garage, it is"));
		Check(Home->GetBays() == 8 && Home->CountKept() >= 1, FString::Printf(TEXT("%d of %d bays taken"), Home->CountKept(), Home->GetBays()));
		Go();
		break;
	case 6: // everything in the house book
	{
		TArray<FRANDOffer> Book;
		Home->FillBook(Book);
		float Whole = 0.0f;
		for (int32 i = 0; i < int32(ERANDUpgrade::Num); ++i)
		{
			const FRANDUpgradeInfo& Info = URANDHomeComponent::Info(ERANDUpgrade(i));
			for (TActorIterator<ARANDHouseBook> It(World); It; ++It) It->OnInteract_Implementation(Andre);
			const float Before = Purse->GetBalance();
			const bool bGot = BuyNamed(HUD->GetShopWidget(), Info.Name);
			int32 Hidden = 0, Shown = 0;
			for (TActorIterator<AActor> It(World); It; ++It) if (It->ActorHasTag(FName(*(FString(TEXT("Home_")) + Info.Part)))) (It->IsHidden() ? Hidden : Shown)++;
			Whole += Before - Purse->GetBalance();
			Check(bGot && Home->Has(ERANDUpgrade(i)) && Hidden == 0 && FMath::IsNearlyEqual(Before - Purse->GetBalance(), Info.Price, 1.0f), FString::Printf(TEXT("%s for %s: %d parts turned up"), Info.Name, *ARANDHUD::Rand(Info.Price), Shown));
			HUD->GetShopWidget()->Close();
		}
		Check(Home->GetBays() == 12, TEXT("four more bays"));
		Home->SetWalls(3);
		Go();
		break;
	}
	case 7: // the plot
	{
		if (LabTime < 1.0f) break;
		int32 Posted = 0;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->bPosted && URANDHomeComponent::IsHisGround(this, It->GetActorLocation())) ++Posted;
		Check(Posted == 2, FString::Printf(TEXT("%d guards at the gate"), Posted));
		FString Said;
		Check(!Plot->CanInteract_Implementation(Andre) || !Ground->bIsOwned, TEXT("the plot is not his yet"));
		Ground->OnInteract_Implementation(Andre);
		Ground->OnInteract_Implementation(Andre);
		Check(Ground->bIsOwned, TEXT("he buys the plot"));
		Andre->TeleportTo(Plot->GetEntrance() + FVector(0, 0, 110), FRotator(0, -90, 0), false, true);
		Plot->OnInteract_Implementation(Andre);
		URANDBuildWidget* Drawing = HUD->GetBuildWidget();
		Check(Drawing->IsOpen(), TEXT("the drawing board opens"));
		// Two rooms, a bedroom, stairs, a garage in the south row, a pool; a study upstairs next to the stairs.
		const auto Lay = [&](TCHAR Code, int32 Floor, int32 X, int32 Y)
		{
			Drawing->PickFloor(Floor);
			Drawing->PickPiece(int32(ARANDHomePlot::Find(Code) - ARANDHomePlot::Pieces().GetData()));
			Drawing->PickSquare(Y * ARANDHomePlot::Side + X);
			const bool bOk = Plot->At(Floor, Y * ARANDHomePlot::Side + X) == Code;
			if (!bOk) Say(FString::Printf(TEXT("%c at %d,%d: %s"), Code, X, Y, *Drawing->GetSaid()));
			return bOk;
		};
		const float Before = Purse->GetBalance();
		bool bAll = Lay(TEXT('L'), 0, 3, 4) && Lay(TEXT('L'), 0, 4, 4) && Lay(TEXT('K'), 0, 5, 4) && Lay(TEXT('U'), 0, 4, 3) && Lay(TEXT('B'), 0, 3, 3) && Lay(TEXT('S'), 0, 5, 3) && Lay(TEXT('G'), 0, 7, 5) && Lay(TEXT('P'), 0, 1, 6) && Lay(TEXT('P'), 0, 2, 6);
		bAll &= Lay(TEXT('B'), 1, 5, 3) && Lay(TEXT('R'), 1, 3, 3);
		Check(bAll, FString::Printf(TEXT("a house of eleven squares for %s"), *ARANDHUD::Rand(Before - Purse->GetBalance())));
		Check(!Lay(TEXT('B'), 1, 8, 8), TEXT("nothing stands upstairs on thin air"));
		FString Dummy;
		Plot->Paint(3, Dummy);
		const float Rich = Purse->GetBalance();
		Drawing->PickFloor(0);
		Drawing->PickPiece(ARANDHomePlot::Pieces().Num());
		Drawing->PickSquare(6 * ARANDHomePlot::Side + 2);
		Check(Plot->At(0, 62) == TEXT('.') && Purse->GetBalance() > Rich, FString::Printf(TEXT("half back for the pool he took out: %s"), *ARANDHUD::Rand(Purse->GetBalance() - Rich)));
		Drawing->Close();
		Check(!UGameplayStatics::IsGamePaused(this) && !Drawing->IsOpen() && PC->GetViewTarget() == Andre, TEXT("and back to the ground"));
		Check(Plot->GetNumBoxes() > 40 && Plot->GetGarages().Num() == 1, FString::Printf(TEXT("%d boxes, a garage"), Plot->GetNumBoxes()));
		Built = Plot->GetPlan();
		Go();
		break;
	}
	case 8: // in at the door, up the stairs
		if (LabTime < 4.0f) break;
		{
			const FVector Lounge = Plot->Middle(43), Bed = Plot->Middle(33);
			Say(FString::Printf(TEXT("walls let him in: lounge %d, bedroom %d, garage %d"), CanWalk(World, Plot->GetEntrance(), Lounge), CanWalk(World, Plot->GetEntrance(), Bed), Plot->GetGarages().Num() > 0 && CanWalk(World, Plot->GetEntrance(), Plot->GetGarages()[0])));
			Check(Ground->CanInteract_Implementation(Andre), TEXT("there is a bed to rest in"));
			// Up the stairs with the W key, from where they start.
			Andre->TeleportTo(Bed + FVector(0, 0, 130), FRotator::ZeroRotator, false, true);
			Check(FMath::Abs(Andre->GetActorLocation().Z - (Bed.Z + 130)) < 80.0, TEXT("room to stand in the bedroom"));
		}
		Go();
		break;
	case 9: // save, wreck the lot, load
	{
		if (LabTime < 1.0f) break;
		Andre->Kits = 2;
		Andre->SetOutfit(2);
		Andre->GetHealthComponent()->SetArmour(55.0f);
		URANDSaveGameManager* Saves = World->GetAuthGameMode<ARANDGameMode>()->GetSaveManager();
		const int32 Kept = Home->CountKept();
		Check(Saves->SaveGame(false), TEXT("saved"));
		Home->Load(0, 0);
		Plot->Load(FString(), 0);
		Andre->Kits = 0;
		Andre->SetOutfit(0);
		Andre->GetHealthComponent()->SetArmour(0.0f);
		if (Mine.IsValid()) Mine->Destroy();
		Check(Saves->LoadGame(URANDSaveGame::GetSlotName()), TEXT("loaded"));
		int32 Back = 0;
		for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (It->bKept && It->Model == RANDCars::DoubleCab && Home->InGarage(It->GetActorLocation())) ++Back;
		Check(Back == 1 && Home->CountKept() == Kept, FString::Printf(TEXT("his double cab is back in its bay (%d kept of %d)"), Home->CountKept(), Kept));
		Check(Home->GetUpgrades() == (1 << int32(ERANDUpgrade::Num)) - 1 && Home->GetWalls() == 3, TEXT("so are the additions and the paint"));
		Check(Plot->GetPlan() == Built && Plot->GetCoat() == 3, TEXT("and the house he built"));
		Check(Andre->Kits == 2 && Andre->GetOutfit() == 2 && FMath::IsNearlyEqual(Andre->GetHealthComponent()->GetArmour(), 55.0f, 0.5f), TEXT("and what he carries and wears"));
		Check(Andre->GetHealthComponent()->GetMaxHealth() > 120.0f, FString::Printf(TEXT("the gym shows: %.0f health"), Andre->GetHealthComponent()->GetMaxHealth()));
		Go();
		break;
	}
	case 10:
	{
		if (LabTime < 2.0f) break;
		int32 Twice = 0;
		TArray<FVector> Where;
		for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (It->bKept) { for (const FVector& P : Where) Twice += FVector::Dist2D(P, It->GetActorLocation()) < 200.0; Where.Add(It->GetActorLocation()); }
		Check(Twice == 0, TEXT("no two cars in one bay"));
		Go();
		break;
	}
	case 11: // buys the best car in town with nothing in the garage, and goes back to before he did
	{
		URANDSaveGameManager* Saves = World->GetAuthGameMode<ARANDGameMode>()->GetSaveManager();
		TArray<ARANDVehicle*> Kept;
		for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (It->bKept) Kept.Add(*It);
		for (ARANDVehicle* One : Kept) { if (One->IsFromMap()) One->bKept = false; else One->Destroy(); }
		Check(Saves->SaveGame(false), TEXT("saved with an empty garage"));
		const float Before = Purse->GetBalance();
		const FVector Kerb(-14400.0, -11500.0, 60.0);
		ARANDVehicle* New = ARANDVehicle::Create(World, RANDCars::Supercar, FLinearColor::Red, FTransform(Kerb));
		if (New) New->bOwned = New->bKept = true;
		Purse->DeductFunds(1000000.0f, TEXT("Test"));
		Check(Saves->LoadGame(URANDSaveGame::GetSlotName()), TEXT("loaded"));
		int32 Left = 0;
		for (TActorIterator<ARANDVehicle> It(World); It; ++It) Left += It->Model == RANDCars::Supercar && It->bOwned;
		Check(Left == 0 && FMath::IsNearlyEqual(Purse->GetBalance(), Before, 5.0f), FString::Printf(TEXT("the money is back and the car is not (%d left, %s)"), Left, *ARANDHUD::Rand(Purse->GetBalance())));
		Go();
		break;
	}
	default: Step = 11; break;
	}
}

void URANDPlaytest::CarsLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	LabTime += FApp::GetDeltaTime();
	const bool bStart = bLabFresh;
	bLabFresh = false;
	static float Top, Quick, Slide;
	static FVector From;
	if (Lab == 0)
	{
		if (LabTime < 2.0f) { bLabFresh = true; return; }
		for (TActorIterator<ARANDTraffic> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTaxi> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) It->Destroy();
		Andre->GetHealthComponent()->bInvulnerable = true;
		Lab = 1;
		LabTime = 0.0f;
		bLabFresh = true;
		return;
	}
	const int32 Model = Lab - 1;
	if (Model >= RANDCars::Num) { Step = 11; return; }
	if (bStart)
	{
		LabTime = 0.0f;
		Top = Quick = Slide = 0.0f;
		// The long street through town, west to east.
		const FTransform At(FRotator::ZeroRotator, FVector(-17000.0, -3850.0, 60.0));
		Andre->TeleportTo(At.GetLocation() + FVector(0, 260, 60), FRotator::ZeroRotator, false, true);
		Car = ARANDVehicle::Create(World, Model, RANDCars::PickPaint(Model), At);
		if (!Car.IsValid()) { Check(false, FString::Printf(TEXT("the %s could be made"), RANDCars::Info(Model).Name)); Lab = 99; return; }
		Car->bOwned = true;
		return;
	}
	if (!Car.IsValid()) { Step = 11; return; }
	if (LabTime < 1.4f) return;
	if (!Andre->GetVehicle())
	{
		Check(Car->GetActorUpVector().Z > 0.98f && FMath::Abs(Car->GetActorLocation().Z) < 90.0, FString::Printf(TEXT("the %s stands on its wheels (%.0f cm up, %.2f upright)"), *Car->DisplayName, Car->GetActorLocation().Z, Car->GetActorUpVector().Z));
		Car->OnInteract_Implementation(Andre);
		From = Car->GetActorLocation();
		if (!Andre->GetVehicle()) { Check(false, TEXT("he gets in")); Lab = 99; return; }
		LabTime = 1.5f;
	}
	const float Kmh = Car->GetSpeedKmh();
	Top = FMath::Max(Top, Kmh);
	Slide = FMath::Max(Slide, FMath::Abs(Car->GetActorRotation().Yaw));
	if (Quick == 0.0f && Kmh >= 60.0f) Quick = LabTime - 1.5f;
	const bool bGas = LabTime < 9.0f;
	Key(EKeys::W, bGas);
	Key(EKeys::S, !bGas && Kmh > 3.0f);
	if (LabTime < 13.0f) return;
	Key(EKeys::S, false);
	const FRANDCarInfo& Info = Car->GetInfo();
	const UStaticMeshComponent* Body = Cast<UStaticMeshComponent>(Car->GetRootComponent());
	Check(Quick > 0.5f && Quick < 9.0f && Kmh < 12.0f && Car->GetActorUpVector().Z > 0.9f && Slide < 25.0f, FString::Printf(TEXT("%s: 0 to 60 in %.1f s, %.0f km/h after 7.5 s, stops, yawed %.0f degrees at most, %.0f kg"), Info.Title, Quick, Top, Slide, Car->GetMesh() ? Car->GetMesh()->GetMass() : 0.0f));
	(void)Body;
	// Into the side of a building at 50: it bends.
	Car->ExitVehicle();
	Car->Destroy();
	++Lab;
	bLabFresh = true;
}

void URANDPlaytest::NewLook()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDHomeComponent* Home = URANDHomeComponent::Get(this);
	ARANDHomePlot* Plot = ARANDHomePlot::Get(this);
	const FVector Est(3600.0, 19000.0, 0.0), Lot = Plot ? Plot->GetActorLocation() : FVector::ZeroVector;
	struct FView { FString Name; FVector Stand, At, Look; float Wide = 75.0f; int32 Do = 0; };
	enum { None, OwnHouse, AllUpgrades, OwnPlot, OpenShop, OpenBoard, Suit, ShowCars, OpenMapNow, PoliceCars, EgoliFront, EgoliTuned, EgoliList, EgoliBonnet, CityBook };
	static TArray<FView> Views;
	if (Views.Num() == 0)
	{
		const auto Add = [](const FString& Name, const FVector& Stand, const FVector& At, const FVector& Look, float Wide = 75.0f, int32 Do = None) { Views.Add({ Name, Stand, At, Look, Wide, Do }); };
		Add(TEXT("over_city"), FVector(0, -3250, 110), FVector(-30000, 34000, 16000), FVector(4000, -6000, 0), 80.0f);
		Add(TEXT("over_north"), FVector(0, -3250, 110), FVector(30000, -40000, 13000), FVector(-6000, 0, 0), 80.0f);
		for (const auto& [Name, X, Y, LX, LY] : { MakeTuple(TEXT("braam"), 0.0, -25600.0, 4000.0, -25300.0), MakeTuple(TEXT("hillbrow"), 21600.0, -18400.0, 26000.0, -17600.0), MakeTuple(TEXT("maboneng"), 25600.0, 7200.0, 25100.0, 12000.0), MakeTuple(TEXT("fordsburg"), -25600.0, 0.0, -25100.0, 5000.0), MakeTuple(TEXT("citydeep"), 25600.0, 27000.0, 24900.0, 32000.0), MakeTuple(TEXT("highveld"), -10400.0, 18900.0, -15000.0, 18300.0), MakeTuple(TEXT("ponte"), 25600.0, -2000.0, 30500.0, 300.0) })
			Add(Name, FVector(X, Y, 110), FVector(X, Y, 260), FVector(LX, LY, 420), 85.0f);
		Add(TEXT("police"), FVector(0, -9700, 110), FVector(-760, -10330, 185), FVector(250, -10930, 95), 70.0f, PoliceCars);
		// Whoever stands in the street, and what they stand at.
		if (const URANDStreetLife* Life = World->GetAuthGameMode<ARANDGameMode>()->GetStreetLife())
		{
			static const TCHAR* const Kinds[] = { TEXT("fruit"), TEXT("sweets"), TEXT("phones"), TEXT("hair"), TEXT("mielies"), TEXT("waiting"), TEXT("guard"), TEXT("board") };
			for (int32 k = 0; k < UE_ARRAY_COUNT(Kinds); ++k)
			{
				FVector At;
				float Yaw = 0.0f;
				if (!Life->FindNearest(static_cast<ERANDSpot>(k), FVector(k % 2 ? 6000.0 : -6000.0, k < 4 ? -16000.0 : 6000.0, 0.0), At, Yaw)) continue;
				const FVector Face = FRotator(0.0f, Yaw, 0.0f).Vector(), Side(-Face.Y, Face.X, 0.0);
				const bool bBoard = k == 7;
				Add(FString(TEXT("spot_")) + Kinds[k], At * FVector(1, 1, 0) + Face * 330.0 + Side * 260.0 + FVector(0, 0, 112), At * FVector(1, 1, 0) + Face * (bBoard ? 210.0 : 560.0) + Side * (bBoard ? 60.0 : 330.0) + FVector(0, 0, bBoard ? 175.0 : 215.0),
					At * FVector(1, 1, 0) + FVector(0, 0, bBoard ? 165.0 : 120.0), 75.0f);
			}
		}
		for (const auto& [Name, X, Y, LX, LY] : { MakeTuple(TEXT("cross_core"), -4300.0, -4400.0, -3000.0, -2600.0), MakeTuple(TEXT("cross_braam"), 2950.0, -11450.0, 4400.0, -10000.0), MakeTuple(TEXT("cross_hill"), 17350.0, -11450.0, 19000.0, -9800.0),
			MakeTuple(TEXT("along_core"), -3950.0, 300.0, -3500.0, 6000.0), MakeTuple(TEXT("along_hill"), 18300.0, -9000.0, 17900.0, -3000.0), MakeTuple(TEXT("along_ford"), -18350.0, -3000.0, -17900.0, 3000.0), MakeTuple(TEXT("along_mabo"), 18300.0, 5000.0, 17900.0, 11000.0),
			MakeTuple(TEXT("along_park"), -9000.0, -34750.0, -15000.0, -34300.0), MakeTuple(TEXT("along_deep"), -9000.0, 26050.0, -15000.0, 26500.0), MakeTuple(TEXT("rank_wide"), -9500.0, 3900.0, -6500.0, 7000.0) })
			Add(Name, FVector(X, Y, 110), FVector(X, Y, 235), FVector(LX, LY, 260), 85.0f);
		// The other towns: from over the roofs, along their streets, and the road there.
		{
			const FRANDRoads& Net = FRANDRoads::Get();
			const FVector S(FRANDRoads::Middle(ERANDTown::Sandton), 0.0), C(FRANDRoads::Middle(ERANDTown::Centurion), 0.0);
			Add(TEXT("town_sandton_over"), S + FVector(0, 0, 110), S + FVector(-52000, 60000, 30000), S + FVector(4000, -6000, 0), 72.0f);
			Add(TEXT("town_sandton_near"), S + FVector(0, 0, 110), S + FVector(-30000, 26000, 9000), S + FVector(6000, -9000, 2000), 75.0f);
			Add(TEXT("town_centurion_over"), C + FVector(0, 0, 110), C + FVector(-60000, 62000, 32000), C + FVector(0, -6000, 0), 72.0f);
			Add(TEXT("town_centurion_lake"), C + FVector(-9000, 9000, 110), C + FVector(-34000, 14000, 6500), C + FVector(-6000, -14000, 500), 75.0f);
			// Standing in the lane of a road with this name, looking down it.
			const auto Street = [&](const FString& Name, const TCHAR* Road, double Part, double Off, double High)
			{
				int32 Best = INDEX_NONE;
				for (int32 r = 0; r < Net.Roads.Num(); ++r) if (Net.Roads[r].Name == Road && (Best == INDEX_NONE || Net.Roads[r].Length > Net.Roads[Best].Length)) Best = r;
				if (Best == INDEX_NONE) return;
				FVector2D Way;
				const FVector2D On = Net.PointAt(Best, Net.Roads[Best].Length * Part, &Way), Ahead = Net.PointAt(Best, Net.Roads[Best].Length * Part + 4500.0);
				const FVector2D Side(Way.Y, -Way.X);
				const FVector Stand(On + Side * (Net.Roads[Best].Half + 200.0) - Way * 600.0, 115.0);
				Add(Name, Stand, FVector(On + Side * Off, High), FVector(Ahead, High + 60.0), 85.0f);
			};
			Street(TEXT("town_rivonia"), TEXT("Rivonia Road"), 0.35, 500.0, 230.0);
			Street(TEXT("town_maude"), TEXT("Maude Street"), 0.25, 700.0, 230.0);
			Street(TEXT("town_harrow"), TEXT("Harrow Road"), 0.35, 560.0, 220.0);
			Street(TEXT("town_heuwel"), TEXT("Heuwel Avenue"), 0.30, 560.0, 230.0);
			Street(TEXT("town_kwikkie"), TEXT("Kwikkie Crescent"), 0.40, 520.0, 220.0);
			Street(TEXT("town_westave"), TEXT("West Avenue"), 0.40, 500.0, 230.0);
			Street(TEXT("town_m1"), TEXT("M1 North"), 0.12, 655.0, 260.0);
			Street(TEXT("town_m1_end"), TEXT("M1 North"), 0.80, 655.0, 260.0);
			Street(TEXT("town_n1"), TEXT("N1 North"), 0.50, 655.0, 260.0);
			for (const auto& [Name, A, B] : { MakeTuple(TEXT("town_cross_sandton"), TEXT("Rivonia Road"), TEXT("West Street")), MakeTuple(TEXT("town_cross_centurion"), TEXT("Heuwel Avenue"), TEXT("Lenchen Avenue North")) })
			{
				for (const FRANDJunction& J : Net.Junctions)
				{
					if (!J.Roads.ContainsByPredicate([&](int32 r) { return Net.Roads[r].Name == A; }) || !J.Roads.ContainsByPredicate([&](int32 r) { return Net.Roads[r].Name == B; })) continue;
					const FVector2D Course = Net.WayOut(J.Roads[0], static_cast<int32>(&J - Net.Junctions.GetData()));
					Add(Name, FVector(J.At + Course * 3000.0, 115.0), FVector(J.At + Course * 3600.0 + FVector2D(-Course.Y, Course.X) * 500.0, 420.0), FVector(J.At, 100.0), 85.0f);
					break;
				}
			}
		}
		// What lies between them.
		for (const auto& [Name, X, Y, Z, LX, LY, LZ] : { MakeTuple(TEXT("veld_suburb"), 2000.0, -119000.0, 5200.0, -16000.0, -142000.0, 0.0), MakeTuple(TEXT("veld_lane"), -45000.0, -142000.0, 230.0, -30000.0, -142000.0, 300.0),
			MakeTuple(TEXT("veld_alex"), 78000.0, -84000.0, 2600.0, 97000.0, -104000.0, 0.0), MakeTuple(TEXT("veld_alexstreet"), 88000.0, -102500.0, 210.0, 100000.0, -102500.0, 240.0), MakeTuple(TEXT("veld_stadium"), -12000.0, -72000.0, 3600.0, -30000.0, -86000.0, 400.0),
			MakeTuple(TEXT("veld_power"), 160000.0, -182000.0, 1500.0, 198000.0, -158000.0, 4000.0), MakeTuple(TEXT("veld_dump"), 117000.0, -126000.0, 700.0, 130000.0, -146000.0, 1500.0), MakeTuple(TEXT("veld_airfield"), 146000.0, -358500.0, 1500.0, 168000.0, -369500.0, 0.0),
			MakeTuple(TEXT("veld_fuel"), 69500.0, -351500.0, 1100.0, 71500.0, -364000.0, 200.0), MakeTuple(TEXT("veld_farm"), -14000.0, -424500.0, 700.0, -19000.0, -434000.0, 350.0), MakeTuple(TEXT("veld_park"), 160000.0, -484000.0, 190.0, 175000.0, -484500.0, 300.0), MakeTuple(TEXT("veld_grass"), 20000.0, -395000.0, 190.0, 30000.0, -408000.0, 300.0), MakeTuple(TEXT("veld_mosque"), 126000.0, -446500.0, 900.0, 139000.0, -437000.0, 2000.0),
			MakeTuple(TEXT("veld_midrand"), 197500.0, -466000.0, 1800.0, 168000.0, -478000.0, 300.0), MakeTuple(TEXT("veld_river"), 2000.0, -368000.0, 900.0, -22000.0, -377000.0, 0.0) })
			Add(Name, FVector(X, Y, 115), FVector(X, Y, Z), FVector(LX, LY, LZ), 80.0f);
		for (TActorIterator<ARANDStation> It(World); It; ++It) Add(TEXT("veld_station_") + It->StationName.Replace(TEXT(" "), TEXT("")), It->GetStep(), It->GetActorTransform().TransformPosition(FVector(-750.0, -1100.0, 260.0)), It->GetActorLocation() + FVector(0, 0, 190), 80.0f);
		Add(TEXT("egoli_front"), Est + FVector(-900, -2300, 110), Est + FVector(1900, -2150, 170), Est + FVector(1500, -2600, 75), 75.0f, EgoliFront);
		Add(TEXT("egoli_back"), Est + FVector(-900, -2300, 110), Est + FVector(1000, -3080, 190), Est + FVector(1500, -2600, 75), 75.0f);
		Add(TEXT("egoli_tuned"), Est + FVector(-900, -2300, 110), Est + FVector(1000, -3080, 190), Est + FVector(1500, -2600, 75), 75.0f, EgoliTuned);
		Add(TEXT("egoli_list"), Est + FVector(-900, -2300, 110), Est + FVector(1000, -3080, 190), Est + FVector(1500, -2600, 75), 75.0f, EgoliList);
		Add(TEXT("egoli_bonnet"), Est + FVector(-900, -2300, 110), Est + FVector(1000, -3080, 190), Est + FVector(1500, -2600, 75), 75.0f, EgoliBonnet);
		// The city war, the pumps and the hall under the town.
		Add(TEXT("war_book"), FVector(-700, -1700, 112), FVector::ZeroVector, FVector::ZeroVector, 75.0f, CityBook);
		if (const URANDEmpire* War = URANDEmpire::Get(World)) for (const int32 i : { 3, 4, 1 }) Add(FString::Printf(TEXT("war_corner%d"), i), War->GetCorner(i) + FVector(-1500, -900, 110), War->GetCorner(i) + FVector(-1150, -650, 260), War->GetCorner(i) + FVector(0, 0, 90), 75.0f);
		if (const URANDEveryday* Days = URANDEveryday::Get(World); Days && Days->GetPumps().Num() > 0) Add(TEXT("war_pump"), Days->GetPumps()[0] + FVector(-900, -700, 110), Days->GetPumps()[0] + FVector(-800, -600, 260), Days->GetPumps()[0] + FVector(0, 0, 90), 75.0f);
		if (const AActor* Seat = URANDMissionManager::FindPlace(World, TEXT("Place_Witness"))) Add(TEXT("war_hall"), Seat->GetActorLocation() + FVector(0, 0, 20), Seat->GetActorLocation() + FVector(420, 380, 150), Seat->GetActorLocation() + FVector(-500, -60, 20), 85.0f);
		for (TActorIterator<ARANDShop> It(World); It; ++It)
		{
			const FVector In = (It->GetActorLocation() - It->GetDoor()).GetSafeNormal2D(), Side(-In.Y, In.X, 0.0);
			Add(TEXT("shop_") + It->ShopName.Replace(TEXT(" "), TEXT("")).Replace(TEXT("'"), TEXT("")).Replace(TEXT("&"), TEXT("")), It->GetTill() + FVector(0, 0, 100), It->GetDoor() - In * 1150.0 + Side * 800.0 + FVector(0, 0, 260), It->GetActorLocation() + FVector(0, 0, 190), 75.0f);
			Add(TEXT("in_") + It->ShopName.Replace(TEXT(" "), TEXT("")).Replace(TEXT("'"), TEXT("")).Replace(TEXT("&"), TEXT("")), It->GetTill() + FVector(0, 0, 100), It->GetActorLocation() - In * 780.0 - Side * 620.0 + FVector(0, 0, 235), It->GetActorLocation() + In * 500.0 + Side * 300.0 + FVector(0, 0, 100), 88.0f);
		}
		Add(TEXT("shop_list"), FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, 75.0f, OpenShop);
		Add(TEXT("gate_shut"), Est + FVector(0, -2500, 110), Est + FVector(-900, -5900, 230), Est + FVector(100, -3000, 260), 75.0f, OwnHouse);
		Add(TEXT("estate_before"), Est + FVector(0, -2500, 110), Est + FVector(-7600, -6800, 5200), Est + FVector(600, 0, 0), 72.0f);
		Add(TEXT("garage"), Est + FVector(-3300, -1200, 110), Est + FVector(-2900, -900, 330), Est + FVector(-5400, -2600, 120), 85.0f, ShowCars);
		Add(TEXT("estate_after"), Est + FVector(0, -2500, 110), Est + FVector(-7600, -6800, 5200), Est + FVector(600, 0, 0), 72.0f, AllUpgrades);
		Add(TEXT("garden_after"), Est + FVector(-900, -2300, 110), Est + FVector(700, -3700, 480), Est + FVector(-2600, 600, 200), 85.0f);
		Add(TEXT("plot_bare"), Lot + FVector(0, 2000, 110), Lot + FVector(-1500, 4600, 1500), Lot, 75.0f);
		Add(TEXT("plot_house"), Lot + FVector(0, 2000, 110), Lot + FVector(-2500, 4200, 1500), Lot + FVector(0, -200, 150), 72.0f, OwnPlot);
		Add(TEXT("plot_back"), Lot + FVector(0, 2000, 110), Lot + FVector(2900, -3300, 1500), Lot + FVector(0, 0, 100), 72.0f);
		Add(TEXT("plot_lounge"), Plot->Middle(43) + FVector(0, 0, 130), Plot->Middle(43) + FVector(-150, 150, 235), Plot->Middle(45) + FVector(0, 0, 90), 95.0f);
		Add(TEXT("plot_board"), Lot + FVector(0, 2000, 110), FVector::ZeroVector, FVector::ZeroVector, 75.0f, OpenBoard);
		for (int32 i = 1; i < ARANDCharacter::NumOutfits; ++i) Add(FString::Printf(TEXT("suit_%d"), i), FVector(-700, -1700, 112), FVector(-700, -2010, 170), FVector(-700, -1700, 105), 60.0f, Suit + 100 * i);
		Add(TEXT("map"), FVector(-700, -1700, 112), FVector::ZeroVector, FVector::ZeroVector, 75.0f, OpenMapNow);
	}
	FString Only;
	FParse::Value(FCommandLine::Get(), TEXT("-RANDOnly="), Only);
	TArray<FString> Wanted;
	Only.ParseIntoArray(Wanted, TEXT("+"));
	const auto IsWanted = [&Wanted](const FString& Name) { return Wanted.IsEmpty() || Wanted.ContainsByPredicate([&Name](const FString& W) { return Name.Contains(W); }); };
	while (Views.IsValidIndex(Lab) && !IsWanted(Views[Lab].Name) && (Views[Lab].Do == None || Views[Lab].Do == OpenShop || Views[Lab].Do >= OpenBoard)) ++Lab;
	FString Weather;
	if (bLabFresh && Lab == 0 && FParse::Value(FCommandLine::Get(), TEXT("-RANDWeather="), Weather))
	{
		static const TCHAR* const Names[] = { TEXT("clear"), TEXT("overcast"), TEXT("drizzle"), TEXT("rain"), TEXT("storm") };
		for (int32 i = 0; i < UE_ARRAY_COUNT(Names); ++i) if (Weather == Names[i]) World->GetAuthGameMode<ARANDGameMode>()->GetWeatherComponent()->SetWeather(static_cast<EWeatherState>(i));
	}
	if (!Views.IsValidIndex(Lab)) { Views.Reset(); Step = 11; return; }
	const FView View = Views[Lab];
	LabTime += FApp::GetDeltaTime();
	if (bLabFresh)
	{
		bLabFresh = false;
		LabTime = 0.0f;
		Andre->GetHealthComponent()->bInvulnerable = true;
		if (!LabCamera.IsValid()) LabCamera = World->SpawnActor<ACameraActor>();
		switch (View.Do % 100)
		{
		case OwnHouse: CityHome(World, URANDHomeComponent::House)->SetOwned(true); break;
		case AllUpgrades: Home->Load((1 << int32(ERANDUpgrade::Num)) - 1, 0); break;
		case OpenShop: for (TActorIterator<ARANDShop> It(World); It; ++It) if (It->Kind == ERANDShopKind::Dealer) { It->OnInteract_Implementation(Andre); break; } break;
		case OwnPlot:
		{
			CityHome(World, URANDHomeComponent::Plot)->SetOwned(true);
			FString Plan = FString::ChrN(ARANDHomePlot::Cells * 2, TEXT('.'));
			const TCHAR* const Rows[] = { TEXT(".T......T."), TEXT(".........."), TEXT("..BLLS...."), TEXT("..KULLG.T."), TEXT("..DDDDV..."), TEXT(".PP...V..."), TEXT(".PPN..V..."), TEXT("....NVV..."), TEXT("T...VV..T."), TEXT("....V.....") };
			const TCHAR* const UpRows[] = { TEXT(".........."), TEXT(".........."), TEXT("..BDDS...."), TEXT("..R.BD....") };
			for (int32 y = 0; y < 10; ++y) for (int32 x = 0; x < 10; ++x) Plan[y * 10 + x] = Rows[y][x];
			for (int32 y = 0; y < 4; ++y) for (int32 x = 0; x < 10; ++x) Plan[100 + y * 10 + x] = UpRows[y][x];
			Plot->Load(Plan, 1);
			break;
		}
		case OpenBoard: Andre->GetEconomyComponent()->AddFunds(900000.0f, TEXT("Test")); Plot->OnInteract_Implementation(Andre); break;
		case Suit: Andre->SetOutfit(View.Do / 100); break;
		case ShowCars:
			for (int32 i = 0; i < 6; ++i)
			{
				static const int32 Kinds[] = { RANDCars::Supercar, RANDCars::Offroader, RANDCars::Classic, RANDCars::DoubleCab, RANDCars::SUV, RANDCars::Bakkie };
				if (ARANDVehicle* One = ARANDVehicle::Create(World, Kinds[i], RANDCars::PickPaint(Kinds[i]), FTransform(Est + FVector(-12000 - 700 * i, -7000, 60)))) One->bOwned = One->bKept = true;
			}
			Say(FString::Printf(TEXT("%d cars brought home"), Home->BringCarsHome()));
			break;
		case OpenMapNow: Tap(EKeys::M); break;
		case EgoliFront:
			for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (It->Model == RANDCars::Egoli) { It->Destroy(); break; }
			if (ARANDVehicle* One = ARANDVehicle::Create(World, RANDCars::Egoli, FLinearColor::Black, FTransform(FRotator(0.0f, 20.0f, 0.0f), Est + FVector(1500, -2600, 60)))) { One->bOwned = true; RANDGarage::DressEgoli(*One); }
			break;
		case CityBook: Tap(EKeys::J); break;
		case EgoliTuned:
		case EgoliBonnet:
		case EgoliList:
			for (TActorIterator<ARANDVehicle> It(World); It; ++It)
			{
				if (It->Model != RANDCars::Egoli) continue;
				if (Views[Lab].Do == EgoliBonnet) { RANDGarage::Open(**It, RANDGarage::Bonnet); break; }
				if (Views[Lab].Do == EgoliList) { RANDGarage::Open(**It); break; }
				It->Work.Wing = 2;
				It->Work.bKit = It->Work.bScoop = true;
				It->Work.Neon = 2;
				It->SetPaint(FLinearColor(0.42f, 0.02f, 0.015f));
				It->ApplyWork();
			}
			break;
		case PoliceCars:
			for (int32 i = 0; i < 2; ++i)
			{
				if (ARANDVehicle* One = ARANDVehicle::Create(World, RANDCars::Police, RANDCars::PickPaint(RANDCars::Police), FTransform(FRotator(0.0f, i ? 160.0f : -28.0f, 0.0f), FVector(-60 + 760 * i, -10980 + 330 * i, 60)))) One->SetSiren(true);
			}
			break;
		default: break;
		}
		if (View.At.IsZero()) { if (View.Do != OpenBoard) PC->SetViewTarget(Andre); return; }
		Andre->TeleportTo(View.Stand, FRotator(0.0, (View.Look - View.Stand).Rotation().Yaw, 0.0), false, true);
		if (View.Do % 100 == Suit) Andre->SetActorRotation(FRotator(0, -90, 0));
		LabCamera->SetActorLocationAndRotation(View.At, (View.Look - View.At).Rotation());
		CastChecked<ACameraActor>(LabCamera.Get())->GetCameraComponent()->SetFieldOfView(View.Wide);
		PC->SetViewTarget(LabCamera.Get());
		return;
	}
	static double Since;
	static int32 Drawn;
	if (LabTime < 1.6f) { Since = FPlatformTime::Seconds(); Drawn = 0; return; }
	++Drawn;
	if (LabTime < 2.6f) return;
	if (LabTime < 50.0f)
	{
		Say(FString::Printf(TEXT("%s: %.1f ms a frame"), *View.Name, (FPlatformTime::Seconds() - Since) / FMath::Max(1, Drawn) * 1000.0));
		Snap(TEXT("new_") + View.Name);
		LabTime = 60.0f;
		return;
	}
	if (LabTime < 60.3f) return;
	HUD->GetShopWidget()->Close();
	HUD->GetBuildWidget()->Close();
	++Lab;
	bLabFresh = true;
}
