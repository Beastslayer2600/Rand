// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDPlaytest.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCombatComponent.h"
#include "RANDCareerComponent.h"
#include "RANDHUD.h"
#include "RANDMenuWidget.h"
#include "RANDMissionManager.h"
#include "RANDPhoneWidget.h"
#include "RANDRadioComponent.h"
#include "RANDSaveGame.h"
#include "RANDVehicle.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogRANDPlaytest, Log, All);

bool URANDPlaytest::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	FString Mode;
	const bool bWanted = FParse::Param(FCommandLine::Get(), TEXT("RANDPlaytest")) || FParse::Value(FCommandLine::Get(), TEXT("RANDPlaytest="), Mode);
	return bWanted && World && World->IsGameWorld();
#endif
}

void URANDPlaytest::Key(const FKey& InKey, bool bDown)
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(InKey, bDown ? IE_Pressed : IE_Released, bDown ? 1.0f : 0.0f));
	}
}

void URANDPlaytest::Tap(const FKey& InKey)
{
	Key(InKey, true);
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, InKey]()
	{
		GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, InKey]() { Key(InKey, false); }));
	}));
}

bool URANDPlaytest::IsMode(const TCHAR* Name) const
{
	FString Mode;
	FParse::Value(FCommandLine::Get(), TEXT("RANDPlaytest="), Mode);
	return Mode == Name;
}

void URANDPlaytest::Next() { ++Step; StepTime = 0.0f; bEntered = false; }

void URANDPlaytest::Check(bool bOk, const FString& What)
{
	if (!bOk) ++Fails;
	UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST %s  %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What);
}

void URANDPlaytest::Snap(const FString& Name)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("RANDShots"))) return;
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Playtest/%02d_%s.png"), Shot++, *Name), true, false);
}

void URANDPlaytest::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	if (!PC || !Andre || !HUD || !HUD->GetMenuWidget()) return;

	const float Dt = FApp::GetDeltaTime();
	StepTime += Dt;
	Total += Dt;
	++Frames;
	const bool bFirst = !bEntered;
	bEntered = true;

	switch (Step)
	{
	case 0: // title screen, then Enter through the real UI focus path
		if (StepTime < 2.0f) break;
		Check(HUD->GetMenuWidget()->GetMenu() == ERANDMenu::Title && UGameplayStatics::IsGamePaused(this), TEXT("title screen is up and the game is paused"));
		Snap(TEXT("title"));
		Next();
		break;
	case 1:
		if (StepTime < 0.5f) break;
		if (!IsMode(TEXT("resume"))) UGameplayStatics::DeleteGameInSlot(URANDSaveGame::GetSlotName(), 0);
		{
			const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
			FSlateApplication::Get().ProcessKeyDownEvent(Enter);
			FSlateApplication::Get().ProcessKeyUpEvent(Enter);
		}
		if (HUD->GetMenuWidget()->GetMenu() != ERANDMenu::Closed)
		{
			Check(false, TEXT("Enter starts the game"));
			HUD->GetMenuWidget()->Close();
		}
		else Check(true, TEXT("Enter starts the game"));
		Next();
		if (IsMode(TEXT("resume"))) Step = 20;
		break;
	case 2: // walk
		if (StepTime < 3.5f) break;
		if (Mark.IsZero()) { Snap(TEXT("street")); Mark = Andre->GetActorLocation(); Key(EKeys::W, true); }
		if (StepTime < 5.5f) break;
		Key(EKeys::W, false);
		Check(FVector::Dist2D(Mark, Andre->GetActorLocation()) > 300.0f, FString::Printf(TEXT("W walks (moved %.0f cm in 2 s)"), FVector::Dist2D(Mark, Andre->GetActorLocation())));
		Snap(TEXT("walking"));
		Next();
		break;
	case 3: // NPCs exist and move
	{
		int32 People = 0, Moving = 0;
		for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It) { ++People; if (It->GetVelocity().Size2D() > 20.0f) ++Moving; }
		if (Moving == 0 && StepTime < 8.0f) break;
		Check(People >= 10, FString::Printf(TEXT("%d people on the street"), People));
		Check(Moving > 0, FString::Printf(TEXT("%d of them walking (navigation works)"), Moving));
		Next();
		break;
	}
	case 4: // get in the car
		if (bFirst)
		{
			float Best = FLT_MAX;
			for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
			{
				const float D = FVector::Dist(It->GetActorLocation(), Andre->GetActorLocation());
				if (D < Best) { Best = D; Car = *It; }
			}
			Check(Car.IsValid(), TEXT("there is a car"));
			if (!Car.IsValid()) { Step = 7; Next(); break; }
			Check(Car->GetActorLocation().Z > -50.0f && Car->GetActorUpVector().Z > 0.9f, TEXT("car is resting on its wheels"));
			Andre->TeleportTo(Car->GetActorLocation() + Car->GetActorRightVector() * 190.0f + FVector(0, 0, 100), FRotator::ZeroRotator);
		}
		if (StepTime < 1.0f) break;
		Snap(TEXT("car_prompt"));
		Tap(EKeys::E);
		Next();
		break;
	case 5: // drive
		if (StepTime < 1.0f) break;
		if (Andre->GetVehicle() != Car.Get()) { Check(false, TEXT("E gets into the car")); Step = 7; Next(); break; }
		if (MarkValue == 0.0f) { Check(true, TEXT("E gets into the car")); Mark = Car->GetActorLocation(); MarkValue = 1.0f; Key(EKeys::W, true); }
		if (StepTime > 2.5f && MarkValue == 1.0f) { MarkValue = 2.0f; Snap(TEXT("driving")); }
		if (StepTime < 4.0f) break;
		Check(FVector::Dist2D(Mark, Car->GetActorLocation()) > 800.0f, FString::Printf(TEXT("W drives (%.0f m in 3 s, %.0f km/h)"), FVector::Dist2D(Mark, Car->GetActorLocation()) / 100.0f, Car->GetSpeedKmh()));
		Key(EKeys::W, false);
		Key(EKeys::SpaceBar, true);
		MarkValue = static_cast<float>(Car->GetRadioComponent()->GetStation());
		Tap(EKeys::R);
		Next();
		break;
	case 6: // radio, brake, get out
		if (StepTime < 2.5f) break;
		if (bFirst || StepTime < 2.6f + Dt)
		{
			Check(static_cast<float>(Car->GetRadioComponent()->GetStation()) != MarkValue, TEXT("R changes the radio station"));
			Check(Car->GetSpeedKmh() < 25.0f, FString::Printf(TEXT("handbrake stops the car (%.0f km/h)"), Car->GetSpeedKmh()));
		}
		Key(EKeys::SpaceBar, false);
		Tap(EKeys::F);
		Next();
		break;
	case 7:
		if (StepTime < 1.0f) break;
		Check(!Andre->GetVehicle() && PC->GetPawn() == Andre, TEXT("F gets out, Andre is controllable again"));
		Next();
		break;
	case 8: // shoot, get chased, survive
		if (bFirst)
		{
			Andre->GetCombatComponent()->SetArmed(true);
			MarkValue = Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS);
		}
		if (StepTime < 0.5f) break;
		if (StepTime < 0.5f + Dt * 1.5f) { Tap(EKeys::LeftMouseButton); break; }
		if (StepTime < 6.0f) break;
		Check(Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS) > MarkValue, FString::Printf(TEXT("firing in public draws heat (%.0f)"), Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS)));
		Check(Andre->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) < EHeatLevel::Burned, TEXT("one shot does not spiral to Burned"));
		Snap(TEXT("wanted"));
		Andre->GetCombatComponent()->SetArmed(false);
		Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 70.0f);
		Step = 12; StepTime = 0.0f; bEntered = false;
		break;
	case 12: // stand still at Manhunt: officers must arrive and lay hands on him
	{
		if (StepTime < 1.0f) break;
		Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 70.0f);
		const bool bHurt = Andre->GetHealthComponent()->GetHealth() < 100.0f;
		if (!bHurt && StepTime < 25.0f) break;
		Check(bHurt, FString::Printf(TEXT("police reach and hit a stationary suspect (%.0f s)"), StepTime));
		Snap(TEXT("arrest"));
		Andre->GetWantedComponent()->ClearAllHeat();
		UGameplayStatics::ApplyDamage(Andre, 1000.0f, nullptr, nullptr, nullptr);
		Next();
		break;
	}
	case 13:
		if (StepTime > 1.8f && Mark != FVector::OneVector) { Mark = FVector::OneVector; Snap(TEXT("down")); }
		if (StepTime < 5.0f) break;
		Check(!Andre->GetHealthComponent()->IsDead() && Andre->GetHealthComponent()->GetHealth() > 99.0f, TEXT("he gets up again after dying"));
		Mark = Andre->GetActorLocation();
		Key(EKeys::W, true);
		Next();
		break;
	case 14:
		if (StepTime < 1.5f) break;
		Key(EKeys::W, false);
		Check(FVector::Dist2D(Mark, Andre->GetActorLocation()) > 200.0f, TEXT("and can walk"));
		Step = 9; StepTime = 0.0f; bEntered = false;
		break;
	case 20: // Continue from the title
		if (StepTime < 4.0f) break;
		Check(URANDMissionManager::Get(this)->GetActiveMissionID() == TEXT("M4_Braai"), FString::Printf(TEXT("Continue resumes the saved mission (%s, %s)"),
			*URANDMissionManager::Get(this)->GetActiveMissionID().ToString(), *ARANDHUD::Rand(Andre->GetEconomyComponent()->GetBalance())));
		Check(URANDMissionManager::Get(this)->GetObjectiveTarget() != nullptr, TEXT("and its objective is marked"));
		Step = 11; StepTime = 0.0f;
		break;
	case 9:
		PlayCampaign();
		break;
	case 10: // ending screen
		if (StepTime < 8.0f) break;
		Check(HUD->GetMenuWidget()->GetMenu() == ERANDMenu::Ending, TEXT("ending screen appears"));
		Snap(TEXT("ending"));
		Next();
		break;
	case 11:
		if (StepTime > 1.0f) Finish();
		break;
	default:
		break;
	}
}

void URANDPlaytest::PlayCampaign()
{
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);

	if (Andre->GetCareerComponent()->GetEnding() != ERANDEnding::None)
	{
		Check(true, FString::Printf(TEXT("campaign reaches an ending: %s with %s"),
			*UEnum::GetDisplayValueAsText(Andre->GetCareerComponent()->GetEnding()).ToString(), *ARANDHUD::Rand(Andre->GetEconomyComponent()->GetBalance())));
		Next();
		return;
	}
	if (StepTime > 150.0f)
	{
		Check(false, FString::Printf(TEXT("campaign stuck on %s"), *Missions->GetActiveMissionID().ToString()));
		Next();
		return;
	}

	const FName Mission = Missions->GetActiveMissionID();
	if (Mission != LastMission)
	{
		UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST ....  %s begins, balance %s"), *Mission.ToString(), *ARANDHUD::Rand(Andre->GetEconomyComponent()->GetBalance()));
		LastMission = Mission;
	}
	if (Total < NextTap) return;
	NextTap = Total + 0.6f;

	// Quick save and load, once, in the middle of the campaign.
	if (Mission == TEXT("M4_Braai") && SaveTest < 4)
	{
		URANDEconomyComponent* Econ = Andre->GetEconomyComponent();
		if (SaveTest == 0) { MarkValue = Econ->GetBalance(); Tap(EKeys::F5); }
		else if (SaveTest == 1) { Econ->AddFunds(500000.0f, TEXT("Playtest")); Tap(EKeys::F9); }
		else if (SaveTest == 3)
		{
			Check(FMath::Abs(Econ->GetBalance() - MarkValue) < 2000.0f && Mission == TEXT("M4_Braai") && Missions->GetObjectiveTarget(),
				FString::Printf(TEXT("F5 / F9 restores money and mission (%s)"), *ARANDHUD::Rand(Econ->GetBalance())));
		}
		++SaveTest;
		return;
	}

	if (HUD->IsInDialogue())
	{
		if (Shot < 14) Snap(TEXT("dialogue"));
		Tap(EKeys::E);
	}
	else if (AActor* Target = Missions->GetObjectiveTarget())
	{
		if (Phone->IsOpen()) { Tap(EKeys::Tab); return; }
		if (FVector::Dist2D(Target->GetActorLocation(), Andre->GetActorLocation()) > 190.0f)
		{
			const FVector Spot = Target->GetActorLocation() - Target->GetActorForwardVector() * 130.0f;
			Andre->TeleportTo(FVector(Spot.X, Spot.Y, Target->GetActorLocation().Z + 30.0f), (Target->GetActorLocation() - Andre->GetActorLocation()).GetSafeNormal2D().Rotation(), false, true);
		}
		else Tap(EKeys::E);
	}
	else if (Phone->HasPendingChoice())
	{
		if (!Phone->IsOpen()) { Tap(EKeys::Tab); return; }
		if (Shot < 18) Snap(TEXT("phone"));
		Tap(IsMode(TEXT("clean")) ? EKeys::Two : EKeys::One);
	}
}

void URANDPlaytest::Finish()
{
	UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST DONE  %d failed, %.0f s, average %.0f fps"), Fails, Total, Frames / FMath::Max(1.0f, Total));
	Next();
	UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, true);
}
