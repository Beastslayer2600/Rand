// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDMenuWidget.h"
#include "RANDCharacter.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDSaveGame.h"
#include "RANDSaveGameManager.h"
#include "RANDUIStyle.h"
#include "EconomyComponent.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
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
		TEXT("E talk, use, get in    Tab phone    1 / 2 reply\n")
		TEXT("Left click fire    R reload\n")
		TEXT("In a car: W / S drive and brake, Space handbrake, R radio, F get out, Backspace repair\n")
		TEXT("F5 save    F9 load    F6 go dark    F7 file taxes    Esc pause"), 11.0f, RANDUI::Dim, false, 0.0f);
}

void URANDMenuWidget::Open(ERANDMenu InMenu, ERANDEnding Ending)
{
	if (!Column) return;
	Menu = InMenu;
	Column->ClearChildren();

	if (Menu == ERANDMenu::Title)
	{
		AddLine(TEXT("RAND"), 84.0f, RANDUI::Paper, true, 0.0f, 100);
		AddLine(TEXT("Johannesburg. Every decision is a business decision."), 15.0f, RANDUI::Gold, false, 34.0f);
		AddLine(TEXT("You are Andre Venter, 38, tender consultant. A rigged bid cost you everything once. You are not angry. You are precise."),
			13.0f, RANDUI::Paper, false, 30.0f);
		if (UGameplayStatics::DoesSaveGameExist(URANDSaveGame::GetSlotName(), 0))
		{
			AddButton(TEXT("Continue"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleContinueSave);
			AddButton(TEXT("New game"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleResume);
		}
		else
		{
			AddButton(TEXT("Start"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleResume);
		}
	}
	else if (Menu == ERANDMenu::Pause)
	{
		AddLine(TEXT("PAUSED"), 40.0f, RANDUI::Paper, true, 26.0f, 80);
		AddButton(TEXT("Resume"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleResume);
		AddButton(TEXT("Start over"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleNewGame);
	}
	else
	{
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
		default:
			Title = TEXT("STAYED CLEAN");
			Body = TEXT("The money is smaller. You still sleep. In this city that counts as winning, even if nobody will say so.");
			break;
		}
		const ARANDCharacter* Player = ARANDCharacter::Get(this);
		const float Cash = Player && Player->GetEconomyComponent() ? Player->GetEconomyComponent()->GetBalance() : 0.0f;
		AddLine(Title, 40.0f, Ending == ERANDEnding::Destroyed ? RANDUI::Bad : RANDUI::Gold, true, 14.0f, 40);
		AddLine(Body, 15.0f, RANDUI::Paper, false, 20.0f);
		AddLine(FString::Printf(TEXT("You finished with %s."), *ARANDHUD::Rand(Cash)), 13.0f, RANDUI::Dim, false, 26.0f);
		AddButton(TEXT("Keep playing"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleResume);
		AddButton(TEXT("New game"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleNewGame);
	}
	AddButton(TEXT("Quit"))->OnClicked.AddDynamic(this, &URANDMenuWidget::HandleQuit);
	Column->AddChildToVerticalBox(RANDUI::Text(WidgetTree, TEXT(" "), 10.0f, RANDUI::Dim));
	AddControls();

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
		if (Menu == ERANDMenu::Title && UGameplayStatics::DoesSaveGameExist(URANDSaveGame::GetSlotName(), 0)) HandleContinueSave();
		else HandleResume();
		return FReply::Handled();
	}
	if (Key == EKeys::Escape && Menu == ERANDMenu::Pause)
	{
		HandleResume();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void URANDMenuWidget::HandleResume() { Close(); }

void URANDMenuWidget::HandleContinueSave()
{
	Close();
	if (ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>())
	{
		if (URANDSaveGameManager* Save = GM->GetSaveManager()) Save->LoadWhenReady();
	}
}

void URANDMenuWidget::HandleNewGame()
{
	UGameplayStatics::SetGamePaused(this, false);
	UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}

void URANDMenuWidget::HandleQuit()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}
