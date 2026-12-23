// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDSaveGameManager.h"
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
#include "RANDInventoryComponent.h"
#include "RANDSARSComponent.h"
#include "RANDVehicle.h"
#include "RANDProperty.h"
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
	const bool bPlaytest = FString(FCommandLine::Get()).Contains(TEXT("-RANDPlaytest"));
	return FString(bPlaytest ? TEXT("RANDSave_Playtest") : TEXT("RANDSave_Slot0")) + (bAuto ? TEXT("_Auto") : TEXT(""));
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

void URANDSaveGameManager::HandleManualSave()
{
	const bool bDone = SaveGame();
	ARANDHUD::Notify(this, bDone ? TEXT("Saved.") : TEXT("You can't save now."), bDone ? RANDUI::Good : RANDUI::Bad);
}

void URANDSaveGameManager::HandleManualLoad()
{
	// His own save if he made one, else the last autosave.
	const bool bOwn = UGameplayStatics::DoesSaveGameExist(URANDSaveGame::GetSlotName(), 0);
	if (!LoadGame(URANDSaveGame::GetSlotName(!bOwn))) ARANDHUD::Notify(this, TEXT("Nothing saved yet. F5 saves."), RANDUI::Bad);
}

void URANDSaveGameManager::HandleHourPassed(int32, int32)
{
	// Never bank a losing chase over a good autosave.
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (Player && Player->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) < EHeatLevel::Wanted) SaveGame(true);
}

bool URANDSaveGameManager::SaveGame(bool bAuto)
{
	URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::CreateSaveGameObject(URANDSaveGame::StaticClass()));
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	// Never overwrite a good save with an empty one.
	if (!Save || !Player || (Player->GetHealthComponent() && Player->GetHealthComponent()->IsDead())) return false;
	Save->SavedAt = FDateTime::UtcNow();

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
			Save->Dirt = Career->GetDirt();
			Career->GetDark(Save->DarkUntilDay, Save->DarkUntilHour);
		}
		if (URANDReputationComponent* Rep = Player->GetReputationComponent()) Rep->CopyStandings(Save->ContactStandings);
		if (URANDCombatComponent* Combat = Player->GetCombatComponent())
		{
			Save->bArmed = Combat->IsArmed();
			Save->Mag = Combat->GetMag();
			Save->Reserve = Combat->GetReserve();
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
	return UGameplayStatics::SaveGameToSlot(Save, URANDSaveGame::GetSlotName(bAuto), 0);
}

bool URANDSaveGameManager::LoadGame(const FString& Slot)
{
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
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->SetQuiet(true); // a restored balance is not income

	if (ARANDCharacter* Player = ARANDCharacter::Get(this))
	{
		if (Player->GetVehicle()) Player->GetVehicle()->ExitVehicle();
		Player->StandUp();
		if (URANDEconomyComponent* Econ = Player->GetEconomyComponent()) Econ->LoadState(Save->Balance, Save->TransactionLog);
		if (URANDBusinessManager* Biz = Player->GetBusinessManager()) Biz->SetBusinesses(Save->OwnedBusinesses);
		if (UWantedComponent* Wanted = Player->GetWantedComponent())
		{
			Wanted->SetHeat(EAgency::SAPS, Save->HeatSAPS);
			Wanted->SetHeat(EAgency::Hawks, Save->HeatHawks);
			Wanted->SetHeat(EAgency::Rivals, Save->HeatRivals);
		}
		Player->TeleportTo(Save->PlayerLocation + FVector(0.0f, 0.0f, 20.0f), Player->GetActorRotation());
		Player->bAcceptedBribe = Save->bAcceptedBribe;
		if (URANDCareerComponent* Career = Player->GetCareerComponent()) 
		{
			Career->LoadState(Save->CareerStage, Save->Ending);
			Career->LoadLedger(Save->Dirt, Save->DarkUntilDay, Save->DarkUntilHour);
		}
		if (URANDReputationComponent* Rep = Player->GetReputationComponent()) Rep->LoadStandings(Save->ContactStandings);
		if (URANDCombatComponent* Combat = Player->GetCombatComponent()) Combat->LoadState(Save->bArmed, Save->Mag, Save->Reserve);
		if (URANDInventoryComponent* Inv = Player->GetInventoryComponent()) Inv->LoadItems(Save->Inventory);
	}
	if (URANDSARSComponent* SARS = URANDSARSComponent::Get(this))
	{
		SARS->LoadState(Save->InflationMultiplier, Save->bSARSInvestigation, Save->bFiledThisWeek, Save->LastFiledDay);
	}
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Clock->SetTime(Save->Day, Save->Hour, Save->Minute);
	}

	// Buildings he already owns are not for sale again.
	for (TActorIterator<ARANDProperty> It(GetWorld()); It; ++It)
	{
		It->bIsOwned = Save->OwnedBusinesses.ContainsByPredicate(
			[&It](const FRANDBusiness& B) { return B.BusinessName == It->PropertyName; });
	}

	RestoreCampaign(Save->ActiveMission);
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->SetQuiet(false);
	ARANDHUD::Notify(this, TEXT("Loaded."), RANDUI::Good);
	return true;
}

void URANDSaveGameManager::RestoreCampaign(FName MissionID)
{
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	if (!Missions || !GM) return;
	GM->GetSideHustle()->ResetOffer();
	// Mission 1 restarts from its first step, which is where a new session already is.
	if (MissionID == ARANDMission_Consultation::MissionID) return;
	GM->GetMissionSteps()->Cancel();

	if (ARANDMission_Consultation* First = Cast<ARANDMission_Consultation>(
		UGameplayStatics::GetActorOfClass(this, ARANDMission_Consultation::StaticClass()))) First->Retire();
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this)) Phone->ClearPendingChoices();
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
	GetWorld()->GetTimerManager().SetTimer(LoadTimer, FTimerDelegate::CreateWeakLambda(this, [this, Slot]() { LoadWhenReady(Slot); }), 0.2f, false);
}
