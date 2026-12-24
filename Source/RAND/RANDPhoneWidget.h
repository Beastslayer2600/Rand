// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RANDPhoneWidget.generated.h"

class URANDHUDWidget;
class UScrollBox;
class UVerticalBox;

USTRUCT(BlueprintType)
struct FRANDMessageOption
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Phone")
	FText Label;

	UPROPERTY(BlueprintReadWrite, Category = "Phone")
	FName ActionId;

	/** What saying yes costs. He cannot pick what he cannot pay for. */
	UPROPERTY(BlueprintReadWrite, Category = "Phone")
	float Cost = 0.0f;
};

USTRUCT(BlueprintType)
struct FRANDMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Phone")
	FString Sender;

	UPROPERTY(BlueprintReadOnly, Category = "Phone")
	FText MessageText;

	UPROPERTY(BlueprintReadOnly, Category = "Phone")
	FString GameTimestamp;

	UPROPERTY(BlueprintReadOnly, Category = "Phone")
	bool bIsRead = false;

	UPROPERTY(BlueprintReadOnly, Category = "Phone")
	TArray<FRANDMessageOption> Options;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPhoneMessageOption, FName, ActionId);

UCLASS()
class RAND_API URANDPhoneWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	URANDPhoneWidget(const FObjectInitializer& ObjectInitializer);

	static URANDPhoneWidget* GetPhone(const UObject* WorldContext);

	UFUNCTION(BlueprintCallable, Category = "Phone")
	void ReceiveMessage(const FString& Sender, const FText& Text);

	UFUNCTION(BlueprintCallable, Category = "Phone")
	void ReceiveMessageWithOptions(const FString& Sender, const FText& Text,
		const TArray<FRANDMessageOption>& Options);

	UFUNCTION(BlueprintPure, Category = "Phone")
	int32 GetUnreadCount() const;

	UFUNCTION(BlueprintCallable, Category = "Phone")
	void OpenPhone();

	UFUNCTION(BlueprintCallable, Category = "Phone")
	void ClosePhone();

	UFUNCTION(BlueprintCallable, Category = "Phone")
	void TogglePhone();

	UFUNCTION(BlueprintPure, Category = "Phone")
	bool IsOpen() const { return bIsOpen; }

	/** True while a message is still waiting on a reply. */
	UFUNCTION(BlueprintPure, Category = "Phone")
	bool HasPendingChoice() const { return Messages.IsValidIndex(PendingOptionMessage); }

	/** Drops every unanswered question (the save being loaded has its own). */
	void ClearPendingChoices();

	const TArray<FRANDMessage>& GetMessages() const { return Messages; }

	/** The question on screen, empty when there is none. */
	FString GetPendingText() const { return Messages.IsValidIndex(PendingOptionMessage) ? Messages[PendingOptionMessage].MessageText.ToString() : FString(); }

	/** He read it off the top of the screen, without taking the phone out. */
	void MarkRead(int32 Index);
	void MarkAllRead();

	/** Left and right arrow: messages, money, people. */
	void TurnPage(int32 Direction);

	/** Reply 0, 1 or 2 to the question on screen. */
	UFUNCTION(BlueprintCallable, Category = "Phone")
	void ChooseOptionByIndex(int32 OptionIndex);

	void SetHUDWidget(URANDHUDWidget* InHUDWidget);

	UPROPERTY(BlueprintAssignable, Category = "Phone")
	FOnPhoneMessageOption OnMessageOptionSelected;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	UPROPERTY()
	TObjectPtr<UScrollBox> MessageList;

	UPROPERTY()
	TObjectPtr<UVerticalBox> OptionBox;

private:
	UPROPERTY()
	TArray<FRANDMessage> Messages;

	bool bIsOpen = false;
	int32 PendingOptionMessage = INDEX_NONE;
	/** When the current question appeared: a key already on its way down is not an answer. */
	double QuestionShownAt = 0.0;
	int32 Page = 0;
	UPROPERTY() TArray<TObjectPtr<class UTextBlock>> Tabs;

	void FillMessages();
	void FillMoney();
	void FillPeople();
	void Line(const FString& Left, const FString& Right, const FLinearColor& Color, float Size = 13.0f, float SpaceAfter = 4.0f);
	TWeakObjectPtr<URANDHUDWidget> HUDWidget;

	void AddMessage(const FString& Sender, const FText& Text, const TArray<FRANDMessageOption>& Options);
	void RebuildMessageList();
	void RebuildOptions();
	FString CurrentTimestamp() const;

	void SelectOption(int32 OptionIndex);
	void UpdateNotification();

	/** The story's question first, then side jobs, oldest first: an offer never buries a campaign choice. */
	void FindNextQuestion();
};
