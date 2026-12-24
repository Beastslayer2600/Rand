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
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "RANDAudio.h"
#include "BusinessManager.h"
#include "EconomyComponent.h"
#include "RANDCareerComponent.h"
#include "RANDCharacter.h"
#include "RANDInventoryComponent.h"
#include "RANDReputationComponent.h"
#include "RANDSARSComponent.h"
#include "WantedComponent.h"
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

		UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		for (const TCHAR* Name : { TEXT("MESSAGES"), TEXT("MONEY"), TEXT("PEOPLE") })
		{
			UTextBlock* Tab = RANDUI::Text(WidgetTree, Name, 12.0f, RANDUI::Dim, true, 40);
			Tabs.Add(Tab);
			Header->AddChildToHorizontalBox(Tab)->SetPadding(FMargin(0.0f, 0.0f, 18.0f, 0.0f));
		}
		Column->AddChildToVerticalBox(Header)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
		Column->AddChildToVerticalBox(RANDUI::Text(WidgetTree, TEXT("Left / Right to switch    Tab to close"), 9.0f, RANDUI::Dim))->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));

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
	Message.bIsRead = bIsOpen && Page == 0; // on the money page he has not seen it
	Message.Options = Options;

	const int32 Index = Messages.Add(Message);
	if (!Message.bIsRead && HUDWidget.IsValid()) HUDWidget->ShowText(Index, Sender, Text.ToString(), Options.Num() > 0);
	URANDAudio::Play(this, ERANDSound::Phone);
	FindNextQuestion();

	RebuildMessageList();
	RebuildOptions();

	UpdateNotification();
}

void URANDPhoneWidget::FindNextQuestion()
{
	const int32 Before = PendingOptionMessage;
	PendingOptionMessage = Messages.IndexOfByPredicate([](const FRANDMessage& M) { return M.Options.Num() > 0 && !M.Options[0].ActionId.ToString().StartsWith(TEXT("Hustle_")); });
	if (PendingOptionMessage == INDEX_NONE) PendingOptionMessage = Messages.IndexOfByPredicate([](const FRANDMessage& M) { return M.Options.Num() > 0; });
	if (PendingOptionMessage != Before) QuestionShownAt = GetWorld()->GetRealTimeSeconds();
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
	if (HUDWidget.IsValid()) 
	{
		const bool bShow = !bIsOpen && (GetUnreadCount() > 0 || HasPendingChoice());
		const FString Who = HasPendingChoice() ? Messages[PendingOptionMessage].Sender : Messages.Num() > 0 ? Messages.Last().Sender : FString();
		HUDWidget->SetPhoneNotification(bShow, Who, HasPendingChoice());
	}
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
	if (HUDWidget.IsValid()) HUDWidget->ClearTexts();
}

void URANDPhoneWidget::MarkRead(int32 Index)
{
	if (Messages.IsValidIndex(Index)) Messages[Index].bIsRead = true;
	UpdateNotification();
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
	Page = 0;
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

void URANDPhoneWidget::TurnPage(int32 Direction)
{
	if (!bIsOpen) return;
	Page = (Page + Direction + 3) % 3;
	if (Page == 0) MarkAllRead();
	RebuildMessageList();
	RebuildOptions();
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
	for (int32 i = 0; i < Tabs.Num(); ++i) Tabs[i]->SetColorAndOpacity(FSlateColor(i == Page ? FLinearColor(0.30f, 0.85f, 0.45f) : RANDUI::Dim));
	if (Page == 1) FillMoney();
	else if (Page == 2) FillPeople();
	else FillMessages();
}

void URANDPhoneWidget::Line(const FString& Left, const FString& Right, const FLinearColor& Color, float Size, float SpaceAfter)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* L = RANDUI::Text(WidgetTree, Left, Size, Color);
	L->SetAutoWrapText(true);
	Row->AddChildToHorizontalBox(L)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	if (!Right.IsEmpty()) Row->AddChildToHorizontalBox(RANDUI::Text(WidgetTree, Right, Size, Color, true));
	if (UScrollBoxSlot* RowSlot = Cast<UScrollBoxSlot>(MessageList->AddChild(Row))) RowSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, SpaceAfter));
}

void URANDPhoneWidget::FillMoney()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player) return;
	const URANDEconomyComponent* Econ = Player->GetEconomyComponent();
	const URANDBusinessManager* Biz = Player->GetBusinessManager();
	Line(TEXT("Balance"), ARANDHUD::Rand(Econ->GetBalance()), RANDUI::Gold, 17.0f, 2.0f);
	Line(TEXT("Coming in every hour"), ARANDHUD::Rand(Biz->GetTotalPassiveIncomePerHour()), RANDUI::Good, 13.0f, 14.0f);

	Line(TEXT("WHAT YOU OWN"), FString(), RANDUI::Dim, 10.0f);
	for (const FRANDBusiness& B : Biz->GetBusinesses())
	{
		Line(B.BusinessName, B.bIsActive ? ARANDHUD::Rand(B.PassiveIncomePerHour) + TEXT("/h") : FString::Printf(TEXT("shut, %d h"), B.ClosedHours), B.bIsActive ? RANDUI::Paper : RANDUI::Bad);
	}
	Line(FString(), FString(), RANDUI::Dim, 6.0f);

	if (const URANDSARSComponent* SARS = URANDSARSComponent::Get(this))
	{
		Line(TEXT("SARS"), FString(), RANDUI::Dim, 10.0f);
		Line(SARS->IsInvestigationActive() ? TEXT("You are being audited.") : SARS->HasFiled() ? TEXT("Filed for this week.") : TEXT("Nothing filed this week."), FString(), SARS->IsInvestigationActive() ? RANDUI::Bad : RANDUI::Paper);
		if (!SARS->HasFiled()) Line(TEXT("[F7]  File a return"), ARANDHUD::Rand(SARS->GetBill()), RANDUI::Gold, 13.0f, 14.0f);
	}

	Line(TEXT("LAST MOVEMENTS"), FString(), RANDUI::Dim, 10.0f);
	const TArray<FRANDTransaction>& Log = Econ->GetTransactionLog();
	int32 Shown = 0;
	for (int32 i = Log.Num() - 1; i >= 0 && Shown < 8; --i)
	{
		if (Log[i].Amount < 500.0f) continue; // the hourly trickle
		Line(Log[i].Source, (Log[i].bIsCredit ? TEXT("+") : TEXT("-")) + ARANDHUD::Rand(Log[i].Amount), Log[i].bIsCredit ? RANDUI::Good : RANDUI::Paper, 11.0f);
		++Shown;
	}
}

void URANDPhoneWidget::FillPeople()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player) return;
	const URANDReputationComponent* Rep = Player->GetReputationComponent();
	Line(TEXT("WHO WOULD PICK UP THE PHONE"), FString(), RANDUI::Dim, 10.0f);
	for (ERANDContact Contact : { ERANDContact::Sipho, ERANDContact::Thandi, ERANDContact::RankMarshal, ERANDContact::Lawyer })
	{
		const float Standing = Rep->GetStanding(Contact);
		const TCHAR* Mood = Standing >= 40.0f ? TEXT("owes you") : Standing >= 15.0f ? TEXT("warm") : TEXT("a stranger");
		Line(Contact == ERANDContact::RankMarshal ? TEXT("Bra Mike") : Rep->GetContactName(Contact), Mood, RANDUI::Paper);
	}
	Line(FString(), FString(), RANDUI::Dim, 6.0f);

	Line(TEXT("WHO IS LOOKING FOR YOU"), FString(), RANDUI::Dim, 10.0f);
	const TCHAR* Names[] = { TEXT("SAPS, on the street"), TEXT("Hawks, on paper"), TEXT("The other rank") };
	for (int32 i = 0; i < 3; ++i)
	{
		const EHeatLevel Level = Player->GetWantedComponent()->GetHeatLevel(static_cast<EAgency>(i));
		Line(Names[i], URANDHUDWidget::HeatLevelToText(Level).ToString(), Level >= EHeatLevel::Wanted ? RANDUI::Bad : RANDUI::Paper);
	}
	const URANDCareerComponent* Career = Player->GetCareerComponent();
	Line(Career->IsDark() ? TEXT("You are off the grid.") : TEXT("[F6]  Go dark for 6 hours"), Career->IsDark() ? FString() : ARANDHUD::Rand(Career->DarkCostZAR), Career->IsDark() ? RANDUI::Good : RANDUI::Gold, 13.0f, 14.0f);

	Line(TEXT("IN YOUR POCKETS"), FString(), RANDUI::Dim, 10.0f);
	for (ERANDItem Item : Player->GetInventoryComponent()->GetItems()) Line(Player->GetInventoryComponent()->GetItemName(Item), FString(), RANDUI::Paper);
}

void URANDPhoneWidget::FillMessages()
{
	for (int32 i = FMath::Max(0, Messages.Num() - 30); i < Messages.Num(); ++i)
	{
		const FRANDMessage& Message = Messages[i];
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

	if (!bIsOpen || Page != 0 || !Messages.IsValidIndex(PendingOptionMessage)) return;

	const TArray<FRANDMessageOption>& Options = Messages[PendingOptionMessage].Options;
	UTextBlock* Who = RANDUI::Text(WidgetTree, FString::Printf(TEXT("Reply to %s: %s"),
		*Messages[PendingOptionMessage].Sender, *Messages[PendingOptionMessage].MessageText.ToString()), 11.0f, RANDUI::Dim);
	Who->SetAutoWrapText(true);
	OptionBox->AddChildToVerticalBox(Who);
	for (int32 i = 0; i < Options.Num() && i < 4; ++i)
	{
		const ARANDCharacter* Player = ARANDCharacter::Get(this);
		const bool bCanPay = Options[i].Cost <= 0.0f || (Player && Player->GetEconomyComponent()->GetBalance() >= Options[i].Cost);
		UBorder* Row = RANDUI::Panel(WidgetTree, FMargin(12.0f, 9.0f), bCanPay ? FLinearColor(0.02f, 0.12f, 0.06f, 1.0f) : FLinearColor(0.03f, 0.03f, 0.03f, 1.0f), 10.0f);
		Row->SetContent(RANDUI::Text(WidgetTree, FString::Printf(TEXT("[%d]  %s"), i + 1, *Options[i].Label.ToString()), 13.0f, bCanPay ? RANDUI::Paper : RANDUI::Dim, true));
		OptionBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 0.0f));
	}
}

void URANDPhoneWidget::SelectOption(int32 OptionIndex)
{
	if (!Messages.IsValidIndex(PendingOptionMessage)) return;
	const TArray<FRANDMessageOption>& Options = Messages[PendingOptionMessage].Options;
	if (!Options.IsValidIndex(OptionIndex)) return;
	if (Page != 0 || GetWorld()->GetRealTimeSeconds() - QuestionShownAt < 0.8) return;
	if (const ARANDCharacter* Player = ARANDCharacter::Get(this))
	{
		const float Short = Options[OptionIndex].Cost - Player->GetEconomyComponent()->GetBalance();
		if (Options[OptionIndex].Cost > 0.0f && Short > 0.0f)
		{
			ARANDHUD::Notify(this, FString::Printf(TEXT("You are %s short."), *ARANDHUD::Rand(Short)), RANDUI::Bad);
			return;
		}
	}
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
	UpdateNotification();
	OnMessageOptionSelected.Broadcast(ActionId);
}
