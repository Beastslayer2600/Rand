// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDHUDWidget.h"
#include "TextureResource.h"
#include "RANDCharacter.h"
#include "HealthComponent.h"
#include "InteractionComponent.h"
#include "TimeComponent.h"
#include "EconomyComponent.h"
#include "RANDCareerComponent.h"
#include "RANDCombatComponent.h"
#include "RANDAudio.h"
#include "RANDMissionManager.h"
#include "IInteractable.h"
#include "RANDMissionSteps.h"
#include "RANDMinimapWidget.h"
#include "RANDNavigator.h"
#include "RANDVehicle.h"
#include "RANDRadioComponent.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/SizeBox.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Engine/Texture2D.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "RANDHUD.h"
#include "RANDPhoneWidget.h"
#include "RANDUIStyle.h"

namespace
{
	const FLinearColor LabelColor(0.92f, 0.92f, 0.92f);

	/** Clear in the middle, red towards the corners. */
	UTexture2D* MakeVignette()
	{
		constexpr int32 Side = 64;
		UTexture2D* Texture = UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8);
		if (!Texture) return nullptr;
		FColor* Pixels = static_cast<FColor*>(Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
		for (int32 i = 0; i < Side * Side; ++i)
		{
			const FVector2D P(((i % Side) + 0.5) / Side * 2.0 - 1.0, ((i / Side) + 0.5) / Side * 2.0 - 1.0);
			Pixels[i] = FColor(190, 12, 6, static_cast<uint8>(FMath::SmoothStep(0.55, 1.35, P.Size()) * 255.0));
		}
		Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
		Texture->UpdateResource();
		return Texture;
	}

	/** An arc at the top of a circle, thick in the middle and gone at its ends. */
	UTexture2D* MakeArc()
	{
		constexpr int32 Side = 256;
		UTexture2D* Texture = UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8);
		if (!Texture) return nullptr;
		FColor* Pixels = static_cast<FColor*>(Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
		for (int32 i = 0; i < Side * Side; ++i)
		{
			const FVector2D P(((i % Side) + 0.5) / Side * 2.0 - 1.0, ((i / Side) + 0.5) / Side * 2.0 - 1.0);
			const double Off = FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(P.X, -P.Y))) / 30.0;
			const double Thick = 0.085 * (1.0 - Off * Off);
			const double In = Off < 1.0 ? FMath::Clamp((Thick - FMath::Abs(P.Size() - 0.86)) * 40.0, 0.0, 1.0) * (1.0 - Off * Off * 0.6) : 0.0;
			Pixels[i] = FColor(235, 38, 22, static_cast<uint8>(In * 255.0));
		}
		Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
		Texture->UpdateResource();
		return Texture;
	}
}

URANDHUDWidget::URANDHUDWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

FText URANDHUDWidget::HeatLevelToText(EHeatLevel Level)
{
	switch (Level)
	{
	case EHeatLevel::Noticed: return NSLOCTEXT("RANDHUD", "Heat_Noticed", "Noticed");
	case EHeatLevel::Wanted:  return NSLOCTEXT("RANDHUD", "Heat_Wanted",  "Wanted");
	case EHeatLevel::Manhunt: return NSLOCTEXT("RANDHUD", "Heat_Manhunt", "Manhunt");
	case EHeatLevel::Burned:  return NSLOCTEXT("RANDHUD", "Heat_Burned",  "Burned");
	default:                  return NSLOCTEXT("RANDHUD", "Heat_None",    "None");
	}
}

UHorizontalBox* URANDHUDWidget::BuildHeatRow(int32 AgencyIdx, const TCHAR* DisplayName, const FLinearColor& Color)
{
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), *FString::Printf(TEXT("HeatRow_%s"), DisplayName));
	UTextBlock* NameLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("HeatName_%s"), DisplayName));
	NameLabel->SetText(FText::FromString(DisplayName));
	NameLabel->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 11));
	NameLabel->SetColorAndOpacity(FSlateColor(LabelColor));
	NameLabel->SetMinDesiredWidth(64.0f);
	if (UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameLabel))
	{
		NameSlot->SetVerticalAlignment(VAlign_Center);
		NameSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
	}
	UProgressBar* Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), *FString::Printf(TEXT("HeatBar_%s"), DisplayName));
	FProgressBarStyle BarStyle = Bar->GetWidgetStyle();
	BarStyle.SetBackgroundImage(FSlateRoundedBoxBrush(FLinearColor(0.1f, 0.1f, 0.1f, 0.9f), 3.0f));
	BarStyle.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White, 3.0f));
	Bar->SetWidgetStyle(BarStyle);
	Bar->SetFillColorAndOpacity(Color);
	Bar->SetPercent(0.0f);
	HeatBars[AgencyIdx] = Bar;
	if (UHorizontalBoxSlot* BarSlot = Row->AddChildToHorizontalBox(Bar))
	{
		BarSlot->SetVerticalAlignment(VAlign_Center);
		BarSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	UTextBlock* LevelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), *FString::Printf(TEXT("HeatLevel_%s"), DisplayName));
	LevelText->SetText(HeatLevelToText(EHeatLevel::None));
	LevelText->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 11));
	LevelText->SetColorAndOpacity(FSlateColor(LabelColor));
	LevelText->SetMinDesiredWidth(72.0f);
	HeatLevelTexts[AgencyIdx] = LevelText;
	if (UHorizontalBoxSlot* LevelSlot = Row->AddChildToHorizontalBox(LevelText))
	{
		LevelSlot->SetVerticalAlignment(VAlign_Center);
		LevelSlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
	}
	return Row;
}

TSharedRef<SWidget> URANDHUDWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
		WidgetTree->RootWidget = Root;

		FlashImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("FlashImage"));
		FlashImage->SetBrushFromTexture(MakeVignette());
		FlashImage->SetRenderOpacity(0.0f);
		FlashImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		UCanvasPanelSlot* FlashSlot = Root->AddChildToCanvas(FlashImage);
		FlashSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		FlashSlot->SetOffsets(FMargin(0.0f));

		BannerBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BannerBox"));
		BannerTitle = RANDUI::Text(WidgetTree, TEXT(""), 38.0f, RANDUI::Gold, true, 90);
		BannerDetail = RANDUI::Text(WidgetTree, TEXT(""), 16.0f, RANDUI::Paper, true);
		BannerTitle->SetJustification(ETextJustify::Center);
		BannerDetail->SetJustification(ETextJustify::Center);
		BannerBox->AddChildToVerticalBox(BannerTitle);
		BannerBox->AddChildToVerticalBox(BannerDetail);
		BannerBox->SetVisibility(ESlateVisibility::Collapsed);
		UCanvasPanelSlot* BannerSlot = Root->AddChildToCanvas(BannerBox);
		BannerSlot->SetAnchors(FAnchors(0.5f, 0.24f));
		BannerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		BannerSlot->SetAutoSize(true);

		// Backing plates, so the numbers read against a sunlit wall.
		UBorder* StatsPlate = RANDUI::Panel(WidgetTree, FMargin(0.0f), FLinearColor(0.01f, 0.01f, 0.01f, 0.55f), 8.0f);
		UCanvasPanelSlot* PlateSlot = Root->AddChildToCanvas(StatsPlate);
		PlateSlot->SetPosition(FVector2D(24.0f, 28.0f));
		PlateSlot->SetSize(FVector2D(340.0f, 154.0f));

		const FLinearColor AgencyColors[AgencyCount] = { FLinearColor(0.10f, 0.35f, 0.90f), FLinearColor(0.85f, 0.65f, 0.10f), FLinearColor(0.80f, 0.15f, 0.15f) };
		const TCHAR* AgencyNames[AgencyCount] = { TEXT("SAPS"), TEXT("Hawks"), TEXT("Rivals") };
		HeatBars.SetNum(AgencyCount);
		HeatLevelTexts.SetNum(AgencyCount);

		UVerticalBox* HeatBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("HeatBox"));
		for (int32 i = 0; i < AgencyCount; ++i)
		{
			if (UVerticalBoxSlot* RowSlot = HeatBox->AddChildToVerticalBox(BuildHeatRow(i, AgencyNames[i], AgencyColors[i])))
			{
				RowSlot->SetPadding(FMargin(0.0f, 3.0f));
			}
		}
		UCanvasPanelSlot* HeatCanvasSlot = Root->AddChildToCanvas(HeatBox);
		HeatCanvasSlot->SetPosition(FVector2D(40.0f, 40.0f));
		HeatCanvasSlot->SetSize(FVector2D(280.0f, 96.0f));

		StatusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StatusText"));
		StatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.85f, 0.35f)));
		StatusText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 15));
		StatusText->SetShadowOffset(FVector2D(1.0f, 1.0f));
		UCanvasPanelSlot* StatusSlot = Root->AddChildToCanvas(StatusText);
		StatusSlot->SetPosition(FVector2D(40.0f, 150.0f));
		StatusSlot->SetAutoSize(true);

		UOverlay* HealthOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("HealthOverlay"));
		HealthBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("HealthBar"));
		FProgressBarStyle HealthStyle = HealthBar->GetWidgetStyle();
		HealthStyle.SetBackgroundImage(FSlateRoundedBoxBrush(FLinearColor(0.01f, 0.01f, 0.01f, 0.6f), 5.0f));
		HealthStyle.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White, 5.0f));
		HealthBar->SetWidgetStyle(HealthStyle);
		HealthBar->SetFillColorAndOpacity(FLinearColor(0.15f, 0.75f, 0.20f));
		HealthBar->SetPercent(1.0f);
		if (UOverlaySlot* BarSlot = HealthOverlay->AddChildToOverlay(HealthBar))
		{
			BarSlot->SetHorizontalAlignment(HAlign_Fill);
			BarSlot->SetVerticalAlignment(VAlign_Fill);
		}
		HealthText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HealthText"));
		HealthText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 11));
		HealthText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		HealthText->SetJustification(ETextJustify::Center);
		if (UOverlaySlot* TextSlot = HealthOverlay->AddChildToOverlay(HealthText))
		{
			TextSlot->SetHorizontalAlignment(HAlign_Center);
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}
		UCanvasPanelSlot* HealthCanvasSlot = Root->AddChildToCanvas(HealthOverlay);
		HealthCanvasSlot->SetAnchors(FAnchors(0.0f, 1.0f));
		HealthCanvasSlot->SetAlignment(FVector2D(0.0f, 1.0f));
		HealthCanvasSlot->SetPosition(FVector2D(40.0f, -40.0f));
		HealthCanvasSlot->SetSize(FVector2D(300.0f, 26.0f));
		ArmourBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("ArmourBar"));
		ArmourBar->SetWidgetStyle(HealthStyle);
		ArmourBar->SetFillColorAndOpacity(FLinearColor(0.28f, 0.42f, 0.62f));
		ArmourBar->SetVisibility(ESlateVisibility::Collapsed);
		UCanvasPanelSlot* ArmourSlot = Root->AddChildToCanvas(ArmourBar);
		ArmourSlot->SetAnchors(FAnchors(0.0f, 1.0f));
		ArmourSlot->SetAlignment(FVector2D(0.0f, 1.0f));
		ArmourSlot->SetPosition(FVector2D(40.0f, -70.0f));
		ArmourSlot->SetSize(FVector2D(300.0f, 9.0f));

		InteractionText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InteractionText"));
		InteractionText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		InteractionText->SetJustification(ETextJustify::Center);
		InteractionText->SetVisibility(ESlateVisibility::Collapsed);
		InteractionText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 17));
		InteractionText->SetShadowOffset(FVector2D(1.0f, 1.0f));
		UCanvasPanelSlot* PromptCanvasSlot = Root->AddChildToCanvas(InteractionText);
		PromptCanvasSlot->SetAnchors(FAnchors(0.5f, 1.0f));
		PromptCanvasSlot->SetAlignment(FVector2D(0.5f, 1.0f));
		PromptCanvasSlot->SetPosition(FVector2D(0.0f, -120.0f));
		PromptCanvasSlot->SetAutoSize(true);

		Minimap = WidgetTree->ConstructWidget<URANDMinimapWidget>(URANDMinimapWidget::StaticClass(), TEXT("Minimap"));
		UCanvasPanelSlot* MinimapSlot = Root->AddChildToCanvas(Minimap);
		MinimapSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		MinimapSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		MinimapSlot->SetPosition(FVector2D(-40.0f, 40.0f));
		MinimapSlot->SetSize(FVector2D(200.0f, 200.0f));

		TimeText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TimeText"));
		TimeText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		TimeText->SetJustification(ETextJustify::Right);
		UCanvasPanelSlot* TimeCanvasSlot = Root->AddChildToCanvas(TimeText);
		TimeCanvasSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		TimeCanvasSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		TimeCanvasSlot->SetPosition(FVector2D(-40.0f, 252.0f));
		TimeCanvasSlot->SetAutoSize(true);

		TurnPlate = RANDUI::Panel(WidgetTree, FMargin(12.0f, 9.0f), FLinearColor(0.01f, 0.01f, 0.01f, 0.68f), 8.0f);
		UHorizontalBox* TurnRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		TurnPlate->SetContent(TurnRow);
		TurnArrow = WidgetTree->ConstructWidget<URANDTurnArrow>(URANDTurnArrow::StaticClass());
		USizeBox* ArrowRoom = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		ArrowRoom->SetWidthOverride(34.0f);
		ArrowRoom->SetHeightOverride(34.0f);
		ArrowRoom->AddChild(TurnArrow);
		UHorizontalBoxSlot* ArrowSlot = TurnRow->AddChildToHorizontalBox(ArrowRoom);
		ArrowSlot->SetVerticalAlignment(VAlign_Center);
		ArrowSlot->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		UVerticalBox* TurnWords = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		TurnMetres = RANDUI::Text(WidgetTree, TEXT(""), 16.0f, RANDUI::Paper, true);
		TurnText = RANDUI::Text(WidgetTree, TEXT(""), 12.0f, RANDUI::Paper);
		TurnText->SetWrapTextAt(230.0f);
		TurnWords->AddChildToVerticalBox(TurnMetres);
		TurnWords->AddChildToVerticalBox(TurnText);
		TurnRow->AddChildToHorizontalBox(TurnWords)->SetVerticalAlignment(VAlign_Center);
		TurnPlate->SetVisibility(ESlateVisibility::Collapsed);
		UCanvasPanelSlot* TurnSlot = Root->AddChildToCanvas(TurnPlate);
		TurnSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		TurnSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		TurnSlot->SetPosition(FVector2D(-40.0f, 290.0f));
		TurnSlot->SetAutoSize(true);

		MissionBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("MissionBox"));
		MissionBox->SetVisibility(ESlateVisibility::Collapsed);
		UBorder* MissionPlate = RANDUI::Panel(WidgetTree, FMargin(16.0f, 10.0f), FLinearColor(0.01f, 0.01f, 0.01f, 0.55f), 8.0f);
		MissionPlate->SetContent(MissionBox);
		UCanvasPanelSlot* MissionCanvasSlot = Root->AddChildToCanvas(MissionPlate);
		MissionCanvasSlot->SetAnchors(FAnchors(1.0f, 1.0f));
		MissionCanvasSlot->SetAlignment(FVector2D(1.0f, 1.0f));
		MissionCanvasSlot->SetPosition(FVector2D(-40.0f, -40.0f));
		MissionCanvasSlot->SetAutoSize(true);

		PhoneNotificationText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PhoneNotificationText"));
		PhoneNotificationText->SetText(NSLOCTEXT("RANDHUD", "NewMessage", "New message  [Tab]"));
		PhoneNotificationText->SetColorAndOpacity(FSlateColor(FLinearColor(0.30f, 0.85f, 0.45f)));
		PhoneNotificationText->SetJustification(ETextJustify::Center);
		PhoneNotificationText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 14));
		PhonePlate = RANDUI::Panel(WidgetTree, FMargin(18.0f, 9.0f), FLinearColor(0.01f, 0.01f, 0.01f, 0.82f), 8.0f);
		UVerticalBox* PhoneColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		PhoneWords = RANDUI::Text(WidgetTree, TEXT(""), 16.0f, RANDUI::Paper);
		PhoneWords->SetJustification(ETextJustify::Center);
		PhoneWords->SetWrapTextAt(600.0f);
		PhoneColumn->AddChildToVerticalBox(PhoneNotificationText);
		PhoneColumn->AddChildToVerticalBox(PhoneWords);
		PhonePlate->SetContent(PhoneColumn);
		PhonePlate->SetVisibility(ESlateVisibility::Collapsed);
		UCanvasPanelSlot* NotifSlot = Root->AddChildToCanvas(PhonePlate);
		NotifSlot->SetAnchors(FAnchors(0.5f, 0.0f));
		NotifSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		NotifSlot->SetPosition(FVector2D(0.0f, 20.0f));
		NotifSlot->SetAutoSize(true);

		auto MakeMarker = [this, Root](const FLinearColor& Color, TObjectPtr<UImage>& Icon, TObjectPtr<UTextBlock>& Text)
		{
			Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Icon->SetBrush(FSlateRoundedBoxBrush(Color, 2.0f));
			Icon->SetRenderTransformAngle(45.0f);
			Icon->SetVisibility(ESlateVisibility::Collapsed);
			UCanvasPanelSlot* IconSlot = Root->AddChildToCanvas(Icon);
			IconSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			IconSlot->SetSize(FVector2D(13.0f, 13.0f));
			Text = RANDUI::Text(WidgetTree, TEXT(""), 12.0f, Color, true);
			Text->SetVisibility(ESlateVisibility::Collapsed);
			UCanvasPanelSlot* TextSlot = Root->AddChildToCanvas(Text);
			TextSlot->SetAlignment(FVector2D(0.5f, 0.0f));
			TextSlot->SetAutoSize(true);
		};
		MakeMarker(RANDUI::Gold, MarkerIcon, MarkerText);
		MakeMarker(RANDUI::Good, SideIcon, SideText);
		MakeMarker(URANDNavigatorComponent::WaypointColor, WayIcon, WayText);

		Crosshair = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Crosshair"));
		Crosshair->SetBrush(FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.85f), 3.0f));
		UCanvasPanelSlot* CrosshairSlot = Root->AddChildToCanvas(Crosshair);
		CrosshairSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		CrosshairSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CrosshairSlot->SetSize(FVector2D(5.0f, 5.0f));
		Crosshair->SetVisibility(ESlateVisibility::Collapsed);

		UTexture2D* Arc = MakeArc();
		for (int32 i = 0; i < UE_ARRAY_COUNT(Hurts); ++i)
		{
			UImage* Image = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Image->SetBrushFromTexture(Arc);
			Image->SetVisibility(ESlateVisibility::Collapsed);
			UCanvasPanelSlot* ArcSlot = Root->AddChildToCanvas(Image);
			ArcSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			ArcSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			ArcSlot->SetSize(FVector2D(430.0f, 430.0f));
			HurtArcs.Add(Image);
		}

		// Four ticks round the dot that open up as the shot gets wilder.
		for (int32 i = 0; i < 4; ++i)
		{
			UImage* Tick = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			Tick->SetBrush(FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.8f), 1.0f));
			UCanvasPanelSlot* TickSlot = Root->AddChildToCanvas(Tick);
			TickSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			TickSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			TickSlot->SetSize(i < 2 ? FVector2D(9.0f, 2.0f) : FVector2D(2.0f, 9.0f));
			Tick->SetVisibility(ESlateVisibility::Collapsed);
			CrossTicks.Add(Tick);
		}

		GearText = RANDUI::Text(WidgetTree, TEXT(""), 20.0f, RANDUI::Paper, true);
		UCanvasPanelSlot* GearSlot = Root->AddChildToCanvas(GearText);
		GearSlot->SetAnchors(FAnchors(0.0f, 1.0f));
		GearSlot->SetAlignment(FVector2D(0.0f, 1.0f));
		GearSlot->SetPosition(FVector2D(40.0f, -74.0f));
		GearSlot->SetAutoSize(true);

		ToastBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ToastBox"));
		UCanvasPanelSlot* ToastSlot = Root->AddChildToCanvas(ToastBox);
		ToastSlot->SetPosition(FVector2D(40.0f, 190.0f));
		ToastSlot->SetAutoSize(true);
	}
	return Super::RebuildWidget();
}

void URANDHUDWidget::BindToCharacter(ARANDCharacter* Character)
{
	if (!Character) return;
	BoundHealth = Character->GetHealthComponent();
	BoundInteraction = Character->GetInteractionComponent();
	BoundWanted = Character->GetWantedComponent();
	if (UHealthComponent* Health = BoundHealth.Get()) Health->OnHealthChanged.AddDynamic(this, &URANDHUDWidget::HandleHealthChanged);
	if (UInteractionComponent* Interaction = BoundInteraction.Get()) Interaction->OnTargetChanged.AddDynamic(this, &URANDHUDWidget::HandleTargetChanged);
	if (UWantedComponent* Wanted = BoundWanted.Get()) Wanted->OnHeatChanged.AddDynamic(this, &URANDHUDWidget::HandleHeatChanged);
	if (URANDEconomyComponent* Econ = Character->GetEconomyComponent()) Econ->OnBalanceChanged.AddDynamic(this, &URANDHUDWidget::HandleBalanceChanged);
	BoundTime = URANDTimeComponent::Get(this);
	if (URANDTimeComponent* Clock = BoundTime.Get()) Clock->OnMinutePassed.AddDynamic(this, &URANDHUDWidget::HandleMinutePassed);
	BoundMissions = URANDMissionManager::Get(this);
	if (URANDMissionManager* Missions = BoundMissions.Get())
	{
		Missions->OnMissionStarted.AddDynamic(this, &URANDHUDWidget::HandleMissionStarted);
		Missions->OnObjectiveComplete.AddDynamic(this, &URANDHUDWidget::HandleObjectiveComplete);
		Missions->OnMissionComplete.AddDynamic(this, &URANDHUDWidget::HandleMissionComplete);
		Missions->OnMissionFailed.AddDynamic(this, &URANDHUDWidget::HandleMissionFailed);
	}
	RefreshAll();
}

void URANDHUDWidget::NativeDestruct()
{
	if (UHealthComponent* Health = BoundHealth.Get()) Health->OnHealthChanged.RemoveDynamic(this, &URANDHUDWidget::HandleHealthChanged);
	if (UInteractionComponent* Interaction = BoundInteraction.Get()) Interaction->OnTargetChanged.RemoveDynamic(this, &URANDHUDWidget::HandleTargetChanged);
	if (UWantedComponent* Wanted = BoundWanted.Get()) Wanted->OnHeatChanged.RemoveDynamic(this, &URANDHUDWidget::HandleHeatChanged);
	if (URANDTimeComponent* Clock = BoundTime.Get()) Clock->OnMinutePassed.RemoveDynamic(this, &URANDHUDWidget::HandleMinutePassed);
	if (URANDMissionManager* Missions = BoundMissions.Get())
	{
		Missions->OnMissionStarted.RemoveDynamic(this, &URANDHUDWidget::HandleMissionStarted);
		Missions->OnObjectiveComplete.RemoveDynamic(this, &URANDHUDWidget::HandleObjectiveComplete);
		Missions->OnMissionComplete.RemoveDynamic(this, &URANDHUDWidget::HandleMissionComplete);
		Missions->OnMissionFailed.RemoveDynamic(this, &URANDHUDWidget::HandleMissionFailed);
	}
	Super::NativeDestruct();
}

void URANDHUDWidget::RefreshAll()
{
	if (UHealthComponent* Health = BoundHealth.Get()) HandleHealthChanged(Health->GetHealth(), 0.0f);
	if (UWantedComponent* Wanted = BoundWanted.Get())
	{
		for (int32 i = 0; i < AgencyCount; ++i)
		{
			HandleHeatChanged(static_cast<EAgency>(i), EHeatLevel::None, Wanted->GetHeatLevel(static_cast<EAgency>(i)));
		}
	}
	if (UInteractionComponent* Interaction = BoundInteraction.Get()) HandleTargetChanged(Interaction->GetCurrentTarget());
	if (URANDTimeComponent* Clock = BoundTime.Get()) HandleMinutePassed(Clock->GetCurrentDay(), Clock->GetCurrentHour(), Clock->GetCurrentMinute());
	UpdateMissionDisplay();
	UpdateStatusLine();
}

void URANDHUDWidget::HandleHealthChanged(float, float Delta)
{
	if (Delta < -0.5f) Flash(FMath::Clamp(-Delta / 40.0f, 0.25f, 1.0f));
	UHealthComponent* Health = BoundHealth.Get();
	if (!Health) return;
	if (HealthBar) HealthBar->SetPercent(Health->GetHealthPercent());
	if (ArmourBar)
	{
		ArmourBar->SetPercent(Health->GetArmour() / 100.0f);
		ArmourBar->SetVisibility(Health->GetArmour() > 0.5f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (HealthText) HealthText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), FMath::RoundToInt(Health->GetHealth()), FMath::RoundToInt(Health->GetMaxHealth()))));
}

void URANDHUDWidget::HandleHeatChanged(EAgency Agency, EHeatLevel, EHeatLevel NewLevel)
{
	const int32 Idx = static_cast<int32>(Agency);
	if (HeatBars.IsValidIndex(Idx) && HeatBars[Idx]) HeatBars[Idx]->SetPercent(static_cast<float>(NewLevel) / static_cast<float>(MaxHeatLevel));
	if (HeatLevelTexts.IsValidIndex(Idx) && HeatLevelTexts[Idx]) HeatLevelTexts[Idx]->SetText(HeatLevelToText(NewLevel));
}

void URANDHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateRadioLine();
	if (!bRadioLineActive && InteractionText && BoundInteraction.IsValid() && BoundInteraction->GetCurrentTarget())
	{
		// What it offers can change while he stands there: another gun in his hand, a drill that ended.
		const FText Prompt = BoundInteraction->GetPromptText();
		if (!Prompt.EqualTo(InteractionText->GetText())) InteractionText->SetText(Prompt);
	}
	UpdateObjectiveMarker();
	UpdateDirections();
	UpdateGear();
	UpdateHurts();
	UpdateSpeech();
	UpdateBanner(InDeltaTime);
	FlashNow = FMath::FInterpConstantTo(FlashNow, 0.0f, InDeltaTime, 1.4f);
	if (FlashImage) FlashImage->SetRenderOpacity(FlashNow);

	while (ToastExpiry.Num() > 0 && ToastExpiry[0] < GetWorld()->GetTimeSeconds())
	{
		ToastExpiry.RemoveAt(0);
		ToastBox->RemoveChildAt(0);
	}
}

void URANDHUDWidget::UpdateObjectiveMarker()
{
	const URANDMissionManager* Missions = BoundMissions.Get();
	if (!Missions || !MarkerIcon) return;
	FString Clock;
	if (const URANDMissionSteps* Steps = URANDMissionSteps::Get(this))
	{
		const int32 Left = FMath::CeilToInt(Steps->GetTimeLeft());
		if (Left > 0) Clock = FString::Printf(TEXT("   %d:%02d"), Left / 60, Left % 60);
		if (MissionNote)
		{
			const FString Note = Left > 0 ? (Steps->GetNote().IsEmpty() ? FString() : Steps->GetNote() + TEXT("     ")) + FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60) : Steps->GetNote();
			MissionNote->SetText(FText::FromString(Note));
			MissionNote->SetVisibility(Note.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	}
	MarkersPlaced.Reset();
	const AActor* Story = Missions->GetObjectiveTarget();
	const AActor* Side = Missions->GetSideTarget();
	PlaceMarker(Story, MarkerIcon, MarkerText, Clock);
	PlaceMarker(Side, SideIcon, SideText, FString());
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	// A waypoint on the job itself would only hide the clock.
	const FVector* Point = Navigator && Navigator->HasWaypoint() ? &Navigator->GetWaypoint() : nullptr;
	for (const AActor* Target : { Story, Side }) if (Point && Target && FVector::Dist2D(*Point, Target->GetActorLocation()) < 300.0) Point = nullptr;
	PlaceMarker(Point, WayIcon, WayText, FString());
}

void URANDHUDWidget::UpdateDirections()
{
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	if (!TurnPlate) return;
	FVector Goal;
	FString Name;
	FLinearColor Color;
	// The story is only spelled out when it is round a corner; a waypoint is something he asked for.
	const bool bShow = Navigator && Player && Navigator->GetTurn().bValid && Navigator->GetGoal(Goal, Name, Color) && !(HUD && HUD->IsInDialogue()) && !Player->GetHealthComponent()->IsDead()
		&& (Navigator->HasWaypoint() || Navigator->GetRoute().Num() > 3);
	TurnPlate->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bShow) return;
	const FRANDTurn& Turn = Navigator->GetTurn();
	TurnArrow->Angle = Turn.Angle;
	TurnArrow->Color = Color;
	const int32 Metres = FMath::RoundToInt(Turn.Metres / 5.0f) * 5;
	TurnMetres->SetText(FText::FromString(Metres > 0 ? FString::Printf(TEXT("%d m"), Metres) : FString(TEXT("Now"))));
	TurnText->SetText(FText::FromString(Turn.Text));
}

void URANDHUDWidget::PlaceMarker(const AActor* Target, UImage* Icon, UTextBlock* Text, const FString& Extra)
{
	const FVector At = Target ? Target->GetActorLocation() : FVector::ZeroVector;
	PlaceMarker(Target ? &At : nullptr, Icon, Text, Extra);
}

void URANDHUDWidget::PlaceMarker(const FVector* At, UImage* Icon, UTextBlock* Text, const FString& Extra)
{
	APlayerController* PC = GetOwningPlayer();
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	const bool bShow = At && PC && PC->GetPawn() && !(HUD && HUD->IsInDialogue());
	if (bShow)
	{
		FVector2D Screen = FVector2D::ZeroVector;
		const FVector Goal = *At + FVector(0.0f, 0.0f, 130.0f);
		const FVector2D Size = UWidgetLayoutLibrary::GetViewportSize(this) / UWidgetLayoutLibrary::GetViewportScale(this);
		FVector CamLoc; FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		const FVector Local = CamRot.UnrotateVector(Goal - CamLoc);
		if (Local.X <= 10.0f || !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Goal, Screen, false))
		{
			// Behind him: pin it to the side he should turn towards.
			Screen = FVector2D(Local.Y >= 0.0f ? Size.X : 0.0f, Size.Y * 0.5f);
		}
		Screen.X = FMath::Clamp(Screen.X, 60.0, Size.X - 60.0);
		Screen.Y = FMath::Clamp(Screen.Y, 70.0, Size.Y - 170.0);
		if (Screen.X > Size.X - 340.0) Screen.Y = FMath::Max(Screen.Y, 390.0); // under the map, the clock and the directions, not on them
		for (int32 Try = 0; Try < 3; ++Try)
		{
			const FVector2D* Under = MarkersPlaced.FindByPredicate([&Screen](const FVector2D& M) { return FMath::Abs(M.X - Screen.X) < 90.0 && FMath::Abs(M.Y - Screen.Y) < 36.0; });
			if (!Under) break;
			Screen.Y = Under->Y + (Under->Y + 38.0 > Size.Y - 170.0 ? -38.0 : 38.0);
		}
		MarkersPlaced.Add(Screen);
		const float Metres = FVector::Dist(PC->GetPawn()->GetActorLocation(), *At) / 100.0f;
		Text->SetText(FText::FromString(FString::Printf(TEXT("%.0f m%s"), Metres, *Extra)));
		Cast<UCanvasPanelSlot>(Icon->Slot)->SetPosition(Screen);
		Cast<UCanvasPanelSlot>(Text->Slot)->SetPosition(Screen + FVector2D(0.0f, 14.0f));
	}
	const ESlateVisibility Vis = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	Icon->SetVisibility(Vis);
	Text->SetVisibility(Vis);
}

void URANDHUDWidget::AddSpeech(AActor* Speaker, const FString& Words)
{
	UCanvasPanel* Root = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Root || !Speaker || Words.IsEmpty()) return;
	for (FSpeech& Old : Speeches) if (Old.Speaker == Speaker) Old.Until = 0.0;
	if (Speeches.Num() >= 6) Speeches[0].Until = 0.0;
	UTextBlock* Text = RANDUI::Text(WidgetTree, Words, 13.0f, RANDUI::Paper, true);
	Text->SetJustification(ETextJustify::Center);
	Text->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* TextSlot = Root->AddChildToCanvas(Text);
	TextSlot->SetAlignment(FVector2D(0.5f, 1.0f));
	TextSlot->SetAutoSize(true);
	Speeches.Add({ Speaker, Text, GetWorld()->GetTimeSeconds() + 3.0 });
}

void URANDHUDWidget::UpdateSpeech()
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 i = Speeches.Num() - 1; i >= 0; --i)
	{
		const AActor* Who = Speeches[i].Speaker.Get();
		UTextBlock* Text = Speeches[i].Text.Get();
		if (!Who || !Text || Now > Speeches[i].Until)
		{
			if (Text) Text->RemoveFromParent();
			Speeches.RemoveAt(i);
			continue;
		}
		FVector2D Screen;
		const bool bSeen = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(GetOwningPlayer(), Who->GetActorLocation() + FVector(0.0f, 0.0f, 120.0f), Screen, false);
		if (bSeen) Cast<UCanvasPanelSlot>(Text->Slot)->SetPosition(Screen);
		Text->SetVisibility(bSeen ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void URANDHUDWidget::HitFrom(const FVector& Where)
{
	// The same man again, or the arc that has been up longest.
	FHurt* Use = &Hurts[0];
	for (FHurt& One : Hurts)
	{
		if (FVector::Dist(One.From, Where) < 250.0) { Use = &One; break; }
		if (One.At < Use->At) Use = &One;
	}
	Use->From = Where;
	Use->At = GetWorld()->GetTimeSeconds();
}

void URANDHUDWidget::UpdateHurts()
{
	const APlayerController* PC = GetOwningPlayer();
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	for (int32 i = 0; i < HurtArcs.Num(); ++i)
	{
		const float Age = static_cast<float>(GetWorld()->GetTimeSeconds() - Hurts[i].At);
		const bool bShow = PC && PC->PlayerCameraManager && Player && Age < 1.6f && !Player->GetHealthComponent()->IsDead();
		HurtArcs[i]->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (!bShow) continue;
		const FVector Way = FRotator(0.0f, PC->PlayerCameraManager->GetCameraRotation().Yaw, 0.0f).UnrotateVector(Hurts[i].From - Player->GetActorLocation());
		HurtArcs[i]->SetRenderTransformAngle(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X))));
		HurtArcs[i]->SetRenderOpacity(FMath::Clamp((1.6f - Age) * 1.4f, 0.0f, 1.0f));
	}
}

void URANDHUDWidget::UpdateGear()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player || !GearText || !Crosshair) return;
	const URANDCombatComponent* Combat = Player->GetCombatComponent();
	const bool bArmedOnFoot = !Player->GetVehicle() && Combat && Combat->IsArmed();
	FString Line;
	if (const ARANDVehicle* Car = Player->GetVehicle()) 
	{
		Line = FString::Printf(TEXT("%.0f km/h"), Car->GetSpeedKmh());
		Line += Car->Fuel > 0.0f ? FString::Printf(TEXT("   petrol %.0f%%"), FMath::CeilToFloat(Car->Fuel * 100.0f)) : FString(TEXT("   NO PETROL"));
		if (Car->GetSpool() >= 0.0f) Line += FString::Printf(TEXT("   boost %.1f bar"), 1.3f * Car->GetSpool());
		if (Car->IsHandbrakeOn()) Line += TEXT("   HANDBRAKE");
		if (Car->GetEngineHealth() <= 0.0f) Line += TEXT("   Engine dead  [Backspace] repair");
		else if (Car->GetEngineHealth() < 0.99f) Line += FString::Printf(TEXT("   Engine %.0f%%"), Car->GetEngineHealth() * 100.0f);
	}
	else if (bArmedOnFoot)
	{
		Line = FString::Printf(TEXT("%s   %d / %d"), RANDGuns::Info(Combat->GetGun()).Name, Combat->GetMag(), Combat->GetReserve());
		if (Combat->GetReloadProgress() >= 0.0f) Line += TEXT("   reloading");
		else if (Combat->GetMag() <= 0) Line += Combat->GetReserve() > 0 ? TEXT("   [R] reload") : TEXT("   out of rounds");
	}
	if (Line != GearShown)
	{
		GearShown = Line;
		GearText->SetText(FText::FromString(Line));
	}
	const ESlateVisibility Shown = bArmedOnFoot ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	Crosshair->SetVisibility(Shown);
	for (UImage* Tick : CrossTicks) Tick->SetVisibility(Shown);
	if (!bArmedOnFoot) return;
	const APlayerController* PC = GetOwningPlayer();
	const float HalfView = FMath::DegreesToRadians(PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() * 0.5f : 45.0f);
	const float HalfWide = UWidgetLayoutLibrary::GetViewportSize(GetOwningPlayer()).X * 0.5f / FMath::Max(0.1f, UWidgetLayoutLibrary::GetViewportScale(GetOwningPlayer()));
	const float Out = 5.0f + HalfWide * FMath::Tan(FMath::DegreesToRadians(Combat->GetSpread())) / FMath::Tan(HalfView);
	const FVector2D At[4] = { FVector2D(-Out - 4.5f, 0.0f), FVector2D(Out + 4.5f, 0.0f), FVector2D(0.0f, -Out - 4.5f), FVector2D(0.0f, Out + 4.5f) };
	const FLinearColor Colour = Combat->GetSinceHit() < 0.18f ? FLinearColor(1.0f, 0.25f, 0.12f) : FLinearColor::White;
	for (int32 i = 0; i < CrossTicks.Num(); ++i)
	{
		if (UCanvasPanelSlot* TickSlot = Cast<UCanvasPanelSlot>(CrossTicks[i]->Slot)) TickSlot->SetPosition(At[i]);
		CrossTicks[i]->SetColorAndOpacity(Colour);
	}
	Crosshair->SetColorAndOpacity(Colour);
}

void URANDHUDWidget::AddBanner(const FString& Title, const FString& Detail, const FLinearColor& Color)
{
	Banners.Add({ Title, Detail, Color });
}

void URANDHUDWidget::UpdateBanner(float DeltaTime)
{
	if (!BannerBox) return;
	if (Banners.IsEmpty()) { BannerBox->SetVisibility(ESlateVisibility::Collapsed); BannerAge = 0.0f; return; }
	constexpr float Hold = 3.2f;
	if (BannerAge == 0.0f)
	{
		BannerTitle->SetText(FText::FromString(Banners[0].Title.ToUpper()));
		BannerTitle->SetColorAndOpacity(FSlateColor(Banners[0].Color));
		BannerDetail->SetText(FText::FromString(Banners[0].Detail));
		BannerBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	BannerAge += FMath::Max(DeltaTime, 0.001f);
	BannerBox->SetRenderOpacity(FMath::Clamp(FMath::Min(BannerAge / 0.25f, (Hold - BannerAge) / 0.5f), 0.0f, 1.0f));
	if (BannerAge >= Hold) { Banners.RemoveAt(0); BannerAge = 0.0f; }
}

void URANDHUDWidget::AddToast(const FString& Message, const FLinearColor& Color)
{
	if (!ToastBox) return;
	if (ToastExpiry.Num() >= 5) { ToastExpiry.RemoveAt(0); ToastBox->RemoveChildAt(0); }
	ToastBox->AddChildToVerticalBox(RANDUI::Text(WidgetTree, Message, 13.0f, Color, true));
	ToastExpiry.Add(GetWorld()->GetTimeSeconds() + 5.0);
}

void URANDHUDWidget::HandleBalanceChanged(float, float Delta)
{
	UpdateStatusLine();
	if (bQuiet || FMath::Abs(Delta) < 1000.0f) return; // rent trickling in every minute is not news
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const URANDEconomyComponent* Econ = Player ? Player->GetEconomyComponent() : nullptr;
	URANDAudio::Play(this, ERANDSound::Cash);
	const FString Why = Econ && Econ->GetTransactionLog().Num() > 0 ? Econ->GetTransactionLog().Last().Source : FString();
	AddToast(FString::Printf(TEXT("%s%s   %s"), Delta > 0.0f ? TEXT("+") : TEXT("-"), *ARANDHUD::Rand(FMath::Abs(Delta)), *Why),
		Delta > 0.0f ? RANDUI::Good : RANDUI::Bad);
}

void URANDHUDWidget::UpdateRadioLine()
{
	if (!InteractionText) return;

	// While André is driving, the prompt line carries the radio instead.
	ARANDVehicle* Vehicle = nullptr;
	if (const APlayerController* PC = GetOwningPlayer())
	{
		Vehicle = Cast<ARANDVehicle>(PC->GetPawn());
	}

	URANDRadioComponent* Radio = Vehicle ? Vehicle->GetRadioComponent() : nullptr;
	if (Radio)
	{
		bRadioLineActive = true;
		// Pulled up beside whoever he came for: say how to get to them.
		bool bGetOut = false;
		if (const URANDMissionManager* Missions = BoundMissions.Get(); Missions && Vehicle->GetSpeedKmh() < 10.0f)
		{
			for (AActor* Target : { Missions->GetObjectiveTarget(), Missions->GetSideTarget() })
			{
				if (Target && Target->Implements<UInteractable>() && IInteractable::Execute_CanInteract(Target, Vehicle)
					&& FVector::Dist2D(Target->GetActorLocation(), Vehicle->GetActorLocation()) < 1500.0f) bGetOut = true;
			}
		}
		InteractionText->SetText(FText::FromString(bGetOut ? FString(TEXT("[F]  Get out")) : Radio->GetDisplayString()));
		InteractionText->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}

	if (bRadioLineActive)
	{
		// Just stepped out — hand the line back to the interaction prompt.
		bRadioLineActive = false;
		HandleTargetChanged(BoundInteraction.IsValid() ? BoundInteraction->GetCurrentTarget() : nullptr);
	}
}

void URANDHUDWidget::HandleTargetChanged(AActor* NewTarget)
{
	if (!InteractionText) return;
	if (bRadioLineActive) return; // Radio owns the line while driving.
	if (NewTarget && BoundInteraction.IsValid())
	{
		InteractionText->SetText(BoundInteraction->GetPromptText());
		InteractionText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		InteractionText->SetText(FText::GetEmpty());
		InteractionText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void URANDHUDWidget::HandleMinutePassed(int32, int32, int32)
{
	if (TimeText)
	{
		if (URANDTimeComponent* Clock = BoundTime.Get()) TimeText->SetText(FText::FromString(Clock->GetTimeString()));
	}
	UpdateStatusLine();
}

void URANDHUDWidget::SetPhoneNotification(bool bShow, const FString& Who, bool bReplyWaiting)
{
	bPlateWanted = bShow;
	PlateLine = bReplyWaiting ? Who + TEXT(" is waiting for an answer   [Tab]") : TEXT("Message from ") + Who + TEXT("   [Tab]");
}

void URANDHUDWidget::UpdateTexts(float DeltaTime)
{
	if (!PhonePlate || !PhoneWords) return;
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDPhoneWidget* Phone = HUD ? HUD->GetPhoneWidget() : nullptr;
	// He is talking to whoever sent it: he hears it in person, and "come see me" afterwards makes no sense.
	if (Phone && HUD->IsInDialogue())
	{
		const FString Speaker = HUD->GetSpeaker();
		for (int32 i = Texts.Num() - 1; i >= 0; --i)
		{
			if (Texts[i].bAsks || Texts[i].Who != Speaker) continue;
			const int32 Heard = Texts[i].Index;
			Texts.RemoveAt(i);
			if (i == 0) TextAge = 0.0f;
			Phone->MarkRead(Heard);
		}
	}
	// One voice at a time: nothing over a conversation, and not while he has the phone out.
	if (!Phone || Phone->IsOpen() || HUD->IsInDialogue() || GetWorld()->IsPaused() || (Texts.IsEmpty() && !bPlateWanted))
	{
		PhonePlate->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	const bool bReading = Texts.Num() > 0;
	PhoneNotificationText->SetText(FText::FromString(!bReading ? PlateLine : Texts[0].Who + (Texts[0].bAsks ? TEXT("   [Tab] to answer") : TEXT(""))));
	PhoneWords->SetVisibility(bReading ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (bReading) PhoneWords->SetText(FText::FromString(Texts[0].Words));
	PhonePlate->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (!bReading) return;
	TextAge += DeltaTime;
	if (TextAge < 2.0f + Texts[0].Words.Len() / 16.0f) return; // time to find it, then an ordinary reader's pace
	const int32 Read = Texts[0].Index;
	Texts.RemoveAt(0);
	TextAge = 0.0f;
	Phone->MarkRead(Read);
}

void URANDHUDWidget::AnnounceMission()
{
	if (const URANDMissionManager* Missions = BoundMissions.Get()) HandleMissionStarted(Missions->GetActiveMissionID());
}

void URANDHUDWidget::HandleMissionStarted(FName MissionID)
{
	FRANDMission Mission;
	if (BoundMissions.IsValid() && BoundMissions->GetMission(MissionID, Mission) && Mission.Objectives.Num() > 0)
	{
		// Usually the first step; the one he has to do over if he was caught.
		const int32 Now = FMath::Max(0, Mission.Objectives.IndexOfByPredicate([](const FRANDObjective& O) { return !O.bIsComplete; }));
		AddBanner(Mission.MissionName.ToString(), Mission.Objectives[Now].ObjectiveText.ToString(), RANDUI::Gold);
	}
	UpdateMissionDisplay();
}

void URANDHUDWidget::HandleObjectiveComplete(FName, int32) { UpdateMissionDisplay(); }

void URANDHUDWidget::HandleMissionComplete(FName MissionID)
{
	FRANDMission Mission;
	if (BoundMissions.IsValid() && BoundMissions->GetMission(MissionID, Mission)) 
	{
		AddBanner(Mission.MissionName.ToString(), TEXT("Done"), RANDUI::Good);
		URANDAudio::Play(this, ERANDSound::Good);
	}
	UpdateMissionDisplay();
}

void URANDHUDWidget::HandleMissionFailed(FName) { UpdateMissionDisplay(); }

void URANDHUDWidget::UpdateStatusLine()
{
	if (!StatusText) return;
	ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player)
	{
		StatusText->SetText(FText::GetEmpty());
		return;
	}
	const float Cash = Player->GetEconomyComponent() ? Player->GetEconomyComponent()->GetBalance() : 0.f;
	FString Stage = TEXT("Consultant");
	if (URANDCareerComponent* Career = Player->GetCareerComponent())
	{
		switch (Career->GetStage())
		{
		case ERANDCareerStage::Player: Stage = TEXT("Player"); break;
		case ERANDCareerStage::Operator: Stage = TEXT("Operator"); break;
		case ERANDCareerStage::Untouchable: Stage = TEXT("Untouchable"); break;
		case ERANDCareerStage::TheCityIsYours: Stage = TEXT("The city is yours"); break;
		default: break;
		}
	}
	const bool bArmed = Player->GetCombatComponent() && Player->GetCombatComponent()->IsArmed();
	StatusText->SetText(FText::FromString(FString::Printf(TEXT("%s   %s   %s"), *ARANDHUD::Rand(Cash), *Stage, bArmed ? TEXT("armed") : TEXT("unarmed"))));
}

void URANDHUDWidget::UpdateMissionDisplay()
{
	if (!MissionBox) return;
	MissionBox->ClearChildren();
	FRANDMission Mission;
	URANDMissionManager* Missions = BoundMissions.Get();
	if (!Missions || !Missions->GetActiveMission(Mission))
	{
		MissionBox->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	MissionBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Title->SetText(Mission.MissionName);
	Title->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 17));
	Title->SetShadowOffset(FVector2D(1.0f, 1.0f));
	Title->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.85f, 0.30f)));
	Title->SetJustification(ETextJustify::Right);
	MissionBox->AddChildToVerticalBox(Title);
	// Only what to do now; what comes after is a surprise.
	const int32 Now = Mission.Objectives.IndexOfByPredicate([](const FRANDObjective& O) { return !O.bIsComplete; });
	if (Now == INDEX_NONE) return;
	UTextBlock* Line = RANDUI::Text(WidgetTree, Mission.Objectives[Now].ObjectiveText.ToString(), 14.0f, RANDUI::Paper);
	Line->SetJustification(ETextJustify::Right);
	MissionBox->AddChildToVerticalBox(Line);
	MissionNote = RANDUI::Text(WidgetTree, TEXT(""), 14.0f, RANDUI::Gold, true);
	MissionNote->SetJustification(ETextJustify::Right);
	MissionNote->SetVisibility(ESlateVisibility::Collapsed);
	MissionBox->AddChildToVerticalBox(MissionNote);
}
