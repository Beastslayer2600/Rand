// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDMapWidget.h"
#include "RANDCharacter.h"
#include "RANDHUD.h"
#include "RANDMinimapWidget.h"
#include "RANDProperty.h"
#include "RANDUIStyle.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

static bool IsClosingKey(const FKey& Key) { return Key == EKeys::M || Key == EKeys::Escape || Key == EKeys::P || Key == EKeys::Tab; }

UButton* URANDMapWidget::MakeButton(TSubclassOf<UButton> Class, UTextBlock* Label, bool bStrong) const
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(Class);
	const FMargin Room(14.0f, bStrong ? 12.0f : 8.0f);
	FButtonStyle Style;
	Style.SetNormal(FSlateRoundedBoxBrush(bStrong ? FLinearColor(0.05f, 0.045f, 0.04f) : FLinearColor(0.02f, 0.018f, 0.016f), 3.0f));
	Style.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.32f, 0.19f, 0.03f), 3.0f));
	Style.SetPressed(FSlateRoundedBoxBrush(FLinearColor(0.20f, 0.12f, 0.02f), 3.0f));
	Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.02f, 0.018f, 0.016f), 3.0f));
	Style.SetNormalPadding(Room);
	Style.SetPressedPadding(Room);
	Button->SetStyle(Style);
	if (UButtonSlot* Inside = Cast<UButtonSlot>(Button->AddChild(Label))) Inside->SetHorizontalAlignment(bStrong ? HAlign_Center : HAlign_Left);
	return Button;
}

TSharedRef<SWidget> URANDMapWidget::RebuildWidget()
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
		constexpr float Side = 480.0f;
		Stretch(RANDUI::Panel(WidgetTree, FMargin(0.0f), FLinearColor(0.006f, 0.0055f, 0.005f, 0.97f), 0.0f), FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FMargin(0.0f));

		View = WidgetTree->ConstructWidget<URANDMinimapWidget>(URANDMinimapWidget::StaticClass(), TEXT("BigMap"));
		View->bFull = true;
		View->SetClipping(EWidgetClipping::ClipToBounds);
		View->SetVisibility(ESlateVisibility::Visible); // a user widget lets the mouse through unless it is told not to
		View->OnClicked = [this](int32 Place, const FVector2D& World, bool bClear) { HandleMap(Place, World, bClear); };
		Stretch(View, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FMargin(Side, 28.0f, 28.0f, 28.0f));

		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		const auto Add = [Column](UWidget* What, float After, bool bFill = false)
		{
			UVerticalBoxSlot* Place = Column->AddChildToVerticalBox(What);
			Place->SetPadding(FMargin(0.0f, 0.0f, 0.0f, After));
			if (bFill) Place->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		};
		Add(RANDUI::Text(WidgetTree, TEXT("JOHANNESBURG"), 30.0f, RANDUI::Paper, true, 80), 2.0f);
		Add(RANDUI::Text(WidgetTree, TEXT("PLACES"), 10.0f, RANDUI::Gold, true, 120), 10.0f);
		List = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
		Add(List, 16.0f, true);
		NameText = RANDUI::Text(WidgetTree, TEXT(""), 19.0f, RANDUI::Gold, true);
		DetailText = RANDUI::Text(WidgetTree, TEXT(""), 13.0f, RANDUI::Paper);
		WhyText = RANDUI::Text(WidgetTree, TEXT(""), 12.0f, RANDUI::Dim);
		for (UTextBlock* Text : { NameText.Get(), DetailText.Get(), WhyText.Get() }) Text->SetAutoWrapText(true);
		Add(NameText, 4.0f);
		Add(DetailText, 14.0f);
		WaypointText = RANDUI::Text(WidgetTree, TEXT(""), 15.0f, RANDUI::Paper, true);
		WaypointButton = MakeButton(UButton::StaticClass(), WaypointText, true);
		WaypointButton->OnClicked.AddDynamic(this, &URANDMapWidget::HandleWaypoint);
		Add(WaypointButton, 8.0f);
		TravelText = RANDUI::Text(WidgetTree, TEXT("Fast travel"), 15.0f, RANDUI::Paper, true);
		TravelButton = MakeButton(UButton::StaticClass(), TravelText, true);
		TravelButton->OnClicked.AddDynamic(this, &URANDMapWidget::HandleTravel);
		Add(TravelButton, 6.0f);
		Add(WhyText, 18.0f);
		UTextBlock* Keys = RANDUI::Text(WidgetTree, TEXT("Click the ground: waypoint    Right click: remove it\nClick a place: choose it, then Set waypoint\nWheel: zoom    Drag: move    M or Esc: close"), 11.0f, RANDUI::Dim);
		Add(Keys, 0.0f);
		UCanvasPanelSlot* Left = Root->AddChildToCanvas(Column);
		Left->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 1.0f));
		Left->SetOffsets(FMargin(40.0f, 40.0f, Side - 80.0f, 34.0f));
	}
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Collapsed);
	return Super::RebuildWidget();
}

void URANDMapWidget::FillList()
{
	List->ClearChildren();
	Rows.Reset();
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		const float Metres = Him ? static_cast<float>(FVector::Dist2D(Him->GetActorLocation(), Places[i].At) / 100.0) : 0.0f;
		const FLinearColor Color = Places[i].Kind == ERANDPlace::Story || Places[i].Kind == ERANDPlace::Home || Places[i].Kind == ERANDPlace::Ours ? RANDUI::Gold : Places[i].Kind == ERANDPlace::Side ? RANDUI::Good
			: Places[i].Kind == ERANDPlace::Danger || Places[i].Kind == ERANDPlace::Theirs ? RANDUI::Bad : RANDUI::Paper;
		URANDPlaceButton* Row = Cast<URANDPlaceButton>(MakeButton(URANDPlaceButton::StaticClass(),
			RANDUI::Text(WidgetTree, FString::Printf(TEXT("%s   %.0f m"), *Places[i].Name, Metres), 14.0f, Color, true), false));
		Row->Index = i;
		Row->OnPicked = [this](int32 Index) { Pick(Index); };
		Row->Listen();
		Rows.Add(Row);
		if (UScrollBoxSlot* Place = Cast<UScrollBoxSlot>(List->AddChild(Row))) Place->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 4.0f));
	}
}

void URANDMapWidget::ShowPicked()
{
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	if (!Navigator || !NameText) return;
	View->Picked = Picked;
	const bool bPlace = Places.IsValidIndex(Picked);
	ARANDProperty* Home = bPlace ? Places[Picked].Property.Get() : nullptr;
	const bool bHere = Navigator->HasWaypoint() && bPlace && FVector::Dist2D(Navigator->GetWaypoint(), Places[Picked].At) < 10.0;
	FString Name = TEXT("Click a place, or anywhere on the map"), Detail = TEXT("Directions follow the streets and stay on the screen until you get there.");
	if (bPlace)
	{
		Name = Places[Picked].Name;
		Detail = Places[Picked].Detail;
	}
	else if (Navigator->HasWaypoint())
	{
		FVector At;
		FLinearColor Color;
		Navigator->GetGoal(At, Name, Color);
		Detail = FString::Printf(TEXT("%.0f m by road."), Navigator->GetRouteMetres());
	}
	if (bHere) Detail += FString::Printf(TEXT(" %.0f m by road."), Navigator->GetRouteMetres());
	NameText->SetText(FText::FromString(Name));
	DetailText->SetText(FText::FromString(Detail));

	const bool bRemove = bHere || (!bPlace && Navigator->HasWaypoint());
	WaypointText->SetText(FText::FromString(bRemove ? TEXT("Remove waypoint") : TEXT("Set waypoint")));
	WaypointButton->SetIsEnabled(bPlace || bRemove);
	WaypointText->SetRenderOpacity(bPlace || bRemove ? 1.0f : 0.35f);

	FString Why;
	bCanTravel = Home && Navigator->CanTravelTo(Home, Why);
	TravelButton->SetVisibility(Home ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	TravelButton->SetIsEnabled(bCanTravel);
	TravelText->SetRenderOpacity(bCanTravel ? 1.0f : 0.35f);
	WhyText->SetText(FText::FromString(Why));
	WhyText->SetVisibility(Why.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (bOpen) SetKeyboardFocus(); // not left on a button that has just gone grey: M has to keep working
}

void URANDMapWidget::Pick(int32 Index)
{
	Picked = Places.IsValidIndex(Index) ? Index : INDEX_NONE;
	ShowPicked();
}

void URANDMapWidget::HandleWaypoint()
{
	URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	if (!Navigator) return;
	const bool bPlace = Places.IsValidIndex(Picked);
	const bool bHere = Navigator->HasWaypoint() && (!bPlace || FVector::Dist2D(Navigator->GetWaypoint(), Places[Picked].At) < 10.0);
	if (bHere) Navigator->ClearWaypoint();
	else if (bPlace) Navigator->SetWaypoint(Places[Picked].At, Places[Picked].Name);
	ShowPicked();
}

void URANDMapWidget::HandleMap(int32 Place, const FVector2D& World, bool bClear)
{
	URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	if (!Navigator) return;
	if (bClear) Navigator->ClearWaypoint();
	else if (Place == INDEX_NONE) Navigator->SetWaypoint(Navigator->Reachable(World));
	Pick(Place);
}

void URANDMapWidget::HandleTravel()
{
	URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	ARANDProperty* Home = Places.IsValidIndex(Picked) ? Places[Picked].Property.Get() : nullptr;
	if (!Navigator || !Home || !bCanTravel) return;
	Close(); // the world has to be moving for him to arrive in it
	Navigator->TravelTo(Home);
}

void URANDMapWidget::Open()
{
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	if (bOpen || !Navigator || !List) return;
	bOpen = true;
	bClosing = false;
	Places = Navigator->GetPlaces();
	Picked = INDEX_NONE;
	FillList();
	View->ResetView();
	ShowPicked();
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

void URANDMapWidget::Close()
{
	if (!bOpen) return;
	bOpen = false;
	SetVisibility(ESlateVisibility::Collapsed);
	UGameplayStatics::SetGamePaused(this, false);
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
}

FReply URANDMapWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!IsClosingKey(InKeyEvent.GetKey())) return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	if (!InKeyEvent.IsRepeat()) bClosing = true; // the M that opened it is still down, and repeating
	return FReply::Handled();
}

FReply URANDMapWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!IsClosingKey(InKeyEvent.GetKey())) return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
	if (bClosing) Close();
	return FReply::Handled();
}
