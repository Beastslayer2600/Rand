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
 * Tab opens the phone. Esc closes the phone, or pauses if it is already closed.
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

	/** Red at the edges for a moment. 0 to 1. */
	void Flash(float Strength);

	/** The phone, a conversation or a menu has his hands: no shooting, no jumping. */
	bool BlocksActions() const;

	URANDPhoneWidget* GetPhoneWidget() const { return PhoneWidget; }
	URANDMenuWidget* GetMenuWidget() const { return MenuWidget; }

	void ShowDialogue(URANDDialogueComponent* Dialogue);
	bool IsInDialogue() const;

	/** E: moves a conversation on. False when there isn't one. */
	bool AdvanceDialogue();

	/** 1-3: a reply, to whoever is asking (conversation first, then the phone). */
	void ChooseOption(int32 Index);

	void HandleMenuClosed(bool bWasTitle);

protected:
	virtual void BeginPlay() override;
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

	UPROPERTY() TObjectPtr<UInputMappingContext> PhoneMappingContext;
	UPROPERTY() TObjectPtr<UInputAction> TogglePhoneAction;
	UPROPERTY() TObjectPtr<UInputAction> BackAction;

	FTimerHandle SetupTimer;
	FTimerHandle EndingTimer;

	void SetupInput();
	void OpenTitle();
	void TogglePhone();
	void Back();

	UFUNCTION()
	void HandleCampaignEnded(ERANDEnding Ending);
};
