// Copyright Fortitudo Studio. All Rights Reserved.

// "days": what owning a car comes with: petrol burnt and bought, an empty tank, the man who watches it,
// fines, insurance, a ride, the car brought to him, a hijacking, and all of it in the save.

#include "RANDPlaytest.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDEveryday.h"
#include "RANDSaveGame.h"
#include "Engine/GameViewportClient.h"
#include "RANDCareerComponent.h"
#include "RANDEmpire.h"
#include "RANDMissionManager.h"
#include "RANDMission_Consultation.h"
#include "RANDGameMode.h"
#include "RANDNavigator.h"
#include "RANDSaveGame.h"
#include "RANDSaveGameManager.h"
#include "RANDShopWidget.h"
#include "RANDVehicle.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/App.h"

/** "again": a finished game begins its story anew and loses nothing else. The level is opened again half way. */
void URANDPlaytest::AgainLab()
{
	static int32 Part = 0;
	static float Had = 0.0f;
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	URANDSaveGameManager* Saves = GetWorld()->GetAuthGameMode<ARANDGameMode>()->GetSaveManager();
	if (Part == 0)
	{
		Part = 1;
		Andre->GetEconomyComponent()->AddFunds(777000.0f, TEXT("Test"));
		Andre->GetCareerComponent()->LoadState(ERANDCareerStage::TheCityIsYours, ERANDEnding::StateCapture);
		ARANDVehicle* Mine = ARANDVehicle::Create(GetWorld(), RANDCars::Coupe, FLinearColor::Green, FTransform(FVector(0.0, -9750.0, 70.0)));
		Mine->bOwned = Mine->bKept = true;
		FRANDEmpireState City = URANDEmpire::Get(this)->GetState();
		City.Owner[3] = 0;
		URANDEmpire::Get(this)->Load(City);
		Had = Andre->GetEconomyComponent()->GetBalance();
		// As it is asked for: from a page that has the keyboard to itself.
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->SetInputMode(FInputModeUIOnly());
		FString Said;
		if (!Saves->StoryAgain(Said)) { Check(false, Said); Step = 11; }
		return;
	}
	FRANDMission Now;
	const URANDMissionManager* Missions = URANDMissionManager::Get(this);
	const bool bFirst = Missions && Missions->GetActiveMission(Now) && Now.MissionID == ARANDMission_Consultation::MissionID;
	int32 Green = 0;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) Green += It->bKept && It->PaintColor.Equals(FLinearColor::Green, 0.05f);
	Check(bFirst && Andre->GetCareerComponent()->GetEnding() == ERANDEnding::None, FString::Printf(TEXT("the story starts again, with %s"), *Now.MissionID.ToString()));
	Check(FMath::Abs(Andre->GetEconomyComponent()->GetBalance() - Had) < 5000.0f && Green == 1 && URANDEmpire::Get(this)->GetState().Owner[3] == 0, FString::Printf(TEXT("he keeps R%.0f of R%.0f, his car and his corner"), Andre->GetEconomyComponent()->GetBalance(), Had));
	Check(UGameplayStatics::DoesSaveGameExist(URANDSaveGameManager::BeforeSlot(), 0), TEXT("and the finished game is kept beside it"));
	Check(GetWorld()->GetGameViewport() && !GetWorld()->GetGameViewport()->IgnoreInput(), TEXT("the keyboard is his again"));
	const auto Ends = [](const FString& Slot) { const URANDSaveGame* One = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0)); return One ? One->Ending : ERANDEnding::Destroyed; };
	const FString Back = URANDSaveGameManager::SwapLives();
	Say(FString::Printf(TEXT("swapped: %s ends %d, kept one ends %d, newest %s"), *Back, static_cast<int32>(Ends(Back)), static_cast<int32>(Ends(URANDSaveGameManager::BeforeSlot())), *URANDSaveGame::GetNewestSlot()));
	Check(!Back.IsEmpty() && Ends(Back) == ERANDEnding::StateCapture && Ends(URANDSaveGameManager::BeforeSlot()) == ERANDEnding::None && URANDSaveGame::GetNewestSlot() == Back, TEXT("the title screen swaps the two games and keeps both"));
	Step = 11;
	StepTime = 0.0f;
}

void URANDPlaytest::DaysLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	URANDEveryday* Days = URANDEveryday::Get(this);
	if (!Andre || !Days) return;
	LabTime += FApp::GetDeltaTime();
	const bool bStart = bLabFresh;
	bLabFresh = false;
	const auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	static float Money;
	static FVector From;
	URANDEconomyComponent* Bank = Andre->GetEconomyComponent();
	Andre->GetHealthComponent()->bInvulnerable = true;
	switch (Lab)
	{
	case 0: // drives some of it away
		if (bStart)
		{
			Bank->AddFunds(100000.0f, TEXT("Test"));
			Car = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor::White, FTransform(FVector(140000.0, -364000.0, 70.0)));
			Car->bOwned = Car->bKept = true;
			Car->DisplayName = TEXT("sedan");
			Andre->TeleportTo(FVector(140000.0, -363700.0, 150.0), FRotator::ZeroRotator, false, true);
			Car->OnInteract_Implementation(Andre);
			From = Car->GetActorLocation();
			break;
		}
		if (LabTime < 2.0f) break;
		Key(EKeys::W, LabTime < 12.0f);
		Key(EKeys::S, LabTime >= 12.0f && Car->GetSpeedKmh() > 4.0f);
		if (LabTime < 17.0f) break;
		LetGo();
		Check(Car->Fuel < 0.999f && Car->Fuel > 0.95f, FString::Printf(TEXT("%.0f m burn %.2f%% of the tank: %.0f km on a full one"), FVector::Dist2D(From, Car->GetActorLocation()) / 100.0, (1.0f - Car->Fuel) * 100.0f, FVector::Dist2D(From, Car->GetActorLocation()) / 100000.0 / FMath::Max(1.0f - Car->Fuel, 0.0001f)));
		Go();
		break;
	case 1: // every pump can be driven up to and sells
	{
		static int32 At, Dry;
		static FString Bad;
		if (bStart) { At = 0; Dry = 0; Bad.Reset(); Check(Days->GetPumps().Num() >= 4, FString::Printf(TEXT("%d pumps on the map"), Days->GetPumps().Num())); From = FVector::ZeroVector; }
		if (At < Days->GetPumps().Num())
		{
			if (From.IsZero())
			{
				From = Days->GetPumps()[At];
				FVector2D Along;
				const FVector2D On = URANDNavigatorComponent::OnStreet(FVector2D(From), &Along);
				const FVector2D Out = (FVector2D(From) - On).GetSafeNormal();
				Car->Fuel = 0.1f;
				Car->PlaceAt(FVector(FVector2D(From) - Out * 300.0, 50.0), static_cast<float>(FVector(-Out.Y, Out.X, 0.0).Rotation().Yaw));
				Money = Bank->GetBalance();
				LabTime = 0.1f;
			}
			if (LabTime < 9.0f) break;
			if (Car->Fuel < 0.95f || Bank->GetTransactionLog().FilterByPredicate([](const FRANDTransaction& One) { return One.Source == TEXT("Petrol"); }).Num() <= At) { ++Dry; Bad += FString::Printf(TEXT("%s (%.0f%%) "), *From.ToCompactString(), Car->Fuel * 100.0f); }
			else if (At == 0) Say(FString::Printf(TEXT("90%% of a tank costs R%.0f"), Money - Bank->GetBalance()));
			++At;
			From = FVector::ZeroVector;
			break;
		}
		Check(Dry == 0, FString::Printf(TEXT("all of them fill a car %s"), *Bad));
		Go();
		break;
	}
	case 2: // empty
		if (bStart) { Car->PlaceAt(FVector(140000.0, -364000.0, 60.0), 0.0f); Car->Fuel = 0.00001f; break; }
		Key(EKeys::W, LabTime > 1.0f);
		if (LabTime < 10.0f) break;
		LetGo();
		Check(Car->Fuel <= 0.0f && Car->GetSpeedKmh() > 5.0f && Car->GetSpeedKmh() < 75.0f, FString::Printf(TEXT("an empty tank: it limps at %.0f km/h"), Car->GetSpeedKmh()));
		Car->Fuel = 0.8f;
		Car->ApplyTuning();
		Go();
		break;
	case 3: // fines and insurance
	{
		Days->Flash(*Car, 104.0f, 60.0f);
		Check(Days->GetState().Fines == 1 && Days->GetState().FinesDue == 600.0f, FString::Printf(TEXT("104 in a 60 costs R%.0f"), Days->GetState().FinesDue));
		TArray<FRANDOffer> Rows;
		Days->Fill(Rows);
		FString Said;
		for (const FRANDOffer& One : Rows) if (One.Name.Contains(TEXT("fines")) || One.Name.Contains(TEXT("insurance"))) One.Take(Said);
		Check(Days->GetState().Fines == 0 && Days->IsInsured(), TEXT("paid, and insured"));
		FRANDEverydayState Kept = Days->GetState();
		World->GetAuthGameMode<ARANDGameMode>()->GetSaveManager()->SaveGame(false);
		const URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(URANDSaveGame::GetSlotName(false), 0));
		Check(Save && Save->Everyday.InsuredUntil == Kept.InsuredUntil && Save->Cars.ContainsByPredicate([](const FRANDSavedCar& One) { return FMath::IsNearlyEqual(One.Fuel, 0.8f, 0.02f); }), TEXT("the save keeps the cover and the petrol"));
		Go();
		break;
	}
	case 4: // a ride, and the car after him
	{
		FString Said;
		if (bStart)
		{
			Andre->GetVehicle()->ExitVehicle();
			URANDNavigatorComponent::Get(this)->SetWaypoint(FVector(-30000.0, -262000.0, 0.0), TEXT("a pin"));
			From = Andre->GetActorLocation();
			const bool b = Days->Ride(Said);
			Check(b && FVector::Dist2D(From, Andre->GetActorLocation()) > 50000.0, FString::Printf(TEXT("a ride of %.0f m: %s"), FVector::Dist2D(From, Andre->GetActorLocation()) / 100.0, *Said));
			break;
		}
		if (LabTime < 2.0f) break;
		const bool b = Days->BringCar(Said);
		Check(b && FVector::Dist2D(Car->GetActorLocation(), Andre->GetActorLocation()) < 9000.0, Said);
		Go();
		break;
	}
	case 5: // two men who want it
	{
		if (LabTime < 2.0f) break;
		if (!Andre->GetVehicle()) Car->OnInteract_Implementation(Andre);
		const bool b = Days->Hijack();
		int32 Men = 0;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->bHunter) { ++Men; It->Destroy(); }
		Check(b && Men >= 1, FString::Printf(TEXT("a hijacking: %d of them"), Men));
		Go();
		break;
	}
	case 6: // the man who looks after it
	{
		static int32 Tries;
		if (bStart) { Tries = 0; Car->PlaceAt(FVector(-3800.0, -3850.0, 60.0), 0.0f); break; }
		if (LabTime < 1.5f) break;
		if (!Days->GetGuard() && Tries < 25)
		{
			++Tries;
			LabTime = 0.9f;
			if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle(); else Car->OnInteract_Implementation(Andre);
			break;
		}
		Money = Bank->GetBalance();
		const bool bGuard = Days->GetGuard() != nullptr;
		if (bGuard && From.X != 1.0) { From.X = 1.0; LabTime = 0.0f; Car->OnInteract_Implementation(Andre); break; }
		Check(bGuard || From.X == 1.0, FString::Printf(TEXT("a car guard turns up, after %d times of parking"), Tries / 2));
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
