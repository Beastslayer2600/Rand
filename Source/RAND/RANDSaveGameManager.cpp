// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDSaveGameManager.h"
#include "RANDCinema.h"
#include "RANDStory.h"
#include "RANDSaveGame.h"
#include "RANDCharacter.h"
#include "EconomyComponent.h"
#include "BusinessManager.h"
#include "WantedComponent.h"
#include "HealthComponent.h"
#include "TimeComponent.h"
#include "RANDCareerComponent.h"
#include "RANDReputationComponent.h"
#include "RANDCombatComponent.h"
#include "RANDShootingRange.h"
#include "RANDTurf.h"
#include "RANDNavigator.h"
#include "RANDCharacter_NPC.h"
#include "RANDWantedResponseComponent.h"
#include "RANDInventoryComponent.h"
#include "RANDSARSComponent.h"
#include "RANDVehicle.h"
#include "RANDProperty.h"
#include "RANDHome.h"
#include "RANDHomePlot.h"
#include "RANDMissionManager.h"
#include "RANDMission_Consultation.h"
#include "RANDCampaignDirector.h"
#include "RANDAct3Director.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDMissionSteps.h"
#include "RANDSideHustleComponent.h"
#include "RANDUIStyle.h"
#include "RANDPhoneWidget.h"
#include "RANDMenuWidget.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"

FString URANDSaveGameManager::LoadOnArrival;

FString URANDSaveGame::GetSlotName(bool bAuto)
{
	FString Mode;
	const bool bBot = FParse::Value(FCommandLine::Get(), TEXT("RANDPlaytest="), Mode) || FParse::Param(FCommandLine::Get(), TEXT("RANDPlaytest"));
	// Bots running side by side keep out of each other's saves; "resume" picks up where the campaign bot saved.
	const FString Base = !bBot ? FString(TEXT("RANDSave_Slot0")) : Mode.IsEmpty() || Mode == TEXT("resume") ? FString(TEXT("RANDSave_Playtest")) : TEXT("RANDSave_Playtest_") + Mode;
	return bAuto ? Base + TEXT("_Auto") : Base;
}

FString URANDSaveGame::GetNewestSlot()
{
	FString Newest;
	FDateTime When = FDateTime::MinValue();
	for (const bool bAuto : { false, true })
	{
		const FString Slot = GetSlotName(bAuto);
		if (!UGameplayStatics::DoesSaveGameExist(Slot, 0)) continue;
		const URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
		if (Save && (Newest.IsEmpty() || Save->SavedAt > When))
		{
			Newest = Slot;
			When = Save->SavedAt;
		}
	}
	return Newest;
}

bool URANDSaveGameManager::TakeLoadOnArrival(FString& OutSlot)
{
	OutSlot = LoadOnArrival;
	LoadOnArrival.Reset();
	return !OutSlot.IsEmpty();
}

URANDSaveGameManager::URANDSaveGameManager()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void URANDSaveGameManager::BeginPlay()
{
	Super::BeginPlay();
	Run = FGuid::NewGuid();
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->OnHourPassed.AddDynamic(this, &URANDSaveGameManager::HandleHourPassed);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(InputSetupTimer, this, &URANDSaveGameManager::SetupInput, 0.5f, false);
	}
}

void URANDSaveGameManager::SetupInput()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->GetLocalPlayer()) return;

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
	{
		SaveMappingContext = NewObject<UInputMappingContext>(this, TEXT("SaveMappingContext"));
		SaveAction = NewObject<UInputAction>(this, TEXT("IA_QuickSave"));
		SaveAction->ValueType = EInputActionValueType::Boolean;
		SaveMappingContext->MapKey(SaveAction, EKeys::F5);
		LoadAction = NewObject<UInputAction>(this, TEXT("IA_QuickLoad"));
		LoadAction->ValueType = EInputActionValueType::Boolean;
		SaveMappingContext->MapKey(LoadAction, EKeys::F9);
		Subsystem->AddMappingContext(SaveMappingContext, 2);
		if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PC->InputComponent))
		{
			EIC->BindAction(SaveAction, ETriggerEvent::Started, this, &URANDSaveGameManager::HandleManualSave);
			EIC->BindAction(LoadAction, ETriggerEvent::Started, this, &URANDSaveGameManager::HandleManualLoad);
		}
	}
}

bool URANDSaveGameManager::AreRivalsAfterHim() const
{
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It) if (It->IsHostile()) return true;
	return false;
}

void URANDSaveGameManager::HandleManualSave()
{
	const bool bFight = AreRivalsAfterHim();
	const bool bDone = !bFight && SaveGame();
	ARANDHUD::Notify(this, bDone ? TEXT("Saved.") : bFight ? TEXT("Not while somebody is after you.") : TEXT("You can't save now."), bDone ? RANDUI::Good : RANDUI::Bad);
}

void URANDSaveGameManager::HandleManualLoad()
{
	if (!IsReady()) return;
	// His own save if he made one, else the last autosave, but only from this playthrough.
	for (const bool bAuto : { false, true })
	{
		const FString Slot = URANDSaveGame::GetSlotName(bAuto);
		const URANDSaveGame* Save = UGameplayStatics::DoesSaveGameExist(Slot, 0) ? Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0)) : nullptr;
		if (Save && Save->Run == Run && LoadGame(Slot)) return;
	}
	ARANDHUD::Notify(this, TEXT("Nothing saved in this game yet. F5 saves."), RANDUI::Bad);
}

void URANDSaveGameManager::HandleHourPassed(int32, int32)
{
	// Never bank a losing chase over a good autosave.
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (Player && Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) < EHeatLevel::Wanted && !AreRivalsAfterHim()) SaveGame(true);
}

bool URANDSaveGameManager::IsReady() const
{
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	return !bLoadPending && GM && GM->GetCampaignDirector()->IsReady() && !(Him && Him->IsInHall()); // nobody wakes up under the city
}

bool URANDSaveGameManager::SaveGame(bool bAuto)
{
	if (!IsReady()) return false;
	URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::CreateSaveGameObject(URANDSaveGame::StaticClass()));
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	// Never overwrite a good save with an empty one.
	if (!Save || !Player || (Player->GetHealthComponent() && Player->GetHealthComponent()->IsDead())) return false;
	// The autosave from before they came for him is his way back in. Keep it.
	// Once he has chosen to play on after that ending, it is his game again and saves like any other.
	if (const URANDCareerComponent* Career = Player->GetCareerComponent(); Career && Career->GetEnding() == ERANDEnding::Destroyed)
	{
		const ARANDHUD* HUD = ARANDHUD::Get(this);
		if (!Career->bEndingShown || (HUD && HUD->GetMenuWidget() && HUD->GetMenuWidget()->GetMenu() == ERANDMenu::Ending)) return false;
	}
	Save->SavedAt = FDateTime::UtcNow();
	Save->Run = Run;
	Save->bInherited = true;

	{
		if (URANDEconomyComponent* Econ = Player->GetEconomyComponent())
		{
			Save->Balance = Econ->GetBalance();
			const TArray<FRANDTransaction>& Log = Econ->GetTransactionLog();
			const int32 Start = FMath::Max(0, Log.Num() - 50);
			for (int32 i = Start; i < Log.Num(); ++i) Save->TransactionLog.Add(Log[i]);
		}
		if (URANDBusinessManager* Biz = Player->GetBusinessManager()) Save->OwnedBusinesses = Biz->GetBusinesses();
		if (UWantedComponent* Wanted = Player->GetWantedComponent())
		{
			Save->HeatSAPS = Wanted->GetRawHeat(EAgency::SAPS);
			Save->HeatHawks = Wanted->GetRawHeat(EAgency::Hawks);
			Save->HeatRivals = Wanted->GetRawHeat(EAgency::Rivals);
		}
		Save->PlayerLocation = Player->GetActorLocation();
		Save->bAcceptedBribe = Player->bAcceptedBribe;
		if (URANDCareerComponent* Career = Player->GetCareerComponent())
		{
			Save->CareerStage = Career->GetStage();
			Save->Ending = Career->GetEnding();
			Save->bEndingShown = Career->bEndingShown;
			Save->Dirt = Career->GetDirt();
			Save->Facts = Career->GetFacts();
			Save->Evidence = Career->GetEvidence();
			Career->GetDark(Save->DarkUntilDay, Save->DarkUntilHour);
		}
		if (URANDReputationComponent* Rep = Player->GetReputationComponent()) Rep->CopyStandings(Save->ContactStandings);
		if (URANDCombatComponent* Combat = Player->GetCombatComponent())
		{
			Save->Mag = Combat->GetMag();
			Save->Reserve = Combat->GetReserve();
			Combat->SaveState(Save->GunsCarried, Save->GunsKnown, Save->GunInHand, Save->bArmed, Save->GunMags, Save->GunReserves);
		}
		if (URANDInventoryComponent* Inv = Player->GetInventoryComponent()) Save->Inventory = Inv->GetItems();
	}
	if (URANDSARSComponent* SARS = URANDSARSComponent::Get(this))
	{
		Save->InflationMultiplier = SARS->GetInflationMultiplier();
		Save->bSARSInvestigation = SARS->IsInvestigationActive();
		Save->bFiledThisWeek = SARS->HasFiled();
		Save->LastFiledDay = SARS->GetFiledDay();
	}
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Save->Day = Clock->GetCurrentDay();
		Save->Hour = Clock->GetCurrentHour();
		Save->Minute = Clock->GetCurrentMinute();
	}
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Save->ActiveMission = Missions->GetStoryPosition();
	if (const URANDSideHustleComponent* Jobs = URANDSideHustleComponent::Get(this))
	{
		Save->SideJob = Jobs->GetRunning();
		Save->bSideCarrying = Jobs->IsCarrying();
	}
	for (TActorIterator<ARANDShootingRange> It(GetWorld()); It; ++It) Save->RangeBest = FMath::Max(Save->RangeBest, It->GetBest());
	for (TActorIterator<ARANDTurf> It(GetWorld()); It; ++It)
	{
		Save->TurfTakenDay = It->GetTakenDay();
		Save->TurfFellDay = It->GetFellDay();
		Save->bTurfTold = It->WasTold();
	}
	if (const URANDHomeComponent* Home = URANDHomeComponent::Get(this))
	{
		Save->Cars = Home->DescribeCars();
		Save->HouseUpgrades = Home->GetUpgrades();
		Save->HouseWalls = Home->GetWalls();
	}
	if (const ARANDHomePlot* Plot = ARANDHomePlot::Get(this))
	{
		Save->PlotPlan = Plot->GetPlan();
		Save->PlotCoat = Plot->GetCoat();
	}
	if (const URANDEmpire* Empire = URANDEmpire::Get(this)) Save->Empire = Empire->GetState();
	if (const URANDEveryday* Days = URANDEveryday::Get(this)) Save->Everyday = Days->GetState();
	if (const URANDOpenWorld* Life = URANDOpenWorld::Get(this)) Save->World = Life->GetFound();
	Save->Armour = Player->GetHealthComponent()->GetArmour();
	Save->Kits = Player->Kits;
	Save->Outfit = Player->GetOutfit();
	return UGameplayStatics::SaveGameToSlot(Save, URANDSaveGame::GetSlotName(bAuto), 0);
}

FString URANDSaveGameManager::BeforeSlot() { return URANDSaveGame::GetSlotName(false) + TEXT("_BeforeStory"); }

FString URANDSaveGameManager::SwapLives()
{
	const FString Auto = URANDSaveGame::GetSlotName(true), Newest = URANDSaveGame::GetNewestSlot();
	URANDSaveGame* Kept = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(BeforeSlot(), 0));
	URANDSaveGame* Now = Newest.IsEmpty() ? nullptr : Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Newest, 0));
	// By way of a third slot, so that both are on the disk at every moment.
	const FString Between = BeforeSlot() + TEXT("_Swap");
	if (!Kept || !Now || !UGameplayStatics::SaveGameToSlot(Now, Between, 0)) return FString();
	Kept->SavedAt = FDateTime::UtcNow();
	if (!UGameplayStatics::SaveGameToSlot(Kept, Auto, 0)) return FString();
	UGameplayStatics::SaveGameToSlot(Now, BeforeSlot(), 0);
	return Auto;
}

bool URANDSaveGameManager::StoryAgain(FString& Said)
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him || Him->GetWantedComponent()->IsChased() || AreRivalsAfterHim() || !SaveGame(true)) { Said = TEXT("Not now. Get clear first."); return false; }
	const FString Slot = URANDSaveGame::GetSlotName(true);
	URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!Save || !UGameplayStatics::SaveGameToSlot(Save, BeforeSlot(), 0)) { Said = TEXT("Your game could not be kept, so nothing was changed."); return false; }
	Save->ActiveMission = ARANDMission_Consultation::MissionID;
	Save->CareerStage = ERANDCareerStage::Consultant;
	Save->Ending = ERANDEnding::None;
	Save->bEndingShown = Save->bAcceptedBribe = Save->bSideCarrying = false;
	Save->SideJob = -1;
	Save->Dirt = Save->DarkUntilDay = Save->DarkUntilHour = 0;
	Save->HeatSAPS = Save->HeatHawks = Save->HeatRivals = 0.0f;
	Save->bSARSInvestigation = false;
	// The three deals the story itself sells him are still to be made.
	Save->OwnedBusinesses.RemoveAll([](const FRANDBusiness& One) { return One.BusinessName == RANDStory::Corridor || One.BusinessName == RANDStory::Yard || One.BusinessName == RANDStory::PonteFloor; });
	Save->Inventory.Remove(ERANDItem::BurnerPhone);
	Save->Inventory.Remove(ERANDItem::WarehouseKey);
	Save->ContactStandings.Reset();
	Save->Facts = URANDSaveGame::StaticClass()->GetDefaultObject<URANDSaveGame>()->Facts;
	Save->Evidence = URANDSaveGame::StaticClass()->GetDefaultObject<URANDSaveGame>()->Evidence;
	Save->SavedAt = FDateTime::UtcNow();
	Save->Run = FGuid::NewGuid();
	if (!UGameplayStatics::SaveGameToSlot(Save, Slot, 0)) { Said = TEXT("It could not be written."); return false; }
	Said = TEXT("The first morning again.");
	LoadOnArrival = Slot;
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
	return true;
}

bool URANDSaveGameManager::LoadGame(const FString& Slot)
{
	bLoadPending = false;
	if (!UGameplayStatics::DoesSaveGameExist(Slot, 0)) return false;
	URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!Save) return false;

	// Back to mission 1 from further on: its cast has gone home, so set the whole stage again.
	if (Save->ActiveMission == ARANDMission_Consultation::MissionID)
	{
		FRANDMission Now;
		const URANDMissionManager* Missions = URANDMissionManager::Get(this);
		const bool bFresh = Missions && Missions->GetActiveMission(Now) && Now.MissionID == ARANDMission_Consultation::MissionID
			&& !Now.Objectives.ContainsByPredicate([](const FRANDObjective& O) { return O.bIsComplete; });
		if (!bFresh)
		{
			LoadOnArrival = Slot;
			UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
			return true;
		}
	}
	if (Save->Run.IsValid()) Run = Save->Run;
	if (const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>()) GM->GetWantedResponse()->Reset();
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->SetQuiet(true); // a restored balance is not income
	// The clock first: setting it runs one minute of business, which the saved figures then replace.
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) Clock->SetTime(Save->Day, Save->Hour, Save->Minute);

	if (ARANDCharacter* Player = ARANDCharacter::Get(this))
	{
		if (Player->GetVehicle()) Player->GetVehicle()->ExitVehicle();
		Player->StandUp();
		// Before the heat: whoever that brings turns up round him.
		Player->TeleportTo(Save->PlayerLocation + FVector(0.0f, 0.0f, 20.0f), Player->GetActorRotation());
		if (URANDEconomyComponent* Econ = Player->GetEconomyComponent()) Econ->LoadState(Save->Balance, Save->TransactionLog);
		if (URANDBusinessManager* Biz = Player->GetBusinessManager()) Biz->SetBusinesses(Save->OwnedBusinesses);
		if (UWantedComponent* Wanted = Player->GetWantedComponent())
		{
			Wanted->ClearAllHeat(); // the chase he was in is not the one in the save
			Wanted->SetHeat(EAgency::SAPS, Save->HeatSAPS);
			Wanted->SetHeat(EAgency::Hawks, Save->HeatHawks);
			Wanted->SetHeat(EAgency::Rivals, Save->HeatRivals);
		}
		Player->bAcceptedBribe = Save->bAcceptedBribe;
		if (URANDCareerComponent* Career = Player->GetCareerComponent()) 
		{
			Career->LoadState(Save->CareerStage, Save->Ending);
			Career->bEndingShown = Save->bEndingShown;
			Career->LoadLedger(Save->Dirt, Save->DarkUntilDay, Save->DarkUntilHour);
			Career->LoadMemory(Save->Facts, Save->Evidence);
		}
		if (URANDReputationComponent* Rep = Player->GetReputationComponent()) Rep->LoadStandings(Save->ContactStandings);
		if (URANDCombatComponent* Combat = Player->GetCombatComponent())
		{
			if (Save->GunMags.IsEmpty()) Combat->LoadPistol(Save->bArmed, Save->Mag, Save->Reserve);
			else Combat->LoadState(Save->GunsCarried, Save->GunsKnown, Save->GunInHand, Save->bArmed, Save->GunMags, Save->GunReserves);
		}
		if (URANDInventoryComponent* Inv = Player->GetInventoryComponent()) Inv->LoadItems(Save->Inventory);
	}
	if (URANDSARSComponent* SARS = URANDSARSComponent::Get(this))
	{
		SARS->LoadState(Save->InflationMultiplier, Save->bSARSInvestigation, Save->bFiledThisWeek, Save->LastFiledDay);
	}

	// Buildings he already owns are not for sale again.
	for (TActorIterator<ARANDProperty> It(GetWorld()); It; ++It)
	{
		It->SetOwned(Save->OwnedBusinesses.ContainsByPredicate(
			[&It](const FRANDBusiness& B) { return B.BusinessName == It->PropertyName; }));
	}
	// The house before the cars that stand in it.
	if (ARANDHomePlot* Plot = ARANDHomePlot::Get(this)) Plot->Load(Save->PlotPlan, Save->PlotCoat);
	if (URANDEmpire* Empire = URANDEmpire::Get(this)) Empire->Load(Save->Empire);
	if (URANDEveryday* Days = URANDEveryday::Get(this)) Days->Load(Save->Everyday);
	if (URANDOpenWorld* Life = URANDOpenWorld::Get(this)) Life->Load(Save->World);
	if (URANDHomeComponent* Home = URANDHomeComponent::Get(this))
	{
		Home->Load(Save->HouseUpgrades, Save->HouseWalls);
		Home->RestoreCars(Save->Cars);
	}
	if (ARANDCharacter* Player = ARANDCharacter::Get(this))
	{
		Player->GetHealthComponent()->Revive(); // a gym makes him bigger than he was a moment ago
		Player->GetHealthComponent()->SetArmour(Save->Armour);
		Player->Kits = FMath::Clamp(Save->Kits, 0, ARANDCharacter::MaxKits);
		Player->SetOutfit(Save->Outfit);
	}
	for (TActorIterator<ARANDShootingRange> It(GetWorld()); It; ++It)
	{
		It->Reset();
		It->SetBest(Save->RangeBest);
	}
	for (TActorIterator<ARANDTurf> It(GetWorld()); It; ++It) 
	{
		It->SetTold(Save->bTurfTold);
		It->Reset(Save->TurfTakenDay, Save->TurfFellDay);
	}

	RestoreCampaign(Save->ActiveMission);
	if (URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this)) Navigator->ClearWaypoint();
	if (URANDSideHustleComponent* Jobs = URANDSideHustleComponent::Get(this)) Jobs->Resume(Save->SideJob, Save->bSideCarrying);
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->SetQuiet(false);
	ARANDHUD::Notify(this, TEXT("Loaded."), RANDUI::Good);
	if (!Save->bInherited) GetWorld()->GetAuthGameMode<ARANDGameMode>()->GetCampaignDirector()->Inherit(true);
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->HandleLoaded();
	return true;
}

void URANDSaveGameManager::RestoreCampaign(FName MissionID)
{
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	if (!Missions || !GM) return;
	GM->GetCampaignDirector()->CancelLater();
	if (URANDCinema* Film = GM->GetCinema()) Film->Stop();
	GM->GetSideHustle()->ResetOffer();
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this)) Phone->ClearPendingChoices();
	// Mission 1 restarts from its first step, which is where a new session already is.
	if (MissionID == ARANDMission_Consultation::MissionID) return;
	GM->GetMissionSteps()->Cancel();
	// Nor do the texts of the life he just left; the mission sends its own again.
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this)) Phone->MarkAllRead();

	if (ARANDMission_Consultation* First = Cast<ARANDMission_Consultation>(
		UGameplayStatics::GetActorOfClass(this, ARANDMission_Consultation::StaticClass()))) First->Retire();
	Missions->AbandonActive();
	if (MissionID.IsNone()) return; // campaign already finished
	if (!GM->GetCampaignDirector()->ResumeMission(MissionID)) GM->GetAct3Director()->ResumeMission(MissionID);
}

void URANDSaveGameManager::LoadWhenReady(const FString& Slot)
{
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	if (GM && GM->GetCampaignDirector()->IsReady())
	{
		LoadGame(Slot);
		return;
	}
	bLoadPending = true;
	GetWorld()->GetTimerManager().SetTimer(LoadTimer, FTimerDelegate::CreateWeakLambda(this, [this, Slot]() { LoadWhenReady(Slot); }), 0.2f, false);
}
