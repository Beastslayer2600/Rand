// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDDialogueWidget.h"
#include "DialogueComponent.h"
#include "RANDUIStyle.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"

TSharedRef<SWidget> URANDDialogueWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		WidgetTree->RootWidget = Root;

		UBorder* Panel = RANDUI::Panel(WidgetTree, FMargin(28.0f, 20.0f));
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Panel->SetContent(Column);

		SpeakerText = RANDUI::Text(WidgetTree, TEXT(""), 12.0f, RANDUI::Gold, true, 60);
		Column->AddChildToVerticalBox(SpeakerText);
		LineText = RANDUI::Text(WidgetTree, TEXT(""), 17.0f, RANDUI::Paper);
		LineText->SetAutoWrapText(true);
		Column->AddChildToVerticalBox(LineText)->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 12.0f));
		ChoiceBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Column->AddChildToVerticalBox(ChoiceBox);

		UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Panel);
		PanelSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		PanelSlot->SetPosition(FVector2D(0.0f, -70.0f));
		PanelSlot->SetSize(FVector2D(760.0f, 190.0f));
	}
	SetVisibility(ESlateVisibility::Collapsed);
	return Super::RebuildWidget();
}

bool URANDDialogueWidget::IsActive() const
{
	return Dialogue.IsValid() && Dialogue->IsDialogueActive();
}

void URANDDialogueWidget::Show(URANDDialogueComponent* InDialogue)
{
	Dialogue = InDialogue;
	Refresh();
}

FString URANDDialogueWidget::GetSpeaker() const
{
	FRANDDialogueLine Line;
	return IsActive() && Dialogue->GetCurrentLine(Line) ? Line.Speaker : FString();
}

void URANDDialogueWidget::Drop()
{
	if (IsActive()) Dialogue->Cancel();
	Refresh();
}

bool URANDDialogueWidget::Advance()
{
	if (!IsActive()) return false;
	FRANDDialogueLine Line;
	Dialogue->GetCurrentLine(Line);
	if (Line.Choices.Num() <= 1) // with real alternatives on offer, make him pick one
	{
		Dialogue->AdvanceDialogue(0);
		Refresh();
	}
	return true;
}

bool URANDDialogueWidget::Choose(int32 Index)
{
	if (!IsActive()) return false;
	Dialogue->AdvanceDialogue(Index);
	Refresh();
	return true;
}

void URANDDialogueWidget::Refresh()
{
	const bool bActive = IsActive();
	HoldPlayer(bActive);
	SetVisibility(bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bActive || !ChoiceBox) return;

	FRANDDialogueLine Line;
	Dialogue->GetCurrentLine(Line);
	SpeakerText->SetText(FText::FromString(Line.Speaker.ToUpper()));
	LineText->SetText(Line.Line);
	ChoiceBox->ClearChildren();
	if (Line.Choices.Num() <= 1)
	{
		const FString Reply = Line.Choices.Num() == 1 ? Line.Choices[0].ChoiceText.ToString() : FString(TEXT("Continue"));
		ChoiceBox->AddChildToVerticalBox(RANDUI::Text(WidgetTree, FString::Printf(TEXT("[E]  %s"), *Reply), 14.0f, RANDUI::Gold));
		return;
	}
	for (int32 i = 0; i < Line.Choices.Num(); ++i)
	{
		ChoiceBox->AddChildToVerticalBox(RANDUI::Text(WidgetTree,
			FString::Printf(TEXT("[%d]  %s"), i + 1, *Line.Choices[i].ChoiceText.ToString()), 14.0f, RANDUI::Gold));
	}
}

void URANDDialogueWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	// The speaker can be destroyed mid-sentence; never leave Andre frozen for it.
	if (!IsActive() && (bHoldingPlayer || GetVisibility() != ESlateVisibility::Collapsed)) Refresh();
}

void URANDDialogueWidget::HoldPlayer(bool bHold)
{
	if (bHold == bHoldingPlayer) return;
	bHoldingPlayer = bHold;
	if (APlayerController* PC = GetOwningPlayer()) PC->SetIgnoreMoveInput(bHold);
}
