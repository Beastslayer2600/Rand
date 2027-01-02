// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDShopWidget.h"
#include "EconomyComponent.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDHUD.h"
#include "RANDMapWidget.h"
#include "RANDUIStyle.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

static bool IsLeavingKey(const FKey& Key) { return Key == EKeys::Escape || Key == EKeys::P || Key == EKeys::Tab || Key == EKeys::BackSpace; }

URANDShopWidget* URANDShopWidget::Get(const UObject* WorldContext)
{
	const ARANDHUD* HUD = ARANDHUD::Get(WorldContext);
	return HUD ? HUD->GetShopWidget() : nullptr;
}

TSharedRef<SWidget> URANDShopWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		WidgetTree->RootWidget = Root;
		const auto Stretch = [Root](UWidget* What, const FAnchors& Anchors, const FMargin& Offsets)
		{
			UCanvasPanelSlot* Place = Root->AddChildToCanvas(What);
			Place->SetAnchors(Anchors);
			Place->SetOffsets(Offsets);
		};
		Stretch(RANDUI::Panel(WidgetTree, FMargin(0.0f), FLinearColor(0.0f, 0.0f, 0.0f, 0.35f), 0.0f), FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FMargin(0.0f));
		Stretch(RANDUI::Panel(WidgetTree, FMargin(0.0f), FLinearColor(0.006f, 0.0055f, 0.005f, 0.96f), 0.0f), FAnchors(0.0f, 0.0f, 0.0f, 1.0f), FMargin(0.0f, 0.0f, 720.0f, 0.0f));
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		const auto Add = [Column](UWidget* What, float After, bool bFill = false)
		{
			UVerticalBoxSlot* Place = Column->AddChildToVerticalBox(What);
			Place->SetPadding(FMargin(0.0f, 0.0f, 0.0f, After));
			if (bFill) Place->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		};
		TitleText = RANDUI::Text(WidgetTree, TEXT(""), 28.0f, RANDUI::Paper, true, 40);
		LineText = RANDUI::Text(WidgetTree, TEXT(""), 13.0f, RANDUI::Dim);
		MoneyText = RANDUI::Text(WidgetTree, TEXT(""), 16.0f, RANDUI::Gold, true);
		SaidText = RANDUI::Text(WidgetTree, TEXT(""), 14.0f, RANDUI::Paper, true);
		for (UTextBlock* Text : { TitleText.Get(), LineText.Get(), SaidText.Get() }) Text->SetAutoWrapText(true);
		Add(TitleText, 2.0f);
		Add(LineText, 10.0f);
		Add(MoneyText, 16.0f);
		List = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
		Add(List, 14.0f, true);
		Add(SaidText, 14.0f);
		Add(RANDUI::Text(WidgetTree, TEXT("Up and Down: choose    Enter or click: take it    Esc: leave"), 11.0f, RANDUI::Dim), 0.0f);
		Stretch(Column, FAnchors(0.0f, 0.0f, 0.0f, 1.0f), FMargin(40.0f, 36.0f, 640.0f, 30.0f));
	}
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Collapsed);
	return Super::RebuildWidget();
}

void URANDShopWidget::Show(const UObject* WorldContext, const FString& Title, const FString& Line, FFill InFill)
{
	URANDShopWidget* It = Get(WorldContext);
	if (!It || It->bOpen || !It->List) return;
	It->bOpen = true;
	It->bClosing = false;
	It->At = 0;
	It->Fill = MoveTemp(InFill);
	It->TitleText->SetText(FText::FromString(Title.ToUpper()));
	It->LineText->SetText(FText::FromString(Line));
	It->Tell(FString(), true);
	It->Refresh();
	It->SetVisibility(ESlateVisibility::Visible);
	if (APlayerController* PC = It->GetOwningPlayer())
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(It->TakeWidget());
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
		PC->FlushPressedKeys();
	}
	UGameplayStatics::SetGamePaused(It, true);
}

void URANDShopWidget::Close()
{
	if (!bOpen) return;
	bOpen = false;
	Fill = nullptr;
	Offers.Reset();
	SetVisibility(ESlateVisibility::Collapsed);
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
}

void URANDShopWidget::Tell(const FString& Words, bool bGood)
{
	Said = Words;
	SaidText->SetText(FText::FromString(Words));
	SaidText->SetColorAndOpacity(FSlateColor(bGood ? RANDUI::Good : RANDUI::Bad));
}

void URANDShopWidget::Refresh()
{
	Offers.Reset();
	if (Fill) Fill(Offers);
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const float Money = Him ? Him->GetEconomyComponent()->GetBalance() : 0.0f;
	MoneyText->SetText(FText::FromString(FString::Printf(TEXT("You have %s"), *ARANDHUD::Rand(Money))));
	List->ClearChildren();
	Rows.Reset();
	for (int32 i = 0; i < Offers.Num(); ++i)
	{
		const FRANDOffer& One = Offers[i];
		const bool bCan = One.Blocked.IsEmpty() && One.Price <= Money;
		URANDPlaceButton* Row = WidgetTree->ConstructWidget<URANDPlaceButton>(URANDPlaceButton::StaticClass());
		UHorizontalBox* Across = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UVerticalBox* Words = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Words->AddChildToVerticalBox(RANDUI::Text(WidgetTree, One.Name, 15.0f, bCan ? RANDUI::Paper : RANDUI::Dim, true));
		UTextBlock* Under = RANDUI::Text(WidgetTree, One.Detail, 11.0f, RANDUI::Dim);
		Under->SetAutoWrapText(true);
		Words->AddChildToVerticalBox(Under);
		Across->AddChildToHorizontalBox(Words)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		UHorizontalBoxSlot* Right = Across->AddChildToHorizontalBox(RANDUI::Text(WidgetTree, !One.Blocked.IsEmpty() ? One.Blocked : One.Price > 0.0f ? ARANDHUD::Rand(One.Price) : FString(One.Name.EndsWith(TEXT(">")) || One.Name.StartsWith(TEXT("<")) ? TEXT("") : TEXT("Free")), 15.0f, !One.Blocked.IsEmpty() ? RANDUI::Dim : bCan ? RANDUI::Gold : RANDUI::Bad, true));
		Right->SetVerticalAlignment(VAlign_Center);
		Right->SetPadding(FMargin(16.0f, 0.0f, 0.0f, 0.0f));
		if (UButtonSlot* Inside = Cast<UButtonSlot>(Row->AddChild(Across))) Inside->SetHorizontalAlignment(HAlign_Fill);
		Row->Index = i;
		Row->OnPicked = [this](int32 Index) { At = Index; Buy(Index); };
		Row->Listen();
		Rows.Add(Row);
		if (UScrollBoxSlot* Place = Cast<UScrollBoxSlot>(List->AddChild(Row))) Place->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 5.0f));
	}
	At = FMath::Clamp(At, 0, FMath::Max(0, Offers.Num() - 1));
	Mark();
	if (bOpen) SetKeyboardFocus(); // the button that was clicked is gone
}

void URANDShopWidget::Mark()
{
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const FMargin Room(14.0f, 9.0f);
		FButtonStyle Style;
		Style.SetNormal(FSlateRoundedBoxBrush(i == At ? FLinearColor(0.16f, 0.10f, 0.02f) : FLinearColor(0.02f, 0.018f, 0.016f), 3.0f));
		Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.32f, 0.19f, 0.03f), 3.0f));
		Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.20f, 0.12f, 0.02f), 3.0f));
		Style.SetNormalPadding(Room);
		Style.SetPressedPadding(Room);
		Rows[i]->SetStyle(Style);
	}
}

void URANDShopWidget::Move(int32 By)
{
	if (Offers.IsEmpty()) return;
	At = (At + By + Offers.Num()) % Offers.Num();
	Mark();
	List->ScrollWidgetIntoView(Rows[At], true, EDescendantScrollDestination::IntoView);
}

bool URANDShopWidget::Buy(int32 Index)
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!bOpen || !Him || !Offers.IsValidIndex(Index)) return false;
	const FRANDOffer One = Offers[Index]; // filling the list again would take it from under our feet
	URANDEconomyComponent* Money = Him->GetEconomyComponent();
	if (!One.Blocked.IsEmpty()) { Tell(One.Blocked + TEXT("."), false); return false; }
	if (Money->GetBalance() < One.Price)
	{
		Tell(FString::Printf(TEXT("You are %s short."), *ARANDHUD::Rand(One.Price - Money->GetBalance())), false);
		return false;
	}
	FString Words;
	const bool bTook = One.Take && One.Take(Words);
	if (bTook && One.Price > 0.0f) Money->DeductFunds(One.Price, One.Name);
	if (bTook) URANDAudio::Play(this, ERANDSound::Cash);
	if (!bOpen) return bTook; // some things happen outside
	Refresh();
	Tell(Words, bTook);
	return bTook;
}

FReply URANDShopWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Up || Key == EKeys::W) Move(-1);
	else if (Key == EKeys::Down || Key == EKeys::S) Move(1);
	else if (IsLeavingKey(Key)) { if (!InKeyEvent.IsRepeat()) bClosing = true; }
	else if (Key == EKeys::Enter) { if (!InKeyEvent.IsRepeat()) Buy(At); }
	else return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	return FReply::Handled();
}

FReply URANDShopWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!IsLeavingKey(InKeyEvent.GetKey())) return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
	if (bClosing) Close();
	return FReply::Handled();
}
