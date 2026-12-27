// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDProperty.generated.h"

class UStaticMeshComponent;

/** Broad category of a buyable property. */
UENUM(BlueprintType)
enum class ERANDPropertyType : uint8
{
	Residential	UMETA(DisplayName = "Residential"),
	Commercial	UMETA(DisplayName = "Commercial"),
	Industrial	UMETA(DisplayName = "Industrial"),
	Government	UMETA(DisplayName = "Government"),
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPropertyPurchased, AActor*, Buyer);

/**
 * ARANDProperty — a buyable building. Implements IInteractable: when unowned the
 * prompt reads "Buy Property R<price>"; once owned it reads "View Property".
 *
 * Purchase deducts the price from the buyer's economy and, on success, registers
 * the property as a Legitimate-tier FRANDBusiness in their business manager so
 * its rent flows as passive income.
 */
UCLASS()
class RAND_API ARANDProperty : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDProperty();

	// --- IInteractable ------------------------------------------------------

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	// --- Property data ------------------------------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Property")
	FString PropertyName = TEXT("Unnamed Property");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Property")
	ERANDPropertyType PropertyType = ERANDPropertyType::Residential;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Property")
	float PurchasePrice = 250000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Property")
	float MonthlyRentalIncome = 8000.0f;

	/** Rent per game hour. When 0, worked out from the monthly figure. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Property")
	float RentPerHour = 0.0f;

	float GetRentPerHour() const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Property")
	bool bIsOwned = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Property")
	FString OwnerName;

	/** Where the place to rest is, seen from the for-sale sign. The sign itself goes when it is his. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Property")
	FVector RestOffset = FVector::ZeroVector;

	/** Bare ground to build on (ARANDHomePlot): nowhere to rest until there is a bedroom. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Property")
	bool bPlot = false;
	/** The plot says where the bed is, if there is one. */
	void SetBed(bool bThere, const FVector& Where);

	/** Bought, sold off by a load, or as the map has it. Cars tagged with the property's name come with it. */
	void SetOwned(bool bHis);

	/** Where you walk up to it, whether or not the sign is still there. */
	FVector GetDoor() const { return HasActorBegunPlay() ? SignAt : GetActorLocation(); }

	/** Does he own the property of this name? */
	static bool IsHis(const UObject* WorldContext, const FString& Name);

	/** Fired once when the property is bought. */
	UPROPERTY(BlueprintAssignable, Category = "Property")
	FOnPropertyPurchased OnPurchased;

protected:
	virtual void BeginPlay() override;

private:
	/** What the sign says, for a property that has one. */
	UPROPERTY(VisibleAnywhere, Category = "Property") TObjectPtr<class UTextRenderComponent> Board;
	FVector SignAt = FVector::ZeroVector;
	bool bBed = true;

	/** Day and hour of the last rest: once an hour is enough. */
	int32 RestedAt = -1;

	UPROPERTY(VisibleAnywhere, Category = "Property", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> Mesh;
};
