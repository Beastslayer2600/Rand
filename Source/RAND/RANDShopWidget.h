// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RANDShopWidget.generated.h"

class UScrollBox;
class UTextBlock;
class URANDPlaceButton;

/** One line of a price list. */
struct FRANDOffer
{
	FString Name, Detail;
	float Price = 0.0f;
	/** Why it cannot be had just now. Empty: it can. */
	FString Blocked;
	/** Hands it over. Says something, and returns false if nothing came of it: then nothing is paid. */
	TFunction<bool(FString&)> Take;
};

/**
 * URANDShopWidget — a price list over the game, with the world held still. Every shop and
 * the house book use it. Up and Down, or W and S, move; Enter or a click buys; Esc leaves.
 */
UCLASS()
class RAND_API URANDShopWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	using FFill = TFunction<void(TArray<FRANDOffer>&)>;
	static URANDShopWidget* Get(const UObject* WorldContext);
	/** Fill is asked again after every purchase. */
	static void Show(const UObject* WorldContext, const FString& Title, const FString& Line, FFill Fill);

	void Close();
	bool IsOpen() const { return bOpen; }
	const TArray<FRANDOffer>& GetOffers() const { return Offers; }
	/** The rows' buttons, and the test bot, call this. */
	bool Buy(int32 Index);
	const FString& GetSaid() const { return Said; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	bool bOpen = false, bClosing = false;
	int32 At = 0;
	FString Said;
	FFill Fill;
	TArray<FRANDOffer> Offers;

	UPROPERTY() TObjectPtr<UTextBlock> TitleText;
	UPROPERTY() TObjectPtr<UTextBlock> LineText;
	UPROPERTY() TObjectPtr<UTextBlock> MoneyText;
	UPROPERTY() TObjectPtr<UTextBlock> SaidText;
	UPROPERTY() TObjectPtr<UScrollBox> List;
	UPROPERTY() TArray<TObjectPtr<URANDPlaceButton>> Rows;

	void Refresh();
	void Move(int32 By);
	void Mark();
	void Tell(const FString& Words, bool bGood);
};
