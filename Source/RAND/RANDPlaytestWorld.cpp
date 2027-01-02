// Copyright Fortitudo Studio. All Rights Reserved.

// "world": what there is to see, find and do between missions, and the war for the city: every
// happening from beginning to end, a corner taken, held and lost, a day's income, and the save.

#include "RANDPlaytest.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDDriver.h"
#include "RANDEmpire.h"
#include "RANDGameMode.h"
#include "RANDNavigator.h"
#include "RANDOpenWorld.h"
#include "RANDSaveGame.h"
#include "RANDSaveGameManager.h"
#include "RANDShopWidget.h"
#include "RANDVehicle.h"
#include "TimeComponent.h"
#include "WantedComponent.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/App.h"

void URANDPlaytest::WorldLab()
{
	static double Ran = 0.0;
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	URANDOpenWorld* Life = URANDOpenWorld::Get(this);
	URANDEmpire* City = URANDEmpire::Get(this);
	if (!Andre || !Life || !City) return;
	LabTime += FApp::GetDeltaTime();
	const bool bStart = bLabFresh;
	bLabFresh = false;
	const auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	static TWeakObjectPtr<ARANDVehicle> Ride;
	static float Money, First;
	static int32 Count;
	static FVector From;
	URANDEconomyComponent* Bank = Andre->GetEconomyComponent();
	const auto Put = [&](const FVector& At) { Andre->TeleportTo(FVector(At.X, At.Y, FMath::Max(At.Z, 0.0) + 120.0), FRotator::ZeroRotator, false, true); };
	const auto Drive = [&](const FVector& At, float Yaw)
	{
		if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle();
		if (Ride.IsValid()) Ride->Destroy();
		Ride = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor::White, FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(At.X, At.Y, 60.0)));
		if (!Ride.IsValid()) return false;
		Ride->bOwned = true;
		Andre->TeleportTo(FVector(At.X, At.Y, 160.0) + FRotator(0.0f, Yaw + 90.0f, 0.0f).Vector() * 300.0, FRotator::ZeroRotator, false, true);
		Ride->OnInteract_Implementation(Andre);
		return Andre->GetVehicle() == Ride.Get();
	};
	const auto OnFoot = [&]() { if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle(); if (Ride.IsValid()) Ride->Destroy(); };
	const auto KillAll = [&]() { for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : City->GetFoes()) if (One.IsValid() && !One->GetHealthComponent()->IsDead()) UGameplayStatics::ApplyDamage(One.Get(), 1000.0f, nullptr, nullptr, UDamageType::StaticClass()); };
	Andre->GetHealthComponent()->bInvulnerable = true;

	switch (Lab)
	{
	case 0: // what was laid out
	{
		if (LabTime < 2.0f) { bLabFresh = true; break; }
		int32 Corners = 0, Cameras = 0, Sights = 0;
		FString Where;
		for (int32 i = 0; i < URANDEmpire::Num; ++i)
		{
			const FVector At = City->GetCorner(i);
			const bool bGood = !At.IsZero() && URANDEmpire::NameOf(i) == URANDCity::AreaName(URANDCity::AreaAt(FVector2D(At)));
			Corners += bGood;
			if (!bGood) Where += URANDEmpire::NameOf(i) + TEXT(" ");
		}
		Check(Corners == URANDEmpire::Num, FString::Printf(TEXT("%d of %d parts of town have a corner to fight over %s"), Corners, URANDEmpire::Num, *Where));
		FVector At;
		FVector2D Heading;
		for (int32 i = 0; i < URANDOpenWorld::NumCameras; ++i) Cameras += Life->GetCamera(i, At, Heading);
		for (int32 i = 0; i < URANDOpenWorld::NumSights(); ++i) { const bool b = !Life->GetSight(i).IsZero(); Sights += b; if (!b) Say(FString::Printf(TEXT("sight %d is nowhere"), i)); }
		Check(Cameras == URANDOpenWorld::NumCameras && Sights == URANDOpenWorld::NumSights(), FString::Printf(TEXT("%d cameras, %d sights"), Cameras, Sights));
		Go();
		break;
	}
	case 1: // a sight
		if (bStart) { Money = Bank->GetBalance(); Count = Life->GetFound().Sights; Put(Life->GetSight(8) + FVector(-9000.0, 0.0, 200.0)); }
		if (LabTime < 2.0f) break;
		Check(Life->GetFound().Sights != Count && Bank->GetBalance() > Money, FString::Printf(TEXT("reaching the power station counts and pays R%.0f; %d%% of everything"), Bank->GetBalance() - Money, Life->GetPercent()));
		Go();
		break;
	case 2: // a camera
	{
		FVector At;
		FVector2D Heading;
		if (bStart)
		{
			Money = Bank->GetBalance();
			Life->GetCamera(0, At, Heading);
			Check(Drive(At - FVector(Heading, 0.0) * 2600.0, static_cast<float>(FVector(Heading, 0.0).Rotation().Yaw)), TEXT("he has a car"));
			break;
		}
		if (LabTime < 1.2f) break;
		if (Ride.IsValid() && LabTime < 3.5f)
		{
			Life->GetCamera(0, At, Heading);
			Ride->GetMesh()->SetPhysicsLinearVelocity(FVector(Heading, 0.0) * 120.0 / 0.036);
			break;
		}
		Check(Life->GetFound().Cameras[0] > 100.0f && Bank->GetBalance() > Money, FString::Printf(TEXT("past a speed camera at %.0f km/h: R%.0f"), Life->GetFound().Cameras[0], Bank->GetBalance() - Money));
		OnFoot();
		Go();
		break;
	}
	case 3: // gold: every one of them can be reached
	{
		static int32 Index, Missing;
		static FString Lost;
		if (bStart) { Index = -1; Missing = 0; Lost.Reset(); First = 0.0f; }
		if (Index >= 0 && Life->GetCoinNear().IsZero() && LabTime - First < 0.7f) break;
		if (Index >= 0 && !Life->GetCoinNear().IsZero()) { Put(Life->GetCoinNear()); if (LabTime - First < 1.5f) break; }
		if (Index >= 0 && !Life->GetFound().Coins.Contains(Index)) { ++Missing; Lost += FString::Printf(TEXT("%d "), Index); }
		++Index;
		First = LabTime;
		while (Index < URANDOpenWorld::NumCoins && Life->GetFound().Coins.Contains(Index)) ++Index;
		if (Index < URANDOpenWorld::NumCoins) { Put(Life->GetCoinAbout(Index) + FVector(0.0, 0.0, 6000.0)); break; }
		Check(Missing <= 0, FString::Printf(TEXT("%d of %d Krugerrands can be picked up; not: %s"), Life->GetFound().Coins.Num(), URANDOpenWorld::NumCoins, *Lost));
		Go();
		break;
	}
	case 4: // a lift
		if (bStart) { Life->Stop(); Put(FVector(0.0, -9750.0, 0.0)); Count = Life->GetFound().Deeds; }
		if (Life->GetNow() == ERANDHappening::None && Life->GetFound().Deeds == Count)
		{
			if (LabTime > 1.0f) Life->Start(ERANDHappening::Lift);
			if (LabTime > 20.0f) { Check(false, TEXT("somebody wants a lift")); Go(); }
			First = LabTime;
			break;
		}
		if (Life->GetStage() == 0 && Life->GetNow() == ERANDHappening::Lift)
		{
			if (!Andre->GetVehicle()) { const FVector At = Life->GetSpot(); FVector2D Along; const FVector2D On = URANDNavigatorComponent::OnStreet(FVector2D(At), &Along); Drive(FVector(On + (FVector2D(At) - On).GetSafeNormal() * 350.0, 0.0), static_cast<float>(FVector(Along, 0.0).Rotation().Yaw)); }
			if (LabTime - First > 15.0f) { Check(false, TEXT("they get in")); Life->Stop(); Go(); }
			break;
		}
		if (Life->GetStage() == 1)
		{
			Money = Bank->GetBalance();
			if (Andre->GetVehicle()) Andre->GetVehicle()->PlaceAt(FVector(Life->GetGoal().X, Life->GetGoal().Y, 60.0), 0.0f);
			break;
		}
		Check(Life->GetFound().Deeds == Count + 1 && Bank->GetBalance() > Money, FString::Printf(TEXT("a lift: picked up, dropped off, paid R%.0f"), Bank->GetBalance() - Money));
		OnFoot();
		Go();
		break;
	case 5: // a bag snatcher
		if (bStart) { Life->Stop(); Put(FVector(0.0, -9750.0, 0.0)); Count = Life->GetFound().Deeds; From = FVector::ZeroVector; First = 0.0f; }
		if (Life->GetNow() == ERANDHappening::None && Life->GetFound().Deeds == Count)
		{
			if (LabTime > 1.0f) Life->Start(ERANDHappening::Snatch);
			if (LabTime > 20.0f) { Check(false, TEXT("there is a bag snatcher")); Go(); }
			First = LabTime;
			break;
		}
		if (const ARANDCharacter_NPC* Thief = Life->GetSomebody(); Thief && Life->GetNow() == ERANDHappening::Snatch)
		{
			if (From.IsZero()) From = Thief->GetActorLocation();
			static float Told;
			if (LabTime < Told) Told = 0.0f;
			if (LabTime - First < 9.0f && LabTime - Told > 1.5f)
			{
				Told = LabTime;
				Say(FString::Printf(TEXT("thief at %.0f %.0f, %.1f m/s of %.1f, %s"), Thief->GetActorLocation().X, Thief->GetActorLocation().Y, Thief->GetVelocity().Size2D() / 100.0, Thief->GetCharacterMovement()->MaxWalkSpeed / 100.0f, *GetNameSafe(Thief->GetController())));
			}
			if (LabTime - First < 9.0f) break;
			if (LabTime - First < 9.2f) Check(FVector::Dist2D(From, Thief->GetActorLocation()) > 1500.0, FString::Printf(TEXT("he runs: %.0f m in 9 s"), FVector::Dist2D(From, Thief->GetActorLocation()) / 100.0));
			Money = Bank->GetBalance();
			Put(Thief->GetActorLocation() + Thief->GetActorForwardVector() * 90.0);
			if (LabTime - First < 25.0f) break;
		}
		Check(Life->GetFound().Deeds == Count + 1 && Bank->GetBalance() > Money, FString::Printf(TEXT("caught, and she pays R%.0f"), Bank->GetBalance() - Money));
		Life->Stop();
		Go();
		break;
	case 6: // a breakdown, or a trap
		if (bStart) { Put(FVector(0.0, -9750.0, 0.0)); Count = Life->GetFound().Deeds; First = -1.0f; }
		if (First < 0.0f)
		{
			if (LabTime > 1.0f && Life->Start(ERANDHappening::Breakdown)) First = LabTime;
			if (LabTime > 20.0f) { Check(false, TEXT("somebody has broken down")); Go(); }
			break;
		}
		if (Life->GetNow() == ERANDHappening::Breakdown && LabTime - First < 15.0f) { if (LabTime - First < 1.0f) Put(Life->GetSpot()); break; }
		{
			int32 Robbers = 0;
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->bHunter) { ++Robbers; It->Destroy(); }
			Check(Life->GetNow() == ERANDHappening::None && (Life->GetFound().Deeds == Count + 1 || Robbers == 2), FString::Printf(TEXT("a breakdown: %s"), Robbers ? TEXT("it was a trap, two of them") : TEXT("pushed, and it runs")));
		}
		Life->Stop();
		Go();
		break;
	case 7: // a race
		if (bStart) { OnFoot(); Put(FVector(0.0, -9750.0, 0.0)); Count = Life->GetFound().Deeds; From = FVector::ZeroVector; First = -1.0f; }
		if (First < 0.0f)
		{
			if (LabTime > 1.0f && Life->Start(ERANDHappening::Race)) { First = LabTime; Bank->AddFunds(20000.0f, TEXT("Test")); Money = Bank->GetBalance(); }
			if (LabTime > 25.0f) { Check(false, TEXT("somebody wants to race")); Go(); }
			break;
		}
		if (Life->GetStage() == 0 && Life->GetNow() == ERANDHappening::Race)
		{
			if (!Andre->GetVehicle()) { FVector2D Along; const FVector2D On = URANDNavigatorComponent::OnStreet(FVector2D(Life->GetSpot()), &Along); Drive(FVector(On - (FVector2D(Life->GetSpot()) - On).GetSafeNormal() * 330.0, 0.0), static_cast<float>(FVector(Along, 0.0).Rotation().Yaw)); }
			if (LabTime - First > 20.0f) { Check(false, TEXT("the race begins")); Life->Stop(); Go(); }
			break;
		}
		if (Life->GetStage() == 1) { From = FVector::ZeroVector; break; }
		if (const URANDTrip* Other = Life->GetRival(); Other && Life->GetStage() == 2)
		{
			if (From.IsZero())
			{
				From = Other->GetCar()->GetActorLocation();
				Ran = 0.0;
				First = LabTime;
				if (ARANDVehicle* Mine = Andre->GetVehicle()) Mine->PlaceAt(Mine->GetActorLocation() - Mine->GetActorForwardVector() * 3000.0, static_cast<float>(Mine->GetActorRotation().Yaw)); // out of his way
			}
			static float Told = 0.0f;
			if (FMath::Abs(LabTime - Told) > 1.0f) { Told = LabTime; Say(FString::Printf(TEXT("RIVAL %.0f s: %s"), LabTime - First, *Other->Tell())); }
			Ran += Other->GetCar()->GetVelocity().Size2D() * FApp::GetDeltaTime(); // along the road: he may have turned a corner
			if (LabTime - First < 14.0f) break;
			if (Andre->GetVehicle() && LabTime - First < 14.1f)
			{
				Check(Ran > 10000.0, FString::Printf(TEXT("the other one races: %.0f m in 14 s, %.0f m to go"), Ran / 100.0, Other->GetLeft()));
				Andre->GetVehicle()->PlaceAt(FVector(Life->GetGoal().X, Life->GetGoal().Y, 60.0), 0.0f);
				break;
			}
			if (LabTime - First < 20.0f) break;
		}
		Check(Life->GetFound().Deeds == Count + 1 && Bank->GetTransactionLog().ContainsByPredicate([](const FRANDTransaction& One) { return One.Source == TEXT("You won") && One.Amount == 10000.0f; }), FString::Printf(TEXT("won: R%.0f up"), Bank->GetBalance() - Money));
		Life->Stop();
		OnFoot();
		Go();
		break;
	case 8: // take a corner
	{
		if (bStart) { Count = City->CountOf(0); Put(City->GetCorner(3) + FVector(-700.0, 0.0, 0.0)); First = -1.0f; }
		if (LabTime < 2.0f) break;
		if (First < 0.0f) { First = LabTime; City->Challenge(3); Check(City->IsFighting() && City->CountFoes() >= 3, FString::Printf(TEXT("%s: %d of them stand there and fight"), *URANDEmpire::NameOf(3), City->CountFoes())); }
		if (City->IsFighting() && LabTime - First < 60.0f) { if (FMath::Frac(LabTime) < 0.05f && LabTime - First > 5.0f) KillAll(); break; }
		Check(City->CountOf(0) == Count + 1 && City->GetState().Owner[3] == 0 && City->GetState().Rank == 1, FString::Printf(TEXT("the last one falls and it is his; rank %d"), City->GetState().Rank));
		Go();
		break;
	}
	case 9: // men, a morning, and the book
	{
		FString Said;
		City->OpenBook();
		URANDShopWidget* Book = URANDShopWidget::Get(this);
		const int32 Rows = Book ? Book->GetOffers().Num() : 0;
		const bool bHouse = Book && Book->GetOffers().ContainsByPredicate([](const FRANDOffer& One) { return One.Name.Contains(TEXT("own house")); });
		const int32 Row = Book ? Book->GetOffers().IndexOfByPredicate([](const FRANDOffer& One) { return One.Name.StartsWith(URANDEmpire::NameOf(3)); }) : INDEX_NONE;
		if (Book && Row != INDEX_NONE) Book->Buy(Row);
		const int32 Hire = Book ? Book->GetOffers().IndexOfByPredicate([](const FRANDOffer& One) { return One.Name == TEXT("Hire a man"); }) : INDEX_NONE;
		Bank->AddFunds(60000.0f, TEXT("Test"));
		Money = Bank->GetBalance();
		if (Hire != INDEX_NONE) for (int32 i = 0; i < 4; ++i) Book->Buy(Hire);
		Check(Rows >= URANDEmpire::Num + 1 && bHouse && City->GetState().Men[3] == 5 && FMath::IsNearlyEqual(Money - Bank->GetBalance(), 24000.0f, 1.0f), FString::Printf(TEXT("the book: %d rows, his own house among them; four men hired for R%.0f"), Rows, Money - Bank->GetBalance()));
		if (Book) Book->Close();
		Money = Bank->GetBalance();
		const float Should = URANDEmpire::IncomeOf(3) - 5 * URANDEmpire::Wage;
		City->NewDay(2);
		Check(FMath::IsNearlyEqual(Bank->GetBalance() - Money, Should, 1.0f), FString::Printf(TEXT("a morning pays R%.0f after wages"), Bank->GetBalance() - Money));
		Go();
		break;
	}
	case 10: // they come, and he is there
	{
		URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
		if (bStart) { Put(City->GetCorner(3) + FVector(-700.0, 0.0, 0.0)); City->StartRaid(3, 2, 7, Clock->GetCurrentDay() * 24 + Clock->GetCurrentHour() + 1); First = -1.0f; }
		if (LabTime < 1.0f) break;
		if (First < 0.0f) { First = LabTime; Clock->Advance(61); Check(City->IsFighting(), TEXT("at the hour they said, they are there")); }
		if (City->IsFighting() && LabTime - First < 90.0f) { if (FMath::Frac(LabTime) < 0.05f && LabTime - First > 30.0f) KillAll(); if (FMath::Abs(LabTime - First - 29.0f) < 0.02f) Say(FString::Printf(TEXT("after 29 s %d are up"), City->CountFoes())); break; }
		Check(City->GetState().Owner[3] == 0 && City->GetState().RaidOn < 0, TEXT("the corner holds"));
		Go();
		break;
	}
	case 11: // the save, and a corner nobody defends
	{
		ARANDGameMode* GM = World->GetAuthGameMode<ARANDGameMode>();
		const FRANDEmpireState Was = City->GetState();
		const int32 Coins = Life->GetFound().Coins.Num();
		GM->GetSaveManager()->SaveGame(false);
		const URANDSaveGame* Kept = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(URANDSaveGame::GetSlotName(false), 0));
		Check(Kept && Kept->Empire.Owner == Was.Owner && Kept->Empire.Men == Was.Men && Kept->World.Coins.Num() == Coins && Kept->World.Sights == Life->GetFound().Sights, FString::Printf(TEXT("the save keeps the city and the %d coins"), Coins));
		City->Load(FRANDEmpireState());
		Check(City->CountOf(0) == 0 && City->GetState().Owner.Num() == URANDEmpire::Num, TEXT("a save from before all this starts with nothing of his"));
		if (Kept) City->Load(Kept->Empire);
		Check(City->GetState().Owner[3] == 0, TEXT("and loading it gives the corner back"));
		FRANDEmpireState Weak = City->GetState();
		Weak.Men[3] = 1;
		Weak.Walls[3] = 0;
		City->Load(Weak);
		City->StartRaid(3, 2, 9, 1);
		City->SettleRaid();
		Check(City->GetState().Owner[3] == 2, TEXT("one man against nine loses it"));
		Go();
		break;
	}
	default:
		LetGo();
		Andre->GetHealthComponent()->bInvulnerable = false;
		Step = 11;
		StepTime = 0.0f;
		break;
	}
}
