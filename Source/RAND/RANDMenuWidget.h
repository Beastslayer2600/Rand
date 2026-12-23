// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RANDCareerComponent.h"
#include "RANDMenuWidget.generated.h"

class UButton;
class UVerticalBox;

UENUM()
enum class ERANDMenu : uint8 { Closed, Title, Pause, Ending, Settings };

/**
 * URANDMenuWidget — title, pause and ending screens. While one is up the world is
 * paused and the mouse is free. Keyboard: Enter takes the first option, Esc
 * resumes from pause.
 */
UCLASS()
class RAND_API URANDMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open(ERANDMenu InMenu, ERANDEnding Ending = ERANDEnding::None);
	void Close();
	ERANDMenu GetMenu() const { return Menu; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	ERANDMenu Menu = ERANDMenu::Closed;
	UPROPERTY() TObjectPtr<UVerticalBox> Column;

	void AddLine(const FString& Text, float Size, const FLinearColor& Color, bool bBold, float SpaceAfter, int32 Tracking = 0);
	UButton* AddButton(const FString& Label);
	void AddControls();

	/** Where the settings page goes back to. */
	ERANDMenu Parent = ERANDMenu::Title;
	bool bConfirmNew = false;

	void Cycle(TFunctionRef<void()> Change);
	UFUNCTION() void HandleSettings();
	UFUNCTION() void HandleBack();
	UFUNCTION() void HandleQuality();
	UFUNCTION() void HandleSharpness();
	UFUNCTION() void HandleWindow();
	UFUNCTION() void HandleVSync();
	UFUNCTION() void HandleVolume();
	UFUNCTION() void HandleSensitivity();
	UFUNCTION() void HandleInvert();
	UFUNCTION() void HandleFreshStart();
	UFUNCTION() void HandleResume();
	UFUNCTION() void HandleContinueSave();
	UFUNCTION() void HandleNewGame();
	UFUNCTION() void HandleQuit();
};
