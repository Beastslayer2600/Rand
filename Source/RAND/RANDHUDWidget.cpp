// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDHUDWidget.h"
#include "RANDCharacter.h"
#include "HealthComponent.h"
#include "InteractionComponent.h"
#include "TimeComponent.h"
#include "EconomyComponent.h"
#include "RANDCareerComponent.h"
#include "RANDCombatComponent.h"
#include "RANDMissionManager.h"
#include "RANDMinimapWidget.h"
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
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "Components/Image.h"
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
		PhoneNotificationText->SetVisibility(ESlateVisibility::Collapsed);
		UCanvasPanelSlot* NotifSlot = Root->AddChildToCanvas(PhoneNotificationText);
		NotifSlot->SetAnchors(FAnchors(0.5f, 0.0f));
		NotifSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		NotifSlot->SetPosition(FVector2D(0.0f, 20.0f));
		NotifSlot->SetAutoSize(true);

		MarkerIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("MarkerIcon"));
		MarkerIcon->SetBrush(FSlateRoundedBoxBrush(RANDUI::Gold, 2.0f));
		MarkerIcon->SetRenderTransformAngle(45.0f);
		UCanvasPanelSlot* MarkerSlot = Root->AddChildToCanvas(MarkerIcon);
		MarkerSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		MarkerSlot->SetSize(FVector2D(13.0f, 13.0f));
		MarkerText = RANDUI::Text(WidgetTree, TEXT(""), 11.0f, RANDUI::Gold, true);
		UCanvasPanelSlot* MarkerTextSlot = Root->AddChildToCanvas(MarkerText);
		MarkerTextSlot->SetAlignment(FVector2D(0.5f, 0.0f));
		MarkerTextSlot->SetAutoSize(true);

		Crosshair = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Crosshair"));
		Crosshair->SetBrush(FSlateRoundedBoxBrush(FLinearColor(1.0f, 1.0f, 1.0f, 0.85f), 3.0f));
		UCanvasPanelSlot* CrosshairSlot = Root->AddChildToCanvas(Crosshair);
		CrosshairSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		CrosshairSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CrosshairSlot->SetSize(FVector2D(5.0f, 5.0f));
		Crosshair->SetVisibility(ESlateVisibility::Collapsed);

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
	UpdateObjectiveMarker();
	UpdateGear();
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
	if (!MarkerIcon || !MarkerText) return;
	const AActor* Target = BoundMissions.IsValid() ? BoundMissions->GetObjectiveTarget() : nullptr;
	APlayerController* PC = GetOwningPlayer();
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	bool bShow = Target && PC && PC->GetPawn() && !(HUD && HUD->IsInDialogue());
	FVector2D Screen = FVector2D::ZeroVector;
	if (bShow)
	{
		const FVector Goal = Target->GetActorLocation() + FVector(0.0f, 0.0f, 130.0f);
		const FVector2D Size = UWidgetLayoutLibrary::GetViewportSize(this) / UWidgetLayoutLibrary::GetViewportScale(this);
		FVector CamLoc; FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		const FVector Local = CamRot.UnrotateVector(Goal - CamLoc);
		const bool bAhead = Local.X > 10.0f && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, Goal, Screen, false);
		if (!bAhead)
		{
			// Behind him: pin it to the side he should turn towards.
			Screen = FVector2D(Local.Y >= 0.0f ? Size.X : 0.0f, Size.Y * 0.5f);
		}
		Screen.X = FMath::Clamp(Screen.X, 60.0, Size.X - 60.0);
		Screen.Y = FMath::Clamp(Screen.Y, 70.0, Size.Y - 170.0);
		const float Metres = FVector::Dist(PC->GetPawn()->GetActorLocation(), Target->GetActorLocation()) / 100.0f;
		MarkerText->SetText(FText::FromString(FString::Printf(TEXT("%.0f m"), Metres)));
		Cast<UCanvasPanelSlot>(MarkerIcon->Slot)->SetPosition(Screen);
		Cast<UCanvasPanelSlot>(MarkerText->Slot)->SetPosition(Screen + FVector2D(0.0f, 14.0f));
	}
	const ESlateVisibility Vis = bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
	MarkerIcon->SetVisibility(Vis);
	MarkerText->SetVisibility(Vis);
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
		if (Car->GetEngineHealth() <= 0.0f) Line += TEXT("   Engine dead  [Backspace] repair");
		else if (Car->GetEngineHealth() < 0.99f) Line += FString::Printf(TEXT("   Engine %.0f%%"), Car->GetEngineHealth() * 100.0f);
	}
	else if (bArmedOnFoot) Line = Combat->GetMag() > 0 ? FString::Printf(TEXT("%d / %d"), Combat->GetMag(), Combat->GetReserve()) : FString::Printf(TEXT("0 / %d   [R] reload"), Combat->GetReserve());
	GearText->SetText(FText::FromString(Line));
	Crosshair->SetVisibility(bArmedOnFoot ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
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
	if (FMath::Abs(Delta) < 1000.0f) return; // rent trickling in every minute is not news
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const URANDEconomyComponent* Econ = Player ? Player->GetEconomyComponent() : nullptr;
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
		InteractionText->SetText(FText::FromString(Radio->GetDisplayString()));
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

void URANDHUDWidget::SetPhoneNotification(bool bShow, bool bReplyWaiting)
{
	if (PhoneNotificationText)
	{
		PhoneNotificationText->SetText(bReplyWaiting ? NSLOCTEXT("RANDHUD", "ReplyWaiting", "Reply waiting  [Tab]") : NSLOCTEXT("RANDHUD", "NewMessage", "New message  [Tab]"));
		PhoneNotificationText->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void URANDHUDWidget::HandleMissionStarted(FName) { UpdateMissionDisplay(); }
void URANDHUDWidget::HandleObjectiveComplete(FName, int32) { UpdateMissionDisplay(); }
void URANDHUDWidget::HandleMissionComplete(FName) { UpdateMissionDisplay(); }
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
	for (const FRANDObjective& Objective : Mission.Objectives)
	{
		UTextBlock* Line = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		const FString Box = Objective.bIsComplete ? TEXT("[x] ") : TEXT("[ ] ");
		const FString Optional = Objective.bIsOptional ? TEXT("  (optional)") : TEXT("");
		Line->SetText(FText::FromString(Box + Objective.ObjectiveText.ToString() + Optional));
		Line->SetColorAndOpacity(FSlateColor(Objective.bIsComplete ? FLinearColor(0.55f, 0.85f, 0.55f) : LabelColor));
		Line->SetFont(FCoreStyle::GetDefaultFontStyle("Regular", 13));
		Line->SetShadowOffset(FVector2D(1.0f, 1.0f));
		Line->SetJustification(ETextJustify::Right);
		MissionBox->AddChildToVerticalBox(Line);
	}
}
