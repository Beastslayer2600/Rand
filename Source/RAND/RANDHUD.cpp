// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDHUD.h"
#include "RANDCinema.h"
#include "RANDCharacter.h"
#include "RANDDialogueWidget.h"
#include "RANDHUDWidget.h"
#include "RANDMapWidget.h"
#include "Engine/Engine.h"
#include "RANDShopWidget.h"
#include "RANDEmpire.h"
#include "RANDBuildWidget.h"
#include "RANDMenuWidget.h"
#include "RANDPhoneWidget.h"
#include "RANDAudio.h"
#include "RANDGameMode.h"
#include "RANDOptions.h"
#include "RANDSARSComponent.h"
#include "RANDSaveGameManager.h"
#include "RANDUIStyle.h"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"

ARANDHUD::ARANDHUD()
{
	// Code-built widgets by default; designers may override with WBPs.
	HUDWidgetClass = URANDHUDWidget::StaticClass();
	PhoneWidgetClass = URANDPhoneWidget::StaticClass();
}

ARANDHUD* ARANDHUD::Get(const UObject* WorldContext)
{
	const APlayerController* PC = UGameplayStatics::GetPlayerController(WorldContext, 0);
	return PC ? Cast<ARANDHUD>(PC->GetHUD()) : nullptr;
}

void ARANDHUD::Notify(const UObject* WorldContext, const FString& Message, const FLinearColor& Color)
{
	if (const ARANDHUD* HUD = Get(WorldContext)) if (HUD->HUDWidget) HUD->HUDWidget->AddToast(Message, Color);
}

void ARANDHUD::Banner(const UObject* WorldContext, const FString& Title, const FString& Detail, const FLinearColor& Color)
{
	if (const ARANDHUD* HUD = Get(WorldContext)) if (HUD->HUDWidget) HUD->HUDWidget->AddBanner(Title, Detail, Color);
	URANDAudio::Play(WorldContext, Color == RANDUI::Bad ? ERANDSound::Bad : ERANDSound::Good);
}

void ARANDHUD::Say(const UObject* WorldContext, AActor* Speaker, const FString& Words)
{
	if (const ARANDHUD* HUD = Get(WorldContext)) if (HUD->HUDWidget) HUD->HUDWidget->AddSpeech(Speaker, Words);
}

void ARANDHUD::Hint(const UObject* WorldContext, FName Id, const FString& Text)
{
	ARANDHUD* HUD = Get(WorldContext);
	if (!HUD || HUD->HintsGiven.Contains(Id)) return;
	HUD->HintsGiven.Add(Id);
	Notify(WorldContext, Text, RANDUI::Paper);
}

void ARANDHUD::SetQuiet(bool bQuiet) { if (HUDWidget) HUDWidget->SetQuiet(bQuiet); }

void ARANDHUD::Flash(float Strength) { if (HUDWidget) HUDWidget->Flash(Strength); }
void ARANDHUD::HitFrom(const FVector& Where) { if (HUDWidget) HUDWidget->HitFrom(Where); }

bool ARANDHUD::BlocksActions() const
{
	return IsInDialogue() || (PhoneWidget && PhoneWidget->IsOpen()) || (MapWidget && MapWidget->IsOpen()) || (ShopWidget && ShopWidget->IsOpen()) || (BuildWidget && BuildWidget->IsOpen())
		|| (MenuWidget && MenuWidget->GetMenu() != ERANDMenu::Closed) || (URANDCinema::Get(this) && URANDCinema::Get(this)->IsPlaying());
}

void ARANDHUD::SetCinema(bool bOn)
{
	if (HUDWidget) HUDWidget->SetRenderOpacity(bOn ? 0.0f : 1.0f);
}

FString ARANDHUD::Rand(float Amount)
{
	FString Digits = FString::Printf(TEXT("%lld"), FMath::Abs(FMath::RoundToInt64(Amount)));
	for (int32 i = Digits.Len() - 3; i > 0; i -= 3) Digits.InsertAt(i, TEXT(","));
	return (Amount < -0.5f ? TEXT("-R") : TEXT("R")) + Digits;
}

void ARANDHUD::BeginPlay()
{
	Super::BeginPlay();
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return;
	if (GEngine) GEngine->Exec(GetWorld(), TEXT("DisableAllScreenMessages")); // the engine's notes to its programmer do not belong over the game

	HUDWidget = CreateWidget<URANDHUDWidget>(PC, HUDWidgetClass);
	HUDWidget->AddToViewport(0);
	PhoneWidget = CreateWidget<URANDPhoneWidget>(PC, PhoneWidgetClass);
	PhoneWidget->AddToViewport(10);
	PhoneWidget->SetHUDWidget(HUDWidget);
	DialogueWidget = CreateWidget<URANDDialogueWidget>(PC, URANDDialogueWidget::StaticClass());
	DialogueWidget->AddToViewport(5);
	MapWidget = CreateWidget<URANDMapWidget>(PC, URANDMapWidget::StaticClass());
	MapWidget->AddToViewport(50);
	ShopWidget = CreateWidget<URANDShopWidget>(PC, URANDShopWidget::StaticClass());
	ShopWidget->AddToViewport(40);
	BuildWidget = CreateWidget<URANDBuildWidget>(PC, URANDBuildWidget::StaticClass());
	BuildWidget->AddToViewport(41);
	MenuWidget = CreateWidget<URANDMenuWidget>(PC, URANDMenuWidget::StaticClass());
	MenuWidget->AddToViewport(100);

	if (ARANDCharacter* Player = ARANDCharacter::Get(this))
	{
		HUDWidget->BindToCharacter(Player);
		if (URANDCareerComponent* Career = Player->GetCareerComponent())
		{
			Career->OnCampaignEnded.AddDynamic(this, &ARANDHUD::HandleCampaignEnded);
		}
	}

	SetupInput();

	// Establishing shot of the city behind the title.
	for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(TEXT("TitleCamera")))
		{
			PC->SetViewTarget(*It);
			break;
		}
	}
	HUDWidget->SetVisibility(ESlateVisibility::Collapsed);
	// A few frames of play first, so people are standing in poses rather than T-posing.
	GetWorldTimerManager().SetTimer(SetupTimer, this, &ARANDHUD::OpenTitle, 0.25f, false);
}

void ARANDHUD::OpenTitle()
{
	if (!GIsEditor) FRANDOptions::PickQualityOnce();
	FString Slot;
	if (URANDSaveGameManager::TakeLoadOnArrival(Slot))
	{
		// It may have been asked for from a page that had the keyboard to itself.
		if (APlayerController* PC = GetOwningPlayerController())
		{
			PC->SetInputMode(FInputModeGameOnly());
			PC->SetShowMouseCursor(false);
		}
		HandleMenuClosed(true);
		if (const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>()) GM->GetSaveManager()->LoadWhenReady(Slot);
		return;
	}
	MenuWidget->Open(ERANDMenu::Title);
}

void ARANDHUD::HandleMenuClosed(bool bWasTitle)
{
	HUDWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	HUDWidget->RefreshAll();
	APlayerController* PC = GetOwningPlayerController();
	if (bWasTitle && PC && PC->GetPawn()) PC->SetViewTargetWithBlend(PC->GetPawn(), 1.6f, VTBlend_EaseInOut, 2.0f);
}

void ARANDHUD::SetupInput()
{
	APlayerController* PC = GetOwningPlayerController();
	UEnhancedInputLocalPlayerSubsystem* Subsystem = PC && PC->GetLocalPlayer()
		? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	UEnhancedInputComponent* EIC = PC ? Cast<UEnhancedInputComponent>(PC->InputComponent) : nullptr;
	if (!Subsystem || !EIC) return;

	PhoneMappingContext = NewObject<UInputMappingContext>(this);
	TogglePhoneAction = NewObject<UInputAction>(this);
	TogglePhoneAction->ValueType = EInputActionValueType::Boolean;
	BackAction = NewObject<UInputAction>(this);
	BackAction->ValueType = EInputActionValueType::Boolean;
	PhoneMappingContext->MapKey(TogglePhoneAction, EKeys::Tab);
	PhoneMappingContext->MapKey(BackAction, EKeys::Escape);
	PhoneMappingContext->MapKey(BackAction, EKeys::P); // Esc ends the session in the editor
	auto MapNew = [this](const FKey& Key)
	{
		UInputAction* Action = NewObject<UInputAction>(this);
		Action->ValueType = EInputActionValueType::Boolean;
		PhoneMappingContext->MapKey(Action, Key);
		return Action;
	};
	PageLeftAction = MapNew(EKeys::Left);
	PageRightAction = MapNew(EKeys::Right);
	GoDarkAction = MapNew(EKeys::F6);
	FileTaxesAction = MapNew(EKeys::F7);
	EIC->BindAction(PageLeftAction, ETriggerEvent::Started, this, &ARANDHUD::PageLeft);
	EIC->BindAction(PageRightAction, ETriggerEvent::Started, this, &ARANDHUD::PageRight);
	EIC->BindAction(GoDarkAction, ETriggerEvent::Started, this, &ARANDHUD::GoDark);
	EIC->BindAction(FileTaxesAction, ETriggerEvent::Started, this, &ARANDHUD::FileTaxes);
	EIC->BindAction(MapNew(EKeys::M), ETriggerEvent::Started, this, &ARANDHUD::OpenMap);
	EIC->BindAction(MapNew(EKeys::J), ETriggerEvent::Started, this, &ARANDHUD::OpenEmpire);
	Subsystem->AddMappingContext(PhoneMappingContext, 6);

	EIC->BindAction(TogglePhoneAction, ETriggerEvent::Started, this, &ARANDHUD::TogglePhone);
	EIC->BindAction(BackAction, ETriggerEvent::Started, this, &ARANDHUD::Back);
}

void ARANDHUD::TogglePhone()
{
	if (PhoneWidget && !IsInDialogue()) PhoneWidget->TogglePhone();
}

void ARANDHUD::OpenMap()
{
	if (!MapWidget || IsInDialogue() || (MenuWidget && MenuWidget->GetMenu() != ERANDMenu::Closed)) return;
	if (PhoneWidget) PhoneWidget->ClosePhone();
	MapWidget->Open();
}

void ARANDHUD::OpenEmpire()
{
	const URANDShopWidget* Shop = URANDShopWidget::Get(this);
	if (IsInDialogue() || (Shop && Shop->IsOpen()) || (MenuWidget && MenuWidget->GetMenu() != ERANDMenu::Closed)) return;
	if (PhoneWidget) PhoneWidget->ClosePhone();
	if (URANDEmpire* Empire = URANDEmpire::Get(this)) Empire->OpenBook();
}

void ARANDHUD::PageLeft() { if (PhoneWidget) PhoneWidget->TurnPage(-1); }
void ARANDHUD::PageRight() { if (PhoneWidget) PhoneWidget->TurnPage(1); }

bool ARANDHUD::Confirm(FName What, const FString& Question)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Armed == What && Now - ArmedAt < 5.0)
	{
		Armed = NAME_None;
		return true;
	}
	Armed = What;
	ArmedAt = Now;
	Notify(this, Question, RANDUI::Gold);
	return false;
}

void ARANDHUD::GoDark()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDCareerComponent* Career = Player ? Player->GetCareerComponent() : nullptr;
	if (!Career) return;
	if (Career->IsDark()) { Notify(this, TEXT("You are already off the grid."), RANDUI::Paper); return; }
	if (!Confirm(TEXT("Dark"), FString::Printf(TEXT("F6 again: go dark for %s. Police heat gone, the Hawks cool, the black money stops for 6 hours."), *Rand(Career->DarkCostZAR)))) return;
	if (!Career->GoDark()) Notify(this, FString::Printf(TEXT("Disappearing costs %s. You don't have it."), *Rand(Career->DarkCostZAR)), RANDUI::Bad);
}

void ARANDHUD::FileTaxes()
{
	URANDSARSComponent* SARS = URANDSARSComponent::Get(this);
	if (!SARS) return;
	if (SARS->HasFiled() || Confirm(TEXT("Tax"), FString::Printf(TEXT("F7 again: file with SARS. The assessment is %s."), *Rand(SARS->GetBill())))) SARS->FileReturn();
}

void ARANDHUD::Back()
{
	if (URANDCinema* Film = URANDCinema::Get(this); Film && Film->IsPlaying())
	{
		Film->Skip();
		return;
	}
	if (PhoneWidget && PhoneWidget->IsOpen()) PhoneWidget->ClosePhone();
	else if (MenuWidget) MenuWidget->Open(ERANDMenu::Pause);
}

void ARANDHUD::ShowDialogue(URANDDialogueComponent* Dialogue)
{
	if (PhoneWidget) PhoneWidget->ClosePhone();
	if (DialogueWidget) DialogueWidget->Show(Dialogue);
}

bool ARANDHUD::IsInDialogue() const { return DialogueWidget && DialogueWidget->IsActive(); }
void ARANDHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (HUDWidget) HUDWidget->UpdateTexts(DeltaSeconds);
}

FString ARANDHUD::GetSpeaker() const { return DialogueWidget ? DialogueWidget->GetSpeaker() : FString(); }
void ARANDHUD::DropDialogue() { if (DialogueWidget) DialogueWidget->Drop(); }
void ARANDHUD::AnnounceMission() { if (HUDWidget) HUDWidget->AnnounceMission(); }
bool ARANDHUD::AdvanceDialogue() { return DialogueWidget && DialogueWidget->Advance(); }

void ARANDHUD::ChooseOption(int32 Index)
{
	if (DialogueWidget && DialogueWidget->Choose(Index)) return;
	// Only with the phone in hand: a stray key should not accept a bribe.
	if (PhoneWidget && PhoneWidget->IsOpen()) PhoneWidget->ChooseOptionByIndex(Index);
}

void ARANDHUD::HandleCampaignEnded(ERANDEnding Ending)
{
	// Leave time to read the last message.
	GetWorldTimerManager().SetTimer(EndingTimer, FTimerDelegate::CreateWeakLambda(this, [this, Ending]() { ShowEnding(Ending); }), 5.0f, false);
}

void ARANDHUD::ShowEnding(ERANDEnding Ending)
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	URANDCareerComponent* Career = Player ? Player->GetCareerComponent() : nullptr;
	if (!Career || Career->GetEnding() != Ending || !MenuWidget) return;
	Career->bEndingShown = true;
	if (PhoneWidget) PhoneWidget->ClosePhone();
	if (MapWidget) MapWidget->Close();
	if (ShopWidget) ShopWidget->Close();
	if (BuildWidget) BuildWidget->Close();
	MenuWidget->Open(ERANDMenu::Ending, Ending);
}

void ARANDHUD::HandleLoaded()
{
	GetWorldTimerManager().ClearTimer(EndingTimer);
	if (HUDWidget) HUDWidget->RefreshAll();
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const URANDCareerComponent* Career = Player ? Player->GetCareerComponent() : nullptr;
	if (Career && Career->GetEnding() != ERANDEnding::None && !Career->bEndingShown) ShowEnding(Career->GetEnding());
}

void ARANDHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UUserWidget* Widget : { static_cast<UUserWidget*>(HUDWidget), static_cast<UUserWidget*>(PhoneWidget),
		static_cast<UUserWidget*>(DialogueWidget), static_cast<UUserWidget*>(MenuWidget), static_cast<UUserWidget*>(MapWidget), static_cast<UUserWidget*>(ShopWidget), static_cast<UUserWidget*>(BuildWidget) })
	{
		if (Widget) Widget->RemoveFromParent();
	}
	Super::EndPlay(EndPlayReason);
}
