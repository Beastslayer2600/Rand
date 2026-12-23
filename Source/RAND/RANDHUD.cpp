// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDHUD.h"
#include "RANDCharacter.h"
#include "RANDDialogueWidget.h"
#include "RANDHUDWidget.h"
#include "RANDMenuWidget.h"
#include "RANDPhoneWidget.h"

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
}

void ARANDHUD::Flash(float Strength) { if (HUDWidget) HUDWidget->Flash(Strength); }

bool ARANDHUD::BlocksActions() const
{
	return IsInDialogue() || (PhoneWidget && PhoneWidget->IsOpen()) || (MenuWidget && MenuWidget->GetMenu() != ERANDMenu::Closed);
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

	HUDWidget = CreateWidget<URANDHUDWidget>(PC, HUDWidgetClass);
	HUDWidget->AddToViewport(0);
	PhoneWidget = CreateWidget<URANDPhoneWidget>(PC, PhoneWidgetClass);
	PhoneWidget->AddToViewport(10);
	PhoneWidget->SetHUDWidget(HUDWidget);
	DialogueWidget = CreateWidget<URANDDialogueWidget>(PC, URANDDialogueWidget::StaticClass());
	DialogueWidget->AddToViewport(5);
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
	// First run on this PC: measure it and pick graphics settings to suit.
	UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (Settings && Settings->GetLastGPUBenchmarkResult() < 0.0f && !GIsEditor)
	{
		Settings->RunHardwareBenchmark();
		Settings->ApplyHardwareBenchmarkResults();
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
	Subsystem->AddMappingContext(PhoneMappingContext, 6);

	EIC->BindAction(TogglePhoneAction, ETriggerEvent::Started, this, &ARANDHUD::TogglePhone);
	EIC->BindAction(BackAction, ETriggerEvent::Started, this, &ARANDHUD::Back);
}

void ARANDHUD::TogglePhone()
{
	if (PhoneWidget && !IsInDialogue()) PhoneWidget->TogglePhone();
}

void ARANDHUD::Back()
{
	if (PhoneWidget && PhoneWidget->IsOpen()) PhoneWidget->ClosePhone();
	else if (MenuWidget) MenuWidget->Open(ERANDMenu::Pause);
}

void ARANDHUD::ShowDialogue(URANDDialogueComponent* Dialogue)
{
	if (PhoneWidget) PhoneWidget->ClosePhone();
	if (DialogueWidget) DialogueWidget->Show(Dialogue);
}

bool ARANDHUD::IsInDialogue() const { return DialogueWidget && DialogueWidget->IsActive(); }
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
	GetWorldTimerManager().SetTimer(EndingTimer, FTimerDelegate::CreateWeakLambda(this, [this, Ending]()
	{
		if (PhoneWidget) PhoneWidget->ClosePhone();
		if (MenuWidget) MenuWidget->Open(ERANDMenu::Ending, Ending);
	}), 5.0f, false);
}

void ARANDHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UUserWidget* Widget : { static_cast<UUserWidget*>(HUDWidget), static_cast<UUserWidget*>(PhoneWidget),
		static_cast<UUserWidget*>(DialogueWidget), static_cast<UUserWidget*>(MenuWidget) })
	{
		if (Widget) Widget->RemoveFromParent();
	}
	Super::EndPlay(EndPlayReason);
}
