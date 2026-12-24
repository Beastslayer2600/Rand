// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDCareerComponent.generated.h"

UENUM(BlueprintType)
enum class ERANDCareerStage : uint8
{
	Consultant		UMETA(DisplayName = "Consultant"),
	Player			UMETA(DisplayName = "Player"),
	Operator		UMETA(DisplayName = "Operator"),
	Untouchable		UMETA(DisplayName = "Untouchable"),
	TheCityIsYours	UMETA(DisplayName = "The City Is Yours"),
};

UENUM(BlueprintType)
enum class ERANDEnding : uint8
{
	None				UMETA(DisplayName = "None"),
	Legitimate			UMETA(DisplayName = "Stayed Clean"),
	StateCapture		UMETA(DisplayName = "The City Is Yours"),
	Destroyed			UMETA(DisplayName = "Burned"),
	InsideMan			UMETA(DisplayName = "The Inside Man"),
	RichOut				UMETA(DisplayName = "Got Out Rich"),
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCareerStageChanged, ERANDCareerStage, OldStage, ERANDCareerStage, NewStage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnCampaignEnded, ERANDEnding, Ending);

UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API URANDCareerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDCareerComponent();

	UFUNCTION(BlueprintPure, Category = "Career")
	ERANDCareerStage GetStage() const { return Stage; }

	UFUNCTION(BlueprintPure, Category = "Career")
	ERANDEnding GetEnding() const { return Ending; }

	/** What it takes to walk away and call it rich. */
	static constexpr float RichZAR = 500000.0f;

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsCampaignComplete() const { return Ending != ERANDEnding::None; }

	UFUNCTION(BlueprintPure, Category = "Career")
	bool IsDark() const { return bIsDark; }

	UFUNCTION(BlueprintCallable, Category = "Career")
	void SetStage(ERANDCareerStage NewStage);

	UFUNCTION(BlueprintCallable, Category = "Career")
	void ResolveEnding(ERANDEnding InEnding);

	UFUNCTION(BlueprintCallable, Category = "Career")
	bool GoDark();

	UFUNCTION(BlueprintCallable, Category = "Career")
	void ComeUpForAir();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Dark")
	float DarkCostZAR = 25000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Dark")
	int32 DarkDurationHours = 6;

	UPROPERTY(BlueprintAssignable, Category = "Career")
	FOnCareerStageChanged OnStageChanged;

	UPROPERTY(BlueprintAssignable, Category = "Career")
	FOnCampaignEnded OnCampaignEnded;

	void LoadState(ERANDCareerStage InStage, ERANDEnding InEnding);

	/** He has seen the ending screen; if he quit before it came up, loading shows it. */
	bool bEndingShown = false;

	/** How much of this he said yes to. Decides which ending he has earned. */
	int32 GetDirt() const { return Dirt; }
	void AddDirt(int32 Amount) { Dirt += Amount; }

	/** Off the grid until this day and hour; day 0 when he is not. For saves. */
	void GetDark(int32& OutDay, int32& OutHour) const { OutDay = bIsDark ? DarkUntilDay : 0; OutHour = DarkUntilHour; }
	void LoadLedger(int32 InDirt, int32 DarkDay, int32 DarkHour) { Dirt = InDirt; bIsDark = DarkDay > 0; DarkUntilDay = DarkDay; DarkUntilHour = DarkHour; }

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	ERANDCareerStage Stage = ERANDCareerStage::Consultant;

	UPROPERTY()
	ERANDEnding Ending = ERANDEnding::None;

	int32 Dirt = 0;
	bool bIsDark = false;
	int32 DarkUntilDay = 0;
	int32 DarkUntilHour = 0;

	UFUNCTION()
	void HandleHourPassed(int32 Day, int32 Hour);
};
