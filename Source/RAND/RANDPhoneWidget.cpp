// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDPhoneWidget.h"
#include "RANDHUDWidget.h"
#include "RANDHUD.h"
#include "TimeComponent.h"
#include "RANDUIStyle.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"

URANDPhoneWidget::URANDPhoneWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

URANDPhoneWidget* URANDPhoneWidget::GetPhone(const UObject* WorldContext)
{
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(WorldContext, 0))
	{
		if (ARANDHUD* HUD = Cast<ARANDHUD>(PC->GetHUD()))
		{
			return HUD->GetPhoneWidget();
		}
	}
	return nullptr;
}

TSharedRef<SWidget> URANDPhoneWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(), TEXT("PhoneRoot"));
		WidgetTree->RootWidget = Root;

		UBorder* Frame = RANDUI::Panel(WidgetTree, FMargin(18.0f, 22.0f), FLinearColor(0.012f, 0.016f, 0.014f, 0.97f), 26.0f);

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(), TEXT("PhoneColumn"));
		Frame->SetContent(Column);

		UTextBlock* Header = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PhoneHeader"));
		Header->SetText(NSLOCTEXT("RANDPhone", "Messages", "Messages"));
		Header->SetColorAndOpacity(FSlateColor(FLinearColor(0.30f, 0.85f, 0.45f)));
		if (UVerticalBoxSlot* HSlot = Column->AddChildToVerticalBox(Header))
		{
			HSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}

		MessageList = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("MessageList"));
		if (UVerticalBoxSlot* LSlot = Column->AddChildToVerticalBox(MessageList))
		{
			LSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}

		OptionBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OptionBox"));
		if (UVerticalBoxSlot* OSlot = Column->AddChildToVerticalBox(OptionBox))
		{
			OSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
		}

		UCanvasPanelSlot* FrameSlot = Root->AddChildToCanvas(Frame);
		FrameSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		FrameSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		FrameSlot->SetPosition(FVector2D(-36.0f, 30.0f));
		FrameSlot->SetSize(FVector2D(390.0f, 650.0f));
	}

	SetVisibility(bIsOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	return Super::RebuildWidget();
}

void URANDPhoneWidget::ReceiveMessage(const FString& Sender, const FText& Text)
{
	AddMessage(Sender, Text, {});
}

void URANDPhoneWidget::ReceiveMessageWithOptions(const FString& Sender, const FText& Text,
	const TArray<FRANDMessageOption>& Options)
{
	AddMessage(Sender, Text, Options);
}

void URANDPhoneWidget::AddMessage(const FString& Sender, const FText& Text,
	const TArray<FRANDMessageOption>& Options)
{
	FRANDMessage Message;
	Message.Sender = Sender;
	Message.MessageText = Text;
	Message.GameTimestamp = CurrentTimestamp();
	Message.bIsRead = bIsOpen;
	Message.Options = Options;

	Messages.Add(Message);
	FindNextQuestion();

	RebuildMessageList();
	RebuildOptions();

	UpdateNotification();
}

void URANDPhoneWidget::FindNextQuestion()
{
	PendingOptionMessage = Messages.IndexOfByPredicate([](const FRANDMessage& M) { return M.Options.Num() > 0; });
}

void URANDPhoneWidget::ClearPendingChoices()
{
	for (FRANDMessage& Message : Messages) Message.Options.Reset();
	FindNextQuestion();
	RebuildOptions();
	UpdateNotification();
}

void URANDPhoneWidget::UpdateNotification()
{
	// Stays up while someone is waiting for an answer, read or not.
	if (HUDWidget.IsValid()) HUDWidget->SetPhoneNotification(!bIsOpen && (GetUnreadCount() > 0 || HasPendingChoice()), HasPendingChoice());
}

int32 URANDPhoneWidget::GetUnreadCount() const
{
	int32 Count = 0;
	for (const FRANDMessage& Message : Messages)
	{
		if (!Message.bIsRead) ++Count;
	}
	return Count;
}

void URANDPhoneWidget::MarkAllRead()
{
	for (FRANDMessage& Message : Messages) Message.bIsRead = true;
}

FString URANDPhoneWidget::CurrentTimestamp() const
{
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this))
	{
		return Clock->GetTimeString();
	}
	return FString();
}

void URANDPhoneWidget::OpenPhone()
{
	bIsOpen = true;
	SetVisibility(ESlateVisibility::Visible);
	MarkAllRead();
	RebuildMessageList();
	RebuildOptions();
	UpdateNotification();
}

void URANDPhoneWidget::ClosePhone()
{
	bIsOpen = false;
	SetVisibility(ESlateVisibility::Collapsed);
	UpdateNotification();
}

void URANDPhoneWidget::TogglePhone()
{
	if (bIsOpen) ClosePhone();
	else OpenPhone();
}

void URANDPhoneWidget::SetHUDWidget(URANDHUDWidget* InHUDWidget)
{
	HUDWidget = InHUDWidget;
}

void URANDPhoneWidget::ChooseOptionByIndex(int32 OptionIndex)
{
	SelectOption(OptionIndex);
}

void URANDPhoneWidget::RebuildMessageList()
{
	if (!MessageList) return;
	MessageList->ClearChildren();

	for (const FRANDMessage& Message : Messages)
	{
		UVerticalBox* Bubble = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

		UTextBlock* SenderLine = RANDUI::Text(WidgetTree, Message.Sender, 12.0f, Message.Sender == TEXT("You") ? RANDUI::Gold : FLinearColor(0.30f, 0.75f, 0.42f), true);
		Bubble->AddChildToVerticalBox(SenderLine);

		UTextBlock* Body = RANDUI::Text(WidgetTree, Message.MessageText.ToString(), 13.0f, RANDUI::Paper);
		Body->SetAutoWrapText(true);
		Bubble->AddChildToVerticalBox(Body);

		UTextBlock* Stamp = RANDUI::Text(WidgetTree, Message.GameTimestamp, 9.0f, RANDUI::Dim);
		Bubble->AddChildToVerticalBox(Stamp);

		if (UPanelSlot* BubbleSlot = MessageList->AddChild(Bubble))
		{
			if (UScrollBoxSlot* ScrollSlot = Cast<UScrollBoxSlot>(BubbleSlot))
			{
				ScrollSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
			}
		}
	}

	MessageList->ScrollToEnd();
}

void URANDPhoneWidget::RebuildOptions()
{
	if (!OptionBox) return;
	OptionBox->ClearChildren();

	if (!bIsOpen || !Messages.IsValidIndex(PendingOptionMessage)) return;

	const TArray<FRANDMessageOption>& Options = Messages[PendingOptionMessage].Options;
	UTextBlock* Who = RANDUI::Text(WidgetTree, FString::Printf(TEXT("Reply to %s: %s"),
		*Messages[PendingOptionMessage].Sender, *Messages[PendingOptionMessage].MessageText.ToString()), 11.0f, RANDUI::Dim);
	Who->SetAutoWrapText(true);
	OptionBox->AddChildToVerticalBox(Who);
	for (int32 i = 0; i < Options.Num() && i < 4; ++i)
	{
		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		UTextBlock* Label = RANDUI::Text(WidgetTree, TEXT(""), 13.0f, RANDUI::Paper, true);
		FButtonStyle Style;
		Style.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.12f, 0.06f, 1.0f), 10.0f));
		Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.03f, 0.2f, 0.09f, 1.0f), 10.0f));
		Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.09f, 0.05f, 1.0f), 10.0f));
		Style.SetNormalPadding(FMargin(12.0f, 9.0f));
		Button->SetStyle(Style);
		Label->SetText(FText::Format(NSLOCTEXT("RANDPhone", "Opt", "{0}. {1}"), FText::AsNumber(i + 1), Options[i].Label));
		Button->AddChild(Label);

		switch (i)
		{
		case 0: Button->OnClicked.AddDynamic(this, &URANDPhoneWidget::HandleOption0); break;
		case 1: Button->OnClicked.AddDynamic(this, &URANDPhoneWidget::HandleOption1); break;
		case 2: Button->OnClicked.AddDynamic(this, &URANDPhoneWidget::HandleOption2); break;
		case 3: Button->OnClicked.AddDynamic(this, &URANDPhoneWidget::HandleOption3); break;
		default: break;
		}

		if (UVerticalBoxSlot* ButtonSlot = OptionBox->AddChildToVerticalBox(Button))
		{
			ButtonSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
		}
	}
}

void URANDPhoneWidget::HandleOption0() { SelectOption(0); }
void URANDPhoneWidget::HandleOption1() { SelectOption(1); }
void URANDPhoneWidget::HandleOption2() { SelectOption(2); }
void URANDPhoneWidget::HandleOption3() { SelectOption(3); }

void URANDPhoneWidget::SelectOption(int32 OptionIndex)
{
	if (!Messages.IsValidIndex(PendingOptionMessage)) return;
	const TArray<FRANDMessageOption>& Options = Messages[PendingOptionMessage].Options;
	if (!Options.IsValidIndex(OptionIndex)) return;
	const FName ActionId = Options[OptionIndex].ActionId;
	const FText Reply = Options[OptionIndex].Label;
	Messages[PendingOptionMessage].Options.Reset();
	FRANDMessage Mine;
	Mine.Sender = TEXT("You");
	Mine.MessageText = Reply;
	Mine.GameTimestamp = CurrentTimestamp();
	Mine.bIsRead = true;
	Messages.Add(Mine);
	FindNextQuestion();
	RebuildMessageList();
	RebuildOptions();
	OnMessageOptionSelected.Broadcast(ActionId);
}
