// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WantedComponent.h"
#include "RANDHUDWidget.generated.h"

class ARANDCharacter;
class UHealthComponent;
class UInteractionComponent;
class URANDTimeComponent;
class URANDMissionManager;
class URANDMinimapWidget;
class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UImage;

UCLASS()
class RAND_API URANDHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	URANDHUDWidget(const FObjectInitializer& ObjectInitializer);

	void BindToCharacter(ARANDCharacter* Character);

	/** Re-reads every value; the HUD is bound before components have begun play. */
	void RefreshAll();
	void SetPhoneNotification(bool bShow, const FString& Who, bool bReplyWaiting);
	/** A text that just came in, readable while he walks, drives or runs. */
	void ShowText(int32 Index, const FString& Who, const FString& Words, bool bAsks) { Texts.Add({ Index, Who, Words, bAsks }); }
	/** Runs off the game's clock, not the screen's: a text is read whether or not a frame was drawn. */
	void UpdateTexts(float DeltaTime);
	void ClearTexts() { Texts.Reset(); TextAge = 0.0f; }
	/** Title and first objective of the mission he is on, in the middle of the screen. */
	void AnnounceMission();
	static FText HeatLevelToText(EHeatLevel Level);

	void AddToast(const FString& Message, const FLinearColor& Color);
	void AddBanner(const FString& Title, const FString& Detail, const FLinearColor& Color);
	void AddSpeech(AActor* Speaker, const FString& Words);
	void SetQuiet(bool bInQuiet) { bQuiet = bInQuiet; }
	void Flash(float Strength) { FlashNow = FMath::Clamp(FMath::Max(FlashNow, Strength), 0.0f, 1.0f); }

	void HitFrom(const FVector& Where);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	UPROPERTY() TObjectPtr<UProgressBar> HealthBar;
	UPROPERTY() TObjectPtr<UTextBlock> HealthText;
	UPROPERTY() TObjectPtr<UTextBlock> InteractionText;
	UPROPERTY() TObjectPtr<UTextBlock> TimeText;
	UPROPERTY() TObjectPtr<UTextBlock> StatusText;
	/** Over his health, while he is wearing any. */
	UPROPERTY() TObjectPtr<UProgressBar> ArmourBar;
	UPROPERTY() TObjectPtr<UVerticalBox> MissionBox;
	UPROPERTY() TObjectPtr<UTextBlock> MissionNote;
	UPROPERTY() TObjectPtr<UTextBlock> PhoneNotificationText;
	UPROPERTY() TObjectPtr<URANDMinimapWidget> Minimap;
	UPROPERTY() TObjectPtr<UImage> MarkerIcon;
	UPROPERTY() TObjectPtr<UTextBlock> MarkerText;
	UPROPERTY() TObjectPtr<UImage> Crosshair;
	UPROPERTY() TArray<TObjectPtr<UImage>> CrossTicks;
	UPROPERTY() TObjectPtr<UTextBlock> GearText;
	UPROPERTY() TObjectPtr<UVerticalBox> ToastBox;
	TArray<double> ToastExpiry;
	UPROPERTY() TArray<TObjectPtr<UProgressBar>> HeatBars;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> HeatLevelTexts;

private:
	static constexpr int32 AgencyCount = 3;
	static constexpr int32 MaxHeatLevel = 4;

	TWeakObjectPtr<UHealthComponent> BoundHealth;
	TWeakObjectPtr<UInteractionComponent> BoundInteraction;
	TWeakObjectPtr<UWantedComponent> BoundWanted;
	TWeakObjectPtr<URANDTimeComponent> BoundTime;
	TWeakObjectPtr<URANDMissionManager> BoundMissions;

	class UHorizontalBox* BuildHeatRow(int32 AgencyIdx, const TCHAR* DisplayName, const FLinearColor& Color);

	UFUNCTION() void HandleHealthChanged(float NewHealth, float Delta);
	UFUNCTION() void HandleHeatChanged(EAgency Agency, EHeatLevel OldLevel, EHeatLevel NewLevel);
	UFUNCTION() void HandleTargetChanged(AActor* NewTarget);
	UFUNCTION() void HandleMinutePassed(int32 Day, int32 Hour, int32 Minute);
	UFUNCTION() void HandleMissionStarted(FName MissionID);
	UFUNCTION() void HandleObjectiveComplete(FName MissionID, int32 ObjectiveIndex);
	UFUNCTION() void HandleMissionComplete(FName MissionID);
	UFUNCTION() void HandleMissionFailed(FName MissionID);

	void UpdateMissionDisplay();
	void UpdateStatusLine();

	/** While driving, the prompt line shows the radio instead of interactions. */
	void UpdateRadioLine();


	/** Gold diamond and distance over the current objective, a green one over a side job. */
	void UpdateObjectiveMarker();
	void PlaceMarker(const AActor* Target, UImage* Icon, UTextBlock* Text, const FString& Extra);
	void PlaceMarker(const FVector* At, UImage* Icon, UTextBlock* Text, const FString& Extra);
	/** Where this frame's markers are, so that none is drawn over another. */
	TArray<FVector2D> MarkersPlaced;
	UPROPERTY() TObjectPtr<UImage> WayIcon;
	UPROPERTY() TObjectPtr<UTextBlock> WayText;

	/** Under the clock: which way next. */
	void UpdateDirections();
	UPROPERTY() TObjectPtr<class UBorder> TurnPlate;
	UPROPERTY() TObjectPtr<class URANDTurnArrow> TurnArrow;
	UPROPERTY() TObjectPtr<UTextBlock> TurnMetres;
	UPROPERTY() TObjectPtr<UTextBlock> TurnText;
	UPROPERTY() TObjectPtr<UImage> SideIcon;
	UPROPERTY() TObjectPtr<UTextBlock> SideText;
	UPROPERTY() TObjectPtr<class UBorder> PhonePlate;
	bool bQuiet = false;

	struct FSpeech { TWeakObjectPtr<AActor> Speaker; TWeakObjectPtr<UTextBlock> Text; double Until = 0.0; };
	TArray<FSpeech> Speeches;
	void UpdateSpeech();
	/** Red arcs round the crosshair, one for each side he is being hit from. */
	struct FHurt { FVector From = FVector::ZeroVector; double At = -100.0; };
	FHurt Hurts[3];
	UPROPERTY() TArray<TObjectPtr<UImage>> HurtArcs;
	void UpdateHurts();

	FString GearShown;
	/** Crosshair and ammo on foot, speed in a car. */
	void UpdateGear();
	void UpdateBanner(float DeltaTime);

	struct FIncomingText { int32 Index = INDEX_NONE; FString Who, Words; bool bAsks = false; };
	TArray<FIncomingText> Texts;
	float TextAge = 0.0f;
	bool bPlateWanted = false;
	FString PlateLine;
	UPROPERTY() TObjectPtr<UTextBlock> PhoneWords;

	struct FBanner { FString Title, Detail; FLinearColor Color; };
	TArray<FBanner> Banners;
	float BannerAge = 0.0f;
	float FlashNow = 0.0f;
	UPROPERTY() TObjectPtr<UVerticalBox> BannerBox;
	UPROPERTY() TObjectPtr<UTextBlock> BannerTitle;
	UPROPERTY() TObjectPtr<UTextBlock> BannerDetail;
	UPROPERTY() TObjectPtr<UImage> FlashImage;

	UFUNCTION() void HandleBalanceChanged(float NewBalance, float Delta);

	/** True on the frame the radio line owns the prompt, so it isn't fought over. */
	bool bRadioLineActive = false;
};
