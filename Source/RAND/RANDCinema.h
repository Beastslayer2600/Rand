// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ActorComponent.h"
#include "RANDCinema.generated.h"

class ACameraActor;
class UBorder;
class UImage;
class UTextBlock;

/** One look at something: where the camera is and what it looks at, from the first moment to the last. */
struct FRANDShot
{
	FVector From = FVector::ZeroVector, LookFrom = FVector::ZeroVector;
	FVector To = FVector::ZeroVector, LookTo = FVector::ZeroVector;
	float Seconds = 4.0f;
	FString Who, Words;
	float Fov = 75.0f;
};

/** Black bars, the words under the picture, and the black card with a title on it. */
UCLASS()
class RAND_API URANDCinemaWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Bars 0 to 1: how far in they are. Shade: how black the whole picture is. */
	void Set(float Bars, const FString& Who, const FString& Words, float Shade, const FString& Title, const FString& Detail, float Lit);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	UPROPERTY() TObjectPtr<UBorder> Top;
	UPROPERTY() TObjectPtr<UBorder> Bottom;
	UPROPERTY() TObjectPtr<UTextBlock> Speaker;
	UPROPERTY() TObjectPtr<UTextBlock> Said;
	UPROPERTY() TObjectPtr<UImage> Black;
	UPROPERTY() TObjectPtr<UTextBlock> Heading;
	UPROPERTY() TObjectPtr<UTextBlock> Under;
};

/**
 * URANDCinema - takes the camera for a moment. A few shots with words under them and black bars
 * above and below; or a black card ("Three weeks later") behind which time goes by. He cannot
 * move or be hurt meanwhile, and E or Esc ends it.
 */
UCLASS(ClassGroup = "RAND")
class RAND_API URANDCinema : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDCinema();
	static URANDCinema* Get(const UObject* WorldContext);

	void Play(TArray<FRANDShot> InShots, TFunction<void()> InAfter = nullptr);
	/** Meanwhile runs once the picture is black. After runs when it is back. */
	void Card(const FString& InTitle, const FString& InDetail, TFunction<void()> InMeanwhile = nullptr, TFunction<void()> InAfter = nullptr, float Seconds = 3.6f);
	bool IsPlaying() const { return Shot != INDEX_NONE || CardFor > 0.0f; }
	/** To the end, with everything it was going to do done. */
	void Skip();
	/** Off at once and nothing done: a save is being loaded. */
	void Stop();

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	TArray<FRANDShot> Shots;
	int32 Shot = INDEX_NONE;
	float ShotAge = 0.0f, Bars = 0.0f;
	TFunction<void()> After;

	FString Title, Detail;
	float CardFor = 0.0f, CardAge = 0.0f;
	TFunction<void()> Meanwhile, AfterCard;

	UPROPERTY() TObjectPtr<ACameraActor> Camera;
	UPROPERTY() TObjectPtr<URANDCinemaWidget> Widget;
	bool bHolding = false, bWasInvulnerable = false;

	void Hold(bool bOn);
	void Aim();
	void EndShots();
	void EndCard();
	void Show();
};
