// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDBuildWidget.h"
#include "EconomyComponent.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDHomePlot.h"
#include "RANDHUD.h"
#include "RANDMapWidget.h"
#include "RANDUIStyle.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CapsuleComponent.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	FButtonStyle SquareStyle(const FLinearColor& Color, bool bMarked, const FMargin& Room)
	{
		FButtonStyle Style;
		const FLinearColor Edge = bMarked ? RANDUI::Gold : FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
		const FLinearColor Lit(FMath::Min(1.0f, Color.R + 0.12f), FMath::Min(1.0f, Color.G + 0.09f), FMath::Min(1.0f, Color.B + 0.04f), 1.0f);
		Style.SetNormal(FSlateRoundedBoxBrush(Color, 3.0f, Edge, 2.0f));
		Style.SetHovered(FSlateRoundedBoxBrush(Lit, 3.0f, RANDUI::Gold, 1.0f));
		Style.SetPressed(FSlateRoundedBoxBrush(Color, 3.0f, RANDUI::Gold, 2.0f));
		Style.SetNormalPadding(Room);
		Style.SetPressedPadding(Room);
		return Style;
	}
	const FLinearColor Plain(0.022f, 0.020f, 0.018f), Lawn(0.030f, 0.055f, 0.018f);
}

URANDBuildWidget* URANDBuildWidget::Get(const UObject* WorldContext)
{
	const ARANDHUD* HUD = ARANDHUD::Get(WorldContext);
	return HUD ? HUD->GetBuildWidget() : nullptr;
}

URANDPlaceButton* URANDBuildWidget::Button(const FString& Words, int32 Index, float Size, TFunction<void(int32)> Do, UTextBlock** OutText)
{
	URANDPlaceButton* New = WidgetTree->ConstructWidget<URANDPlaceButton>(URANDPlaceButton::StaticClass());
	UTextBlock* Text = RANDUI::Text(WidgetTree, Words, Size, RANDUI::Paper, true);
	New->AddChild(Text);
	New->Index = Index;
	New->OnPicked = MoveTemp(Do);
	New->Listen();
	if (OutText) *OutText = Text;
	return New;
}

TSharedRef<SWidget> URANDBuildWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		WidgetTree->RootWidget = Root;
		const auto Stretch = [Root](UWidget* What, const FMargin& Offsets)
		{
			UCanvasPanelSlot* Place = Root->AddChildToCanvas(What);
			Place->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 1.0f));
			Place->SetOffsets(Offsets);
		};
		Stretch(RANDUI::Panel(WidgetTree, FMargin(0.0f), FLinearColor(0.006f, 0.0055f, 0.005f, 0.96f), 0.0f), FMargin(0.0f, 0.0f, 600.0f, 0.0f));
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		const auto Add = [Column](UWidget* What, float After) { Column->AddChildToVerticalBox(What)->SetPadding(FMargin(0.0f, 0.0f, 0.0f, After)); };
		const auto Grid = [this](const FMargin& Gap)
		{
			UUniformGridPanel* New = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass());
			New->SetSlotPadding(Gap);
			return New;
		};
		const auto Place = [](UUniformGridPanel* In, UWidget* What, int32 Row, int32 At)
		{
			UUniformGridSlot* Spot = In->AddChildToUniformGrid(What, Row, At);
			Spot->SetHorizontalAlignment(HAlign_Fill);
			Spot->SetVerticalAlignment(VAlign_Fill);
		};
		Add(RANDUI::Text(WidgetTree, TEXT("YOUR OWN HOUSE"), 24.0f, RANDUI::Paper, true, 40), 2.0f);
		MoneyText = RANDUI::Text(WidgetTree, TEXT(""), 15.0f, RANDUI::Gold, true);
		Add(MoneyText, 10.0f);
		UUniformGridPanel* Floors = Grid(FMargin(2.0f));
		for (int32 i = 0; i < ARANDHomePlot::Floors; ++i) Place(Floors, FloorButtons.Add_GetRef(Button(i ? TEXT("Upstairs") : TEXT("Ground floor"), i, 13.0f, [this](int32 Index) { PickFloor(Index); })), 0, i);
		Add(Floors, 8.0f);
		UUniformGridPanel* Palette = Grid(FMargin(2.0f));
		const int32 Num = ARANDHomePlot::Pieces().Num();
		for (int32 i = 0; i <= Num; ++i) Place(Palette, PieceButtons.Add_GetRef(Button(i < Num ? FString(ARANDHomePlot::Pieces()[i].Name) : FString(TEXT("Take down")), i, 12.0f, [this](int32 Index) { PickPiece(Index); })), i / 4, i % 4);
		Add(Palette, 6.0f);
		LineText = RANDUI::Text(WidgetTree, TEXT(""), 12.0f, RANDUI::Dim);
		Add(LineText, 10.0f);
		Add(RANDUI::Text(WidgetTree, TEXT("THE STREET IS SOUTH, AT THE BOTTOM"), 10.0f, RANDUI::Dim, true, 60), 4.0f);
		UUniformGridPanel* Squares = Grid(FMargin(1.5f));
		Squares->SetMinDesiredSlotWidth(50.0f);
		Squares->SetMinDesiredSlotHeight(44.0f);
		for (int32 i = 0; i < ARANDHomePlot::Cells; ++i)
		{
			UTextBlock* Text = nullptr;
			Place(Squares, SquareButtons.Add_GetRef(Button(TEXT(" "), i, 10.0f, [this](int32 Index) { PickSquare(Index); }, &Text)), i / ARANDHomePlot::Side, i % ARANDHomePlot::Side);
			SquareTexts.Add(Text);
		}
		Add(Squares, 10.0f);
		UUniformGridPanel* Coats = Grid(FMargin(2.0f));
		for (int32 i = 0; i < ARANDHomePlot::NumCoats(); ++i) Place(Coats, CoatButtons.Add_GetRef(Button(ARANDHomePlot::CoatName(i), i, 11.0f, [this](int32 Index)
		{
			FString Words;
			const bool bDone = Plot.IsValid() && Plot->Paint(Index, Words);
			if (!Words.IsEmpty()) Tell(Words, bDone);
			Refresh();
		})), 0, i);
		Add(Coats, 10.0f);
		SaidText = RANDUI::Text(WidgetTree, TEXT(""), 14.0f, RANDUI::Paper, true);
		SaidText->SetAutoWrapText(true);
		Add(SaidText, 8.0f);
		Add(RANDUI::Text(WidgetTree, TEXT("Click a square to build. Taking down pays half back. Esc: done"), 11.0f, RANDUI::Dim), 0.0f);
		Stretch(Column, FMargin(28.0f, 24.0f, 544.0f, 16.0f));
	}
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Collapsed);
	return Super::RebuildWidget();
}

void URANDBuildWidget::Show(ARANDHomePlot* InPlot)
{
	URANDBuildWidget* It = Get(InPlot);
	APlayerController* PC = It ? It->GetOwningPlayer() : nullptr;
	if (!PC || It->bOpen || !It->LineText) return;
	It->bOpen = true;
	It->bClosing = false;
	It->Plot = InPlot;
	It->Floor = 0;
	It->Tell(FString(), true);
	// Over the street, looking in: the panel covers the left of the picture, so the plot sits right of the middle.
	const FVector Eye = InPlot->GetActorLocation() + FVector(-900.0, 4100.0, 3300.0);
	const FVector Look = InPlot->GetActorLocation() + FVector(-900.0, 250.0, 0.0);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	It->Camera = It->GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, (Look - Eye).Rotation(), Params);
	if (It->Camera)
	{
		It->Camera->GetCameraComponent()->SetFieldOfView(72.0f);
		It->Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		PC->SetViewTarget(It->Camera);
	}
	InPlot->ShowFloor(0);
	It->SetVisibility(ESlateVisibility::Visible);
	It->Refresh();
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(It->TakeWidget());
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	PC->FlushPressedKeys();
	UGameplayStatics::SetGamePaused(It, true);
	PC->UpdateCameraManager(0.0f); // which stands still along with the world
}

void URANDBuildWidget::Close()
{
	if (!bOpen) return;
	bOpen = false;
	SetVisibility(ESlateVisibility::Collapsed);
	UGameplayStatics::SetGamePaused(this, false);
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (ARANDHomePlot* It = Plot.Get())
	{
		It->ShowFloor(-1);
		// Whatever went up where he was standing, he is not inside it.
		if (Him && !Him->GetVehicle())
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BuiltIn), false, Him);
			const FCollisionShape Man = FCollisionShape::MakeCapsule(Him->GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.9f, Him->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.8f);
			if (GetWorld()->OverlapBlockingTestByChannel(Him->GetActorLocation(), FQuat::Identity, ECC_Pawn, Man, Params)) Him->TeleportTo(It->GetEntrance(), Him->GetActorRotation());
		}
	}
	if (APlayerController* PC = GetOwningPlayer())
	{
		if (PC->GetPawn()) PC->SetViewTarget(PC->GetPawn());
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
	if (Camera) Camera->Destroy();
	Camera = nullptr;
}

void URANDBuildWidget::Tell(const FString& Words, bool bGood)
{
	Said = Words;
	SaidText->SetText(FText::FromString(Words));
	SaidText->SetColorAndOpacity(FSlateColor(bGood ? RANDUI::Good : RANDUI::Bad));
}

void URANDBuildWidget::PickPiece(int32 Index)
{
	Piece = Index;
	Refresh();
}

void URANDBuildWidget::PickFloor(int32 InFloor)
{
	Floor = FMath::Clamp(InFloor, 0, ARANDHomePlot::Floors - 1);
	if (Plot.IsValid()) Plot->ShowFloor(Floor);
	Refresh();
}

void URANDBuildWidget::PickSquare(int32 Square)
{
	if (!bOpen || !Plot.IsValid()) return;
	const TConstArrayView<FRANDPiece> Pieces = ARANDHomePlot::Pieces();
	FString Words;
	const bool bDone = Plot->Put(Pieces.IsValidIndex(Piece) ? Pieces[Piece].Code : TEXT('.'), Floor, Square, Words);
	if (bDone) URANDAudio::Play(this, ERANDSound::Cash);
	if (!Words.IsEmpty()) Tell(Words, bDone);
	Refresh();
}

void URANDBuildWidget::Refresh()
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const TConstArrayView<FRANDPiece> Pieces = ARANDHomePlot::Pieces();
	MoneyText->SetText(FText::FromString(FString::Printf(TEXT("You have %s"), *ARANDHUD::Rand(Him ? Him->GetEconomyComponent()->GetBalance() : 0.0f))));
	const FMargin Room(8.0f, 6.0f);
	for (int32 i = 0; i < FloorButtons.Num(); ++i) FloorButtons[i]->SetStyle(SquareStyle(Plain, i == Floor, Room));
	for (int32 i = 0; i < PieceButtons.Num(); ++i) PieceButtons[i]->SetStyle(SquareStyle(Pieces.IsValidIndex(i) ? Pieces[i].Color * 0.55f : FLinearColor(0.16f, 0.02f, 0.015f), i == Piece, Room));
	for (int32 i = 0; i < CoatButtons.Num(); ++i) CoatButtons[i]->SetStyle(SquareStyle(Plain, Plot.IsValid() && i == Plot->GetCoat(), Room));
	LineText->SetText(FText::FromString(Pieces.IsValidIndex(Piece)
		? FString::Printf(TEXT("%s: %s  %s"), Pieces[Piece].Name, *ARANDHUD::Rand(ARANDHomePlot::PriceOf(Pieces[Piece], Floor)), Pieces[Piece].Line) : FString(TEXT("Takes down whatever is there and pays half of it back."))));
	for (int32 i = 0; Plot.IsValid() && i < SquareButtons.Num(); ++i)
	{
		const FRANDPiece* Here = ARANDHomePlot::Find(Plot->At(Floor, i));
		// Upstairs, what is underneath shows through.
		const FRANDPiece* Under = Floor ? ARANDHomePlot::Find(Plot->At(0, i)) : nullptr;
		SquareButtons[i]->SetStyle(SquareStyle(Here ? Here->Color : Under ? Under->Color * 0.22f : Lawn, false, FMargin(1.0f)));
		SquareTexts[i]->SetText(FText::FromString(Here ? FString(Here->Name).Left(4) : FString(TEXT(" "))));
	}
	if (bOpen) SetKeyboardFocus();
}

FReply URANDBuildWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key != EKeys::Escape && Key != EKeys::P && Key != EKeys::Tab) return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
	if (!InKeyEvent.IsRepeat()) bClosing = true;
	return FReply::Handled();
}

FReply URANDBuildWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key != EKeys::Escape && Key != EKeys::P && Key != EKeys::Tab) return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
	if (bClosing) Close();
	return FReply::Handled();
}
