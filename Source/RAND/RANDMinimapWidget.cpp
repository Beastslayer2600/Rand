// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDMinimapWidget.h"
#include "RANDRoads.h"
#include "HealthComponent.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDGunman.h"
#include "RANDNavigator.h"
#include "RANDProperty.h"
#include "RANDTraffic.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	const FLinearColor VeldColor(0.012f, 0.013f, 0.010f), StreetColor(0.105f, 0.097f, 0.085f), BlockColor(0.030f, 0.028f, 0.025f), BuildingColor(0.060f, 0.055f, 0.048f),
		ParkColor(0.022f, 0.045f, 0.018f), LawnColor(0.024f, 0.040f, 0.018f), PersonColor(0.55f, 0.53f, 0.48f), PoliceColor(0.12f, 0.35f, 1.0f), DangerColor(1.0f, 0.06f, 0.04f),
		GuardColor(0.75f, 0.10f, 0.70f), TrafficColor(0.24f, 0.23f, 0.21f), HimColor(0.95f, 0.93f, 0.88f), ShopColor(0.30f, 0.62f, 0.85f);

	const FBox2D WholeCity = URANDCity::Bounds().ExpandBy(RANDStreets::RoadWidth * 0.5);
	const FBox2D Estate(FVector2D(-2400.0, 14700.0), FVector2D(9600.0, 25000.0));
	/** As close as the big map goes, and how close it has to be before every place gets its name. Centimetres to a pixel. */
	constexpr float ClosestZoom = 13.0f, NamesFrom = 62.0f;

	/** Filled shapes, cut off at the edge of the map and sent to the screen in one go. */
	struct FInk
	{
		const FSlateRenderTransform& Transform;
		const TArray<FVector2D>& Edge;
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		float Opacity = 1.0f;

		void Fill(TArray<FVector2D, TInlineAllocator<48>> Shape, const FLinearColor& Color)
		{
			// Sutherland and Hodgman: one side of the edge at a time. The edge runs clockwise on the screen.
			for (int32 e = 0; e < Edge.Num() && Shape.Num() > 2; ++e)
			{
				const FVector2D A = Edge[e], Side = Edge[(e + 1) % Edge.Num()] - A;
				const auto In = [&](const FVector2D& P) { return FVector2D::CrossProduct(Side, P - A); };
				bool bAll = true;
				for (const FVector2D& P : Shape) if (In(P) < 0.0) { bAll = false; break; }
				if (bAll) continue;
				TArray<FVector2D, TInlineAllocator<48>> Kept;
				for (int32 i = 0; i < Shape.Num(); ++i)
				{
					const FVector2D P = Shape[i], Q = Shape[(i + 1) % Shape.Num()];
					const double DP = In(P), DQ = In(Q);
					if (DP >= 0.0) Kept.Add(P);
					if ((DP >= 0.0) != (DQ >= 0.0)) Kept.Add(P + (Q - P) * (DP / (DP - DQ)));
				}
				Shape = MoveTemp(Kept);
			}
			if (Shape.Num() < 3) return;
			const FColor Paint = Color.CopyWithNewOpacity(Color.A * Opacity).ToFColor(true);
			const SlateIndex First = static_cast<SlateIndex>(Vertices.Num());
			for (const FVector2D& P : Shape) Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, FVector2f(P), FVector2f(0.5f, 0.5f), Paint));
			for (int32 i = 2; i < Shape.Num(); ++i) Indices.Append({ First, static_cast<SlateIndex>(First + i - 1), static_cast<SlateIndex>(First + i) });
		}

		void Stroke(const FVector2D& A, const FVector2D& B, double Width, const FLinearColor& Color)
		{
			const FVector2D Way = (B - A).GetSafeNormal() * Width * 0.5, Off(-Way.Y, Way.X);
			if (Way.IsNearlyZero()) return;
			Fill({ A + Off, B + Off, B - Off, A - Off }, Color);
		}

		void Dot(const FVector2D& At, double Radius, const FLinearColor& Color, int32 Sides = 12)
		{
			TArray<FVector2D, TInlineAllocator<48>> Shape;
			for (int32 i = 0; i < Sides; ++i) Shape.Add(At + FVector2D(FMath::Cos(UE_TWO_PI * i / Sides), FMath::Sin(UE_TWO_PI * i / Sides)) * Radius);
			Fill(MoveTemp(Shape), Color);
		}

		/** A shape given in units of Size, turned clockwise. */
		void Shape(const FVector2D& At, double Size, float Degrees, std::initializer_list<FVector2D> Points, const FLinearColor& Color)
		{
			TArray<FVector2D, TInlineAllocator<48>> Out;
			for (const FVector2D& P : Points) Out.Add(At + (P * Size).GetRotated(Degrees));
			Fill(MoveTemp(Out), Color);
		}

		void Send(FSlateWindowElementList& Out, int32 Layer)
		{
			if (Indices.Num() > 0)
			{
				const FSlateResourceHandle White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
				FSlateDrawElement::MakeCustomVerts(Out, Layer, White, Vertices, Indices, nullptr, 0, 0);
			}
			Vertices.Reset();
			Indices.Reset();
		}
	};

	/** A dark disc with something on it that says what the place is. */
	void DrawPlace(FInk& Ink, const FVector2D& At, ERANDPlace Kind, double Size, bool bPicked)
	{
		FLinearColor Color = RANDUI::Paper;
		switch (Kind)
		{
		case ERANDPlace::Story:   Color = RANDUI::Gold; break;
		case ERANDPlace::Side:    Color = RANDUI::Good; break;
		case ERANDPlace::Home:    Color = RANDUI::Gold; break;
		case ERANDPlace::ForSale: Color = RANDUI::Dim; break;
		case ERANDPlace::Danger: case ERANDPlace::Theirs: Color = DangerColor; break;
		case ERANDPlace::Ours:    Color = RANDUI::Gold; break;
		case ERANDPlace::Food: case ERANDPlace::Medic: case ERANDPlace::Clothes: case ERANDPlace::Workshop: case ERANDPlace::Dealer: case ERANDPlace::Petrol: Color = ShopColor; break;
		default: break;
		}
		if (bPicked) Ink.Dot(At, Size * 1.75, HimColor, 24);
		Ink.Dot(At, Size * 1.5, FLinearColor(0.006f, 0.006f, 0.005f), 24);
		switch (Kind)
		{
		case ERANDPlace::Story:
		case ERANDPlace::Side:
			Ink.Shape(At, Size, 0.0f, { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) }, Color);
			break;
		case ERANDPlace::Home:
		case ERANDPlace::ForSale:
			Ink.Shape(At, Size, 0.0f, { FVector2D(0, -1), FVector2D(1.05, -0.05), FVector2D(-1.05, -0.05) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.72, -0.05), FVector2D(0.72, -0.05), FVector2D(0.72, 0.8), FVector2D(-0.72, 0.8) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.2, 0.25), FVector2D(0.2, 0.25), FVector2D(0.2, 0.8), FVector2D(-0.2, 0.8) }, FLinearColor(0.006f, 0.006f, 0.005f));
			break;
		case ERANDPlace::Guns:
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.9, -0.55), FVector2D(0.95, -0.55), FVector2D(0.95, -0.1), FVector2D(-0.9, -0.1) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.85, -0.1), FVector2D(-0.3, -0.1), FVector2D(-0.45, 0.8), FVector2D(-1.0, 0.8) }, Color);
			break;
		case ERANDPlace::Taxi:
		case ERANDPlace::Car:
		case ERANDPlace::Dealer:
			Ink.Shape(At, Size, 0.0f, { FVector2D(-1, -0.1), FVector2D(1, -0.1), FVector2D(1, 0.45), FVector2D(-1, 0.45) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(Kind == ERANDPlace::Taxi ? -0.9 : -0.5, -0.65), FVector2D(0.45, -0.65), FVector2D(0.7, -0.1), FVector2D(Kind == ERANDPlace::Taxi ? -0.95 : -0.75, -0.1) }, Color);
			Ink.Dot(At + FVector2D(-0.55, 0.5) * Size, Size * 0.26, Color, 10);
			Ink.Dot(At + FVector2D(0.55, 0.5) * Size, Size * 0.26, Color, 10);
			break;
		case ERANDPlace::Danger:
			Ink.Shape(At, Size, 45.0f, { FVector2D(-1, -0.24), FVector2D(1, -0.24), FVector2D(1, 0.24), FVector2D(-1, 0.24) }, Color);
			Ink.Shape(At, Size, -45.0f, { FVector2D(-1, -0.24), FVector2D(1, -0.24), FVector2D(1, 0.24), FVector2D(-1, 0.24) }, Color);
			break;
		case ERANDPlace::Ours: // a flag
		case ERANDPlace::Theirs:
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.65, -0.95), FVector2D(-0.4, -0.95), FVector2D(-0.4, 0.95), FVector2D(-0.65, 0.95) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.4, -0.95), FVector2D(0.9, -0.45), FVector2D(-0.4, 0.1) }, Color);
			break;
		case ERANDPlace::Sight: // an eye
			Ink.Shape(At, Size, 0.0f, { FVector2D(-1.0, 0.0), FVector2D(0.0, -0.6), FVector2D(1.0, 0.0), FVector2D(0.0, 0.6) }, Color);
			Ink.Dot(At, Size * 0.3, FLinearColor(0.006f, 0.006f, 0.005f), 12);
			break;
		case ERANDPlace::Petrol: // a pump
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.7, -0.9), FVector2D(0.25, -0.9), FVector2D(0.25, 0.9), FVector2D(-0.7, 0.9) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.5, -0.65), FVector2D(0.05, -0.65), FVector2D(0.05, -0.15), FVector2D(-0.5, -0.15) }, FLinearColor(0.006f, 0.006f, 0.005f));
			Ink.Stroke(At + FVector2D(0.3, 0.3) * Size, At + FVector2D(0.75, 0.3) * Size, Size * 0.18, Color);
			Ink.Stroke(At + FVector2D(0.75, 0.35) * Size, At + FVector2D(0.75, -0.55) * Size, Size * 0.18, Color);
			break;
		case ERANDPlace::Food: // a basket
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.95, -0.15), FVector2D(0.95, -0.15), FVector2D(0.65, 0.8), FVector2D(-0.65, 0.8) }, Color);
			Ink.Stroke(At + FVector2D(-0.6, -0.1) * Size, At + FVector2D(-0.25, -0.85) * Size, Size * 0.24, Color);
			Ink.Stroke(At + FVector2D(0.6, -0.1) * Size, At + FVector2D(0.25, -0.85) * Size, Size * 0.24, Color);
			Ink.Stroke(At + FVector2D(-0.3, -0.8) * Size, At + FVector2D(0.3, -0.8) * Size, Size * 0.24, Color);
			break;
		case ERANDPlace::Medic:
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.3, -0.9), FVector2D(0.3, -0.9), FVector2D(0.3, 0.9), FVector2D(-0.3, 0.9) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.9, -0.3), FVector2D(0.9, -0.3), FVector2D(0.9, 0.3), FVector2D(-0.9, 0.3) }, Color);
			break;
		case ERANDPlace::Clothes: // a shirt
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.5, -0.7), FVector2D(0.5, -0.7), FVector2D(0.5, 0.85), FVector2D(-0.5, 0.85) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.5, -0.7), FVector2D(-0.4, 0.0), FVector2D(-0.8, 0.15), FVector2D(-1.05, -0.35) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(0.5, -0.7), FVector2D(1.05, -0.35), FVector2D(0.8, 0.15), FVector2D(0.4, 0.0) }, Color);
			break;
		case ERANDPlace::Workshop: // a spanner
			Ink.Shape(At, Size, 45.0f, { FVector2D(-0.2, -0.5), FVector2D(0.2, -0.5), FVector2D(0.2, 1.0), FVector2D(-0.2, 1.0) }, Color);
			Ink.Shape(At, Size, 45.0f, { FVector2D(-0.55, -1.05), FVector2D(-0.2, -1.05), FVector2D(-0.2, -0.3), FVector2D(-0.55, -0.45) }, Color);
			Ink.Shape(At, Size, 45.0f, { FVector2D(0.2, -1.05), FVector2D(0.55, -1.05), FVector2D(0.55, -0.45), FVector2D(0.2, -0.3) }, Color);
			break;
		case ERANDPlace::Park:
			Ink.Dot(At + FVector2D(0.0, -0.25) * Size, Size * 0.65, Color, 14);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.13, 0.2), FVector2D(0.13, 0.2), FVector2D(0.13, 0.95), FVector2D(-0.13, 0.95) }, Color);
			break;
		default: // columns under a roof
			Ink.Shape(At, Size, 0.0f, { FVector2D(0, -0.95), FVector2D(0.95, -0.4), FVector2D(-0.95, -0.4) }, Color);
			for (const double X : { -0.62, 0.0, 0.62 }) Ink.Shape(At + FVector2D(X * Size, 0.0), Size, 0.0f, { FVector2D(-0.13, -0.25), FVector2D(0.13, -0.25), FVector2D(0.13, 0.55), FVector2D(-0.13, 0.55) }, Color);
			Ink.Shape(At, Size, 0.0f, { FVector2D(-0.95, 0.6), FVector2D(0.95, 0.6), FVector2D(0.95, 0.82), FVector2D(-0.95, 0.82) }, Color);
			break;
		}
	}

	/** A pin with its point on the spot. */
	void DrawPin(FInk& Ink, const FVector2D& At, double Size, const FLinearColor& Color)
	{
		const FVector2D Head = At - FVector2D(0.0, Size * 1.7);
		Ink.Dot(Head, Size * 1.2, FLinearColor(0.006f, 0.006f, 0.005f), 20);
		Ink.Shape(At, Size, 0.0f, { FVector2D(-0.85, -1.35), FVector2D(0.85, -1.35), FVector2D(0.0, 0.0) }, Color);
		Ink.Dot(Head, Size, Color, 20);
		Ink.Dot(Head, Size * 0.4, FLinearColor(0.006f, 0.006f, 0.005f), 12);
	}

	void Write(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FString& Words, const FVector2D& At, float Size, const FLinearColor& Color, float Degrees = 0.0f, bool bShadow = true)
	{
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", Size);
		const FVector2f Room(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Words, Font));
		const auto Put = [&](const FVector2D& Where, const FLinearColor& Paint)
		{
			const FSlateLayoutTransform Move(FVector2f(Where) - Room * 0.5f);
			const FPaintGeometry Place = FMath::IsNearlyZero(Degrees) ? Geometry.ToPaintGeometry(Room, Move)
				: Geometry.ToPaintGeometry(Room, Move, FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(Degrees))), FVector2f(0.5f, 0.5f));
			FSlateDrawElement::MakeText(Out, Layer, Place, Words, Font, ESlateDrawEffect::None, Paint);
		};
		if (bShadow) Put(At + FVector2D(1.0, 1.0), FLinearColor(0.0f, 0.0f, 0.0f, 0.85f * Color.A));
		Put(At, Color);
	}
}

// --- Looking at it -------------------------------------------------------------

/** Whatever stands on the ground of the city, from above. All of it is square to the streets. */
void URANDMinimapWidget::Survey() const
{
	if (Surveyed == GetWorld()) return;
	Surveyed = GetWorld();
	Footprints.Reset();
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMeshComponent* Body = It->GetStaticMeshComponent();
		const UStaticMesh* Mesh = Body ? Body->GetStaticMesh() : nullptr;
		if (!Mesh || It->IsHidden()) continue;
		const FString Name = Mesh->GetName();
		const bool bBuilding = Name.StartsWith(TEXT("SM_")) && Mesh->GetPathName().Contains(TEXT("/City/Meshes/"));
		const bool bHouse = Name == TEXT("SM_House");
		const FBox Box = Body->Bounds.GetBox();
		const FVector Size = Box.GetSize();
		const bool bBox = Name == TEXT("Cube") && Size.Z > 180.0 && Box.Min.Z < 60.0 && FMath::Min(Size.X, Size.Y) > 150.0 && FMath::Max(Size.X, Size.Y) < 2000.0; // a container
		if (!bBuilding && !bHouse && !bBox) continue;
		const FBox2D Flat(FVector2D(Box.Min), FVector2D(Box.Max));
		if (!WholeCity.IsInside(Flat.GetCenter())) continue;
		Footprints.Add({ Flat, bHouse });
	}
}

/** The town he is in, corner to corner. */
float URANDMinimapWidget::FitScale() const
{
	const FVector2D Size = FRANDRoads::Reach(HisTown()) * 2.0;
	return static_cast<float>(FMath::Max((Size.Y + 1500.0) / FMath::Max(Extent.Y, 1.0), (Size.X + 1500.0) / FMath::Max(Extent.X, 1.0)));
}

ERANDTown URANDMinimapWidget::HisTown() const
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const FVector2D At(Him && Him->GetVehicle() ? Him->GetVehicle()->GetActorLocation() : Him ? Him->GetActorLocation() : FVector::ZeroVector);
	ERANDTown Best = ERANDTown::Joburg;
	for (const ERANDTown Town : { ERANDTown::Sandton, ERANDTown::Centurion }) if (FVector2D::Distance(FRANDRoads::Middle(Town), At) < FVector2D::Distance(FRANDRoads::Middle(Best), At)) Best = Town;
	return Best;
}

void URANDMinimapWidget::ResetView() { bFitted = bPressed = bDragging = false; }

void URANDMinimapWidget::KeepInside()
{
	Scale = FMath::Clamp(Scale, ClosestZoom, FitScale() * 7.0f);
	const FVector2D Half = Extent * 0.5 * Scale;
	FBox2D All = WholeCity.ExpandBy(750.0);
	for (const ERANDTown Town : { ERANDTown::Sandton, ERANDTown::Centurion }) { All += FRANDRoads::Middle(Town) - FRANDRoads::Reach(Town); All += FRANDRoads::Middle(Town) + FRANDRoads::Reach(Town); }
	for (int32 i = 0; i < 2; ++i)
	{
		const double Low = All.Min[i] + Half[i], High = All.Max[i] - Half[i];
		Middle[i] = Low > High ? (Low + High) * 0.5 : FMath::Clamp(Middle[i], Low, High);
	}
}

void URANDMinimapWidget::ZoomBy(float Factor, const FVector2D& AboutLocal)
{
	const FVector2D Under = ToWorld(AboutLocal);
	Scale = FMath::Clamp(Scale * Factor, ClosestZoom, FitScale() * 7.0f);
	Middle += Under - ToWorld(AboutLocal);
	KeepInside();
}

FVector2D URANDMinimapWidget::ToLocal(const FVector2D& World) const
{
	const FVector2D Up(FMath::Cos(FMath::DegreesToRadians(UpYaw)), FMath::Sin(FMath::DegreesToRadians(UpYaw))), Right(-Up.Y, Up.X), Rel = (World - Middle) / Scale;
	return Extent * 0.5 + FVector2D(Rel | Right, -(Rel | Up));
}

FVector2D URANDMinimapWidget::ToWorld(const FVector2D& Local) const
{
	const FVector2D Up(FMath::Cos(FMath::DegreesToRadians(UpYaw)), FMath::Sin(FMath::DegreesToRadians(UpYaw))), Right(-Up.Y, Up.X), Rel = (Local - Extent * 0.5) * Scale;
	return Middle + Right * Rel.X - Up * Rel.Y;
}

void URANDMinimapWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Extent = FVector2D(MyGeometry.GetLocalSize());
	if (bFull)
	{
		UpYaw = -90.0f; // north
		if (!bFitted && Extent.X > 10.0)
		{
			bFitted = true;
			Scale = FitScale();
			Middle = FRANDRoads::Middle(HisTown());
		}
		KeepInside();
		return;
	}
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const APlayerController* PC = GetOwningPlayer();
	if (!Him || !PC || !PC->PlayerCameraManager) return;
	const ARANDVehicle* Car = Him->GetVehicle();
	Middle = FVector2D(Car ? Car->GetActorLocation() : Him->GetActorLocation());
	UpYaw = PC->PlayerCameraManager->GetCameraRotation().Yaw;
	// Further out in a car, and further still at speed.
	const float Want = Car ? FMath::GetMappedRangeValueClamped(FVector2f(20.0f, 110.0f), FVector2f(68.0f, 110.0f), Car->GetSpeedKmh()) : 48.0f;
	Scale = bFitted ? FMath::FInterpTo(Scale, Want, InDeltaTime, 2.0f) : Want;
	bFitted = true;
}

int32 URANDMinimapWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled) + 1;
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	if (!Him || !Navigator || !GetWorld()) return Layer;
	Survey();

	const FVector2D Centre = Extent * 0.5;
	const double Radius = Extent.X * 0.5;
	TArray<FVector2D> Edge;
	if (bFull) Edge = { FVector2D::ZeroVector, FVector2D(Extent.X, 0.0), Extent, FVector2D(0.0, Extent.Y) };
	else for (int32 i = 0; i < 48; ++i) Edge.Add(Centre + FVector2D(FMath::Cos(UE_TWO_PI * i / 48), FMath::Sin(UE_TWO_PI * i / 48)) * Radius);
	const FSlateRenderTransform Transform = AllottedGeometry.ToPaintGeometry().GetAccumulatedRenderTransform();
	FInk Ink{ Transform, Edge };
	const auto Ground = [&](const FBox2D& Box, const FLinearColor& Color)
	{
		Ink.Fill({ ToLocal(Box.Min), ToLocal(FVector2D(Box.Max.X, Box.Min.Y)), ToLocal(Box.Max), ToLocal(FVector2D(Box.Min.X, Box.Max.Y)) }, Color);
	};

	// The ground.
	Ink.Opacity = bFull ? 1.0f : 0.88f;
	Ink.Fill(TArray<FVector2D, TInlineAllocator<48>>(Edge), VeldColor);
	Ground(WholeCity, StreetColor);
	// Anything within the round map or the window; the ink cuts it to shape.
	const double Reach = Extent.Size() * 0.5 * Scale;
	static const TArray<FVector4> Blocks = URANDCity::Blocks();
	for (const FVector4& B : Blocks)
	{
		const FBox2D Block(FVector2D(B.X, B.Y), FVector2D(B.Z, B.W));
		if (FVector2D::Distance(Block.GetClosestPointTo(Middle), Middle) > Reach) continue;
		// The little park of Marshalltown, and the big one up north.
		const bool bPark = Block.IsInside(FVector2D(7200.0, -7200.0)) || Block.IsInside(FVector2D(10800.0, -25200.0));
		Ground(Block, bPark ? ParkColor : BlockColor);
	}
	Ground(Estate, LawnColor);
	Ground(FBox2D(FVector2D(RANDStreets::DriveX - 540.0, 11600.0), FVector2D(RANDStreets::DriveX + 540.0, 17500.0)), StreetColor);
	Ground(FBox2D(FVector2D(1200.0, 16000.0), FVector2D(5200.0, 18950.0)), StreetColor);
	for (const FFootprint& One : Footprints)
	{
		if (FVector2D::Distance(One.Box.GetCenter(), Middle) > Reach + One.Box.GetExtent().Size()) continue;
		Ground(One.Box, One.bHouse ? BuildingColor * 1.9f : BuildingColor);
	}
	Ink.Opacity = 1.0f;

	// The other towns, and the road between them: streets drawn on plain ground.
	const FRANDRoads& Net = FRANDRoads::Get();
	Ink.Opacity = bFull ? 1.0f : 0.88f;
	for (const ERANDTown Town : { ERANDTown::Sandton, ERANDTown::Centurion })
	{
		const FBox2D Box(FRANDRoads::Middle(Town) - FRANDRoads::Reach(Town), FRANDRoads::Middle(Town) + FRANDRoads::Reach(Town));
		if (FVector2D::Distance(Box.GetClosestPointTo(Middle), Middle) < Reach) Ground(Box, BlockColor);
	}
	TArray<int32> Shown;
	Net.Near(Middle, Reach, Shown);
	Shown.RemoveAll([&Net](int32 Id) { return FRANDRoads::TownAt(Net.Junctions[Net.Roads[Id].A].At) == ERANDTown::Joburg && FRANDRoads::TownAt(Net.Junctions[Net.Roads[Id].B].At) == ERANDTown::Joburg; });
	Shown.Sort([&Net](int32 A, int32 B) { return Net.Roads[A].Half < Net.Roads[B].Half; });
	for (const int32 Id : Shown)
	{
		const FRANDRoad& R = Net.Roads[Id];
		const double Wide = FMath::Max(R.Half * 2.0 / Scale, R.Kind == ERANDRoad::Highway ? 2.4 : 1.0);
		const FLinearColor Tar = R.Kind == ERANDRoad::Highway ? StreetColor * 1.7f : StreetColor;
		FVector2D Last = ToLocal(R.Line[0]);
		for (int32 i = 1; i < R.Line.Num(); ++i)
		{
			const FVector2D Next = ToLocal(R.Line[i]);
			Ink.Stroke(Last, Next, Wide, Tar);
			if (Wide > 3.0) Ink.Dot(Next, Wide * 0.5, Tar, 10);
			Last = Next;
		}
	}
	Ink.Opacity = 1.0f;

	// The way there.
	FVector Goal;
	FString GoalName;
	FLinearColor GoalColor = RANDUI::Gold;
	const bool bGoal = Navigator->GetGoal(Goal, GoalName, GoalColor);
	const FVector At = Him->GetVehicle() ? Him->GetVehicle()->GetActorLocation() : Him->GetActorLocation();
	TArray<FVector2D> Way = Navigator->GetRoute();
	if (Way.Num() > 1)
	{
		Way[0] = FVector2D(At);
		const double Wide = bFull ? 6.0 : 7.0;
		for (int32 i = 1; i < Way.Num(); ++i)
		{
			// Across the pavement at either end it is a thinner line: there is no street there.
			const bool bOff = i == Way.Num() - 1 && Way.Num() > 2;
			const FVector2D A = ToLocal(Way[i - 1]), B = ToLocal(Way[i]);
			Ink.Stroke(A, B, bOff ? Wide * 0.5 : Wide, GoalColor);
			if (!bOff) Ink.Dot(B, Wide * 0.5, GoalColor, 10);
		}
	}
	Ink.Send(OutDrawElements, Layer++);

	if (bFull)
	{
		// Names on the streets, in the middle of a block, and again once there is room for the same name twice.
		using Streets = URANDCity;
		const float Size = FMath::Clamp(520.0f / Scale, 8.0f, 15.0f);
		const FLinearColor Faint = RANDUI::Paper.CopyWithNewOpacity(0.75f);
		for (const bool bAcross : { true, false }) for (int32 Line = 0; Line < RANDStreets::N; ++Line)
		{
			double Last = -DBL_MAX;
			for (int32 k = Line % 2; k < RANDStreets::N - 1; ++k) // neighbours start one block apart, so the names do not stand in a row
			{
				if (!Streets::HasPiece(bAcross, bAcross ? k : Line, bAcross ? Line : k)) continue;
				const double Along = bAcross ? (RANDStreets::X[k] + RANDStreets::X[k + 1]) * 0.5 : (RANDStreets::Y[k] + RANDStreets::Y[k + 1]) * 0.5;
				const FVector2D Spot = ToLocal(bAcross ? FVector2D(Along, RANDStreets::Y[Line]) : FVector2D(RANDStreets::X[Line], Along));
				if ((Along - Last) / Scale < 300.0 || Spot.X < 40.0 || Spot.Y < 40.0 || Spot.X > Extent.X - 40.0 || Spot.Y > Extent.Y - 40.0) continue;
				Last = Along;
				Write(OutDrawElements, Layer, AllottedGeometry, Streets::StreetName(bAcross, Line), Spot, Size, Faint, bAcross ? 0.0f : -90.0f);
			}
		}
		// The new towns' names lie along their streets, wherever those run.
		TSet<FString> Said;
		for (int32 k = Shown.Num() - 1; k >= 0; --k)
		{
			const FRANDRoad& R = Net.Roads[Shown[k]];
			if (R.Length / Scale < 90.0 || Said.Contains(R.Name)) continue;
			FVector2D Course;
			const FVector2D Spot = ToLocal(Net.PointAt(Shown[k], R.Length * 0.5, &Course));
			if (Spot.X < 40.0 || Spot.Y < 40.0 || Spot.X > Extent.X - 40.0 || Spot.Y > Extent.Y - 40.0) continue;
			Said.Add(R.Name);
			if (Course.X < 0.0) Course = -Course;
			Write(OutDrawElements, Layer, AllottedGeometry, R.Name, Spot, Size, Faint, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Course.Y, Course.X))));
		}
		// And the parts of town, from far enough away.
		if (Scale > NamesFrom)
		{
			static const TPair<ERANDArea, FVector2D> Parts[] = { { ERANDArea::Marshalltown, FVector2D(0, 0) }, { ERANDArea::Braamfontein, FVector2D(0, -18000) }, { ERANDArea::Hillbrow, FVector2D(26000, -12000) },
				{ ERANDArea::Maboneng, FVector2D(27000, 15000) }, { ERANDArea::Fordsburg, FVector2D(-29000, -3500) }, { ERANDArea::Parktown, FVector2D(-22000, -34000) }, { ERANDArea::CityDeep, FVector2D(-26000, 22500) },
				{ ERANDArea::Sandton, FRANDRoads::Middle(ERANDTown::Sandton) }, { ERANDArea::Centurion, FRANDRoads::Middle(ERANDTown::Centurion) } };
			for (const TPair<ERANDArea, FVector2D>& Part : Parts) Write(OutDrawElements, Layer + 1, AllottedGeometry, URANDCity::AreaName(Part.Key).ToUpper(), ToLocal(Part.Value), 17.0f, RANDUI::Gold.CopyWithNewOpacity(0.85f));
		}
		Layer += 2;
	}

	// Where they are looking for him, while they are looking.
	const UWantedComponent* Heat = Him->GetWantedComponent();
	const bool bChased = Heat->IsChased(), bSeen = Heat->IsSeen();
	const double Beat = FMath::Frac(GetWorld()->GetTimeSeconds() * 1.6);
	if (bChased && !bSeen)
	{
		const FVector2D Known(Heat->GetLastKnown());
		const double Wide = Heat->GetSearchRadius();
		FVector2D Last = ToLocal(Known + FVector2D(Wide, 0.0));
		for (int32 i = 1; i <= 72; ++i)
		{
			const FVector2D Next = ToLocal(Known + FVector2D(FMath::Cos(UE_TWO_PI * i / 72), FMath::Sin(UE_TWO_PI * i / 72)) * Wide);
			Ink.Stroke(Last, Next, bFull ? 3.0 : 3.5, PoliceColor.CopyWithNewOpacity(0.85f));
			Last = Next;
		}
	}

	// Who is about.
	const double Dot = bFull ? 3.0 : 3.2;
	const auto Near = [&](const AActor* Who) { return FVector2D::Distance(FVector2D(Who->GetActorLocation()), Middle) < Reach; };
	if (!bFull)
	{
		const auto Cars = [&](const AActor* Who)
		{
			if (!Near(Who)) return;
			const FVector2D Nose(Who->GetActorForwardVector()), Mid(Who->GetActorLocation());
			Ink.Stroke(ToLocal(Mid - Nose * 230.0), ToLocal(Mid + Nose * 230.0), FMath::Max(190.0 / Scale, 2.5), TrafficColor * 1.6f);
		};
		for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (!It->IsOccupied()) Cars(*It);
		for (TActorIterator<ARANDTaxi> It(GetWorld()); It; ++It) Cars(*It);
		for (TActorIterator<ARANDTrafficCar> It(GetWorld()); It; ++It) if (!It->bParked) Cars(*It);
	}
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
	{
		if (!It->IsDriven() || !Near(*It)) continue;
		// Police: blue, and white on every other beat while the lights are on.
		const FVector2D Nose(It->GetActorForwardVector()), Mid(It->GetActorLocation());
		Ink.Stroke(ToLocal(Mid - Nose * 250.0), ToLocal(Mid + Nose * 250.0), FMath::Max(230.0 / Scale, 4.5), It->IsSirenOn() && Beat < 0.5 ? FLinearColor(0.75f, 0.85f, 1.0f) : PoliceColor);
	}
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
	{
		if (!Near(*It) || It->GetHealthComponent()->IsDead()) continue;
		// Red has a gun out for him; purple guards something and would rather he left.
		const bool bDanger = It->IsHostile() || (It->GetGunman() && It->GetGunman()->IsOut());
		const bool bPolice = It->NPCType == ENPCType::Police, bGuard = It->Leash > 0.0f;
		if (bFull && !bDanger && !bPolice) continue;
		Ink.Dot(ToLocal(FVector2D(It->GetActorLocation())), bDanger || bPolice || bGuard ? Dot * 1.3 : Dot * 0.8, bDanger ? DangerColor : bGuard ? GuardColor : bPolice ? PoliceColor : PersonColor);
	}

	// Places. On the small map what matters stays on the rim when it is further off.
	const TArray<FRANDPlace> Places = Navigator->GetPlaces();
	const auto Pin = [&](FVector2D P, double Margin)
	{
		const FVector2D Off = P - Centre;
		return !bFull && Off.Size() > Radius - Margin ? Centre + Off.GetSafeNormal() * (Radius - Margin) : P;
	};
	for (int32 Pass = 0; Pass < 2; ++Pass) for (int32 i = Places.Num() - 1; i >= 0; --i)
	{
		if ((i == Picked) != (Pass == 1)) continue;
		const FRANDPlace& Place = Places[i];
		const bool bKeep = Place.Kind == ERANDPlace::Story || Place.Kind == ERANDPlace::Side || Place.Kind == ERANDPlace::Home;
		FVector2D P = ToLocal(FVector2D(Place.At));
		if (!bFull && !bKeep && FVector2D::Distance(P, Centre) > Radius - 10.0) continue;
		if (!bFull && Place.Kind == ERANDPlace::Home && Place.Property.IsValid() && Place.Property->RestOffset.IsZero() && FVector2D::Distance(P, Centre) > Radius - 10.0) continue; // one house on the rim is enough
		DrawPlace(Ink, Pin(P, 11.0), Place.Kind, bFull ? 9.0 : 6.5, bFull && i == Picked);
	}
	if (Navigator->HasWaypoint()) DrawPin(Ink, Pin(ToLocal(FVector2D(Navigator->GetWaypoint())), 14.0) + FVector2D(0.0, bFull ? 0.0 : 4.0), bFull ? 9.0 : 6.0, URANDNavigatorComponent::WaypointColor);

	// Him: which way his feet or his bonnet point.
	const float Yaw = Him->GetVehicle() ? Him->GetVehicle()->GetActorRotation().Yaw : Him->GetActorRotation().Yaw;
	const FVector2D Here = ToLocal(FVector2D(At));
	for (const bool bShadow : { true, false })
	{
		Ink.Shape(Here, (bFull ? 11.0 : 9.0) + (bShadow ? 3.0 : 0.0), Yaw - UpYaw, { FVector2D(0, -1), FVector2D(0.72, 0.8), FVector2D(0, 0.42) }, bShadow ? FLinearColor(0.0f, 0.0f, 0.0f, 0.8f) : HimColor);
		Ink.Shape(Here, (bFull ? 11.0 : 9.0) + (bShadow ? 3.0 : 0.0), Yaw - UpYaw, { FVector2D(0, -1), FVector2D(0, 0.42), FVector2D(-0.72, 0.8) }, bShadow ? FLinearColor(0.0f, 0.0f, 0.0f, 0.8f) : HimColor * 0.8f);
	}
	Ink.Send(OutDrawElements, Layer++);

	if (bFull)
	{
		TArray<FVector2D> Written;
		for (int32 i = 0; i < Places.Num(); ++i)
		{
			// Names next to them only once there is room, or for the one he picked and the ones he lives in.
			const bool bAlways = i == Picked || Places[i].Kind == ERANDPlace::Home || (Places[i].Property.IsValid() && !Places[i].Property->RestOffset.IsZero()) || Places[i].Kind == ERANDPlace::Story;
			if (!bAlways && Scale > NamesFrom) continue;
			// Two on one spot: the first one is what he is there for.
			const FVector2D Spot = ToLocal(FVector2D(Places[i].At)) + FVector2D(0.0, 24.0);
			if (Written.ContainsByPredicate([&Spot](const FVector2D& W) { return FMath::Abs(W.X - Spot.X) < 70.0 && FMath::Abs(W.Y - Spot.Y) < 13.0; })) continue;
			Written.Add(Spot);
			Write(OutDrawElements, Layer, AllottedGeometry, Places[i].Name, Spot, 10.0f, i == Picked ? RANDUI::Gold : RANDUI::Paper);
		}
		return Layer + 1;
	}

	// A rim to hide the cut edge, and north on it.
	TArray<FVector2f> Rim;
	for (int32 i = 0; i <= 64; ++i) Rim.Add(FVector2f(Centre + FVector2D(FMath::Cos(UE_TWO_PI * i / 64), FMath::Sin(UE_TWO_PI * i / 64)) * (Radius - 0.5)));
	FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), MoveTemp(Rim), ESlateDrawEffect::None, FLinearColor(0.02f, 0.018f, 0.015f, 1.0f), true, 3.0f);
	if (bChased)
	{
		// Red and blue in turn while they have him; once they do not, what is left of the wait.
		const double Left = bSeen ? 1.0 : 1.0 - FMath::Clamp(Heat->GetHiddenFor() / Heat->GetHideNeeded(), 0.0f, 1.0f);
		TArray<FVector2f> Ring;
		for (int32 i = 0; i <= FMath::CeilToInt32(64 * Left); ++i)
		{
			const double A = UE_TWO_PI * FMath::Min(i / 64.0, Left) - UE_HALF_PI;
			Ring.Add(FVector2f(Centre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (Radius - 2.5)));
		}
		if (Ring.Num() > 1) FSlateDrawElement::MakeLines(OutDrawElements, Layer + 1, AllottedGeometry.ToPaintGeometry(), MoveTemp(Ring), ESlateDrawEffect::None, !bSeen ? FLinearColor(0.72f, 0.80f, 0.95f) : Beat < 0.5 ? DangerColor : PoliceColor, true, 5.0f);
		Write(OutDrawElements, Layer + 2, AllottedGeometry, !Heat->IsHunted() ? FString(TEXT("CALLED IN")) : bSeen ? FString(TEXT("THEY SEE YOU")) : FString::Printf(TEXT("HIDE  %d"), FMath::CeilToInt32((Heat->GetHideNeeded() - Heat->GetHiddenFor()))), Centre + FVector2D(0.0, Radius - 26.0), 12.0f, bSeen ? FLinearColor(1.0f, 0.35f, 0.25f) : RANDUI::Paper);
	}
	const FVector2D North = (ToLocal(Middle + FVector2D(0.0, -10000.0)) - Centre).GetSafeNormal();
	Write(OutDrawElements, Layer + 1, AllottedGeometry, TEXT("N"), Centre + North * (Radius - 9.0), 10.0f, RANDUI::Gold);
	return Layer + 2;
}

// --- Using the big one -------------------------------------------------------------

FReply URANDMinimapWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bFull) return FReply::Unhandled();
	const FVector2D Local(InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()));
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (OnClicked) OnClicked(INDEX_NONE, ToWorld(Local), true);
		return FReply::Handled();
	}
	bPressed = true;
	bDragging = false;
	PressedAt = LastAt = Local;
	return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply URANDMinimapWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bPressed) return FReply::Unhandled();
	const FVector2D Local(InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()));
	bDragging |= FVector2D::Distance(Local, PressedAt) > 6.0;
	if (bDragging)
	{
		Middle += ToWorld(LastAt) - ToWorld(Local);
		KeepInside();
	}
	LastAt = Local;
	return FReply::Handled();
}

FReply URANDMinimapWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bPressed) return FReply::Unhandled();
	bPressed = false;
	const FVector2D Local(InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()));
	if (!bDragging && OnClicked)
	{
		int32 Hit = INDEX_NONE;
		double Best = 16.0;
		if (const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this))
		{
			const TArray<FRANDPlace> Places = Navigator->GetPlaces();
			for (int32 i = 0; i < Places.Num(); ++i)
			{
				const double Off = FVector2D::Distance(ToLocal(FVector2D(Places[i].At)), Local);
				if (Off < Best) { Best = Off; Hit = i; }
			}
		}
		OnClicked(Hit, ToWorld(Local), false);
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void URANDMinimapWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bPressed = bDragging = false;
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
}

FReply URANDMinimapWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!bFull) return FReply::Unhandled();
	ZoomBy(InMouseEvent.GetWheelDelta() > 0.0f ? 0.8f : 1.25f, FVector2D(InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition())));
	return FReply::Handled();
}

// --- The arrow -------------------------------------------------------------

int32 URANDTurnArrow::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled) + 1;
	const FVector2D Size(AllottedGeometry.GetLocalSize());
	const TArray<FVector2D> Edge = { FVector2D::ZeroVector, FVector2D(Size.X, 0.0), Size, FVector2D(0.0, Size.Y) };
	const FSlateRenderTransform Transform = AllottedGeometry.ToPaintGeometry().GetAccumulatedRenderTransform();
	FInk Ink{ Transform, Edge };
	const FVector2D Mid = Size * 0.5;
	const double U = Size.X * 0.5;
	const auto Head = [&](const FVector2D& At, float Degrees) { Ink.Shape(At, U, Degrees, { FVector2D(0, -0.55), FVector2D(0.48, 0.05), FVector2D(-0.48, 0.05) }, Color); };
	if (FMath::Abs(Angle) > 150.0f)
	{
		// Up, over and back down.
		Ink.Stroke(Mid + FVector2D(0.42, 0.8) * U, Mid + FVector2D(0.42, -0.55) * U, U * 0.26, Color);
		Ink.Stroke(Mid + FVector2D(0.55, -0.55) * U, Mid + FVector2D(-0.55, -0.55) * U, U * 0.26, Color);
		Ink.Stroke(Mid + FVector2D(-0.42, -0.55) * U, Mid + FVector2D(-0.42, 0.25) * U, U * 0.26, Color);
		Head(Mid + FVector2D(-0.42, 0.25) * U, 180.0f);
	}
	else if (FMath::Abs(FMath::Abs(Angle) - 90.0f) < 12.0f)
	{
		const double S = Angle > 0.0f ? 1.0 : -1.0;
		Ink.Stroke(Mid + FVector2D(-0.45 * S, 0.8) * U, Mid + FVector2D(-0.45 * S, -0.28) * U, U * 0.26, Color);
		Ink.Stroke(Mid + FVector2D(-0.58 * S, -0.28) * U, Mid + FVector2D(0.35 * S, -0.28) * U, U * 0.26, Color);
		Head(Mid + FVector2D(0.35 * S, -0.28) * U, 90.0f * S);
	}
	else
	{
		const FVector2D Way = FVector2D(0.0, -1.0).GetRotated(Angle);
		Ink.Stroke(Mid - Way * U * 0.8, Mid + Way * U * 0.35, U * 0.26, Color);
		Head(Mid + Way * U * 0.3, Angle);
	}
	Ink.Send(OutDrawElements, Layer);
	return Layer;
}
