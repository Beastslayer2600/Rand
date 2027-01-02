// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCinema.h"
#include "HealthComponent.h"
#include "RANDCharacter.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr float BarHigh = 92.0f, CardIn = 0.55f, CardOut = 0.8f;
}

// --- What is on the glass ---------------------------------------------------

TSharedRef<SWidget> URANDCinemaWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		WidgetTree->RootWidget = Root;
		const auto Bar = [&](float Edge)
		{
			UBorder* Out = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			Out->SetBrushColor(FLinearColor::Black);
			UCanvasPanelSlot* Where = Root->AddChildToCanvas(Out);
			Where->SetAnchors(FAnchors(0.0f, Edge, 1.0f, Edge));
			Where->SetAlignment(FVector2D(0.0f, Edge));
			Where->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, BarHigh));
			return Out;
		};
		Top = Bar(0.0f);
		Bottom = Bar(1.0f);

		UVerticalBox* Words = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Speaker = RANDUI::Text(WidgetTree, TEXT(""), 13.0f, RANDUI::Gold, true, 80);
		Said = RANDUI::Text(WidgetTree, TEXT(""), 19.0f, RANDUI::Paper);
		Speaker->SetJustification(ETextJustify::Center);
		Said->SetJustification(ETextJustify::Center);
		Said->SetWrapTextAt(900.0f);
		Words->AddChildToVerticalBox(Speaker);
		Words->AddChildToVerticalBox(Said);
		UCanvasPanelSlot* WordsSlot = Root->AddChildToCanvas(Words);
		WordsSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		WordsSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		WordsSlot->SetPosition(FVector2D(0.0f, -BarHigh - 14.0f));
		WordsSlot->SetAutoSize(true);

		Black = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		Black->SetColorAndOpacity(FLinearColor::Black);
		UCanvasPanelSlot* BlackSlot = Root->AddChildToCanvas(Black);
		BlackSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BlackSlot->SetOffsets(FMargin(0.0f));

		UVerticalBox* Middle = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		Heading = RANDUI::Text(WidgetTree, TEXT(""), 34.0f, RANDUI::Paper, true, 120);
		Under = RANDUI::Text(WidgetTree, TEXT(""), 16.0f, RANDUI::Dim);
		Heading->SetJustification(ETextJustify::Center);
		Under->SetJustification(ETextJustify::Center);
		Middle->AddChildToVerticalBox(Heading);
		Middle->AddChildToVerticalBox(Under);
		UCanvasPanelSlot* MiddleSlot = Root->AddChildToCanvas(Middle);
		MiddleSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		MiddleSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		MiddleSlot->SetAutoSize(true);
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	return Super::RebuildWidget();
}

void URANDCinemaWidget::Set(float Bars, const FString& Who, const FString& Words, float Shade, const FString& Title, const FString& Detail, float Lit)
{
	if (!Top) return;
	const float Off = (1.0f - FMath::SmoothStep(0.0f, 1.0f, Bars)) * BarHigh;
	Top->SetRenderTranslation(FVector2D(0.0f, -Off));
	Bottom->SetRenderTranslation(FVector2D(0.0f, Off));
	Speaker->SetText(FText::FromString(Who.ToUpper()));
	Said->SetText(FText::FromString(Words));
	Black->SetRenderOpacity(Shade);
	Heading->SetText(FText::FromString(Title));
	Under->SetText(FText::FromString(Detail));
	Heading->SetRenderOpacity(Lit);
	Under->SetRenderOpacity(Lit);
}

// --- The camera ---------------------------------------------------------------

URANDCinema::URANDCinema()
{
	PrimaryComponentTick.bCanEverTick = true;
}

URANDCinema* URANDCinema::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetCinema() : nullptr;
}

void URANDCinema::Hold(bool bOn)
{
	if (bOn == bHolding) return;
	bHolding = bOn;
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC)
	{
		PC->SetIgnoreMoveInput(bOn);
		PC->SetIgnoreLookInput(bOn);
	}
	if (Him)
	{
		if (bOn) bWasInvulnerable = Him->GetHealthComponent()->bInvulnerable;
		Him->GetHealthComponent()->bInvulnerable = bOn || bWasInvulnerable;
		if (ARANDVehicle* Car = Him->GetVehicle()) Car->SetHeld(bOn);
	}
	if (ARANDHUD* HUD = ARANDHUD::Get(this)) HUD->SetCinema(bOn);
	if (bOn && !Widget && PC)
	{
		Widget = CreateWidget<URANDCinemaWidget>(PC, URANDCinemaWidget::StaticClass());
		if (Widget) Widget->AddToViewport(45);
	}
	if (!bOn && Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
}

void URANDCinema::Play(TArray<FRANDShot> InShots, TFunction<void()> InAfter)
{
	if (Shot != INDEX_NONE) EndShots();
	if (InShots.IsEmpty())
	{
		if (InAfter) InAfter();
		return;
	}
	Shots = MoveTemp(InShots);
	After = MoveTemp(InAfter);
	Shot = 0;
	ShotAge = 0.0f;
	Hold(true);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (!Camera) Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, Params);
	if (Camera) Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	Aim();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && Camera) PC->SetViewTarget(Camera);
}

void URANDCinema::Aim()
{
	if (!Camera || !Shots.IsValidIndex(Shot)) return;
	const FRANDShot& Now = Shots[Shot];
	const float T = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp(ShotAge / Now.Seconds, 0.0f, 1.0f), 1.6f);
	const FVector At = FMath::Lerp(Now.From, Now.To, T), Look = FMath::Lerp(Now.LookFrom, Now.LookTo, T);
	Camera->SetActorLocationAndRotation(At, (Look - At).Rotation());
	Camera->GetCameraComponent()->SetFieldOfView(Now.Fov);
}

void URANDCinema::Card(const FString& InTitle, const FString& InDetail, TFunction<void()> InMeanwhile, TFunction<void()> InAfter, float Seconds)
{
	if (CardFor > 0.0f) EndCard();
	Title = InTitle;
	Detail = InDetail;
	Meanwhile = MoveTemp(InMeanwhile);
	AfterCard = MoveTemp(InAfter);
	CardFor = Seconds;
	CardAge = 0.0f;
	Hold(true);
	Show();
}

void URANDCinema::EndShots()
{
	Shot = INDEX_NONE;
	Shots.Reset();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		const ARANDCharacter* Him = ARANDCharacter::Get(this);
		AActor* Body = Him && Him->GetVehicle() ? static_cast<AActor*>(Him->GetVehicle()) : PC->GetPawn();
		if (Body) PC->SetViewTargetWithBlend(Body, 0.35f);
	}
	if (Camera) Camera->SetLifeSpan(1.0f);
	Camera = nullptr;
	if (CardFor <= 0.0f) Hold(false);
	const TFunction<void()> Then = MoveTemp(After);
	After = nullptr;
	if (Then) Then();
}

void URANDCinema::EndCard()
{
	const TFunction<void()> Behind = MoveTemp(Meanwhile), Then = MoveTemp(AfterCard);
	Meanwhile = AfterCard = nullptr;
	CardFor = 0.0f;
	if (Behind) Behind();
	if (Shot == INDEX_NONE) Hold(false);
	if (Then) Then();
}

void URANDCinema::Skip()
{
	if (CardFor > 0.0f)
	{
		if (CardAge > 1.0f) CardAge = FMath::Max(CardAge, CardFor - CardOut);
		return;
	}
	if (Shot == INDEX_NONE) return;
	// The next picture, not the end of the film: he may only be a quick reader.
	if (Shots.IsValidIndex(Shot + 1)) { ++Shot; ShotAge = 0.0f; Aim(); }
	else EndShots();
}

void URANDCinema::Stop()
{
	After = Meanwhile = AfterCard = nullptr;
	CardFor = 0.0f;
	if (Shot != INDEX_NONE) EndShots();
	Hold(false);
}

void URANDCinema::Show()
{
	if (!Widget) return;
	const float Shade = CardFor <= 0.0f ? 0.0f : FMath::Clamp(FMath::Min(CardAge / CardIn, (CardFor - CardAge) / CardOut), 0.0f, 1.0f);
	const float Lit = CardFor <= 0.0f ? 0.0f : FMath::Clamp(FMath::Min((CardAge - CardIn * 0.6f) / 0.5f, (CardFor - CardAge - CardOut * 0.5f) / 0.4f), 0.0f, 1.0f);
	const bool bShot = Shots.IsValidIndex(Shot);
	Widget->Set(Bars, bShot && Shade < 0.5f ? Shots[Shot].Who : FString(), bShot && Shade < 0.5f ? Shots[Shot].Words : FString(), Shade, Title, Detail, Lit);
}

void URANDCinema::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsPlaying()) return;
	if (CardFor > 0.0f)
	{
		CardAge += DeltaTime;
		if (Meanwhile && CardAge >= CardIn + 0.05f)
		{
			const TFunction<void()> Behind = MoveTemp(Meanwhile);
			Meanwhile = nullptr;
			Behind();
		}
		if (CardAge >= CardFor) EndCard();
	}
	else if (Shots.IsValidIndex(Shot))
	{
		Bars = FMath::Min(1.0f, Bars + DeltaTime * 2.4f);
		ShotAge += DeltaTime;
		if (ShotAge >= Shots[Shot].Seconds)
		{
			if (Shots.IsValidIndex(Shot + 1)) { ++Shot; ShotAge = 0.0f; }
			else { EndShots(); if (!IsPlaying()) { Bars = 0.0f; return; } }
		}
		Aim();
	}
	Show();
}
