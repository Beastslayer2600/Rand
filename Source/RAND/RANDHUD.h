// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RANDCareerComponent.h"
#include "RANDHUD.generated.h"

class UInputAction;
class UInputMappingContext;
class URANDDialogueComponent;
class URANDDialogueWidget;
class URANDHUDWidget;
class URANDMenuWidget;
class URANDPhoneWidget;

/**
 * ARANDHUD — owns every screen: the HUD, the phone, conversations and the
 * title/pause/ending menus, and decides which of them a key press belongs to.
 *
 * M opens the map. Tab opens the phone. Esc closes the phone, or pauses if it is already closed.
 */
UCLASS()
class RAND_API ARANDHUD : public AHUD
{
	GENERATED_BODY()

public:
	ARANDHUD();

	static ARANDHUD* Get(const UObject* WorldContext);

	/** R1,234,567 */
	static FString Rand(float Amount);

	/** One line at the edge of the screen: what just happened, or why it did not. */
	static void Notify(const UObject* WorldContext, const FString& Message, const FLinearColor& Color);

	/** Large, centred, a few seconds: a mission starting or ending. */
	static void Banner(const UObject* WorldContext, const FString& Title, const FString& Detail, const FLinearColor& Color);

	/** Words over somebody's head, in the street. */
	static void Say(const UObject* WorldContext, AActor* Speaker, const FString& Words);

	/** A line of advice, the first time it applies this session. */
	static void Hint(const UObject* WorldContext, FName Id, const FString& Text);

	/** While true, changes in money are bookkeeping and not announced. */
	void SetQuiet(bool bQuiet);

	/** The camera is telling something: everything else off the glass. */
	void SetCinema(bool bOn);

	/** A save has just been put in place: show what it says, not what was there before. */
	void HandleLoaded();
	void ShowEnding(ERANDEnding Ending);

	/** Red at the edges for a moment. 0 to 1. */
	void Flash(float Strength);

	/** A round has hit him: show which side it came from. */
	void HitFrom(const FVector& Where);

	/** The phone, a conversation or a menu has his hands: no shooting, no jumping. */
	bool BlocksActions() const;

	URANDPhoneWidget* GetPhoneWidget() const { return PhoneWidget; }
	URANDMenuWidget* GetMenuWidget() const { return MenuWidget; }
	class URANDMapWidget* GetMapWidget() const { return MapWidget; }
	class URANDShopWidget* GetShopWidget() const { return ShopWidget; }
	class URANDBuildWidget* GetBuildWidget() const { return BuildWidget; }

	void ShowDialogue(URANDDialogueComponent* Dialogue);
	bool IsInDialogue() const;
	FString GetSpeaker() const;
	/** Arrested or beaten down in mid-sentence: the conversation is off, and counts for nothing. */
	void DropDialogue();
	void AnnounceMission();

	/** The same expensive key twice within five seconds: he means it. */
	bool Confirm(FName What, const FString& Question);

	/** E: moves a conversation on. False when there isn't one. */
	bool AdvanceDialogue();

	/** 1-3: a reply, to whoever is asking (conversation first, then the phone). */
	void ChooseOption(int32 Index);

	void HandleMenuClosed(bool bWasTitle);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	TSubclassOf<URANDHUDWidget> HUDWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	TSubclassOf<URANDPhoneWidget> PhoneWidgetClass;

private:
	UPROPERTY() TObjectPtr<URANDHUDWidget> HUDWidget;
	UPROPERTY() TObjectPtr<URANDPhoneWidget> PhoneWidget;
	UPROPERTY() TObjectPtr<URANDDialogueWidget> DialogueWidget;
	UPROPERTY() TObjectPtr<URANDMenuWidget> MenuWidget;
	UPROPERTY() TObjectPtr<class URANDMapWidget> MapWidget;
	UPROPERTY() TObjectPtr<class URANDShopWidget> ShopWidget;
	UPROPERTY() TObjectPtr<class URANDBuildWidget> BuildWidget;

	UPROPERTY() TObjectPtr<UInputMappingContext> PhoneMappingContext;
	UPROPERTY() TObjectPtr<UInputAction> TogglePhoneAction;
	UPROPERTY() TObjectPtr<UInputAction> BackAction;
	UPROPERTY() TObjectPtr<UInputAction> PageLeftAction;
	UPROPERTY() TObjectPtr<UInputAction> PageRightAction;
	UPROPERTY() TObjectPtr<UInputAction> GoDarkAction;
	UPROPERTY() TObjectPtr<UInputAction> FileTaxesAction;

	/** The expensive key he pressed last: pressed again soon, it means it. */
	FName Armed;
	double ArmedAt = -100.0;
	TSet<FName> HintsGiven;

	FTimerHandle SetupTimer;
	FTimerHandle EndingTimer;

	void SetupInput();
	void OpenTitle();
	void TogglePhone();
	void OpenMap();
	void OpenEmpire();
	void Back();
	void PageLeft();
	void PageRight();
	void GoDark();
	void FileTaxes();

	UFUNCTION()
	void HandleCampaignEnded(ERANDEnding Ending);
};
