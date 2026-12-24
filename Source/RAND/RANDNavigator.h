// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RANDNavigator.generated.h"

class ARANDProperty;

/** What a place on the map looks like. */
enum class ERANDPlace : uint8 { Story, Side, Home, ForSale, Office, Taxi, Guns, Danger, Park, Car };

struct FRANDPlace
{
	ERANDPlace Kind = ERANDPlace::Office;
	FString Name, Detail;
	FVector At = FVector::ZeroVector;
	/** The home, or the one for sale. */
	TWeakObjectPtr<ARANDProperty> Property;
};

/** The next thing to do on the way there. */
struct FRANDTurn
{
	bool bValid = false;
	/** Where the arrow points: 0 ahead, 90 right, -90 left, 180 round. */
	float Angle = 0.0f;
	float Metres = 0.0f;
	FString Text;
};

/**
 * URANDNavigatorComponent — where he is going and how to get there.
 *
 * A waypoint he put on the map, or else whatever the story or a side job points at. The
 * route follows the streets of make_marshalltown.py (four each way, and the drive of the
 * estate), and is worked out afresh four times a second, so a missed turn mends itself.
 * It also takes him to the safehouse, or a room he owns, when nobody is after him.
 *
 * True north is -Y: that is the side the sun crosses. East is +X.
 */
UCLASS()
class RAND_API URANDNavigatorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URANDNavigatorComponent();
	static URANDNavigatorComponent* Get(const UObject* WorldContext);

	void SetWaypoint(const FVector& At, const FString& Name = FString());
	void ClearWaypoint();
	bool HasWaypoint() const { return bWaypoint; }
	const FVector& GetWaypoint() const { return Waypoint; }

	/** Where the directions lead: his waypoint first, then the story, then the side job. */
	bool GetGoal(FVector& OutAt, FString& OutName, FLinearColor& OutColor) const;
	/** From him to the goal. Empty without one. */
	const TArray<FVector2D>& GetRoute() const { return Route; }
	const FRANDTurn& GetTurn() const { return Turn; }
	float GetRouteMetres() const;

	/** Everything worth a name, what he is doing first. */
	TArray<FRANDPlace> GetPlaces() const;

	/** False, and why, when he cannot be driven home just now. */
	bool CanTravelTo(const ARANDProperty* Home, FString& OutWhy) const;
	/** Straight there, with the car if he is in one. */
	bool TravelTo(ARANDProperty* Home);

	/** Along the streets. Facing is the way he is pointed, or zero if it does not matter. */
	static TArray<FVector2D> Plan(const FVector2D& From, const FVector2D& To, const FVector2D& Facing);
	/** The nearest point on a street, and that street's direction. */
	static FVector2D OnStreet(const FVector2D& From, FVector2D* OutAlong = nullptr);
	/** The point itself if a man can stand there, or else the street nearest to it. */
	FVector Reachable(const FVector2D& Point) const;
	static FString StreetName(const FVector2D& On, const FVector2D& Along);

	static const FLinearColor WaypointColor;
	/** Streets, west to east and north to south. Keep in step with make_marshalltown.py. */
	static constexpr double Lines[4] = { -10800.0, -3600.0, 3600.0, 10800.0 };
	static constexpr double RoadWidth = 1600.0;
	/** The drive: up from the last street to the front of the house. */
	static constexpr double DriveX = 3600.0;
	static constexpr double DriveEnd = 16600.0;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool bWaypoint = false;
	FVector Waypoint = FVector::ZeroVector;
	FString WaypointName;
	TArray<FVector2D> Route;
	FRANDTurn Turn;

	FRANDTurn NextTurn(const FVector2D& Facing, const FString& Name) const;
};
