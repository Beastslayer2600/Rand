// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RANDBuildWidget.generated.h"

class ARANDHomePlot;
class UTextBlock;
class URANDPlaceButton;

/**
 * URANDBuildWidget — the plans for his own house: what to build on the left, the plot as a
 * grid of squares under it, and the house itself, seen from above the gate, beside them.
 */
UCLASS()
class RAND_API URANDBuildWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	static URANDBuildWidget* Get(const UObject* WorldContext);
	static void Show(ARANDHomePlot* Plot);
	void Close();
	bool IsOpen() const { return bOpen; }

	/** The buttons, and the test bot, call these. */
	void PickPiece(int32 Index);
	void PickFloor(int32 InFloor);
	void PickSquare(int32 Square);
	const FString& GetSaid() const { return Said; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	bool bOpen = false, bClosing = false;
	/** Which of ARANDHomePlot::Pieces; one past the last takes things down. */
	int32 Piece = 0, Floor = 0;
	FString Said;
	TWeakObjectPtr<ARANDHomePlot> Plot;

	UPROPERTY() TObjectPtr<class ACameraActor> Camera;
	UPROPERTY() TObjectPtr<UTextBlock> MoneyText;
	UPROPERTY() TObjectPtr<UTextBlock> LineText;
	UPROPERTY() TObjectPtr<UTextBlock> SaidText;
	UPROPERTY() TArray<TObjectPtr<URANDPlaceButton>> PieceButtons;
	UPROPERTY() TArray<TObjectPtr<URANDPlaceButton>> FloorButtons;
	UPROPERTY() TArray<TObjectPtr<URANDPlaceButton>> CoatButtons;
	UPROPERTY() TArray<TObjectPtr<URANDPlaceButton>> SquareButtons;
	UPROPERTY() TArray<TObjectPtr<UTextBlock>> SquareTexts;

	URANDPlaceButton* Button(const FString& Words, int32 Index, float Size, TFunction<void(int32)> Do, UTextBlock** OutText = nullptr);
	void Refresh();
	void Tell(const FString& Words, bool bGood);
};
