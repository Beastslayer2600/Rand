// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RANDDialogueWidget.generated.h"

class URANDDialogueComponent;
class UTextBlock;
class UVerticalBox;

/**
 * URANDDialogueWidget — shows the conversation Andre is in: who is speaking, what
 * they said, and his replies. E continues, 1-3 pick a reply when there are several.
 * Owned by ARANDHUD, which routes the keys here.
 */
UCLASS()
class RAND_API URANDDialogueWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Show(URANDDialogueComponent* InDialogue);
	void Drop();
	bool IsActive() const;
	/** Whose line is on screen, or nothing. */
	FString GetSpeaker() const;

	/** E: continue. Returns false when there is no conversation to continue. */
	bool Advance();

	/** Number keys. Returns false when there is no conversation. */
	bool Choose(int32 Index);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY() TObjectPtr<UTextBlock> SpeakerText;
	UPROPERTY() TObjectPtr<UTextBlock> LineText;
	UPROPERTY() TObjectPtr<UVerticalBox> ChoiceBox;

	TWeakObjectPtr<URANDDialogueComponent> Dialogue;
	bool bHoldingPlayer = false;

	void Refresh();
	void HoldPlayer(bool bHold);
};
