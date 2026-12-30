// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RANDMinimapWidget.generated.h"

enum class ERANDTown : uint8;

/**
 * URANDMinimapWidget — the city from above, drawn, not photographed: blocks, streets, the
 * real footprints of the buildings, who and what is about, and the way to where he is going.
 *
 * Small it is round, in the corner of the screen, and turns with the camera. Full, inside
 * URANDMapWidget, north is up, the wheel zooms, dragging moves it, and a click picks a spot.
 */
UCLASS()
class RAND_API URANDMinimapWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** The big one. Set before it is first shown. */
	bool bFull = false;
	/** The place that is picked in the list beside it. */
	int32 Picked = INDEX_NONE;
	/** A click: on one of URANDNavigatorComponent::GetPlaces(), or on bare ground (INDEX_NONE). Right button: bClear. */
	TFunction<void(int32 Place, const FVector2D& World, bool bClear)> OnClicked;

	/** The whole city, with him somewhere in it. */
	void ResetView();
	void ZoomBy(float Factor, const FVector2D& AboutLocal);
	/** Where on the ground a point of the big map is. */
	FVector2D ToWorld(const FVector2D& Local) const;
	FVector2D ToLocal(const FVector2D& World) const;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	/** World centimetres to a pixel, what is in the middle, and which way is up. */
	float Scale = 120.0f, UpYaw = -90.0f;
	FVector2D Middle = FVector2D::ZeroVector, Extent = FVector2D(200.0, 200.0);
	bool bFitted = false;

	bool bPressed = false, bDragging = false;
	FVector2D PressedAt = FVector2D::ZeroVector, LastAt = FVector2D::ZeroVector;

	float FitScale() const;
	ERANDTown HisTown() const;
	void KeepInside();

	/** What stands in the city, once it has been looked at. */
	struct FFootprint { FBox2D Box; bool bHouse; };
	mutable TArray<FFootprint> Footprints;
	mutable TWeakObjectPtr<UWorld> Surveyed;
	void Survey() const;
};

/** The arrow of the next turn. */
UCLASS()
class RAND_API URANDTurnArrow : public UUserWidget
{
	GENERATED_BODY()

public:
	float Angle = 0.0f;
	FLinearColor Color = FLinearColor::White;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};
