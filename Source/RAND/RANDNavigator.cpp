// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDNavigator.h"
#include "RANDHome.h"
#include "RANDHomePlot.h"
#include "RANDShop.h"
#include "HealthComponent.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDGameMode.h"
#include "RANDGunDisplay.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDProperty.h"
#include "RANDTurf.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "WantedComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"

const FLinearColor URANDNavigatorComponent::WaypointColor(0.10f, 0.72f, 0.66f);

namespace
{
	/** Near enough to count as there, on foot and in a car. */
	constexpr float ThereOnFoot = 700.0f, ThereByCar = 1500.0f;
	/** Closer than this he can see it: no point sending him round the streets. */
	constexpr float InSight = 3500.0f;

	struct FStreetPiece { FVector2D A, B; };
	const TArray<FStreetPiece>& Edges()
	{
		static const TArray<FStreetPiece> All = []()
		{
			TArray<FStreetPiece> Out;
			using City = URANDCity;
			for (int32 i = 0; i < RANDStreets::N; ++i) for (int32 j = 0; j < RANDStreets::N; ++j)
			{
				if (City::HasPiece(true, i, j)) Out.Add({ FVector2D(RANDStreets::X[i], RANDStreets::Y[j]), FVector2D(RANDStreets::X[i + 1], RANDStreets::Y[j]) });
				if (City::HasPiece(false, i, j)) Out.Add({ FVector2D(RANDStreets::X[i], RANDStreets::Y[j]), FVector2D(RANDStreets::X[i], RANDStreets::Y[j + 1]) });
			}
			Out.Add({ FVector2D(RANDStreets::DriveX, RANDStreets::DriveStart), FVector2D(RANDStreets::DriveX, RANDStreets::DriveEnd) }); // always the last
			return Out;
		}();
		return All;
	}

	int32 NearestEdge(const FVector2D& From, FVector2D& OutOn)
	{
		int32 Best = 0;
		double Least = DBL_MAX;
		// Behind the garden walls there is no way but the drive, however near the street outside is.
		for (int32 i = URANDCity::InGarden(From) ? Edges().Num() - 1 : 0; i < Edges().Num(); ++i)
		{
			const FVector2D On = FMath::ClosestPointOnSegment2D(From, Edges()[i].A, Edges()[i].B);
			const double D = FVector2D::DistSquared(On, From);
			if (D < Least) { Least = D; Best = i; OutOn = On; }
		}
		return Best;
	}

	/** Between the kerbs of two streets, or on the corners. */
	bool OnCrossing(const FVector2D& From, FVector2D& Out)
	{
		const int32 I = URANDCity::Nearest(RANDStreets::X, From.X), J = URANDCity::Nearest(RANDStreets::Y, From.Y);
		if (!URANDCity::HasCrossing(I, J)) return false;
		Out = FVector2D(RANDStreets::X[I], RANDStreets::Y[J]);
		return FMath::Max(FMath::Abs(Out.X - From.X), FMath::Abs(Out.Y - From.Y)) <= 1100.0;
	}

	/** To the right is positive: X is ahead and Y is right, as Unreal has it. */
	float Angle(const FVector2D& From, const FVector2D& To)
	{
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(From.X * To.Y - From.Y * To.X, From | To)));
	}
}

URANDNavigatorComponent::URANDNavigatorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.25f;
}

URANDNavigatorComponent* URANDNavigatorComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetNavigator() : nullptr;
}

void URANDNavigatorComponent::SetWaypoint(const FVector& At, const FString& Name)
{
	bWaypoint = true;
	Waypoint = At;
	FVector2D Along;
	const FVector2D On = OnStreet(FVector2D(At), &Along);
	WaypointName = Name.IsEmpty() ? FString::Printf(TEXT("Waypoint, %s"), *StreetName(On, Along)) : Name;
	TickComponent(0.0f, LEVELTICK_All, nullptr);
}

void URANDNavigatorComponent::ClearWaypoint()
{
	bWaypoint = false;
	TickComponent(0.0f, LEVELTICK_All, nullptr);
}

bool URANDNavigatorComponent::GetGoal(FVector& OutAt, FString& OutName, FLinearColor& OutColor) const
{
	if (bWaypoint)
	{
		OutAt = Waypoint;
		OutName = WaypointName;
		OutColor = WaypointColor;
		return true;
	}
	const URANDMissionManager* Missions = URANDMissionManager::Get(this);
	if (!Missions) return false;
	const AActor* Story = Missions->GetObjectiveTarget();
	const AActor* Target = Story ? Story : Missions->GetSideTarget();
	if (!Target) return false;
	OutAt = Target->GetActorLocation();
	OutName = Story ? TEXT("Your next job") : TEXT("The side job");
	OutColor = Story ? RANDUI::Gold : RANDUI::Good;
	return true;
}

float URANDNavigatorComponent::GetRouteMetres() const
{
	double Sum = 0.0;
	for (int32 i = 1; i < Route.Num(); ++i) Sum += FVector2D::Distance(Route[i], Route[i - 1]);
	return static_cast<float>(Sum / 100.0);
}

FVector2D URANDNavigatorComponent::OnStreet(const FVector2D& From, FVector2D* OutAlong)
{
	FVector2D On;
	const FStreetPiece& E = Edges()[NearestEdge(From, On)];
	if (OutAlong) *OutAlong = (E.B - E.A).GetSafeNormal();
	return On;
}

FVector URANDNavigatorComponent::Reachable(const FVector2D& Point) const
{
	const bool bCity = URANDCity::Bounds().ExpandBy(1200.0).IsInside(Point);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(Reachable), false, ARANDCharacter::Get(this));
	const bool bFree = bCity
		&& !GetWorld()->OverlapAnyTestByObjectType(FVector(Point, 130.0), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(40.0f), Params);
	return FVector(bFree ? Point : OnStreet(Point), 100.0);
}

FString URANDNavigatorComponent::StreetName(const FVector2D& On, const FVector2D& Along)
{
	const bool bAcross = FMath::Abs(Along.X) > FMath::Abs(Along.Y);
	if (!bAcross && URANDCity::OnDrive(On)) return TEXT("the drive of Highveld House");
	return URANDCity::StreetName(bAcross, bAcross ? URANDCity::Nearest(RANDStreets::Y, On.Y) : URANDCity::Nearest(RANDStreets::X, On.X));
}

TArray<FVector2D> URANDNavigatorComponent::Plan(const FVector2D& From, const FVector2D& To, const FVector2D& Facing)
{
	if (FVector2D::Distance(From, To) < InSight) return { From, To };
	FVector2D Start, End;
	const int32 StartEdge = NearestEdge(From, Start), EndEdge = NearestEdge(To, End);
	// On a crossing every street that meets there is open to him, whichever kerb he is nearer.
	FVector2D Crossing;
	const bool bCrossing = OnCrossing(From, Crossing);
	if (bCrossing) Start = Crossing;
	if (Start.Equals(End, 1.0)) return { From, To }; // no street between them, as in the garden of the estate

	TArray<FVector2D> Nodes;
	struct FLink { int32 A, B; double Cost; };
	TArray<FLink> Links;
	auto Node = [&Nodes](const FVector2D& P)
	{
		const int32 Has = Nodes.IndexOfByPredicate([&P](const FVector2D& N) { return N.Equals(P, 1.0); });
		return Has != INDEX_NONE ? Has : Nodes.Add(P);
	};
	for (const FStreetPiece& E : Edges()) Links.Add({ Node(E.A), Node(E.B), FVector2D::Distance(E.A, E.B) });
	// Added, not looked up: either may lie exactly on a crossing.
	const int32 S = Nodes.Add(Start), G = Nodes.Add(End);
	auto Leave = [&](const FVector2D& Towards)
	{
		const FVector2D Way = (Towards - Start).GetSafeNormal();
		return FVector2D::Distance(Start, Towards) + ((Way | Facing) < -0.5 ? 4000.0 : 0.0); // rather round the block than round in the road
	};
	for (int32 i = 0; i < Edges().Num(); ++i)
	{
		const FStreetPiece& E = Edges()[i];
		if (bCrossing ? !E.A.Equals(Start, 1.0) && !E.B.Equals(Start, 1.0) : i != StartEdge) continue;
		if (!E.A.Equals(Start, 1.0)) Links.Add({ S, Node(E.A), Leave(E.A) });
		if (!E.B.Equals(Start, 1.0)) Links.Add({ S, Node(E.B), Leave(E.B) });
		if (i == EndEdge) Links.Add({ S, G, Leave(End) });
	}
	Links.Add({ G, Node(Edges()[EndEdge].A), FVector2D::Distance(End, Edges()[EndEdge].A) });
	Links.Add({ G, Node(Edges()[EndEdge].B), FVector2D::Distance(End, Edges()[EndEdge].B) });

	TArray<double> Cost;
	TArray<int32> Before;
	TArray<bool> Done;
	Cost.Init(DBL_MAX, Nodes.Num());
	Before.Init(INDEX_NONE, Nodes.Num());
	Done.Init(false, Nodes.Num());
	Cost[S] = 0.0;
	for (;;)
	{
		int32 At = INDEX_NONE;
		for (int32 i = 0; i < Nodes.Num(); ++i) if (!Done[i] && Cost[i] < DBL_MAX && (At == INDEX_NONE || Cost[i] < Cost[At])) At = i;
		if (At == INDEX_NONE || At == G) break;
		Done[At] = true;
		for (const FLink& L : Links)
		{
			const int32 Next = L.A == At ? L.B : L.B == At ? L.A : INDEX_NONE;
			if (Next == INDEX_NONE || Done[Next] || Cost[At] + L.Cost >= Cost[Next]) continue;
			Cost[Next] = Cost[At] + L.Cost;
			Before[Next] = At;
		}
	}
	TArray<FVector2D> Roads;
	for (int32 At = G; At != INDEX_NONE; At = Before[At]) Roads.Insert(Nodes[At], 0);
	// Crossings he goes straight over are not corners.
	for (int32 i = Roads.Num() - 2; i > 0; --i)
	{
		const FVector2D In = (Roads[i] - Roads[i - 1]).GetSafeNormal(), Out = (Roads[i + 1] - Roads[i]).GetSafeNormal();
		if (In.IsNearlyZero() || Out.IsNearlyZero() || (In | Out) > 0.99) Roads.RemoveAt(i);
	}
	Roads.Insert(From, 0);
	Roads.Add(To);
	return Roads;
}

FRANDTurn URANDNavigatorComponent::NextTurn(const FVector2D& Facing, const FString& Name) const
{
	FRANDTurn Out;
	if (Route.Num() < 2) return Out;
	Out.bValid = true;
	const auto Side = [](float Degrees) { return Degrees > 0.0f ? TEXT("right") : TEXT("left"); };
	if (Route.Num() < 4)
	{
		Out.Angle = Angle(Facing, Route.Last() - Route[0]);
		Out.Metres = static_cast<float>(FVector2D::Distance(Route[0], Route.Last()) / 100.0);
		Out.Text = Name;
		return Out;
	}
	// [0] is where he stands and the last is the door; in between is road.
	const int32 End = Route.Num() - 2;
	const FVector2D First = (Route[2] - Route[1]).GetSafeNormal();
	double Along = 0.0;
	if (!First.IsNearlyZero() && FMath::Abs(Angle(Facing, First)) > 125.0f && FVector2D::Distance(Route[1], Route[2]) > 1200.0)
	{
		Out.Angle = 180.0f;
		Out.Text = FString::Printf(TEXT("Turn round on %s"), *StreetName(Route[1] + First * 100.0, First));
		return Out;
	}
	// On the crossing itself it is the way he faces that counts, until he faces the right one.
	FVector2D Crossing;
	if (!First.IsNearlyZero() && FVector2D::Distance(Route[1], Route[2]) > 1200.0 && FMath::Abs(Angle(Facing, First)) > 40.0f && OnCrossing(Route[0], Crossing))
	{
		Out.Angle = Angle(Facing, First);
		Out.Metres = static_cast<float>(FMath::Max(0.0, (Route[1] - Route[0]) | Facing) / 100.0);
		Out.Text = FString::Printf(TEXT("Turn %s into %s"), Side(Out.Angle), *StreetName(Route[1] + First * 100.0, First));
		return Out;
	}
	// Side on to the street he has to follow.
	if (!First.IsNearlyZero() && FVector2D::Distance(Route[1], Route[2]) > 1200.0 && FMath::Abs(Angle(Facing, First)) > 60.0f)
	{
		Out.Angle = Angle(Facing, First);
		Out.Text = FString::Printf(TEXT("Go %s along %s"), Side(Out.Angle), *StreetName(Route[1] + First * 100.0, First));
		return Out;
	}
	for (int32 i = 2; i <= End; ++i)
	{
		Along += FVector2D::Distance(Route[i], Route[i - 1]);
		const FVector2D In = (Route[i] - Route[i - 1]).GetSafeNormal();
		if (i == End)
		{
			// Beside it, or just past it: left and right are his own.
			const bool bBeside = i == 2 && FVector2D::Distance(Route[1], Route[2]) <= 1200.0;
			const FVector2D Door = Route.Last() - (bBeside ? Route[0] : Route[i]);
			const float Bend = Angle(bBeside || In.IsNearlyZero() ? Facing : In, Door);
			Out.Metres = static_cast<float>(Along / 100.0);
			Out.Angle = Out.Metres < 25.0f && Door.Size() > 400.0 ? FMath::Clamp(Bend, -90.0f, 90.0f) : 0.0f;
			Out.Text = Door.Size() > 400.0 && FMath::Abs(Bend) > 30.0f ? FString::Printf(TEXT("%s, on the %s"), *Name, Side(Bend)) : Name;
			return Out;
		}
		const FVector2D Way = (Route[i + 1] - Route[i]).GetSafeNormal();
		const float Bend = Angle(In, Way);
		if (In.IsNearlyZero() || Way.IsNearlyZero() || FMath::Abs(Bend) < 40.0f) continue;
		Out.Metres = static_cast<float>(Along / 100.0);
		Out.Angle = FMath::Abs(Bend) > 135.0f ? 180.0f : Bend;
		Out.Text = FMath::Abs(Bend) > 135.0f ? TEXT("Turn round") : FString::Printf(TEXT("Turn %s into %s"), Side(Bend), *StreetName(Route[i] + Way * 100.0, Way));
		return Out;
	}
	return Out;
}

void URANDNavigatorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	if (ThisTickFunction) Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const ARANDVehicle* Car = Him ? Him->GetVehicle() : nullptr;
	FVector Goal;
	FString Name;
	FLinearColor Color;
	Route.Reset();
	Turn = FRANDTurn();
	if (!Him || !GetGoal(Goal, Name, Color)) return;
	const FVector At = Car ? Car->GetActorLocation() : Him->GetActorLocation();
	if (bWaypoint && ThisTickFunction && FVector::Dist2D(At, Waypoint) < (Car ? ThereByCar : ThereOnFoot))
	{
		bWaypoint = false;
		ARANDHUD::Notify(this, TEXT("You have arrived."), WaypointColor);
		return;
	}
	FVector2D Facing = FVector2D(Car ? Car->GetActorForwardVector() : Him->GetActorForwardVector()).GetSafeNormal();
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); !Car && PC) Facing = FVector2D(FRotator(0.0f, PC->GetControlRotation().Yaw, 0.0f).Vector());
	Route = Plan(FVector2D(At), FVector2D(Goal), Car ? Facing : FVector2D::ZeroVector);
	Turn = NextTurn(Facing, Name);
}

TArray<FRANDPlace> URANDNavigatorComponent::GetPlaces() const
{
	TArray<FRANDPlace> Out;
	const auto Add = [&Out](ERANDPlace Kind, const FString& Name, const FString& Detail, const FVector& At, ARANDProperty* Property = nullptr)
	{
		FRANDPlace& P = Out.AddDefaulted_GetRef();
		P.Kind = Kind;
		P.Name = Name;
		P.Detail = Detail;
		P.At = At;
		P.Property = Property;
	};
	if (const URANDMissionManager* Missions = URANDMissionManager::Get(this))
	{
		if (const AActor* Goal = Missions->GetObjectiveTarget()) Add(ERANDPlace::Story, TEXT("Your next job"), TEXT("Where the story goes on."), Goal->GetActorLocation());
		if (const AActor* Side = Missions->GetSideTarget()) Add(ERANDPlace::Side, TEXT("The side job"), TEXT("Paid work, and not the story's."), Side->GetActorLocation());
	}
	// The estate first, then the rest.
	TArray<ARANDProperty*> Homes;
	for (TActorIterator<ARANDProperty> It(GetWorld()); It; ++It) Homes.Add(*It);
	Homes.Sort([](const ARANDProperty& A, const ARANDProperty& B) { return A.PurchasePrice > B.PurchasePrice; });
	for (ARANDProperty* Home : Homes)
	{
		const bool bHouse = !Home->RestOffset.IsZero();
		if (Home->bPlot)
		{
			Add(Home->bIsOwned ? ERANDPlace::Home : ERANDPlace::ForSale, Home->bIsOwned ? TEXT("Your own place") : TEXT("Plot in Parktown"),
				Home->bIsOwned ? FString(TEXT("The ground is yours. Build at the board inside the gate.")) : FString::Printf(TEXT("Walled, empty, and yours to build on for %s."), *ARANDHUD::Rand(Home->PurchasePrice)), Home->GetDoor(), Home);
			continue;
		}
		const FString What = bHouse ? TEXT("A bed, a garage, a gun wall and a range.") : TEXT("A room to rest in, and rent every hour.");
		Add(Home->bIsOwned ? ERANDPlace::Home : ERANDPlace::ForSale, bHouse ? FString::Printf(TEXT("Safehouse (%s)"), *Home->PropertyName) : Home->PropertyName,
			What + (Home->bIsOwned ? TEXT(" It is yours.") : *FString::Printf(TEXT(" For sale at the door: %s."), *ARANDHUD::Rand(Home->PurchasePrice))), Home->GetDoor(), Home);
	}
	const auto Tagged = [&](const TCHAR* Tag, ERANDPlace Kind, const TCHAR* Name, const TCHAR* Detail)
	{
		if (const AActor* Spot = URANDMissionManager::FindPlace(this, Tag)) Add(Kind, Name, Detail, Spot->GetActorLocation());
	};
	Tagged(TEXT("Place_Office"), ERANDPlace::Office, TEXT("Supply chain office"), TEXT("City of Tshwane. Tenders in, favours out."));
	Tagged(TEXT("Place_ParkStation"), ERANDPlace::Taxi, TEXT("Park Station taxi rank"), TEXT("Bra Mike's rank."));
	FVector Table = FVector::ZeroVector;
	int32 Guns = 0;
	for (TActorIterator<ARANDGunDisplay> It(GetWorld()); It; ++It) if (It->HouseName.IsEmpty()) { Table += It->GetActorLocation(); ++Guns; }
	if (Guns > 0) Add(ERANDPlace::Guns, TEXT("Hardware table"), TEXT("Four guns and ammunition. Cash only."), Table / Guns);
	for (TActorIterator<ARANDTurf> It(GetWorld()); It; ++It) Add(ERANDPlace::Danger, TEXT("Highveld Long Distance yard"), TEXT("The other rank, armed. Members only."), It->GetActorLocation());
	Tagged(TEXT("Place_Braai"), ERANDPlace::Park, TEXT("The park"), TEXT("Sipho's braai."));

	// Whichever of his cars is nearest, unless he is in it.
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const ARANDVehicle* Car = nullptr;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); Him && It; ++It)
	{
		if (!It->bOwned || It->IsOccupied()) continue;
		if (!Car || FVector::DistSquared(It->GetActorLocation(), Him->GetActorLocation()) < FVector::DistSquared(Car->GetActorLocation(), Him->GetActorLocation())) Car = *It;
	}
	for (TActorIterator<ARANDShop> It(GetWorld()); It; ++It)
	{
		static const ERANDPlace Kinds[] = { ERANDPlace::Food, ERANDPlace::Medic, ERANDPlace::Guns, ERANDPlace::Clothes, ERANDPlace::Dealer, ERANDPlace::Workshop };
		Add(Kinds[static_cast<int32>(It->Kind)], It->ShopName, It->GetLine(), It->GetDoor());
	}
	if (Car) Add(ERANDPlace::Car, TEXT("Your car"), TEXT("The nearest one that is yours."), Car->GetActorLocation());
	return Out;
}

bool URANDNavigatorComponent::CanTravelTo(const ARANDProperty* Home, FString& OutWhy) const
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	const URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
	if (!Him || !Home) return false;
	OutWhy.Reset();
	// The safehouse is always open to him as far as the drive; the rest he has to own.
	if (!Home->bIsOwned && (Home->bPlot || Home->RestOffset.IsZero())) OutWhy = FString::Printf(TEXT("Not yours yet. Buy it at the door for %s."), *ARANDHUD::Rand(Home->PurchasePrice));
	else if (Him->GetHealthComponent()->IsDead() || (HUD && HUD->IsInDialogue())) OutWhy = TEXT("Not now.");
	else if (Him->GetWantedComponent()->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted) OutWhy = TEXT("Not with the police behind you. Lose them first.");
	else if (Steps && Steps->IsUrgent()) OutWhy = TEXT("Not while the clock is running on this job.");
	else if (Him->GetVehicle() && Him->GetVehicle()->GetSpeedKmh() > 10.0f) OutWhy = TEXT("Stop the car first.");
	else
	{
		bool bHunted = Him->IsUnderRivalFire();
		for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It && !bHunted; ++It) bHunted = It->IsHostile();
		if (bHunted) OutWhy = TEXT("Not while somebody is shooting at you.");
	}
	return OutWhy.IsEmpty();
}

bool URANDNavigatorComponent::TravelTo(ARANDProperty* Home)
{
	FString Why;
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Him || !PC) return false;
	if (!CanTravelTo(Home, Why))
	{
		ARANDHUD::Notify(this, Why, RANDUI::Bad);
		return false;
	}
	const FVector Door = Home->GetDoor();
	FVector2D Along;
	const FVector2D Road = OnStreet(FVector2D(Door), &Along);
	const FVector2D Out = (Road - FVector2D(Door)).GetSafeNormal();
	if (ARANDVehicle* Car = Him->GetVehicle())
	{
		// On the drive with the nose to the house, or at the kerb on the left with the door beside him.
		const bool bDrive = URANDCity::OnDrive(Road);
		const FVector2D Nose = bDrive ? FVector2D(0.0, 1.0) : FVector2D(Out.Y, -Out.X);
		const FVector2D Spot = bDrive ? Road : Road - Out * 560.0;
		Car->PlaceAt(FVector(Spot, 45.0), static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Nose.Y, Nose.X))));
	}
	else
	{
		const FVector2D Step = FVector2D(Door) + Out * (Home->RestOffset.IsZero() ? 260.0 : 620.0);
		FVector Spot(Step, 114.0);
		FNavLocation On;
		if (UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld()); Nav && Nav->ProjectPointToNavigation(FVector(Step, 60.0), On, FVector(250.0f, 250.0f, 200.0f))) Spot = On.Location + FVector(0.0f, 0.0f, 100.0f);
		const FRotator In(0.0f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Out.Y, -Out.X))), 0.0f);
		Him->StandUp(false); // a lift home is not a night's rest
		if (!Him->TeleportTo(Spot, In)) Him->TeleportTo(Spot, In, false, true);
		PC->SetControlRotation(FRotator(-8.0f, In.Yaw, 0.0f));
	}
	if (bWaypoint && FVector::Dist2D(Waypoint, Door) < 3000.0) bWaypoint = false;
	if (PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, 1.4f, FLinearColor::Black, false, false);
	ARANDHUD::Notify(this, FString::Printf(TEXT("%s."), *Home->PropertyName), RANDUI::Gold);
	TickComponent(0.0f, LEVELTICK_All, nullptr);
	return true;
}
