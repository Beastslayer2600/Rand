// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDMenuWidget.h"
#include "BusinessManager.h"
#include "RANDCareerComponent.h"
#include "RANDOptions.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "RANDCharacter.h"
#include "RANDGameMode.h"
#include "RANDCampaignDirector.h"
#include "RANDHUD.h"
#include "RANDSaveGame.h"
#include "RANDSaveGameManager.h"
#include "RANDUIStyle.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"
#include "PipelineStateCache.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"

TSharedRef<SWidget> URANDMenuWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		WidgetTree->RootWidget = Root;

		// A dark column down the left; the city stays visible beside it.
		UBorder* Panel = RANDUI::Panel(WidgetTree, FMargin(70.0f, 70.0f, 50.0f, 40.0f), FLinearColor(0.008f, 0.007f, 0.006f, 0.90f), 0.0f);
		Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Panel->SetContent(Column);
		UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel);
		PanelSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 1.0f));
		PanelSlot->SetOffsets(FMargin(0.0f, 0.0f, 620.0f, 0.0f));
	}
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Collapsed);
	return Super::RebuildWidget();
}

void URANDMenuWidget::AddLine(const FString& Text, float Size, const FLinearColor& Color, bool bBold, float SpaceAfter, int32 Tracking)
{
	UTextBlock* Line = RANDUI::Text(WidgetTree, Text, Size, Color, bBold, Tracking);
	Line->SetAutoWrapText(true);
	Column->AddChildToVerticalBox(Line)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, SpaceAfter));
}

UButton* URANDMenuWidget::AddButton(const FString& Label)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
	FButtonStyle Style;
	Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.05f, 0.045f, 0.04f, 1.0f), 3.0f));
	Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.32f, 0.19f, 0.03f, 1.0f), 3.0f));
	Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.20f, 0.12f, 0.02f, 1.0f), 3.0f));
	Style.SetNormalPadding(FMargin(18.0f, 10.0f));
	Style.SetPressedPadding(FMargin(18.0f, 10.0f));
	Button->SetStyle(Style);
	Button->AddChild(RANDUI::Text(WidgetTree, Label, 15.0f, RANDUI::Paper, true));
	Column->AddChildToVerticalBox(Button)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	return Button;
}

void URANDMenuWidget::AddControls()
{
	AddLine(TEXT("CONTROLS"), 10.0f, RANDUI::Gold, true, 6.0f, 120);
	AddLine(TEXT("WASD move    Mouse look    Shift sprint    Space jump\n")
		TEXT("E talk, use, get in    M map    J your city    Tab phone    1 / 2 / 3 reply\n")
		TEXT("Right mouse aim    Left mouse fire    R reload    Wheel change gun    H put it away\n")
		TEXT("In a car: W / S drive and brake, Space handbrake, R radio, F get out, Backspace repair\n")
		TEXT("F5 save    F9 load    F6 go dark    F7 file taxes    Esc or P pause"), 11.0f, RANDUI::Dim, false, 0.0f);
}

bool URANDMenuWidget::bCityReady = false;

bool URANDMenuWidget::HoldUntilReady(void (URANDMenuWidget::*Then)())
{
	if (bCityReady || Menu != ERANDMenu::Title || !FApp::CanEverRender()) return false;
	Pending = Then;
	ShowStatus();
	return true;
}

void URANDMenuWidget::ShowStatus()
{
	if (!Status) return;
	const uint32 Left = PipelineStateCache::NumActivePrecacheRequests();
	Status->SetText(FText::FromString(bCityReady ? FString(TEXT(" ")) : FString::Printf(TEXT("%s  %u left. Only the first start takes this long."),
		Pending ? TEXT("Starting as soon as the city is ready.") : TEXT("Getting the city ready."), Left)));
}

void URANDMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (bCityReady || (Menu != ERANDMenu::Title && Menu != ERANDMenu::Settings)) return;

	// Requests arrive in waves while the level wakes up, so wait for a quiet moment, but never for ever.
	Waited += InDeltaTime;
	Settled = PipelineStateCache::NumActivePrecacheRequests() == 0 ? Settled + InDeltaTime : 0.0f;
	bCityReady = (Waited > 1.0f && Settled > 0.4f) || Waited > 180.0f;
	PipelineStateCache::PrecachePSOsBoostToHighestPriority(!bCityReady);
	ShowStatus();
	if (!bCityReady) return;
	UE_LOG(LogTemp, Display, TEXT("RAND: city ready after %.1f s on the title screen"), Waited);
	if (Pending && Menu == ERANDMenu::Title)
	{
		void (URANDMenuWidget::*Go)() = Pending;
		Pending = nullptr;
		(this->*Go)();
	}
}

void URANDMenuWidget::Open(ERANDMenu InMenu, ERANDEnding Ending)
{
	if (!Column) return;
	Menu = InMenu;
	Status = nullptr;
	Pending = nullptr;
	Column->ClearChildren();
	const ARANDGameMode* Rules = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	const bool bFight = Rules && Rules->GetSaveManager() && Rules->GetSaveManager()->AreRivalsAfterHim();

	if (Menu == ERANDMenu::Title)
	{
		AddLine(TEXT("RAND"), 84.0f, RANDUI::Paper, true, 0.0f, 100);
		AddLine(TEXT("Johannesburg. Every decision is a business decision."), 15.0f, RANDUI::Gold, false, 34.0f);
		AddLine(TEXT("You are Andre Venter, 38, tender consultant. A rigged bid cost you everything once. You are not angry. You are precise."),
			13.0f, RANDUI::Paper, false, 30.0f);
		if (!URANDSaveGame::GetNewestSlot().IsEmpty())
		{
			AddButton(TEXT("Continue"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleContinueSave);
			if (UGameplayStatics::DoesSaveGameExist(URANDSaveGameManager::BeforeSlot(), 0)) AddButton(TEXT("Switch to your other game  (this one is kept)"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleOtherLife);
			AddButton(bConfirmNew ? TEXT("New game: press again, the autosave will be replaced") : TEXT("New game"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleFreshStart);
		}
		else
		{
			AddButton(TEXT("Start"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleResume);
		}
		Status = RANDUI::Text(WidgetTree, TEXT(" "), 11.0f, RANDUI::Gold);
		Column->AddChildToVerticalBox(Status)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		ShowStatus();
		// Their licence asks for this where people can see it (Licenses/OpenStreetMap.txt, Licenses/Microsoft-Rocketbox.txt).
		AddLine(TEXT("Streets of Sandton and Centurion: \u00A9 OpenStreetMap contributors, ODbL. People: Microsoft Rocketbox, MIT."), 9.0f, RANDUI::Dim, false, 0.0f);
	}
	else if (Menu == ERANDMenu::Pause)
	{
		AddLine(TEXT("PAUSED"), 40.0f, RANDUI::Paper, true, 26.0f, 80);
		AddButton(TEXT("Resume"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleResume);
		AddButton(bFight ? TEXT("Title screen, without saving (somebody is after you)") : TEXT("Save and go to the title screen"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleNewGame);
	}
	else if (Menu == ERANDMenu::Settings)
	{
		const FRANDOptions& Options = FRANDOptions::Get();
		const UGameUserSettings* Graphics = GEngine->GetGameUserSettings();
		const TCHAR* Levels[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Very high") };
		AddLine(TEXT("SETTINGS"), 40.0f, RANDUI::Paper, true, 20.0f, 80);
		AddButton(FString::Printf(TEXT("Graphics:  %s"), Levels[FRANDOptions::GetQuality()]))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleQuality);
		AddButton(FString::Printf(TEXT("Sharpness:  %.0f%%"), Graphics->GetResolutionScaleNormalized() * 100.0f))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleSharpness);
		AddButton(Graphics->GetFullscreenMode() == EWindowMode::Windowed ? TEXT("Screen:  Window") : TEXT("Screen:  Full"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleWindow);
		AddButton(Graphics->IsVSyncEnabled() ? TEXT("VSync:  On") : TEXT("VSync:  Off"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleVSync);
		AddButton(FString::Printf(TEXT("Sound:  %.0f%%"), Options.Volume * 100.0f))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleVolume);
		AddButton(FString::Printf(TEXT("Mouse speed:  %.2f"), Options.Sensitivity))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleSensitivity);
		AddButton(Options.bInvertY ? TEXT("Look up and down:  Inverted") : TEXT("Look up and down:  Normal"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleInvert);
		AddLine(TEXT("If the game stutters, turn Graphics down first, then Sharpness."), 11.0f, RANDUI::Dim, false, 14.0f);
		AddButton(TEXT("Back"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleBack);
	}
	else
	{
		const ARANDCharacter* Player = ARANDCharacter::Get(this);
		const float Cash = Player && Player->GetEconomyComponent() ? Player->GetEconomyComponent()->GetBalance() : 0.0f;
		const bool bRich = URANDCampaignDirector::Earned(Player) >= URANDCareerComponent::RichZAR;
		FString Title, Body;
		switch (Ending)
		{
		case ERANDEnding::StateCapture:
			Title = TEXT("THE CITY IS YOURS");
			Body = TEXT("Nobody bribes you any more. They ask permission. The city is a ledger, and your name is on the last line.");
			break;
		case ERANDEnding::Destroyed:
			Title = TEXT("BURNED");
			Body = TEXT("They came at five in the morning. The phones were already off. Everyone you paid remembers you differently now.");
			break;
		case ERANDEnding::InsideMan:
			Title = TEXT("THE INSIDE MAN");
			Body = TEXT("You took the seat with your hands almost clean. Every Tuesday you sit between men who paid for theirs. You are writing it all down.");
			break;
		case ERANDEnding::RichOut:
			Title = bRich ? TEXT("GOT OUT RICH") : TEXT("GOT OUT");
			Body = bRich ? TEXT("You left the table while there was still money on it. A house by the sea, and a phone you don't answer after dark.")
				: TEXT("You left the table before it could keep you. No house by the sea. The favours you bought are still out there, and they know your number.");
			break;
		default:
			Title = TEXT("STAYED CLEAN");
			Body = TEXT("The money is smaller. You still sleep. In this city that counts as winning, even if nobody will say so.");
			break;
		}
		AddLine(Title, 40.0f, Ending == ERANDEnding::Destroyed ? RANDUI::Bad : RANDUI::Gold, true, 14.0f, 40);
		AddLine(Body, 15.0f, RANDUI::Paper, false, 20.0f);
		const int32 Dirt = Player && Player->GetCareerComponent() ? Player->GetCareerComponent()->GetDirt() : 0;
		const float Hourly = Player && Player->GetBusinessManager() ? Player->GetBusinessManager()->GetTotalPassiveIncomePerHour() : 0.0f;
		AddLine(TEXT("THE LEDGER"), 10.0f, RANDUI::Gold, true, 6.0f, 120);
		AddLine(FString::Printf(TEXT("In the bank: %s\nComing in: %s an hour\nFavours on the wrong side of the line: %d"), *ARANDHUD::Rand(Cash), *ARANDHUD::Rand(Hourly), Dirt), 13.0f, RANDUI::Dim, false, 26.0f);
		if (Ending == ERANDEnding::Destroyed && !URANDSaveGame::GetNewestSlot().IsEmpty())
		{
			AddButton(TEXT("Try again from the last save"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleContinueSave);
		}
		AddButton(TEXT("Keep playing"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleResume);
		AddButton(TEXT("Back to the title screen"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleNewGame);
	}
	if (Menu != ERANDMenu::Settings)
	{
		AddButton(TEXT("Settings"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleSettings);
		AddButton(Menu == ERANDMenu::Title || Ending == ERANDEnding::Destroyed ? TEXT("Quit") : bFight ? TEXT("Quit without saving") : TEXT("Save and quit"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleQuit);
		Column->AddChildToVerticalBox(RANDUI::Text(WidgetTree, TEXT(" "), 10.0f, RANDUI::Dim));
		AddControls();
	}

	SetVisibility(ESlateVisibility::Visible);
	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
		PC->FlushPressedKeys();
	}
	UGameplayStatics::SetGamePaused(this, true);
}

void URANDMenuWidget::Close()
{
	const bool bWasTitle = Menu == ERANDMenu::Title;
	Menu = ERANDMenu::Closed;
	SetVisibility(ESlateVisibility::Collapsed);
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->HandleMenuClosed(bWasTitle);
}

FReply URANDMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Enter)
	{
		if (Menu == ERANDMenu::Settings) HandleBack();
		else if (Menu == ERANDMenu::Title && !URANDSaveGame::GetNewestSlot().IsEmpty()) HandleContinueSave();
		else HandleResume();
		return FReply::Handled();
	}
	if (Key == EKeys::Escape && Menu == ERANDMenu::Settings)
	{
		HandleBack();
		return FReply::Handled();
	}
	if ((Key == EKeys::Escape || Key == EKeys::P) && Menu == ERANDMenu::Pause)
	{
		HandleResume();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void URANDMenuWidget::HandleResume()
{
	if (HoldUntilReady(&URANDMenuWidget::HandleResume)) return;
	const bool bNewGame = Menu == ERANDMenu::Title;
	Close();
	// The first mission begins before there is a screen to put its name on.
	if (ARANDHUD* HUD = ARANDHUD::Get(this); HUD && bNewGame) HUD->AnnounceMission();
}

void URANDMenuWidget::HandleOtherLife()
{
	if (URANDSaveGameManager::SwapLives().IsEmpty()) { Open(ERANDMenu::Title); return; }
	HandleContinueSave();
}

void URANDMenuWidget::HandleFreshStart()
{
	if (bConfirmNew) { HandleResume(); return; }
	bConfirmNew = true;
	Open(ERANDMenu::Title);
}

void URANDMenuWidget::HandleSettings()
{
	Parent = Menu;
	Open(ERANDMenu::Settings);
}

void URANDMenuWidget::HandleBack()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	Open(Parent, Player && Player->GetCareerComponent() ? Player->GetCareerComponent()->GetEnding() : ERANDEnding::None);
}

void URANDMenuWidget::Cycle(TFunctionRef<void()> Change)
{
	Change();
	Open(ERANDMenu::Settings);
}

void URANDMenuWidget::HandleQuality() { Cycle([]() { FRANDOptions::SetQuality((FRANDOptions::GetQuality() + 1) % 4); }); }

void URANDMenuWidget::HandleSharpness()
{
	Cycle([]()
	{
		UGameUserSettings* Graphics = GEngine->GetGameUserSettings();
		const float Now = Graphics->GetResolutionScaleNormalized() * 100.0f;
		Graphics->SetResolutionScaleValueEx(Now < 55.0f ? 60.0f : Now < 65.0f ? 72.0f : Now < 80.0f ? 85.0f : Now < 95.0f ? 100.0f : 50.0f);
		Graphics->ApplySettings(false);
	});
}

void URANDMenuWidget::HandleWindow()
{
	Cycle([]()
	{
		UGameUserSettings* Graphics = GEngine->GetGameUserSettings();
		const bool bToWindow = Graphics->GetFullscreenMode() != EWindowMode::Windowed;
		Graphics->SetFullscreenMode(bToWindow ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen);
		Graphics->SetScreenResolution(bToWindow ? FIntPoint(1280, 720) : Graphics->GetDesktopResolution());
		Graphics->ApplySettings(false);
	});
}

void URANDMenuWidget::HandleVSync()
{
	Cycle([]()
	{
		UGameUserSettings* Graphics = GEngine->GetGameUserSettings();
		Graphics->SetVSyncEnabled(!Graphics->IsVSyncEnabled());
		Graphics->ApplySettings(false);
	});
}

void URANDMenuWidget::HandleVolume()
{
	Cycle([]()
	{
		FRANDOptions& Options = FRANDOptions::Get();
		Options.Volume = Options.Volume >= 0.99f ? 0.0f : FMath::Min(1.0f, Options.Volume + 0.2f);
		Options.Save();
	});
}

void URANDMenuWidget::HandleSensitivity()
{
	Cycle([]()
	{
		FRANDOptions& Options = FRANDOptions::Get();
		Options.Sensitivity = Options.Sensitivity >= 2.0f ? 0.25f : Options.Sensitivity + 0.25f;
		Options.Save();
	});
}

void URANDMenuWidget::HandleInvert()
{
	Cycle([]()
	{
		FRANDOptions& Options = FRANDOptions::Get();
		Options.bInvertY = !Options.bInvertY;
		Options.Save();
	});
}

void URANDMenuWidget::HandleContinueSave()
{
	if (HoldUntilReady(&URANDMenuWidget::HandleContinueSave)) return;
	Close();
	if (ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>())
	{
		if (URANDSaveGameManager* Save = GM->GetSaveManager()) Save->LoadWhenReady(URANDSaveGame::GetNewestSlot());
	}
}

void URANDMenuWidget::SaveBeforeLeaving()
{
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	if (!GM) return;
	// Lying in the road cannot be saved. The bill is already paid, so get him up first.
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (Player && Player->GetHealthComponent()->IsDead()) Player->Respawn();
	// Leaving is no way out of a fight: the last autosave from before it stands.
	if (!GM->GetSaveManager()->AreRivalsAfterHim()) GM->GetSaveManager()->SaveGame(true);
}

void URANDMenuWidget::HandleNewGame()
{
	SaveBeforeLeaving();
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void URANDMenuWidget::HandleQuit()
{
	if (Menu != ERANDMenu::Title) SaveBeforeLeaving();
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}
