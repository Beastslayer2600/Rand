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

FString URANDSaveGame::GetSlotName()
{
	const bool bPlaytest = FString(FCommandLine::Get()).Contains(TEXT("-RANDPlaytest"));
	return bPlaytest ? TEXT("RANDSave_Playtest") : TEXT("RANDSave_Slot0");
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

void URANDSaveGameManager::HandleManualSave() { SaveGame(); }
void URANDSaveGameManager::HandleManualLoad() { LoadGame(); }
void URANDSaveGameManager::HandleHourPassed(int32, int32) { SaveGame(); }

void URANDSaveGameManager::SaveGame()
{
	URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::CreateSaveGameObject(URANDSaveGame::StaticClass()));
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	// Never overwrite a good save with an empty one.
	if (!Save || !Player || (Player->GetHealthComponent() && Player->GetHealthComponent()->IsDead())) return;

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
		}
		if (URANDReputationComponent* Rep = Player->GetReputationComponent()) Rep->CopyStandings(Save->ContactStandings);
		if (URANDCombatComponent* Combat = Player->GetCombatComponent()) Save->bArmed = Combat->IsArmed();
		if (URANDInventoryComponent* Inv = Player->GetInventoryComponent()) Save->Inventory = Inv->GetItems();
	}
	if (URANDSARSComponent* SARS = URANDSARSComponent::Get(this))
	{
		Save->InflationMultiplier = SARS->GetInflationMultiplier();
		Save->bSARSInvestigation = SARS->IsInvestigationActive();
	}
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		Save->Day = Clock->GetCurrentDay();
		Save->Hour = Clock->GetCurrentHour();
		Save->Minute = Clock->GetCurrentMinute();
	}
	if (URANDMissionManager* Missions = URANDMissionManager::Get(this)) Save->ActiveMission = Missions->GetActiveMissionID();
	UGameplayStatics::SaveGameToSlot(Save, URANDSaveGame::GetSlotName(), 0);
}

void URANDSaveGameManager::LoadGame()
{
	if (!UGameplayStatics::DoesSaveGameExist(URANDSaveGame::GetSlotName(), 0)) return;
	URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(URANDSaveGame::GetSlotName(), 0));
	if (!Save) return;

	if (ARANDCharacter* Player = ARANDCharacter::Get(this))
	{
		if (Player->GetVehicle()) Player->GetVehicle()->ExitVehicle();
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
		if (URANDCareerComponent* Career = Player->GetCareerComponent()) Career->LoadState(Save->CareerStage, Save->Ending);
		if (URANDReputationComponent* Rep = Player->GetReputationComponent()) Rep->LoadStandings(Save->ContactStandings);
		if (URANDCombatComponent* Combat = Player->GetCombatComponent()) Combat->SetArmed(Save->bArmed);
		if (URANDInventoryComponent* Inv = Player->GetInventoryComponent()) Inv->LoadItems(Save->Inventory);
	}
	if (URANDSARSComponent* SARS = URANDSARSComponent::Get(this))
	{
		SARS->LoadState(Save->InflationMultiplier, Save->bSARSInvestigation);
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
}

void URANDSaveGameManager::RestoreCampaign(FName MissionID)
{
	URANDMissionManager* Missions = URANDMissionManager::Get(this);
	ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	// Mission 1 restarts from its first step, which is where a new session already is.
	if (!Missions || !GM || MissionID == ARANDMission_Consultation::MissionID) return;

	if (ARANDMission_Consultation* First = Cast<ARANDMission_Consultation>(
		UGameplayStatics::GetActorOfClass(this, ARANDMission_Consultation::StaticClass()))) First->Retire();
	if (URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this)) Phone->ClearPendingChoices();
	Missions->AbandonActive();
	if (MissionID.IsNone()) return; // campaign already finished
	if (!GM->GetCampaignDirector()->ResumeMission(MissionID)) GM->GetAct3Director()->ResumeMission(MissionID);
}

void URANDSaveGameManager::LoadWhenReady()
{
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	if (GM && GM->GetCampaignDirector()->IsReady())
	{
		LoadGame();
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(LoadTimer, this, &URANDSaveGameManager::LoadWhenReady, 0.2f, false);
}
