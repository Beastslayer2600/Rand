// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IInteractable.h"
#include "RANDHomePlot.generated.h"

class UBoxComponent;
class UInstancedStaticMeshComponent;

/** One thing that can stand on a square of the plot. */
struct FRANDPiece
{
	TCHAR Code;
	const TCHAR* Name;
	const TCHAR* Line;
	float Price;
	FLinearColor Color;   // on the plan
	bool bIndoors;        // walls and a roof come with it
	bool bUpstairs;       // may stand on the floor above
};

/**
 * ARANDHomePlot — a piece of ground in Parktown, and whatever he builds on it.
 *
 * Ten squares by ten, four metres each, two floors. He says what goes on a square; the
 * walls, windows, doors, ceilings and roof follow from what stands next to what. The whole
 * house is boxes, one instanced mesh for each material, so it can be put up again from
 * the 200 letters that are saved. Row 0 is north.
 */
UCLASS()
class RAND_API ARANDHomePlot : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDHomePlot();
	static ARANDHomePlot* Get(const UObject* WorldContext);

	static constexpr int32 Side = 10;
	static constexpr int32 Floors = 2;
	static constexpr int32 Cells = Side * Side;
	static constexpr double Cell = 400.0;
	static constexpr double Out = 2340.0;
	static constexpr float Upper = 1.25f;
	static constexpr float Refund = 0.5f;
	static constexpr float CoatPrice = 6000.0f;

	static TConstArrayView<FRANDPiece> Pieces();
	static const FRANDPiece* Find(TCHAR Code);
	static const TCHAR* CoatName(int32 Index);
	static int32 NumCoats();
	static float PriceOf(const FRANDPiece& Piece, int32 Floor) { return Piece.Price * (Floor ? Upper : 1.0f); }

	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	/** Pays for it, or gives half back for '.', and says what happened. */
	bool Put(TCHAR Code, int32 Floor, int32 Square, FString& Said);
	bool Paint(int32 Index, FString& Said);
	TCHAR At(int32 Floor, int32 Square) const { return Plan[Floor * Cells + Square]; }
	int32 Count(TCHAR Code) const;

	const FString& GetPlan() const { return Plan; }
	int32 GetCoat() const { return Coat; }
	void Load(const FString& InPlan, int32 InCoat);
	/** While he is building: that floor with the lid off. -1 is the finished house. */
	void ShowFloor(int32 Floor) { Shown = Floor; Rebuild(); }

	bool IsInside(const FVector& Where) const;
	bool IsGarage(const FVector& Where) const;
	/** The middle of the floor of every garage. */
	TArray<FVector> GetGarages() const;
	FVector Middle(int32 Square) const;
	/** Just inside the gate: clear whatever he builds. */
	FVector GetEntrance() const;
	int32 GetNumBoxes() const;

protected:
	virtual void BeginPlay() override;

private:
	FString Plan;
	int32 Coat = 0, Shown = -1;
	UPROPERTY(VisibleAnywhere, Category = "Plot") TObjectPtr<UBoxComponent> Reach;
	UPROPERTY(VisibleAnywhere, Category = "Plot") TObjectPtr<class UTextRenderComponent> Board;
	UPROPERTY() TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> Parts;
	UPROPERTY() TArray<TObjectPtr<class UPointLightComponent>> Lamps;

	TCHAR Seen(int32 Floor, int32 X, int32 Y) const;
	bool Indoors(int32 Floor, int32 X, int32 Y) const;
	UInstancedStaticMeshComponent* Part(FName Mesh, FName Skin);
	void Box(FName Skin, double X0, double X1, double Y0, double Y1, double Z0, double Z1);
	void Wall(int32 Floor, int32 X, int32 Y, int32 Way, bool bDoor);
	void Rebuild();
	void MoveBed();
};
