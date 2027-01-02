// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDPlaytest.h"
#include "IInteractable.h"
#include "InteractionComponent.h"
#include "RANDMissionSteps.h"
#include "Engine/OverlapResult.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDNPCSpawner.h"
#include "RANDCombatComponent.h"
#include "RANDCareerComponent.h"
#include "RANDHUD.h"
#include "RANDMenuWidget.h"
#include "RANDMissionManager.h"
#include "RANDPhoneWidget.h"
#include "RANDRadioComponent.h"
#include "RANDSARSComponent.h"
#include "RANDSaveGame.h"
#include "RANDCrashSim.h"
#include "RANDVehicle.h"
#include "RANDGameMode.h"
#include "RANDSaveGameManager.h"
#include "RANDCampaignDirector.h"
#include "RANDSideHustleComponent.h"
#include "RANDSkyComponent.h"
#include "RANDWeatherComponent.h"
#include "TimeComponent.h"
#include "RANDAudio.h"
#include "RANDTraffic.h"
#include "RANDProperty.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EconomyComponent.h"
#include "BusinessManager.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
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

void URANDPlaytest::ChooseMode()
{
	if (IsMode(TEXT("resume"))) Step = 20;
	if (IsMode(TEXT("traffic"))) Step = 31;
	if (IsMode(TEXT("look"))) Step = 32;
	if (IsMode(TEXT("people"))) Step = 36;
	if (IsMode(TEXT("jobs"))) Step = 33;
	if (IsMode(TEXT("flow")) || IsMode(TEXT("flowfoot")) || IsMode(TEXT("flowclean"))) Step = 37;
	if (IsMode(TEXT("audit"))) Step = 34;
	if (IsMode(TEXT("rank")) || IsMode(TEXT("tail"))) Step = 37;
	if (IsMode(TEXT("caught"))) Step = 38;
	if (IsMode(TEXT("soak"))) Step = 35;
	if (IsMode(TEXT("guns"))) Step = 39;
	if (IsMode(TEXT("gunlook"))) Step = 40;
	if (IsMode(TEXT("house"))) Step = 41;
	if (IsMode(TEXT("shootout")) || IsMode(TEXT("shootout2"))) Step = 42;
	if (IsMode(TEXT("turf"))) Step = 43;
	if (IsMode(TEXT("shootlook"))) Step = 44;
	if (IsMode(TEXT("map")) || IsMode(TEXT("mapwalk"))) Step = 45;
	if (IsMode(TEXT("maplook"))) Step = 46;
	if (IsMode(TEXT("city"))) Step = 47;
	if (IsMode(TEXT("shops"))) Step = 48;
	if (IsMode(TEXT("home"))) Step = 49;
	if (IsMode(TEXT("cars"))) Step = 50;
	if (IsMode(TEXT("newlook"))) Step = 51;
	if (IsMode(TEXT("chase"))) Step = 52;
	if (IsMode(TEXT("towns"))) Step = 53;
	if (IsMode(TEXT("thrown"))) Step = 54;
	if (IsMode(TEXT("veld"))) Step = 55;
	if (IsMode(TEXT("tune"))) Step = 57;
	if (IsMode(TEXT("days"))) Step = 58;
	if (IsMode(TEXT("again"))) Step = 59;
	if (IsMode(TEXT("world"))) Step = 56;
	if (IsMode(TEXT("sound")))
	{
		Check(URANDAudio::WriteDemo(FPaths::ProjectSavedDir() / TEXT("Playtest/sound.wav")), TEXT("sound demo written"));
		Step = 11;
	}
	if (IsMode(TEXT("drive")) || IsMode(TEXT("walls")) || IsMode(TEXT("hits")) || IsMode(TEXT("skid")) || IsMode(TEXT("bodies"))) Step = 30;
}

void URANDPlaytest::Next() { ++Step; StepTime = 0.0f; bEntered = false; }

void URANDPlaytest::Check(bool bOk, const FString& What)
{
	if (!bOk) ++Fails;
	UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST %s  %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What);
}

void URANDPlaytest::Say(const FString& What) { UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST ....  %s"), *What); }

void URANDPlaytest::PeopleLab()
{
	// On the plaza in front of the office, facing the sun.
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	APlayerController* PC = World->GetFirstPlayerController();
	const FVector Line(-700.0f, -1700.0f, 112.0f);
	static TArray<TWeakObjectPtr<ARANDCharacter_NPC>> Row;
	static int32 Take;
	if (!LabCamera.IsValid())
	{
		Take = 0;
		Row.Reset();
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) It->Destroy();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (int32 i = 0, Count = 1; i < Count; ++i)
		{
			ARANDCharacter_NPC* One = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Line + FVector(100.0f * i, 0.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), Params);
			if (!One) break;
			Count = One->GetNumBodies();
			One->SetBody(i);
			if (AController* Brain = One->GetController()) Brain->Destroy();
			One->GetCharacterMovement()->bRunPhysicsWithNoController = true;
			One->GetCharacterMovement()->bUseRVOAvoidance = false;
			Row.Add(One);
		}
		Andre->TeleportTo(Line + FVector(-130.0f, 0.0f, 0.0f), FRotator(0.0f, -90.0f, 0.0f), false, true);
		LabCamera = World->SpawnActor<ACameraActor>();
		StepTime = 0.0f;
	}
	PC->SetViewTarget(LabCamera.Get());
	TArray<UUserWidget*> Shown;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, Shown, UUserWidget::StaticClass(), true);
	for (UUserWidget* Widget : Shown) Widget->SetVisibility(ESlateVisibility::Collapsed);
	enum { Idle, Armed, Walk, Punch, Fall, Thrown, Die, Back };
	struct FTake { FString Name; int32 Do; float X, Back, High, LookHigh; };
	TArray<FTake> Takes = { { TEXT("andre"), Idle, -130.0f, 260.0f, 150.0f, 100.0f }, { TEXT("andre_face"), Idle, -130.0f, 95.0f, 168.0f, 160.0f }, { TEXT("andre_armed"), Armed, -130.0f, 230.0f, 150.0f, 110.0f } };
	for (int32 i = 0; i < Row.Num(); i += 5) Takes.Add({ FString::Printf(TEXT("line_%02d"), i), Idle, 100.0f * i + 200.0f, 380.0f, 150.0f, 95.0f });
	for (int32 i = 0; i < Row.Num(); i += 2) Takes.Add({ FString::Printf(TEXT("face_%02d"), i), Idle, 100.0f * i + 50.0f, 135.0f, 165.0f, 155.0f });
	Takes.Append({ { TEXT("walk_a"), Walk, 300.0f, 520.0f, 150.0f, 95.0f }, { TEXT("walk_b"), Walk, 1300.0f, 520.0f, 150.0f, 95.0f }, { TEXT("punch"), Punch, 500.0f, 520.0f, 170.0f, 95.0f },
		{ TEXT("fall"), Fall, 200.0f, 480.0f, 260.0f, 30.0f }, { TEXT("thrown"), Thrown, 900.0f, 620.0f, 300.0f, 60.0f },
		{ TEXT("andre_dead"), Die, -130.0f, 420.0f, 220.0f, 30.0f }, { TEXT("andre_back"), Back, 0.0f, 420.0f, 150.0f, 95.0f } });
	if (Take >= Takes.Num()) { Check(Row.Num() > 1, FString::Printf(TEXT("%d people in the line-up"), Row.Num())); Step = 11; return; }
	const FTake& T = Takes[Take];
	const FVector From = (T.Do == Back ? Andre->GetActorLocation() + FVector(0.0f, 0.0f, 10.0f) : Line) + FVector(T.X, -T.Back - (T.Do == Walk ? 330.0f : 0.0f), T.High - 98.0f), At = (T.Do == Back ? Andre->GetActorLocation() + FVector(0.0f, 0.0f, 10.0f) : Line) + FVector(T.X, T.Do == Walk ? -330.0f : 0.0f, T.LookHigh - 98.0f);
	LabCamera->SetActorLocationAndRotation(From, (At - From).Rotation());
	const bool bGo = bLabFresh;
	bLabFresh = false;
	Andre->GetCombatComponent()->SetArmed(T.Do == Armed);
	for (int32 i = 0; i < Row.Num(); ++i)
	{
		ARANDCharacter_NPC* One = Row[i].Get();
		if (!One) continue;
		if (T.Do == Walk) One->AddMovementInput(FVector(0.0f, -1.0f, 0.0f));
		if (T.Do == Punch && bGo) { One->TeleportTo(Line + FVector(100.0f * i, 0.0f, 0.0f), FRotator(0.0f, i % 2 ? -90.0f : -40.0f, 0.0f), false, true); }
		if (T.Do == Punch && StepTime > 1.6f && StepTime < 1.6f + FApp::GetDeltaTime() * 1.5f) One->Swing();
		if (T.Do == Fall && bGo && i < 6) UGameplayStatics::ApplyDamage(One, 500.0f, nullptr, nullptr, UDamageType::StaticClass());
		if (T.Do == Thrown && bGo && i >= 6) One->Strike(FVector(0.0f, 300.0f, 100.0f), 500.0f, nullptr, nullptr);
	}
	if (T.Do == Die && bGo) UGameplayStatics::ApplyDamage(Andre, 500.0f, nullptr, nullptr, UDamageType::StaticClass());
	const float Wait = T.Do == Die ? 2.6f : T.Do == Back ? 2.5f : T.Do <= Armed ? 1.0f : T.Do == Walk ? 2.0f : T.Do == Punch ? 1.95f : T.Do == Fall ? 2.6f : 1.6f;
	if (StepTime > (Take == 0 ? 5.0f : Wait))
	{
		Snap(TEXT("people_") + T.Name);
		const auto Height = [](const ACharacter* Who) { return Who->GetMesh()->GetBoneLocation(TEXT("head")).Z; };
		if (T.Do == Fall)
		{
			int32 Down = 0;
			for (int32 i = 0; i < 6; ++i) if (Row[i].IsValid() && Height(Row[i].Get()) < Line.Z - 50.0f) ++Down;
			Check(Down == 6, FString::Printf(TEXT("%d of 6 people who died are lying down"), Down));
		}
		if (T.Do == Die) Check(Height(Andre) < Line.Z - 50.0f, TEXT("Andre is lying down when he dies"));
		if (T.Do == Back) Check(!Andre->GetHealthComponent()->IsDead() && FVector::Dist2D(Andre->GetMesh()->GetBoneLocation(TEXT("head")), Andre->GetActorLocation()) < 60.0f && Height(Andre) > Andre->GetActorLocation().Z + 40.0f, TEXT("he is back on his feet, in one piece"));
		++Take;
		StepTime = 0.0f;
		bLabFresh = true;
	}
}

void URANDPlaytest::Snap(const FString& Name)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("RANDShots"))) return;
	FString Tag;      // so that several of them can photograph at once
	FParse::Value(FCommandLine::Get(), TEXT("-RANDShotTag="), Tag);
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Playtest/%s%02d_%s.png"), *Tag, Shot++, *Name), true, false);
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
		static int32 Starts;
		if (++Starts > 1 && IsMode(TEXT("again"))) { Next(); break; } // straight into the game, without a title
		Check(HUD->GetMenuWidget()->GetMenu() == ERANDMenu::Title && UGameplayStatics::IsGamePaused(this), TEXT("title screen is up and the game is paused"));
		Snap(TEXT("title"));
		Next();
		break;
	case 1:
		if (StepTime < 0.5f) break;
		if (Mark == FVector::OneVector) // Enter is in; on a first start the title waits for the shaders
		{
			if (HUD->GetMenuWidget()->GetMenu() != ERANDMenu::Closed && StepTime < 200.0f) break;
			const bool bStarted = HUD->GetMenuWidget()->GetMenu() == ERANDMenu::Closed;
			Check(bStarted, FString::Printf(TEXT("Enter starts the game (after %.1f s)"), StepTime - 0.5f));
			if (!bStarted) HUD->GetMenuWidget()->Close();
			Mark = FVector::ZeroVector;
			Next();
			ChooseMode();
			break;
		}
		static int32 Cleared; // "again" opens the level a second time, and wants to find what it left
		if (!IsMode(TEXT("resume")) && (Cleared++ == 0 || !IsMode(TEXT("again"))))
		{
			UGameplayStatics::DeleteGameInSlot(URANDSaveGame::GetSlotName(), 0);
			UGameplayStatics::DeleteGameInSlot(URANDSaveGame::GetSlotName(true), 0);
		}
		{
			const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
			FSlateApplication::Get().ProcessKeyDownEvent(Enter);
			FSlateApplication::Get().ProcessKeyUpEvent(Enter);
		}
		Mark = FVector::OneVector;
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
		for (TActorIterator<ARANDTraffic> It(GetWorld()); It; ++It)
		{
			Check(It->CountMoving() >= 3 && It->TotalDistance > 5000.0, FString::Printf(TEXT("traffic drives: %d cars moving, %.0f m so far"), It->CountMoving(), It->TotalDistance / 100.0));
		}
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
		LabSpeed = Car->GetSpeedKmh();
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
			Check(Car->GetSpeedKmh() < FMath::Max(25.0f, LabSpeed * 0.6f), FString::Printf(TEXT("the handbrake slows the car (%.0f to %.0f km/h in 2.5 s)"), LabSpeed, Car->GetSpeedKmh()));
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
			LabPeak = 0.0f;
			LabMag = Andre->GetCombatComponent()->GetShotsFired();
		}
		LabPeak = FMath::Max(LabPeak, Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS)); // an officer round the corner may have him before the end
		if (StepTime < 0.5f) break;
		if (StepTime < 0.5f + Dt * 1.5f) { Tap(EKeys::LeftMouseButton); break; }
		if (StepTime < 6.0f) break;
		Check(LabPeak > MarkValue, FString::Printf(TEXT("firing in public draws heat (%.0f, %d shot fired, now %.0f%s)"), LabPeak, Andre->GetCombatComponent()->GetShotsFired() - LabMag, Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS),
			Andre->GetCombatComponent()->IsArmed() ? TEXT("") : TEXT(", arrested for it")));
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
		if (!bHurt && StepTime < 70.0f) break;
		Check(bHurt, FString::Printf(TEXT("police reach and hit a stationary suspect (%.0f s)"), StepTime));
		Snap(TEXT("arrest"));
		Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 40.0f);
		Andre->GetCombatComponent()->SetArmed(true);
		Mark = Andre->GetActorLocation();
		Step = 15; StepTime = 0.0f; bEntered = false;
		break;
	}
	case 15: // and at Wanted, with the officers right there, they arrest him instead
	{
		const bool bTaken = Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS) <= 0.0f;
		if (!bTaken && StepTime < 60.0f)
		{
			Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 40.0f);
			break;
		}
		Check(bTaken && !Andre->GetCombatComponent()->IsArmed() && !Andre->GetHealthComponent()->IsDead(), FString::Printf(TEXT("arrested after %.0f s: fined, disarmed, released"), StepTime));
		Snap(TEXT("arrested"));
		Step = 12;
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
		if (StepTime < 14.0f) break;
		for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->bKept) Say(FString::Printf(TEXT("his: %s, engine %d, tyres %d, rims %d, at %s"), *It->DisplayName, It->EngineStage, It->TyreStage, It->Work.Rims, *It->GetActorLocation().ToCompactString()));
		{
			// The newest save wins, manual or automatic, so ask the file itself what to expect.
			const URANDSaveGame* Saved = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(URANDSaveGame::GetNewestSlot(), 0));
			SavedMission = Saved ? Saved->ActiveMission : NAME_None;
		}
		Check(!SavedMission.IsNone() && URANDMissionManager::Get(this)->GetActiveMissionID() == SavedMission, FString::Printf(TEXT("Continue resumes the saved mission (saved %s, now %s, %s)"), *SavedMission.ToString(),
			*URANDMissionManager::Get(this)->GetActiveMissionID().ToString(), *ARANDHUD::Rand(Andre->GetEconomyComponent()->GetBalance())));
		Check(URANDMissionManager::Get(this)->GetObjectiveTarget() != nullptr, TEXT("and its objective is marked"));
		Step = 11; StepTime = 0.0f;
		break;
	case 30:
		if (bFirst)
		{
			// An empty street for the crash lab.
			for (TActorIterator<ARANDTraffic> It(GetWorld()); It; ++It) It->Destroy();
			for (TActorIterator<ARANDTrafficCar> It(GetWorld()); It; ++It) It->Destroy();
			for (TActorIterator<ARANDTaxi> It(GetWorld()); It; ++It) if (!It->ActorHasTag(TEXT("Parked"))) It->Destroy();
			if (IsMode(TEXT("drive"))) // nor anybody crossing it while the stopwatch runs
			{
				for (TActorIterator<ARANDNPCSpawner> It(GetWorld()); It; ++It) It->Destroy();
				for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It) if (!It->GetHealthComponent()->bInvulnerable) It->Destroy();
			}
		}
		CrashLab();
		break;
	case 34:
		AuditLab();
		break;
	case 36:
		PeopleLab();
		break;
	case 38:
		CaughtLab();
		break;
	case 37:
		PlayFlow();
		break;
	case 39:
		GunLab();
		break;
	case 40:
		if (StepTime > 3.0f) GunLook();
		break;
	case 41:
		if (StepTime > 2.0f) HouseLook();
		break;
	case 42:
		Shootout();
		break;
	case 43:
		TurfLab();
		break;
	case 44:
		if (StepTime > 2.0f) ShootLook();
		break;
	case 45:
		MapLab();
		break;
	case 46:
		if (StepTime > 2.0f) MapLook();
		break;
	case 47:
		CityLab();
		break;
	case 48:
		ShopLab();
		break;
	case 49:
		HomeLab();
		break;
	case 50:
		CarsLab();
		break;
	case 51:
		if (StepTime > 2.0f) NewLook();
		break;
	case 52:
		if (StepTime > 2.0f) ChaseLab();
		break;
	case 53:
		if (StepTime > 2.0f) TownsLab();
		break;
	case 54:
		if (StepTime > 2.0f) ThrownLab();
		break;
	case 55:
		if (StepTime > 2.0f) VeldLab();
		break;
	case 57:
		if (StepTime > 2.0f) TuneLab();
		break;
	case 58:
		if (StepTime > 2.0f) DaysLab();
		break;
	case 59:
		if (StepTime > 4.0f) AgainLab();
		break;
	case 56:
		if (StepTime > 2.0f) WorldLab();
		break;
	case 35:
		SoakLab();
		break;
	case 33:
		if (StepTime < 3.0f) break; // after the starting money has arrived
		SideJobLab();
		break;
	case 31:
		TrafficLab();
		break;
	case 32:
		if (bFirst) for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->bOwned) Car = *It;
		if (StepTime > 4.0f && Shot == 1) Snap(TEXT("look_street"));
		if (StepTime > 5.0f && Shot == 2 && Car.IsValid() && !Andre->GetVehicle()) IInteractable::Execute_OnInteract(Car.Get(), Andre);
		if (StepTime > 7.0f && Shot == 2) Snap(TEXT("look_car"));
		if (Shot >= 3 && StepTime > 8.0f)
		{
			// Postcards: a shopfront, a street corner, down a street, over the roofs.
			static const struct { const TCHAR* Name; FVector At, Look; } Views[] = {
				{ TEXT("look_shops"), FVector(8900.0f, 4100.0f, 170.0f), FVector(8300.0f, 5000.0f, 230.0f) },
				{ TEXT("look_corner"), FVector(3000.0f, 3000.0f, 200.0f), FVector(6000.0f, 6400.0f, 1300.0f) },
				{ TEXT("look_avenue"), FVector(-3400.0f, -9500.0f, 260.0f), FVector(-3500.0f, 9000.0f, 1100.0f) },
				{ TEXT("look_walls"), FVector(-5200.0f, 3700.0f, 1500.0f), FVector(-6100.0f, 5100.0f, 1600.0f) },
				{ TEXT("look_roofs"), FVector(-9000.0f, -9000.0f, 7500.0f), FVector(2000.0f, 2000.0f, 1500.0f) },
			};
			const int32 View = Shot - 3;
			if (View >= UE_ARRAY_COUNT(Views)) { Step = 11; break; }
			if (!LabCamera.IsValid()) LabCamera = GetWorld()->SpawnActor<ACameraActor>();
			LabCamera->SetActorLocationAndRotation(Views[View].At, (Views[View].Look - Views[View].At).Rotation());
			PC->SetViewTarget(LabCamera.Get());
			if (StepTime > 11.0f) { Snap(Views[View].Name); StepTime = 8.0f; }
		}
		else if (StepTime > 8.0f) Step = 11;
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

void URANDPlaytest::CrashLab()
{
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	LabTime += FApp::GetDeltaTime();
	const float T = LabTime;

	auto Phase = [this](int32 To) { Lab = To; LabTime = 0.0f; bLabHit = false; };
	auto Prop = [&](const TCHAR* Shape, FVector Ahead, FVector Scale)
	{
		if (LabProp.IsValid()) LabProp->Destroy();
		AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(LabStart.TransformPosition(Ahead), LabStart.Rotator());
		A->SetMobility(EComponentMobility::Movable);
		A->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Shape));
		A->SetActorScale3D(Scale);
		A->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
		LabProp = A;
	};
	auto Launch = [&](float Kmh)
	{
		Car->Repair();
		Car->SetActorTransform(LabStart, false, nullptr, ETeleportType::TeleportPhysics);
		Car->GetMesh()->SetPhysicsLinearVelocity(LabStart.GetRotation().GetForwardVector() * Kmh / 0.036f);
		LabSpeed = Kmh;
		LabDelta = LabPeak = 0.0f;
		Andre->GetHealthComponent()->Revive();
		Andre->GetWantedComponent()->ClearAllHeat();
	};
	auto Look = [&](FVector Eye, FVector At)
	{
		if (!LabCamera.IsValid()) LabCamera = World->SpawnActor<ACameraActor>();
		const FVector From = LabStart.TransformPosition(Eye);
		LabCamera->SetActorLocationAndRotation(From, (LabStart.TransformPosition(At) - From).Rotation());
		PC->SetViewTarget(LabCamera.Get());
	};
	const FVector Local = Car.IsValid() ? LabStart.InverseTransformPosition(Car->GetActorLocation()) : FVector::ZeroVector;
	const FVector LocalVel = Car.IsValid() ? LabStart.InverseTransformVectorNoScale(Car->GetVelocity()) * 0.036f : FVector::ZeroVector;
	// What a crash lab quotes: how much shorter the car got at the bumper, not the worst single node.
	float Crush = 0.0f;
	for (const float Side : { -60.0f, -30.0f, 0.0f, 30.0f, 60.0f })
	{
		if (Car.IsValid()) Crush = FMath::Max(Crush, -Car->GetCrashComponent()->GetDisplacement(FVector(235.0f, Side, 50.0f)).X);
	}
	auto Report = [&](const FString& Name)
	{
		return FString::Printf(TEXT("%s: speed change %.0f km/h, peak %.0f g, crush %.0f cm, leaves at %.0f km/h, turned %.0f deg, engine %.0f%%, Andre %.0f hp"), *Name, LabDelta, LabPeak, Crush,
			LocalVel.X, FRotator::NormalizeAxis(Car->GetActorRotation().Yaw - LabStart.Rotator().Yaw), Car->GetEngineHealth() * 100.0f, Andre->GetHealthComponent()->GetHealth());
	};

	auto SkidPhase = [&](int32 To) { Phase(To); Skid = FSkid(); LabDelta = 0.0f; };
	if (Lab > 100 && Car.IsValid())
	{
		const FVector Body = Car->GetActorTransform().InverseTransformVectorNoScale(Car->GetVelocity());
		Skid.YawRate = Car->GetMesh()->GetPhysicsAngularVelocityInDegrees().Z;
		if (T > 0.05f) Skid.Heading += Skid.YawRate * FApp::GetDeltaTime();
		// Positive when the nose points right of where the car is going.
		Skid.Slip = Car->GetSpeedKmh() > 5.0f ? -FMath::RadiansToDegrees(FMath::Atan2(Body.Y, Body.X)) : 0.0f;
		Skid.WorstSlip = FMath::Max(Skid.WorstSlip, FMath::Abs(Skid.Slip));
		Skid.Side = FMath::Max(Skid.Side, Local.Y);
		if (T > 0.3f) Skid.WorstScreech = FMath::Max(Skid.WorstScreech, Car->GetTyreSlip());
		if (T >= Skid.NextLine)
		{
			Skid.NextLine = T + 0.1f;
			const UChaosWheeledVehicleMovementComponent* Move = CastChecked<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovementComponent());
			UE_LOG(LogRANDPlaytest, Verbose, TEXT("SKID %d t %.2f v %.0f heading %.1f rate %.0f slip %.1f wheel %.1f"), Lab, T, Car->GetSpeedKmh(), Skid.Heading, Skid.YawRate, Skid.Slip, Move->Wheels.Num() ? Move->Wheels[0]->GetSteerAngle() : 0.0f);
		}
	}

	switch (Lab)
	{
	case 0:
		if (T < 2.0f) break; // let it settle on its springs
		for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (It->bOwned) Car = *It;
		if (!Car.IsValid()) { Check(false, TEXT("lab car")); Finish(); return; }
		LabStart = FTransform(FRotator(0.0f, Car->GetActorRotation().Yaw, 0.0f), Car->GetActorLocation());
		LabStart.SetLocation(LabStart.TransformPosition(FVector(0.0f, 360.0f, 0.0f))); // off the kerb, clear of the lamp posts
		Car->SetActorTransform(LabStart, false, nullptr, ETeleportType::TeleportPhysics);
		IInteractable::Execute_OnInteract(Car.Get(), Andre);
		Car->GetCrashComponent()->OnCrash.AddWeakLambda(this, [this](float DeltaV, float G) { if (DeltaV > LabDelta) { LabDelta = DeltaV; LabPeak = G; } });
		{
			const FBodyInstance* Rigid = Car->GetMesh()->GetBodyInstance();
			const FVector I = Rigid->GetBodyInertiaTensor() / 10000.0f;
			UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST ....  mass %.0f kg, inertia roll %.0f pitch %.0f yaw %.0f kg m2, height %.0f"), Rigid->GetBodyMass(), I.X, I.Y, I.Z, Car->GetActorLocation().Z);
		}
		{
			TArray<UStaticMeshComponent*> Parts;
			Car->GetComponents(Parts);
			int32 Upright = 0;
			for (const UStaticMeshComponent* Part : Parts)
			{
				if (Part->GetName().StartsWith(TEXT("Wheel")) && FMath::Abs(Part->GetRightVector() | Car->GetActorRightVector()) > 0.97) ++Upright;
			}
			Check(Upright == 4, FString::Printf(TEXT("%d of 4 wheels stand upright on their axles"), Upright));
		}
		Phase(IsMode(TEXT("skid")) ? 100 : IsMode(TEXT("walls")) ? 34 : IsMode(TEXT("hits")) ? 70 : IsMode(TEXT("bodies")) ? 110 : 1);
		break;
	case 99:
		UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST ....  crash solver: worst frame %.1f ms, %.0f us per step per car, bodywork %.2f ms a frame"), World->GetSubsystem<URANDCrashSubsystem>()->WorstMs,
			(World->GetSubsystem<URANDCrashSubsystem>()->TotalMs - World->GetSubsystem<URANDCrashSubsystem>()->SkinMs) * 1000.0 / FMath::Max<int64>(1, World->GetSubsystem<URANDCrashSubsystem>()->TotalSteps),
			World->GetSubsystem<URANDCrashSubsystem>()->SkinMs / FMath::Max<int64>(1, World->GetSubsystem<URANDCrashSubsystem>()->SkinFrames));
		Step = 11;
		StepTime = 0.0f;
		break;
	case 1: // full throttle, then brakes
		if (!bLabHit) { bLabHit = true; Mark = FVector::ZeroVector; Key(EKeys::W, true); LabSpeed = 0.0f; }
		if (LabSpeed == 0.0f && Car->GetSpeedKmh() >= 80.0f) LabSpeed = T;
		if (Car->GetSpeedKmh() < 80.0f && T < 12.0f) break;
		Check(LabSpeed > 3.0f && LabSpeed < 8.0f, FString::Printf(TEXT("0 to 80 km/h in %.1f s over %.0f m (a quick road car: 4 to 6 s)"), T, Local.X / 100.0f));
		Key(EKeys::W, false);
		Key(EKeys::S, true);
		Mark = Car->GetActorLocation();
		Phase(2);
		break;
	case 2:
		if (Car->GetSpeedKmh() > 2.0f && T < 8.0f) break;
		{
			const float Distance = FVector::Dist2D(Mark, Car->GetActorLocation()) / 100.0f;
			// v^2 / 2d: 80 km/h is 22.2 m/s.
			Check(Distance > 14.0f && Distance < 24.0f, FString::Printf(TEXT("80 to 0 km/h in %.0f m, %.2f g (want 14 to 24 m; an ordinary road car 25 to 30)"), Distance, 22.2f * 22.2f / (2.0f * Distance * 9.81f)));
		}
		Key(EKeys::S, false);
		Launch(55.0f);
		MarkValue = 0.0f;
		Key(EKeys::D, true);
		Phase(3);
		break;
	case 3: // steady turn
		if (T > 0.8f)
		{
			// Average turn rate of the path itself times speed, from here to the end of the phase.
			const FVector Now = Car->GetVelocity();
			if (!bLabHit) { bLabHit = true; Mark = Now; LabSpeed = T; }
			else if (T > LabSpeed + 0.3f) LabPeak = FMath::Acos(FMath::Clamp(Now.GetSafeNormal2D() | Mark.GetSafeNormal2D(), -1.0, 1.0)) / (T - LabSpeed) * (Now.Size2D() + Mark.Size2D()) / 2.0f / 981.0f;
			MarkValue = FMath::Max(MarkValue, FMath::Abs(Car->GetActorRotation().Roll));
		}
		if (T < 1.6f) break;
		Key(EKeys::D, false);
		Check(LabPeak > 1.15f && LabPeak < 1.8f && Car->GetActorUpVector().Z > 0.9f, FString::Printf(TEXT("hard corner pulls %.2f g with %.1f deg of body roll (want 1.15 to 1.8; an ordinary road car 0.8 to 1.0)"), LabPeak, MarkValue));
		Phase(99);
		break;
	case 34: // showroom: undamaged car, front quarter and rear quarter
		if (!bLabHit) { bLabHit = true; Look(FVector(330, -420, 120), FVector(20, 0, 45)); }
		if (T > 0.6f && T - FApp::GetDeltaTime() <= 0.6f) Snap(TEXT("car_front"));
		if (T > 0.8f && T - FApp::GetDeltaTime() <= 0.8f) Look(FVector(-380, 380, 140), FVector(-20, 0, 45));
		if (T > 1.4f && T - FApp::GetDeltaTime() <= 1.4f) Snap(TEXT("car_rear"));
		if (T > 1.6f) Phase(35);
		break;
	case 35:
		Prop(TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(1500, 0, 100), FVector(2, 8, 4));
		Look(FVector(850, -620, 230), FVector(1230, 0, 40));
		Launch(8.0f);
		Car->SetActorLocation(LabStart.TransformPosition(FVector(1100, 0, 0)), false, nullptr, ETeleportType::TeleportPhysics);
		Phase(4);
		break;
	case 4:
		if (T < 2.0f) break;
		Check(Crush < 12.0f, Report(TEXT("8 km/h bump")));
		Launch(56.0f);
		Phase(5);
		break;
	case 5: // the standard full-width barrier test
		if (!bLabHit && Crush > 30.0f) { bLabHit = true; Snap(TEXT("crash_wall_during")); }
		if (T < 2.5f) break;
		Snap(TEXT("crash_wall56"));
		Check(Crush > 35.0f && Crush < 95.0f && LabPeak > 20.0f && LabPeak < 70.0f && LocalVel.X > -12.0f, Report(TEXT("56 km/h wall (real: 45 to 70 cm, 30 to 50 g, small rebound)")));
		Phase(50);
		break;
	case 50:
		if (T < 0.3f) break;
		Launch(100.0f);
		Phase(6);
		break;
	case 6:
		if (T < 2.0f) break;
		Snap(TEXT("crash_wall100"));
		Check(Crush > 60.0f && Local.X < 1420.0f && Car->GetEngineHealth() <= 0.0f, Report(TEXT("100 km/h wall")));
		Phase(60);
		break;
	case 60:
		if (T < 0.3f) break;
		if (!Car->IsOccupied() && T < 6.0f) // the last wall killed him: wait for him to come round, then put him back in
		{
			if (!Andre->GetHealthComponent()->IsDead()) IInteractable::Execute_OnInteract(Car.Get(), Andre);
			break;
		}
		Prop(TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(1500, 110, 100), FVector(2, 1.6f, 4));
		Launch(64.0f);
		Phase(7);
		break;
	case 7: // overlap test: must swing round the corner it caught
		if (T < 2.5f) break;
		Snap(TEXT("crash_offset64"));
		Check(FMath::Abs(Car->GetActorRotation().Yaw - LabStart.Rotator().Yaw) > 5.0f, Report(TEXT("64 km/h offset wall")));
		Phase(62);
		break;
	case 62: // it may still be rolling back, and only a stopped car can be repaired
		Key(EKeys::SpaceBar, true);
		if ((Car->GetSpeedKmh() > 2.0f || Car->GetCrashComponent()->IsSimulating()) && T < 6.0f) break;
		if (T < 0.5f) break;
		Key(EKeys::SpaceBar, false);
		Tap(EKeys::BackSpace); // nose still against the wall: it must come back whole, clear of it, and stay put
		Phase(61);
		break;
	case 61:
		if (T < 1.5f) break;
		Snap(TEXT("repaired_at_wall"));
		Check(Crush < 2.0f && Car->GetEngineHealth() == 1.0f && Car->GetSpeedKmh() < 3.0f && Car->GetActorUpVector().Z > 0.95f,
			FString::Printf(TEXT("repair against a wall: crush %.1f cm, %.0f km/h afterwards"), Crush, Car->GetSpeedKmh()));
		Phase(99);
		break;
	case 70:
		if (T < 0.3f) break;
		Look(FVector(850, -620, 230), FVector(1230, 0, 40));
		Prop(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(1500, 0, 150), FVector(0.3f, 0.3f, 5));
		Launch(50.0f);
		Phase(8);
		break;
	case 8: // pole: deep and narrow
	{
		static FString Seen;
		static float Told;
		if (T < 0.1f) { Seen.Reset(); Told = -1.0f; }
		if (T - Told > 0.2f && T < 2.2f)
		{
			Told = T;
			Seen += FString::Printf(TEXT("%.1fs %.0f,%.0f,%.0f %.0fkmh yaw %.0f; "), T, Local.X, Local.Y, Local.Z, Car->GetSpeedKmh(), Car->GetActorRotation().Yaw - LabStart.Rotator().Yaw);
			TArray<FOverlapResult> About;
			World->OverlapMultiByObjectType(About, Car->GetActorLocation() + Car->GetActorForwardVector() * 150.0, Car->GetActorQuat(), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeBox(FVector(330.0, 130.0, 60.0)), FCollisionQueryParams(NAME_None, false, Car.Get()));
			for (const FOverlapResult& One : About) if (One.GetActor() && One.GetActor() != Andre) Seen += FString::Printf(TEXT("[%s %s] "), *One.GetActor()->GetName(), *GetNameSafe(One.GetComponent()));
		}
		if (T < 2.5f) break;
		if (Car->GetCrashComponent()->GetMaxCrush() < 10.0f) Say(Seen);
		Snap(TEXT("crash_pole50"));
		const float Middle = Car->GetCrashComponent()->GetDisplacement(FVector(225, 0, 50)).Size();
		const float Corner = Car->GetCrashComponent()->GetDisplacement(FVector(215, 85, 50)).Size();
		Check(Middle > 30.0f && Middle > Corner * 1.4f && Local.X < 1420.0f, Report(FString::Printf(TEXT("50 km/h pole, centre %.0f cm vs corner %.0f cm"), Middle, Corner)));
		Phase(80);
		break;
	}
	case 80: // into a parked car, off centre
		if (T < 0.3f) break;
		if (LabProp.IsValid()) LabProp->Destroy();
		for (TActorIterator<ARANDVehicle> It(World); It; ++It)
		{
			if (*It == Car.Get()) continue;
			LabProp = *It;
			It->SetActorTransform(FTransform(LabStart.GetRotation() * FQuat(FRotator(0, 180, 0)), LabStart.TransformPosition(FVector(1500, 60, 0))), false, nullptr, ETeleportType::TeleportPhysics);
			break;
		}
		Launch(60.0f);
		MarkValue = 0.0f;
		Phase(9);
		break;
	case 9:
	{
		ARANDVehicle* Other = Cast<ARANDVehicle>(LabProp.Get());
		const float OtherSpeed = LabStart.InverseTransformVectorNoScale(Other->GetVelocity()).X * 0.036f;
		if (!bLabHit)
		{
			LabSpeed = LocalVel.X + 0.0f > 0.0f && !Car->GetCrashComponent()->IsSimulating() ? LocalVel.X : LabSpeed;
			if (MarkValue == 0.0f && Car->GetCrashComponent()->IsSimulating()) MarkValue = T;
			if ((MarkValue > 0.0f && T > MarkValue + 0.2f) || T > 2.5f)
			{
				bLabHit = true;
				Check(FMath::Abs(LocalVel.X + OtherSpeed - LabSpeed) < LabSpeed * 0.3f && OtherSpeed > 10.0f, FString::Printf(
					TEXT("car into car: %.0f + 0 km/h before, %.0f + %.0f after (momentum kept)"), LabSpeed, LocalVel.X, OtherSpeed));
				Check(Crush > 10.0f && Other->GetCrashComponent()->GetMaxCrush() > 10.0f, FString::Printf(TEXT("both crumple: %.0f cm and %.0f cm"), Crush, Other->GetCrashComponent()->GetMaxCrush()));
			}
		}
		if (T < 3.0f) break;
		Snap(TEXT("crash_cars"));
		Phase(90);
		break;
	}
	case 90: // a pedestrian
		if (T < 0.3f) break;
		LabProp->SetActorLocation(LabStart.TransformPosition(FVector(6000, 0, 0)), false, nullptr, ETeleportType::TeleportPhysics);
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It)
		{
			if (It->GetHealthComponent()->bInvulnerable || It->GetHealthComponent()->IsDead()) continue;
			LabProp = *It;
			if (AController* Brain = It->GetController()) Brain->UnPossess();
			It->TeleportTo(LabStart.TransformPosition(FVector(1000, 0, 100)), FRotator::ZeroRotator, false, true);
			break;
		}
		Launch(50.0f);
		Phase(10);
		break;
	case 10:
	{
		ARANDCharacter_NPC* Person = Cast<ARANDCharacter_NPC>(LabProp.Get());
		if (!bLabHit && Person && Person->GetHealthComponent()->IsDead()) { bLabHit = true; LabTime = 10.0f; }
		if (T < 3.0f || (bLabHit && T < 10.35f)) break;
		Snap(TEXT("crash_person"));
		Check(bLabHit && Person->GetMesh()->IsSimulatingPhysics(), TEXT("50 km/h pedestrian: thrown as a ragdoll"));
		Phase(11);
		break;
	}
	case 11:
		Key(EKeys::S, Car->GetSpeedKmh() > 4.0f); // only a stopped car can be repaired
		if ((Car->GetSpeedKmh() > 4.0f && T < 6.0f) || T < 0.5f) break;
		Key(EKeys::S, false);
		Say(FString::Printf(TEXT("calls the panel-beater after %.1f s at %.1f km/h"), T, Car->GetSpeedKmh()));
		Tap(EKeys::BackSpace);
		Phase(12);
		break;
	case 12:
		if (T < 0.5f) break;
		Check(FMath::Abs(Crush) < 0.1f && Car->GetEngineHealth() > 0.999f, FString::Printf(TEXT("Backspace repairs the car (crush %.5f cm, engine %.4f%%, %.1f km/h, in a crash: %d)"), Crush, Car->GetEngineHealth() * 100.0f, Car->GetSpeedKmh(), Car->GetCrashComponent()->IsSimulating()));
		Phase(99);
		break;

	// --- Skid pad: 400 m of flat tar in the sky, nothing to hit -----------------
	case 110: // a person must never wreck a car: twenty of them, standing and lying, at all speeds and across its whole width
		if (T < 0.2f) break;
		LabProp = nullptr;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It)
		{
			if (It->GetHealthComponent()->bInvulnerable || It->GetHealthComponent()->IsDead()) continue;
			LabProp = *It;
			if (AController* Brain = It->GetController()) Brain->UnPossess();
			It->TeleportTo(LabStart.TransformPosition(FVector(1100, (LabMag % 7 - 3) * 28.0f, 100)), FRotator(0.0f, LabMag * 47.0f, 0.0f), false, true);
			if (LabMag % 2) UGameplayStatics::ApplyDamage(*It, 1000.0f, nullptr, nullptr, nullptr);
			break;
		}
		if (!LabProp.IsValid()) { Check(false, FString::Printf(TEXT("ran out of people after %d"), LabMag)); Phase(99); break; }
		Phase(111);
		break;
	case 111:
		if (T < (LabMag % 2 ? 2.5f : 0.3f)) break; // time to fall down
		Launch(35.0f + LabMag % 5 * 17.0f);
		Key(EKeys::W, true);
		Phase(112);
		break;
	case 112:
		if (T < 2.0f) break;
		Key(EKeys::W, false);
		UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST ....  person %d (%s) at %.0f km/h: bodywork %.0f cm, speed change %.0f km/h"), LabMag, LabMag % 2 ? TEXT("lying") : TEXT("standing"), LabSpeed, Car->GetCrashComponent()->GetMaxCrush(), LabDelta);
		LabWorst = FMath::Max(LabWorst, Car->GetCrashComponent()->GetMaxCrush());
		LabWorstDelta = FMath::Max(LabWorstDelta, LabDelta);
		if (LabProp.IsValid()) LabProp->Destroy();
		if (++LabMag < 20) { Phase(110); break; }
		Check(LabWorst < 35.0f && LabWorstDelta < 15.0f, FString::Printf(TEXT("twenty people under the wheels: at worst %.0f cm of dent and %.0f km/h lost"), LabWorst, LabWorstDelta));
		LabStart = FTransform(FRotator(0.0f, -90.0f, 0.0f), FVector(6100.0f, 16300.0f, 30.0f)); // on the lawn of the estate, facing its garden wall
		Launch(60.0f);
		Phase(113);
		break;
	case 113:
	case 114:
		if (T < 2.5f) break;
		Snap(Lab == 113 ? TEXT("crash_garden_wall") : TEXT("crash_house"));
		Check(Crush > 15.0f && Crush < 120.0f && Local.X < 1300.0f, Report(Lab == 113 ? TEXT("60 km/h into the garden wall") : TEXT("60 km/h into the front of the house")));
		if (Lab == 114) { Phase(99); break; }
		LabStart = FTransform(FRotator(0.0f, 90.0f, 0.0f), FVector(2900.0f, 17700.0f, 30.0f)); // on the forecourt, facing the stone
		Launch(60.0f);
		Phase(114);
		break;
	case 100:
		if (!bLabHit)
		{
			bLabHit = true;
			LabStart = FTransform(FVector(0.0f, 0.0f, 60000.0f));
			Prop(TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(0.0f, 0.0f, -50.0f), FVector(400.0f, 400.0f, 1.0f));
			Car->SetActorTransform(FTransform(FVector(0.0f, 0.0f, 60040.0f)), false, nullptr, ETeleportType::TeleportPhysics);
			Car->GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
		}
		if (T < 2.0f) break;
		LabStart.SetLocation(FVector(0.0f, 0.0f, Car->GetActorLocation().Z));
		if (FParse::Param(FCommandLine::Get(), TEXT("RANDSkidFast"))) { Launch(60.0f); SkidPhase(105); break; }
		Launch(40.0f);
		SkidPhase(101);
		break;
	case 101: // how quickly it answers the wheel, and what it settles at
		Key(EKeys::D, T > 0.3f);
		if (T > 0.3f && LabDelta == 0.0f && Skid.YawRate > 15.0f) LabDelta = T - 0.3f;
		if (T < 1.8f) break;
		Key(EKeys::D, false);
		Check(LabDelta > 0.0f && LabDelta < 0.35f && Skid.YawRate > 25.0f && Skid.YawRate < 85.0f,
			FString::Printf(TEXT("at 40 km/h it is turning %.2f s after the key and holds %.0f deg/s (want under 0.35 s)"), LabDelta, Skid.YawRate));
		Launch(60.0f);
		SkidPhase(102);
		break;
	case 102: // a dab, to change lanes
		Key(EKeys::D, T > 0.3f && T < 0.45f);
		if (T < 1.5f) break;
		Check(Skid.Heading > 0.8f && Skid.Heading < 8.0f, FString::Printf(TEXT("a dab at 60 km/h changes heading by %.1f deg (want 1 to 8)"), Skid.Heading));
		Launch(60.0f);
		SkidPhase(103);
		break;
	case 103: // handbrake turn
		Key(EKeys::D, T > 0.3f);
		Key(EKeys::SpaceBar, T > 0.5f);
		if (T > 1.1f && T - FApp::GetDeltaTime() <= 1.1f) Snap(TEXT("handbrake_turn"));
		if (T < 4.0f) break;
		Key(EKeys::D, false);
		Key(EKeys::SpaceBar, false);
		Check(Skid.WorstScreech > 0.7f, FString::Printf(TEXT("and they howl in a slide (%.2f)"), Skid.WorstScreech));
		Check(Skid.Heading > 120.0f && Skid.Heading < 270.0f && Car->GetActorUpVector().Z > 0.95f && Car->GetSpeedKmh() < 5.0f,
			FString::Printf(TEXT("handbrake turn from 60 km/h comes round %.0f deg and stops at %.0f km/h (want about 180)"), Skid.Heading, Car->GetSpeedKmh()));
		Launch(60.0f);
		SkidPhase(104);
		break;
	case 104: // hang the tail out, then catch it the way a driver does
		if (T < 0.3f) break;
		if (LabDelta == 0.0f)
		{
			Key(EKeys::D, true);
			Key(EKeys::SpaceBar, T > 0.45f);
			if (Skid.Slip > 25.0f || T > 2.5f) { LabDelta = T; MarkValue = Skid.Heading; Key(EKeys::SpaceBar, false); }
			break;
		}
		// Steer into it while it is still sideways, throttle to pull it straight.
		Key(EKeys::D, Skid.Slip < -6.0f);
		Key(EKeys::A, Skid.Slip > 6.0f);
		Key(EKeys::W, T > LabDelta + 0.3f);
		if (T < LabDelta + 3.0f) break;
		for (const FKey& Held : { EKeys::A, EKeys::D, EKeys::W }) Key(Held, false);
		Check(Skid.WorstSlip > 25.0f && Skid.WorstSlip < 70.0f && FMath::Abs(Skid.Slip) < 6.0f && Car->GetSpeedKmh() > 20.0f,
			FString::Printf(TEXT("a %.0f deg slide is caught: %.0f deg out at the end, %.0f km/h, heading %.0f deg"), Skid.WorstSlip, Skid.Slip, Car->GetSpeedKmh(), Skid.Heading));
		if (FParse::Param(FCommandLine::Get(), TEXT("RANDSkidSlow"))) { Phase(99); break; }
		Launch(60.0f);
		SkidPhase(105);
		break;
	case 105: // handbrake alone, off a bump: nobody steering must not mean a spin
		Key(EKeys::SpaceBar, T > 0.3f);
		if (LabDelta == 0.0f && T > 0.3f)
		{
			LabDelta = 1.0f;
			Mark = Car->GetActorLocation();
			Car->GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector(0.0f, 0.0f, 15.0f));
		}
		if (T < 6.0f && Car->GetSpeedKmh() > 2.0f) break;
		Key(EKeys::SpaceBar, false);
		Check(FMath::Abs(Skid.Heading) < 25.0f && Skid.WorstSlip < 15.0f && T > 2.0f && T < 6.0f,
			FString::Printf(TEXT("handbrake alone, after a shove, stops it from 60 km/h in %.0f m, %.0f deg off straight"), FVector::Dist2D(Mark, Car->GetActorLocation()) / 100.0f, Skid.Heading));
		Launch(110.0f);
		SkidPhase(106);
		break;
	case 106: // swerve round something at speed
		Key(EKeys::D, (T > 0.3f && T < 0.7f) || (T > 1.5f && T < 1.9f));
		Key(EKeys::A, T > 0.7f && T < 1.5f);
		if (T < 3.5f) break;
		Check(Skid.WorstSlip < 15.0f && FMath::Abs(Skid.Slip) < 3.0f && Skid.Side > 150.0f, FString::Printf(TEXT("swerve at 110 km/h moves %.1f m over, %.0f deg of slide at worst (want no spin)"), Skid.Side / 100.0f, Skid.WorstSlip));
		Launch(6.0f);
		SkidPhase(107);
		break;
	case 107: // full lock, walking pace
		Key(EKeys::D, true);
		Key(EKeys::W, Car->GetSpeedKmh() < 9.0f);
		if (T < 5.0f) break;
		LabPeak = 2.0f * Car->GetVelocity().Size2D() / 100.0f / FMath::DegreesToRadians(FMath::Max(Skid.YawRate, 1.0f));
		Check(LabPeak > 8.0f && LabPeak < 12.5f, FString::Printf(TEXT("turning circle %.1f m (road car: 10 to 12 m)"), LabPeak));
		Check(Car->GetTyreSlip() < 0.1f && Skid.WorstScreech < 0.1f, FString::Printf(TEXT("tyres stay quiet in a slow tight turn (%.2f)"), Skid.WorstScreech));
		Key(EKeys::D, false);
		Key(EKeys::W, false);
		Launch(60.0f);
		SkidPhase(108);
		break;
	case 108: // jump out half way round a corner
		Key(EKeys::D, T > 0.3f && T < 0.9f);
		if (LabDelta == 0.0f && T > 0.8f) { LabDelta = 1.0f; MarkValue = Skid.Heading; Tap(EKeys::F); }
		if (T < 5.0f) break;
		Check(!Andre->GetVehicle() && Car->GetSpeedKmh() < 3.0f && FMath::Abs(Skid.Heading - MarkValue) < 60.0f,
			FString::Printf(TEXT("the empty car stops by itself, %.0f deg further round (%.0f km/h)"), Skid.Heading - MarkValue, Car->GetSpeedKmh()));
		Phase(99);
		break;
	default:
		break;
	}
}

void URANDPlaytest::SoakLab()
{
	ARANDTraffic* Traffic = nullptr;
	for (TActorIterator<ARANDTraffic> It(GetWorld()); It; ++It) Traffic = *It;
	LabTime += FApp::GetDeltaTime();
	if (!Traffic) { Check(false, TEXT("there is traffic")); Step = 11; return; }
	if (LabTime < 60.0f) return;
	LabTime = 0.0f;
	const float Metres = (Traffic->TotalDistance - SoakMark) / 100.0;
	SoakMark = Traffic->TotalDistance;
	int32 Real = 0;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) ++Real;
	// Nine cars at an easy 30 km/h would do 4,500 m in a minute; well under a third of that is a jam.
	Check(Metres > 1200.0f, FString::Printf(TEXT("minute %d: traffic drove %.0f m, %d moving, %d real cars about"), Lab + 1, Metres, Traffic->CountMoving(), Real));
	if (Lab == 1) // three drivers abandon their cars in the lane
	{
		TArray<ARANDTrafficCar*> Coupes;
		for (TActorIterator<ARANDTrafficCar> It(GetWorld()); It && Coupes.Num() < 3; ++It) Coupes.Add(*It);
		for (ARANDTrafficCar* Coupe : Coupes) Traffic->Adopt(Coupe->BecomeReal());
		MarkValue = Real + Coupes.Num();
	}
	if (Lab == 5)
	{
		Check(Real < static_cast<int32>(MarkValue), FString::Printf(TEXT("wrecks out of sight are swept up (%d real cars, %d with the wrecks)"), Real, static_cast<int32>(MarkValue)));
		Step = 11;
		StepTime = 0.0f;
	}
	++Lab;
}

void URANDPlaytest::AuditLab()
{
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	URANDSaveGameManager* Saves = GM->GetSaveManager();
	URANDEconomyComponent* Econ = Andre->GetEconomyComponent();
	UWantedComponent* Heat = Andre->GetWantedComponent();
	URANDCareerComponent* Career = Andre->GetCareerComponent();
	const FString Own = URANDSaveGame::GetSlotName(), Auto = URANDSaveGame::GetSlotName(true);
	LabTime += FApp::GetDeltaTime();
	auto Go = [this]() { ++Lab; LabTime = 0.0f; };

	switch (Lab)
	{
	case 0: // the first moment after the title: nothing to save yet
		if (!GM->GetCampaignDirector()->IsReady()) Check(!Saves->SaveGame(true) && !UGameplayStatics::DoesSaveGameExist(Auto, 0), TEXT("a game that has not begun cannot overwrite a save"));
		else Check(false, TEXT("got here before the opening beat"));
		Go();
		break;
	case 1: // a manual save from another playthrough
		if (LabTime < 4.0f) break;
		Check(Saves->SaveGame(), TEXT("F5 saves"));
		if (URANDSaveGame* Old = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Own, 0)))
		{
			Check(Econ->CanAfford(350000.0f) && !URANDSARSComponent::Get(this)->IsInvestigationActive() && URANDSARSComponent::Get(this)->GetBill() < 25000.0f, FString::Printf(TEXT("a new game can buy the house on the first day (%s), and the tax man keeps out of it"), *ARANDHUD::Rand(Econ->GetBalance())));
			Old->Balance = 60000.0f;
			Old->bInherited = false;
			UGameplayStatics::SaveGameToSlot(Old, Own, 0);
			Saves->LoadGame(Own);
			const float Once = Econ->GetBalance();
			Saves->SaveGame();
			Saves->LoadGame(Own);
			Check(FMath::Abs(Once - 460000.0f) < 1.0f && FMath::Abs(Econ->GetBalance() - Once) < 1.0f, FString::Printf(TEXT("a save from before the inheritance gets it once (%s, then %s)"), *ARANDHUD::Rand(Once), *ARANDHUD::Rand(Econ->GetBalance())));
			Old->Run = FGuid::NewGuid();
			Old->Balance = 7777777.0f;
			UGameplayStatics::SaveGameToSlot(Old, Own, 0);
		}
		Tap(EKeys::F9);
		Go();
		break;
	case 2:
		if (LabTime < 1.0f) break;
		Check(Econ->GetBalance() < 1000000.0f, FString::Printf(TEXT("F9 does not jump into another playthrough (%s)"), *ARANDHUD::Rand(Econ->GetBalance())));
		Econ->AddFunds(40000.0f, TEXT("Playtest payout"));
		Go();
		break;
	case 3: // a minute of rent must not push the payout out of the ledger, nor a load pay rent twice
		if (LabTime < 55.0f) break;
		Saves->SaveGame();
		MarkValue = Econ->GetBalance();
		Saves->LoadGame(Own);
		Check(FMath::Abs(Econ->GetBalance() - MarkValue) < 0.01f, FString::Printf(TEXT("loading does not pay income again (%.2f to %.2f)"), MarkValue, Econ->GetBalance()));
		Check(Econ->GetTransactionLog().ContainsByPredicate([](const FRANDTransaction& T) { return T.Source == TEXT("Playtest payout"); }), TEXT("the phone still knows about a payout a minute ago"));
		Go();
		break;
	case 4: // rest
	{
		ARANDProperty* Home = nullptr;
		for (TActorIterator<ARANDProperty> It(GetWorld()); It; ++It) Home = *It;
		if (!Home) { Check(false, TEXT("there is a property")); Go(); break; }
		Home->SetOwned(true);
		Heat->SetHeat(EAgency::SAPS, 60.0f);
		IInteractable::Execute_OnInteract(Home, Andre);
		const bool bRefused = Heat->GetRawHeat(EAgency::SAPS) > 59.0f;
		Heat->SetHeat(EAgency::SAPS, 24.0f);
		IInteractable::Execute_OnInteract(Home, Andre);
		const float Once = Heat->GetRawHeat(EAgency::SAPS);
		Heat->SetHeat(EAgency::SAPS, 24.0f);
		IInteractable::Execute_OnInteract(Home, Andre);
		Check(bRefused && Once < 5.0f && Heat->GetRawHeat(EAgency::SAPS) > 23.0f, FString::Printf(TEXT("resting: refused in a chase, works once (24 to %.0f), not twice in an hour"), Once));
		Home->SetOwned(false);
		Heat->ClearAllHeat();
		Go();
		break;
	}
	case 5: // sprint into the car
		if (bEntered && MarkValue != -1.0f)
		{
			MarkValue = -1.0f;
			for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->bOwned) Car = *It;
			Key(EKeys::LeftShift, true);
		}
		if (LabTime < 0.4f) break;
		if (!Andre->GetVehicle()) { IInteractable::Execute_OnInteract(Car.Get(), Andre); LabTime = 0.4f; }
		if (LabTime < 1.0f) break;
		Key(EKeys::LeftShift, false);
		Go();
		break;
	case 6:
		if (LabTime < 0.4f) break;
		Car->ExitVehicle();
		Check(Andre->GetCharacterMovement()->MaxWalkSpeed < 450.0f, FString::Printf(TEXT("he walks, not sprints, after getting out (%.0f)"), Andre->GetCharacterMovement()->MaxWalkSpeed));
		Go();
		break;
	case 7: // quit between the last answer and the ending screen
		if (LabTime < 1.0f) break;
		Career->LoadState(Career->GetStage(), ERANDEnding::RichOut);
		Saves->SaveGame();
		Career->LoadState(Career->GetStage(), ERANDEnding::None);
		Go();
		Saves->LoadGame(Own);
		break;
	case 8:
		Check(HUD->GetMenuWidget()->GetMenu() == ERANDMenu::Ending && Career->bEndingShown, TEXT("an ending he never saw is shown when he loads"));
		HUD->GetMenuWidget()->Close();
		Saves->SaveGame();
		Saves->LoadGame(Own);
		Check(HUD->GetMenuWidget()->GetMenu() == ERANDMenu::Closed, TEXT("and only once"));
		Career->LoadState(Career->GetStage(), ERANDEnding::None);
		UGameplayStatics::ApplyDamage(Andre, 1000.0f, nullptr, nullptr, nullptr);
		Go();
		break;
	case 9: // save and quit while lying in the road
		if (LabTime < 1.0f) break;
		Check(Andre->GetHealthComponent()->IsDead() && !Saves->SaveGame(true), TEXT("he is down, and that cannot be saved"));
		UGameplayStatics::DeleteGameInSlot(Auto, 0);
		HUD->GetMenuWidget()->Open(ERANDMenu::Pause);
		HUD->GetMenuWidget()->SaveBeforeLeaving();
		Check(UGameplayStatics::DoesSaveGameExist(Auto, 0) && !Andre->GetHealthComponent()->IsDead(), TEXT("save and quit gets him up and saves"));
		HUD->GetMenuWidget()->Close();
		Go();
		Step = 11;
		StepTime = 0.0f;
		break;
	default:
		break;
	}
}

void URANDPlaytest::SideJobLab()
{
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	URANDSideHustleComponent* Jobs = URANDSideHustleComponent::Get(this);
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	URANDWeatherComponent* Weather = GetWorld()->GetAuthGameMode<ARANDGameMode>()->GetWeatherComponent();
	LabTime += FApp::GetDeltaTime();
	if (Total < NextTap) return;
	NextTap = Total + 0.6f;

	if (Lab < URANDSideHustleComponent::NumJobs())
	{
		if (LabTime < 2.0f && !LastSide.IsValid() && !Jobs->IsBusy() && SideJobs == 0)
		{
			MarkValue = Andre->GetEconomyComponent()->GetBalance();
			Jobs->OfferJob(Lab);
			return;
		}
		AActor* Target = URANDMissionManager::Get(this)->GetSideTarget();
		if (!Jobs->IsBusy() && SideJobs > 0)
		{
			const float Paid = Andre->GetEconomyComponent()->GetBalance() - MarkValue;
			Check(SideJobs == 2 && Paid > 7000.0f, FString::Printf(TEXT("side job %d: %d legs, paid %s, SAPS %.0f Hawks %.0f rivals %.0f"), Lab + 1, SideJobs, *ARANDHUD::Rand(Paid),
				Andre->GetWantedComponent()->GetRawHeat(EAgency::SAPS), Andre->GetWantedComponent()->GetRawHeat(EAgency::Hawks), Andre->GetWantedComponent()->GetRawHeat(EAgency::Rivals)));
			Andre->GetWantedComponent()->ClearAllHeat();
			++Lab; SideJobs = 0; LastSide = nullptr; LabTime = 0.0f;
			return;
		}
		if (LabTime > 25.0f)
		{
			Check(false, FString::Printf(TEXT("side job %d stuck: %d legs, busy %d, question '%s'"), Lab + 1, SideJobs, Jobs->IsBusy(), *Phone->GetPendingText()));
			Jobs->ResetOffer();
			++Lab; SideJobs = 0; LastSide = nullptr; LabTime = 0.0f;
			return;
		}
		if (!Target)
		{
			if (Phone->HasPendingChoice() && !Phone->IsOpen()) { Tap(EKeys::Tab); NextTap = Total + 1.2f; }
			else if (Phone->HasPendingChoice()) Tap(EKeys::One);
			return;
		}
		if (Phone->IsOpen()) { Tap(EKeys::Tab); return; }
		if (LastSide != Target)
		{
			LastSide = Target;
			++SideJobs;
			Andre->TeleportTo(Target->GetActorLocation() - Target->GetActorForwardVector() * 100.0f + FVector(0, 0, 30), Target->GetActorRotation(), false, true);
		}
		else Tap(EKeys::E);
		return;
	}
	if (Lab == URANDSideHustleComponent::NumJobs()) // jump to a minute before the next outage
	{
		Weather->SetEskomStage(8);
		const int32 Day = Clock->GetCurrentDay();
		int32 Hour = 19;
		while (Hour < 23 && !(Weather->IsOutageAt(Day, Hour) && !Weather->IsOutageAt(Day, Hour - 1))) ++Hour;
		if (Hour == 23) { Hour = 1; while (Hour < 19 && !(Weather->IsOutageAt(Day, Hour) && !Weather->IsOutageAt(Day, Hour - 1))) ++Hour; }
		Clock->SetTime(Day, Hour - 1, 59);
		SideJobs = Hour;
		++Lab;
		LabTime = 0.0f;
		return;
	}
	if (LabTime < 4.0f) return;
	Check(Weather->IsLoadShedding() && Clock->GetCurrentHour() == SideJobs, FString::Printf(TEXT("stage 8: the power goes off on schedule at %02d:00"), SideJobs));
	Snap(TEXT("loadshedding"));
	Step = 11;
	StepTime = 0.0f;
}

void URANDPlaytest::TrafficLab()
{
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDTraffic* Traffic = nullptr;
	for (TActorIterator<ARANDTraffic> It(GetWorld()); It; ++It) Traffic = *It;
	LabTime += FApp::GetDeltaTime();
	if (!Traffic) { Check(false, TEXT("there is traffic")); Step = 11; return; }
	const bool bTaxi = Lab == 2 || Lab == 3;

	if (Lab == 4) // a nudge from behind is not the end of a taxi
	{
		AActor* Taxi = LabTime < 3.0f ? nullptr : Traffic->FindDriving(ARANDTaxi::StaticClass());
		if (LabTime > 90.0f) { Check(false, TEXT("found a taxi to nudge")); Step = 11; StepTime = 0.0f; }
		if (!Taxi) return;
		Car->Repair();
		LabProp = Taxi;
		const FVector Ahead = Taxi->GetActorForwardVector(), At = Taxi->GetActorLocation() - Ahead * 650.0f;
		Car->SetActorTransform(FTransform(Ahead.Rotation(), FVector(At.X, At.Y, 30.0f)), false, nullptr, ETeleportType::TeleportPhysics);
		Car->GetMesh()->SetPhysicsLinearVelocity(Ahead * (Taxi->GetVelocity().Size() + 25.0f / 0.036f));
		MarkValue = 0.0f;
		Lab = 5;
		LabTime = 0.0f;
		return;
	}
	if (Lab == 5)
	{
		const ARANDTaxi* Taxi = Cast<ARANDTaxi>(LabProp.Get());
		if (Taxi && Taxi->IsKnockedAway()) MarkValue = 1.0f;
		const bool bGoing = Taxi && MarkValue > 0.0f && !Taxi->IsKnockedAway() && Taxi->GetVelocity().Size() > 500.0f;
		if (!bGoing && LabTime < 40.0f) return;
		if (!bGoing && Taxi) Say(FString::Printf(TEXT("it is at %s, turned %s"), *Taxi->GetActorLocation().ToCompactString(), *Taxi->GetActorRotation().ToCompactString()));
		Check(bGoing, FString::Printf(TEXT("a nudged minibus drives on (%s, %.0f s)"), MarkValue > 0.0f ? TEXT("it was knocked") : TEXT("it was never touched"), LabTime));
		Step = 11;
		StepTime = 0.0f;
		return;
	}

	if (Lab == 0 || Lab == 2) // wait for one in the middle of a block, then meet it head on
	{
		if (LabTime < 3.0f) return;
		AActor* Victim = Traffic->FindDriving(bTaxi ? TSubclassOf<AActor>(ARANDTaxi::StaticClass()) : TSubclassOf<AActor>(ARANDTrafficCar::StaticClass()));
		if (!Victim)
		{
			if (LabTime > 60.0f) { Check(false, TEXT("found something to hit")); Step = 11; }
			return;
		}
		if (!Car.IsValid()) for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->bOwned) Car = *It;
		Andre->GetHealthComponent()->Revive();
		if (!Car->IsOccupied()) IInteractable::Execute_OnInteract(Car.Get(), Andre);
		Car->Repair();
		LabProp = Victim;
		MarkValue = 0.0f;
		for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) ++MarkValue;
		const FVector Ahead = Victim->GetActorForwardVector();
		const FVector At = Victim->GetActorLocation() + Ahead * 1800.0f;
		Car->SetActorTransform(FTransform((-Ahead).Rotation(), FVector(At.X, At.Y, 30.0f)), false, nullptr, ETeleportType::TeleportPhysics);
		Car->GetMesh()->SetPhysicsLinearVelocity(Ahead * -45.0f / 0.036f);
		++Lab;
		LabTime = 0.0f;
		return;
	}
	if (LabTime < 2.0f) return;
	const float Crush = Car->GetCrashComponent()->GetMaxCrush();
	if (bTaxi)
	{
		const ARANDTaxi* Taxi = Cast<ARANDTaxi>(LabProp.Get());
		Check(Crush > 10.0f && Taxi && Taxi->IsKnockedAway(), FString::Printf(TEXT("head on into a moving minibus: %.0f cm crush, and it is shoved off its line"), Crush));
		Snap(TEXT("traffic_taxi"));
		Lab = 4;
		LabTime = 0.0f;
		return;
	}
	int32 Now = 0;
	float Other = 0.0f;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
	{
		++Now;
		if (*It != Car.Get() && FVector::Dist(It->GetActorLocation(), Car->GetActorLocation()) < 3000.0f) Other = FMath::Max(Other, It->GetCrashComponent()->GetMaxCrush());
	}
	Check(Now == static_cast<int32>(MarkValue) + 1 && Crush > 10.0f && Other > 10.0f, FString::Printf(TEXT("head on into a driven coupe: it turns into a real car (%d to %d) and both crumple, %.0f and %.0f cm"), static_cast<int32>(MarkValue), Now, Crush, Other));
	Snap(TEXT("traffic_coupe"));
	Lab = 2;
	LabTime = 0.0f;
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
		UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST ....  side job legs %d, dirt %d, Hawks %.0f, rivals %.0f, income %s an hour"), SideJobs, Andre->GetCareerComponent()->GetDirt(),
			Andre->GetWantedComponent()->GetRawHeat(EAgency::Hawks), Andre->GetWantedComponent()->GetRawHeat(EAgency::Rivals), *ARANDHUD::Rand(Andre->GetBusinessManager()->GetTotalPassiveIncomePerHour()));
		Next();
		return;
	}
	FRANDMission Running;
	FString Objective;
	if (Missions->GetActiveMission(Running)) for (const FRANDObjective& One : Running.Objectives) if (!One.bIsComplete) { Objective = One.ObjectiveText.ToString(); break; }
	static FString Before;
	static float Since;
	if (Objective != Before) { Before = Objective; Since = Total; }
	if (Total - Since > 90.0f && !Objective.IsEmpty())
	{
		Since = Total + 1000.0f;
		const AActor* To = Missions->GetObjectiveTarget();
		UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST ....  90 s on '%s': talking %d, phone %d, dead %d, wanted %d, under fire %d, step age %.0f, target %s at %.0f cm, side target %s"), *Objective, HUD->IsInDialogue(), Phone->IsOpen(), Andre->GetHealthComponent()->IsDead(),
			static_cast<int32>(Andre->GetWantedComponent()->GetHeatLevel(EAgency::SAPS)), Andre->IsUnderRivalFire(), URANDMissionSteps::Get(this)->GetStepAge(), *GetNameSafe(To), To ? FVector::Dist(To->GetActorLocation(), Andre->GetActorLocation()) : 0.0, *GetNameSafe(Missions->GetSideTarget()));
		const AActor* Reach = Andre->GetInteractionComponent()->GetCurrentTarget();
		UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST ....  in reach of E: %s at %.0f cm, can he be talked to %d, screen open %d, in a car %d, paused %d"), *GetNameSafe(Reach), Reach ? FVector::Dist(Reach->GetActorLocation(), Andre->GetActorLocation()) : 0.0,
			To && To->Implements<UInteractable>() && IInteractable::Execute_CanInteract(To, Andre), HUD->BlocksActions(), !Andre->GetController(), UGameplayStatics::IsGamePaused(this));
	}
	if (StepTime > 800.0f)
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
	// The parts that are played are for "flow": this one is about the thread between them.
	if (URANDMissionSteps* Steps = URANDMissionSteps::Get(this); Steps && !HUD->IsInDialogue() && Steps->Pass()) return;

	// The tail puts him behind a wheel; from there E is the car's.
	if (ARANDVehicle* Seat = Andre->GetVehicle()) { Seat->ExitVehicle(); return; }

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
		static bool bPick;
		Tap((bPick = !bPick) ? EKeys::E : EKeys::One); // where there are answers to choose from, E does not
	}
	else if (AActor* Target = Missions->GetSideTarget() ? Missions->GetSideTarget() : Missions->GetObjectiveTarget())
	{
		if (Missions->GetSideTarget() && LastSide != Target) { LastSide = Target; ++SideJobs; }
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
		// Yes to everything or no to everything; if the answer did not take (no money), try the next one.
		const FString Question = Phone->GetPendingText();
		if (Question != LastQuestion) { LastQuestion = Question; Pick = -1; AskedAt = Total; }
		if (Total < AskedAt + 1.2f) return; // the phone ignores answers this early
		++Pick;
		const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three };
		Tap(Keys[(Pick + (IsMode(TEXT("clean")) ? 1 : 0)) % 3]);
	}
	else if (Phone->IsOpen()) Tap(EKeys::Tab); // the story waits for him to put it away
}

void URANDPlaytest::Finish()
{
	UE_LOG(LogRANDPlaytest, Display, TEXT("PLAYTEST DONE  %d failed, %.0f s, average %.0f fps"), Fails, Total, Frames / FMath::Max(1.0f, Total));
	Next();
	UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, true);
}
