// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "RANDNavigator.h"
#include "RANDMapWidget.generated.h"

class URANDMinimapWidget;
class UScrollBox;
class UTextBlock;

/** A button that knows which place it stands for. */
UCLASS()
class RAND_API URANDPlaceButton : public UButton
{
	GENERATED_BODY()

public:
	int32 Index = INDEX_NONE;
	TFunction<void(int32)> OnPicked;
	void Listen() { OnClicked.AddUniqueDynamic(this, &URANDPlaceButton::HandlePicked); }

private:
	UFUNCTION() void HandlePicked() { if (OnPicked) OnPicked(Index); }
};

/**
 * URANDMapWidget — the map, full screen, with the world held still: M. A click puts a
 * waypoint down, the right button takes it up. The list on the left has every place with
 * a name; the safehouse, and any room he owns, can be travelled to from here.
 */
UCLASS()
class RAND_API URANDMapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Open();
	void Close();
	bool IsOpen() const { return bOpen; }

	/** The list's buttons, and the test bot, call these. */
	void Pick(int32 Index);
	int32 GetPicked() const { return Picked; }
	const TArray<FRANDPlace>& GetPlaces() const { return Places; }
	UFUNCTION() void HandleWaypoint();
	UFUNCTION() void HandleTravel();
	bool CanTravel() const { return bCanTravel; }
	URANDMinimapWidget* GetView() const { return View; }
	UButton* GetWaypointButton() const { return WaypointButton; }
	/** What a click on the map does. */
	void HandleMap(int32 Place, const FVector2D& World, bool bClear);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	bool bOpen = false, bCanTravel = false;
	/** A closing key went down while the map was up: it closes when the key comes up, so holding M does not flicker. */
	bool bClosing = false;
	int32 Picked = INDEX_NONE;
	TArray<FRANDPlace> Places;

	UPROPERTY() TObjectPtr<URANDMinimapWidget> View;
	UPROPERTY() TObjectPtr<UScrollBox> List;
	UPROPERTY() TArray<TObjectPtr<URANDPlaceButton>> Rows;
	UPROPERTY() TObjectPtr<UTextBlock> NameText;
	UPROPERTY() TObjectPtr<UTextBlock> DetailText;
	UPROPERTY() TObjectPtr<UTextBlock> WhyText;
	UPROPERTY() TObjectPtr<UTextBlock> WaypointText;
	UPROPERTY() TObjectPtr<UTextBlock> TravelText;
	UPROPERTY() TObjectPtr<UButton> WaypointButton;
	UPROPERTY() TObjectPtr<UButton> TravelButton;

	void FillList();
	/** Everything about the place that is picked, or about the waypoint when none is. */
	void ShowPicked();
	UButton* MakeButton(TSubclassOf<UButton> Class, UTextBlock* Label, bool bStrong) const;
};
