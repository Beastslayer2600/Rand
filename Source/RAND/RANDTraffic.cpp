// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDTraffic.h"
#include "RANDRoads.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDCars.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDShop.h"
#include "RANDVehicle.h"
#include "RANDWeatherComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

// --- The minibus --------------------------------------------------------------

ARANDTaxi::ARANDTaxi()
{
	PrimaryActorTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	const FVector Size(4.8f, 1.85f, 1.05f);
	Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
	SetRootComponent(Shell);
	Shell->SetStaticMesh(Cube.Object);
	Shell->SetRelativeScale3D(Size);
	Shell->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Shell->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Shell->SetCanEverAffectNavigation(false);
	Shell->ComponentTags.Add(TEXT("Taxi"));

	// The box is what a crash shoves about; what you see hangs on it. Its middle rides 82 cm over the road.
	Shell->SetVisibility(false);
	Shell->SetCastShadow(false);
	auto Add = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& At, const FRotator& Turn = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Shell);
		Part->SetStaticMesh(Mesh);
		Part->SetUsingAbsoluteScale(true);
		Part->SetRelativeLocationAndRotation((At - FVector(0.0, 0.0, 82.0)) / Size, Turn);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Part;
	};
	Body = Add(TEXT("Body"), nullptr, FVector::ZeroVector);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WheelMesh(TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Wheel.SM_SportsCar_Wheel"));
	for (int32 i = 0; i < 4; ++i)
	{
		static const TCHAR* const Names[] = { TEXT("W0"), TEXT("W1"), TEXT("W2"), TEXT("W3") };
		Parts.Add(Add(Names[i], WheelMesh.Object, FVector(i < 2 ? 135.0 : -129.0, i % 2 ? 80.4 : -80.4, 34.0), FRotator(0.0f, i % 2 == 0 ? 180.0f : 0.0f, 0.0f)));
	}
}

void ARANDTaxi::BeginPlay()
{
	Super::BeginPlay();
	Body->SetStaticMesh(RANDCars::LoadMesh(RANDCars::Minibus));
	if (!Body->GetStaticMesh()) { Shell->SetVisibility(true); return; }
	for (int32 i = 0; i < Body->GetNumMaterials(); ++i)
	{
		if (UMaterialInstanceDynamic* Coat = Body->CreateAndSetMaterialInstanceDynamic(i)) Coat->SetVectorParameterValue(TEXT("Paint Tint"), FLinearColor(0.70f, 0.69f, 0.65f));
	}
}

bool ARANDTaxi::IsKnockedAway() const { return Shell->IsSimulatingPhysics(); }

void ARANDTaxi::Settle()
{
	Shell->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Shell->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	Shell->SetSimulatePhysics(false);
	Shell->ComponentVelocity = FVector::ZeroVector;
}

// --- The coupe ----------------------------------------------------------------

ARANDTrafficCar::ARANDTrafficCar()
{
	PrimaryActorTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyMesh(TEXT("/Game/Vehicles/SportsCar/SM_SportsCar.SM_SportsCar"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> GlassMesh(TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Glass.SM_SportsCar_Glass"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WheelMesh(TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Wheel.SM_SportsCar_Wheel"));

	USceneComponent* Ground = CreateDefaultSubobject<USceneComponent>(TEXT("Ground"));
	SetRootComponent(Ground);
	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	Hull->SetupAttachment(Ground);
	Hull->SetRelativeLocation(FVector(12.0f, 0.0f, 68.0f));
	Hull->SetBoxExtent(FVector(228.0f, 104.0f, 58.0f));
	Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Hull->SetCollisionObjectType(ECC_Vehicle);
	Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
	Hull->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Hull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Hull->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	Hull->SetGenerateOverlapEvents(true);
	Hull->SetCanEverAffectNavigation(false);

	auto Add = [&](const TCHAR* Name, UStaticMesh* Mesh)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Ground);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Part;
	};
	Chassis = Add(TEXT("Chassis"), BodyMesh.Object);
	Glass = Add(TEXT("Glass"), GlassMesh.Object);
	static const TCHAR* const Names[] = { TEXT("W0"), TEXT("W1"), TEXT("W2"), TEXT("W3") };
	for (int32 i = 0; i < 4; ++i)
	{
		UStaticMeshComponent* Tyre = Add(Names[i], WheelMesh.Object);
		// Same places as the full car: the rims face outwards.
		Tyre->SetRelativeLocation(FVector(i < 2 ? 135.0f : -129.0f, i % 2 ? 80.4f : -80.4f, 34.0f));
		Tyres.Add(Tyre);
	}
}

void ARANDTrafficCar::ApplyPaint()
{
	if (UStaticMesh* Shape = RANDCars::LoadMesh(Model))
	{
		Chassis->EmptyOverrideMaterials();
		Chassis->SetStaticMesh(Shape);
		Glass->SetStaticMesh(nullptr);
		const FBox Box = Shape->GetBoundingBox();
		Hull->SetRelativeLocation(FVector(Box.GetCenter().X, 0.0, 10.0 + (Box.Max.Z - 10.0) / 2.0));
		Hull->SetBoxExtent(FVector(Box.GetExtent().X - 7.0, Box.GetExtent().Y - 3.0, (Box.Max.Z - 10.0) / 2.0));
	}
	else Model = 0;
	for (int32 i = 0; i < Chassis->GetNumMaterials(); ++i)
	{
		if (UMaterialInstanceDynamic* Coat = Chassis->CreateAndSetMaterialInstanceDynamic(i)) Coat->SetVectorParameterValue(TEXT("Paint Tint"), Paint);
	}
	Roll(0.0f);
}

void ARANDTrafficCar::Roll(float Distance)
{
	Turned = FMath::Fmod(Turned + FMath::RadiansToDegrees(Distance / 34.0f), 360.0f);
	for (int32 i = 0; i < Tyres.Num(); ++i)
	{
		Tyres[i]->SetRelativeRotation(FQuat(FVector::RightVector, FMath::DegreesToRadians(Turned)) * FQuat(FRotator(0.0f, i % 2 == 0 ? 180.0f : 0.0f, 0.0f)));
	}
}

ARANDVehicle* ARANDTrafficCar::BecomeReal()
{
	if (IsActorBeingDestroyed()) return nullptr;
	const FTransform At(GetActorRotation(), GetActorLocation() + FVector(0.0f, 0.0f, 6.0f));
	const FVector Velocity = GetActorForwardVector() * Speed;
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
	ARANDVehicle* Real = GetWorld()->SpawnActorDeferred<ARANDVehicle>(ARANDVehicle::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Real)
	{
		Real->PaintColor = Paint;
		Real->Model = Model;
		Real->FinishSpawning(At);
		Real->GetMesh()->SetPhysicsLinearVelocity(Velocity);
	}
	Destroy();
	return Real;
}

FText ARANDTrafficCar::GetInteractionPrompt_Implementation() const { return FText::FromString(bParked ? TEXT("[E]  Take the car") : TEXT("[E]  Pull the driver out and take the car")); }
bool ARANDTrafficCar::CanInteract_Implementation(const AActor*) const { return Speed < 200.0f; }

void ARANDTrafficCar::OnInteract_Implementation(AActor* Interactor)
{
	if (ARANDVehicle* Real = BecomeReal())
	{
		for (TActorIterator<ARANDTraffic> It(GetWorld()); It; ++It) It->Adopt(Real);
		Real->TheftHeat = bParked ? 15.0f : 30.0f; // with somebody in it, that is a hijacking
		IInteractable::Execute_OnInteract(Real, Interactor);
	}
}

// --- The streets --------------------------------------------------------------

namespace
{
	/** Keep left. */
	FVector2D TrafficLeft(const FVector2D& Way) { return FVector2D(Way.Y, -Way.X); }
	float TrafficYaw(const FVector2D& Way) { return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X))); }
	/** How far somebody turns who comes in this way and goes out that way, degrees: right is positive. */
	float TrafficBend(const FVector2D& In, const FVector2D& Out) { return static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(In.X * Out.Y - In.Y * Out.X, In | Out))); }
	constexpr float TrafficRoadHeight = 4.0f;
	constexpr float TrafficBraking = 650.0f;
	constexpr float BehindTheLine = 660.0f;          // how far short of the junction a car waits: the zebra is in between
	constexpr double KerbNear = 8500.0, KerbGone = 11500.0, KerbSeen = 5600.0;
}

ARANDTraffic::ARANDTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ARANDTraffic::BeginPlay()
{
	Super::BeginPlay();
	for (int32 i = 1; i < RANDCars::Num; ++i) Bodies.Add(RANDCars::LoadMesh(i));
	for (int32 i = 0; i < Cars; ++i) AddDriver(true);
	for (TActorIterator<ARANDShop> It(GetWorld()); It; ++It) KeepClear.Add(FVector2D(It->GetDoor()));
	// Room to drive off: nobody parks him in.
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) KeepClear.Add(FVector2D(It->GetActorLocation() + It->GetActorForwardVector() * 700.0));
	if (const AActor* Rank = URANDMissionManager::FindPlace(this, TEXT("Place_ParkStation"))) KeepClear.Add(FVector2D(Rank->GetActorLocation()));
	KeepClear.Add(FVector2D(RANDStreets::DriveX, RANDStreets::DriveStart));
	WatchKerbs(true);
}

int32 ARANDTraffic::CountMoving() const
{
	int32 Moving = 0;
	for (const FDriver& D : Drivers) Moving += D.Body.IsValid() && D.Speed > 100.0f;
	return Moving;
}

TArray<FString> ARANDTraffic::Describe() const
{
	TArray<FString> Out;
	for (int32 i = 0; i < Drivers.Num(); ++i)
	{
		const FDriver& D = Drivers[i];
		if (!D.Body.IsValid()) continue;
		Out.Add(FString::Printf(TEXT("%d %s at %.0f,%.0f on road %d to junction %d and then %d%s speed %.0f clear %.0f waited %.0f stuck %.0f for %s%s"), i, *D.Body->GetName(), D.Body->GetActorLocation().X, D.Body->GetActorLocation().Y,
			D.Road, D.To, D.Next, D.bTurning ? TEXT(" (turning)") : TEXT(""), D.Speed, FMath::Min(D.Clear, 9999.0f), D.Waited, D.Stuck, D.InFront.IsValid() ? *D.InFront->GetName() : TEXT("nobody"), D.bHolds ? TEXT(", holds the junction") : TEXT("")));
	}
	return Out;
}

AActor* ARANDTraffic::FindDriving(TSubclassOf<AActor> Kind) const
{
	for (const FDriver& D : Drivers) if (D.Body.IsValid() && D.Body->IsA(Kind) && !D.bTurning && D.Speed > 500.0f && D.Clear > 2600.0f && D.Along > 1200.0f && D.Along < 2400.0f) return D.Body.Get();
	return nullptr;
}

bool ARANDTraffic::IsFirst(const FDriver& D) const
{
	const FRANDRoads& Net = FRANDRoads::Get();
	const int32 Lanes = Net.Roads[D.Road].Lanes;
	const bool bRight = TrafficBend(-Net.WayOut(D.Road, D.To), Net.WayOut(D.Next, D.To)) > 28.0f;
	for (const FDriver& O : Drivers)
	{
		if (O.Road != D.Road || O.To != D.To || O.bTurning || O.Along <= D.Along) continue;
		const bool bInside = FMath::Min(D.Pick, Lanes - 1) < FMath::Min(O.Pick, Lanes - 1);
		if (!bInside || bRight || TrafficBend(-Net.WayOut(O.Road, O.To), Net.WayOut(O.Next, O.To)) < 28.0f) return false;
	}
	return true;
}

bool ARANDTraffic::IsTaken(const FDriver& D) const
{
	const FRANDRoads& Net = FRANDRoads::Get();
	const FVector2D MyIn = -Net.WayOut(D.Road, D.To), MyOut = Net.WayOut(D.Next, D.To);
	const auto Cuts = [&](const FDriver& O)
	{
		// Straight on past somebody coming the other way is fine; a right turn is across his bows.
		const FVector2D HisIn = -Net.WayOut(O.Road, O.To), HisOut = Net.WayOut(O.Next, O.To);
		return (MyIn | HisIn) > -0.75 || TrafficBend(HisIn, HisOut) > 28.0f || TrafficBend(MyIn, MyOut) > 28.0f;
	};
	const int32 Lanes = Net.Roads[D.Road].Lanes, LanesOut = Net.Roads[D.Next].Lanes;
	const int32 MyLane = FMath::Min(D.Pick, Lanes - 1);
	for (const FDriver& O : Drivers)
	{
		if (&O == &D || !O.bHolds || O.To != D.To) continue;
		if (O.Road != D.Road)
		{
			if (Cuts(O)) return true;
			continue;
		}
		// From the lane beside his: their ways cross when the one on the left turns further right, and meet when both want the same lane.
		const int32 HisLane = FMath::Min(O.Pick, Lanes - 1);
		if (HisLane == MyLane) continue;
		if (O.Next == D.Next)
		{
			if (FMath::Min(O.Pick, LanesOut - 1) == FMath::Min(D.Pick, LanesOut - 1)) return true;
			continue;
		}
		const float MyBend = TrafficBend(MyIn, MyOut), HisBend = TrafficBend(-Net.WayOut(O.Road, O.To), Net.WayOut(O.Next, O.To));
		if ((MyLane < HisLane) == (MyBend > HisBend)) return true;
	}
	// With a steady stream from the other side a right turn never gets its chance: whoever has stood at the line longest goes first.
	const float Now = GetWorld()->GetTimeSeconds();
	for (const FDriver& O : Drivers)
	{
		if (&O == &D || O.To != D.To || O.Road == D.Road || O.bTurning || O.bHolds || O.Stuck < 20.0f || O.Stuck <= D.Stuck) continue;
		const float Left = static_cast<float>(DriveLength(O.Road, O.To)) - O.Along;
		if (Left > BehindTheLine + 250.0f || O.Clear <= Left || !Cuts(O) || !IsFirst(O)) continue;
		if (!bRobotsWork || !Net.Junctions[O.To].bRobots || Net.Signal(O.To, O.Road, Now) == ERANDSignal::Green) return true;
	}
	return false;
}

ARANDTrafficCar* ARANDTraffic::FindParked(const FVector& To) const
{
	ARANDTrafficCar* Best = nullptr;
	for (const FParkedCar& P : Parked)
	{
		if (P.Body.IsValid() && (!Best || FVector::Dist(P.Body->GetActorLocation(), To) < FVector::Dist(Best->GetActorLocation(), To))) Best = P.Body.Get();
	}
	return Best;
}

void ARANDTraffic::WatchKerbs(bool bFirst)
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const AActor* Eyes = Player && Player->GetVehicle() ? static_cast<const AActor*>(Player->GetVehicle()) : Player;
	const FVector2D Him = Eyes ? FVector2D(Eyes->GetActorLocation()) : FVector2D::ZeroVector;
	for (int32 i = Parked.Num() - 1; i >= 0; --i)
	{
		ARANDTrafficCar* Car = Parked[i].Body.Get();
		if (Car && FVector2D::Distance(FVector2D(Car->GetActorLocation()), Him) < KerbGone) continue;
		if (Car) Car->Destroy();
		Parked.RemoveAtSwap(i);
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector2D Look = PC && PC->PlayerCameraManager ? FVector2D(PC->PlayerCameraManager->GetCameraRotation().Vector()).GetSafeNormal() : FVector2D(1.0, 0.0);
	// Wherever he left it, there is room to drive off when he comes back.
	const ARANDVehicle* Left = Player && !Player->GetVehicle() ? Player->GetLastVehicle() : nullptr;
	const FVector2D HisCar = Left ? FVector2D(Left->GetActorLocation() + Left->GetActorForwardVector() * 350.0) : FVector2D(1.0e9, 1.0e9);
	const FRANDRoads& Net = FRANDRoads::Get();
	TArray<int32> Kerbs;
	Net.Near(Him, KerbNear, Kerbs);
	for (int32 Round = 0; Round < (bFirst ? MostParked : 2) && Parked.Num() < MostParked; ++Round)
	{
		int32 Slot = 0;
		double Nearest = KerbNear;
		FVector2D Place;
		float Yaw = 0.0f;
		for (const int32 Road : Kerbs)
		{
			const FRANDRoad& R = Net.Roads[Road];
			if (R.Half < 600.0 || R.Kind >= ERANDRoad::Avenue) continue; // no room, or nobody would dare
			const double Mid = R.Length * 0.5;
			FVector2D MidWay;
			const FVector2D MidAt = Net.PointAt(Road, Mid, &MidWay);
			const ERANDArea Area = URANDCity::AreaAt(MidAt - TrafficLeft(MidWay) * 1200.0);
			const uint32 Odds = Area == ERANDArea::Parktown ? 18 : Area == ERANDArea::CityDeep ? 26 : 44;
			const double First = FMath::Max(1750.0, R.StopA + 890.0), Final = R.Length - FMath::Max(1750.0, R.StopB + 890.0);
			for (int32 k = 0; First + k * 640.0 < Final; ++k) for (int32 s = 0; s < 2; ++s)
			{
				const int32 Id = Road * 256 + k * 2 + s;
				if (GetTypeHash(Id * 7919 + 17) % 100 >= Odds) continue;
				FVector2D Way;
				const FVector2D On = Net.PointAt(Road, First + k * 640.0, &Way), At = On - TrafficLeft(Way) * (s ? 1.0 : -1.0) * (R.Half - 110.0);
				const double Away = FVector2D::Distance(At, Him);
				if (Away >= Nearest || Away < 700.0 || FVector2D::Distance(At, HisCar) < 1150.0 || Parked.ContainsByPredicate([Id](const FParkedCar& P) { return P.Slot == Id; })) continue;
				if (!bFirst && Away < KerbSeen && (Look | (At - Him).GetSafeNormal()) > 0.35) continue;
				if (KeepClear.ContainsByPredicate([&At](const FVector2D& K) { return FVector2D::Distance(K, At) < 1500.0; })) continue;
				// Nose the way the traffic goes on that side: everybody keeps left.
				const float Facing = TrafficYaw(s ? -Way : Way);
				if (GetWorld()->OverlapAnyTestByObjectType(FVector(At, 95.0), FQuat(FRotator(0.0f, Facing, 0.0f)), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), FCollisionShape::MakeBox(FVector(330.0f, 112.0f, 60.0f)))) continue;
				Slot = Id;
				Nearest = Away;
				Place = At;
				Yaw = Facing;
			}
		}
		if (Nearest >= KerbNear) return;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARANDTrafficCar* Car = GetWorld()->SpawnActor<ARANDTrafficCar>(ARANDTrafficCar::StaticClass(), FVector(Place, TrafficRoadHeight), FRotator(0.0f, Yaw + FMath::FRandRange(-1.6f, 1.6f), 0.0f), Params);
		if (!Car) return;
		Car->bParked = true;
		Car->Model = RANDCars::Pick(URANDCity::AreaAt(Place));
		Car->Paint = RANDCars::PickPaint(Car->Model);
		Car->ApplyPaint();
		Parked.Add({ Car, Slot });
	}
}

/** Where somebody is who has driven this far down this road towards that junction, in that lane from the kerb, and which way he looks there. */
FVector2D ARANDTraffic::OnLane(int32 Road, int32 To, double Gone, int32 Pick, FVector2D* OutWay) const
{
	const FRANDRoads& Net = FRANDRoads::Get();
	const FRANDRoad& R = Net.Roads[Road];
	const bool bUp = R.B == To;
	const double At = bUp ? Gone : R.Length - Gone;
	// The way the road runs over a car's length, so that nobody jerks round a bend.
	FVector2D Way = (Net.PointAt(Road, At + 190.0) - Net.PointAt(Road, At - 190.0)).GetSafeNormal() * (bUp ? 1.0 : -1.0);
	if (OutWay) *OutWay = Way;
	return Net.PointAt(Road, At) + TrafficLeft(Way) * (R.Lane - FMath::Min(Pick, R.Lanes - 1) * R.LaneWide);
}

double ARANDTraffic::DriveLength(int32 Road, int32 To) const
{
	const FRANDRoads& Net = FRANDRoads::Get();
	return FMath::Max(120.0, Net.Roads[Road].Length - Net.Back(Road, To) - Net.Back(Road, Net.Other(Road, To)));
}

/** One way, and off the map: nobody could come back. */
bool ARANDTraffic::LeadsNowhere(int32 Road)
{
	const FRANDRoads& Net = FRANDRoads::Get();
	return Net.Roads[Road].bOneWay && Net.Junctions[Net.Roads[Road].B].Roads.Num() < 2;
}

int32 ARANDTraffic::PickTurn(int32 Road, int32 To) const
{
	const FRANDRoads& Net = FRANDRoads::Get();
	const FVector2D In = -Net.WayOut(Road, To);
	int32 Best = Road; // the end of the road: round and back
	float Most = -1.0f;
	for (const int32 Way : Net.Junctions[To].Roads)
	{
		if (Way == Road || !Net.CanEnter(Way, To) || Net.Roads[Way].Kind == ERANDRoad::Drive || LeadsNowhere(Way)) continue;
		// Big roads draw more people, and most of them go straight on.
		const float Pull = FMath::FRand() * (1.0f + 0.5f * static_cast<int32>(Net.Roads[Way].Kind)) * (FMath::Abs(TrafficBend(In, Net.WayOut(Way, To))) < 30.0f ? 1.6f : 1.0f);
		if (Pull > Most) { Most = Pull; Best = Way; }
	}
	return Best;
}

bool ARANDTraffic::AddDriver(bool bAnywhere)
{
	const AActor* Player = ARANDCharacter::Get(this);
	const FVector2D Him = Player ? FVector2D(Player->GetActorLocation()) : FVector2D::ZeroVector;
	// The roads round him, the longer ones more often.
	const FRANDRoads& Net = FRANDRoads::Get();
	TArray<int32> Roads;
	Net.Near(Him, Near, Roads);
	Roads.RemoveAll([&Net](int32 R) { return Net.Roads[R].Kind == ERANDRoad::Drive || Net.Roads[R].Length < 2600.0 || LeadsNowhere(R); });
	double Whole = 0.0;
	for (const int32 R : Roads) Whole += FMath::Min(Net.Roads[R].Length, 20000.0);
	for (int32 Try = 0; Try < 24 && Roads.Num() > 0; ++Try)
	{
		FDriver D;
		double Pick = FMath::FRandRange(0.0, Whole);
		D.Road = Roads.Last();
		for (const int32 R : Roads) if ((Pick -= FMath::Min(Net.Roads[R].Length, 20000.0)) <= 0.0) { D.Road = R; break; }
		D.To = Net.Roads[D.Road].bOneWay || FMath::RandBool() ? Net.Roads[D.Road].B : Net.Roads[D.Road].A;
		const double Long = DriveLength(D.Road, D.To);
		if (Long < 900.0) continue;
		D.Along = static_cast<float>(FMath::FRandRange(200.0, Long - 600.0));
		D.Pick = FMath::RandHelper(3) ? 0 : FMath::RandRange(1, 2); // most keep to the slow lane
		FVector2D Way;
		const FVector At(OnLane(D.Road, D.To, Net.Back(D.Road, Net.Other(D.Road, D.To)) + D.Along, D.Pick, &Way), TrafficRoadHeight);
		const double Away = FVector2D::Distance(FVector2D(At), Him);
		if (Away > Near || (Player && Away < (bAnywhere ? 1500.0 : 6000.0))) continue;
		const FRotator Facing(0.0f, TrafficYaw(Way), 0.0f);
		if (GetWorld()->OverlapAnyTestByObjectType(At + FVector(0, 0, 90), FQuat(Facing), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), FCollisionShape::MakeBox(FVector(700.0f, 120.0f, 60.0f)))) continue;
		D.Next = PickTurn(D.Road, D.To);
		D.Haste = FMath::FRandRange(0.82f, 1.14f);
		D.Cruise = Net.Roads[D.Road].Speed * D.Haste;
		D.Speed = D.Cruise * 0.7f;

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (FMath::FRand() < 0.3f)
		{
			ARANDTaxi* Taxi = GetWorld()->SpawnActor<ARANDTaxi>(ARANDTaxi::StaticClass(), At + FVector(0.0f, 0.0f, 82.0f), Facing, Params);
			D.Haste *= 1.15f; // of course
			D.Cruise *= 1.15f;
			D.Body = Taxi;
		}
		else if (ARANDTrafficCar* Car = GetWorld()->SpawnActor<ARANDTrafficCar>(ARANDTrafficCar::StaticClass(), At, Facing, Params))
		{
			Car->Model = RANDCars::Pick(URANDCity::AreaAt(FVector2D(At)));
			Car->Paint = RANDCars::PickPaint(Car->Model);
			Car->ApplyPaint();
			D.Body = Car;
		}
		if (!D.Body.IsValid()) return false;
		Drivers.Add(D);
		return true;
	}
	return false;
}

bool ARANDTraffic::IsInRing(int32 Index) const
{
	int32 At = Index;
	for (int32 Step = 0; Step < 8; ++Step)
	{
		const FDriver& D = Drivers[At];
		if (D.Speed > 30.0f || D.Clear > 100.0f || !D.InFront.IsValid()) return false;
		At = Drivers.IndexOfByPredicate([&D](const FDriver& O) { return O.Body == D.InFront; });
		if (At == Index) return true;
		// The first of them on the list goes, so that only one does.
		if (At == INDEX_NONE || (At < Index && Drivers[At].bTurning)) return false;
	}
	return false;
}

float ARANDTraffic::LookAhead(FDriver& D) const
{
	const bool bThrough = D.Through > GetWorld()->GetTimeSeconds();
	const AActor* Me = D.Body.Get();
	const float Reach = 420.0f + D.Speed * D.Speed / (2.0f * TrafficBraking) + D.Speed * 0.3f;
	const FVector Nose = FVector(Me->GetActorLocation().X, Me->GetActorLocation().Y, 95.0f) + Me->GetActorForwardVector() * 150.0f;
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_Vehicle);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RANDTraffic), false, Me);
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, Nose, Nose + Me->GetActorForwardVector() * Reach, Me->GetActorQuat(), Objects, FCollisionShape::MakeBox(FVector(20.0f, 95.0f, 45.0f)), Params);
	float Clear = MAX_flt;
	for (const FHitResult& Hit : Hits)
	{
		if (bThrough && Drivers.ContainsByPredicate([&Hit](const FDriver& O) { return O.Body == Hit.GetActor() && O.bHolds; })) continue;
		// Triggers and prompts are not obstacles; people and metal are.
		if (Hit.GetComponent() && Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block && Hit.Distance - 130.0f < Clear)
		{
			Clear = Hit.Distance - 130.0f;
			D.InFront = Hit.GetActor();
		}
	}
	return Clear;
}

void ARANDTraffic::Drive(int32 Index, float Dt)
{
	const FRANDRoads& Net = FRANDRoads::Get();
	FDriver& D = Drivers[Index];
	AActor* Body = D.Body.Get();
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now >= D.NextLook)
	{
		D.NextLook = Now + 0.12f;
		if (D.bTurning && D.Stuck > 5.0f && Now > D.Through && IsInRing(Index)) D.Through = Now + 5.0f;
		D.Clear = LookAhead(D);
	}

	float Room = D.Clear;
	float Target = D.Cruise;
	FVector2D At, Facing;
	if (!D.bTurning)
	{
		const double Behind = Net.Back(D.Road, Net.Other(D.Road, D.To));
		const float Left = static_cast<float>(DriveLength(D.Road, D.To)) - D.Along;
		const float Bend = TrafficBend(-Net.WayOut(D.Road, D.To), Net.WayOut(D.Next, D.To));
		const float TurnSpeed = FMath::Abs(Bend) < 28.0f ? 800.0f : 430.0f;
		Target = FMath::Min(Target, FMath::Sqrt(TurnSpeed * TurnSpeed + 2.0f * TrafficBraking * 0.6f * FMath::Max(Left, 0.0f)));
		// Slower where the road itself bends.
		FVector2D Soon;
		OnLane(D.Road, D.To, FMath::Min(Behind + D.Along + 1500.0, Net.Roads[D.Road].Length), D.Pick, &Soon);
		At = OnLane(D.Road, D.To, Behind + D.Along, D.Pick, &Facing);
		Target *= FMath::Clamp(1.0f - 1.3f * (1.0f - static_cast<float>(Soon | Facing)), 0.42f, 1.0f);
		if (Left < 2000.0f)
		{
			// Only whoever is first in the lane, with nothing in the way, may take the junction. Anyone
			// else holding it would block the very car that has to move first.
			// On a road with two lanes whoever waits to turn right does not hold up the lane beside him.
			const bool bMayGo = D.Clear > Left && IsFirst(D);
			// On amber the one still waiting to turn right gets his chance.
			const ERANDSignal Lamp = bRobotsWork && Net.Junctions[D.To].bRobots ? Net.Signal(D.To, D.Road, Now) : ERANDSignal::Green;
			const bool bShown = Lamp == ERANDSignal::Green || (Lamp == ERANDSignal::Amber && Bend > 28.0f);
			if (D.bHolds && !bMayGo && Left > BehindTheLine) D.bHolds = false;
			else if (!D.bHolds && bMayGo && bShown && !IsTaken(D)) D.bHolds = true;
			if (!D.bHolds) Room = FMath::Min(Room, Left - BehindTheLine);
		}
		if (Left <= 0.0f && Room > 0.0f)
		{
			D.bTurning = true;
			D.Along = 0.0f;
		}
	}
	if (D.bTurning)
	{
		FVector2D In, Out;
		const int32 After = Net.Other(D.Next, D.To);
		const FVector2D A = OnLane(D.Road, D.To, Net.Roads[D.Road].Length - Net.Back(D.Road, D.To), D.Pick, &In), C = OnLane(D.Next, After, Net.Back(D.Next, D.To), D.Pick, &Out);
		// Where the two lanes cross; halfway when going straight on, or round the far side at the end of a road.
		const float Bend = TrafficBend(In, Out);
		const double Cross = In.X * Out.Y - In.Y * Out.X;
		FVector2D B = (A + C) * 0.5;
		if (D.Next == D.Road) B = (A + C) * 0.5 + In * 700.0;
		else if (FMath::Abs(Bend) > 14.0f && FMath::Abs(Cross) > 0.05)
		{
			const FVector2D To = C - A;
			const double HowFar = (To.X * Out.Y - To.Y * Out.X) / Cross;
			if (HowFar > 0.0 && HowFar < FVector2D::Distance(A, C) * 1.6) B = A + In * HowFar;
		}
		const float Length = (FVector2D::Distance(A, B) + FVector2D::Distance(B, C) + FVector2D::Distance(A, C)) * 0.5f;
		const float T = FMath::Clamp(D.Along / Length, 0.0f, 1.0f);
		At = FMath::Lerp(FMath::Lerp(A, B, T), FMath::Lerp(B, C, T), T);
		Facing = ((B - A) * (1.0f - T) + (C - B) * T).GetSafeNormal();
		Target = FMath::Min(Target, FMath::Abs(Bend) < 28.0f ? 900.0f : 450.0f);
		if (T >= 1.0f)
		{
			D.bHolds = D.bTurning = false;
			D.Along = 0.0f;
			D.Road = D.Next;
			D.To = After;
			D.Next = PickTurn(D.Road, D.To);
			D.Cruise = Net.Roads[D.Road].Speed * D.Haste;
		}
	}

	const bool bTaxi = Body->IsA<ARANDTaxi>();
	// Blue lights near on this street: over to the left, and slowly.
	const FVector2D Way = Facing;
	const bool bGiveWay = Sirens.ContainsByPredicate([&At, &Way](const FVector2D& S) { return FVector2D::Distance(S, At) < 3600.0 && FMath::Abs(FVector2D::CrossProduct(Way, S - At)) < 1100.0; });
	D.Aside = FMath::FInterpConstantTo(D.Aside, bGiveWay ? 1.0f : 0.0f, Dt, bGiveWay ? 0.9f : 0.5f);
	if (D.Aside > 0.0f)
	{
		Target *= 1.0f - 0.72f * D.Aside;
		if (!D.bTurning) At += TrafficLeft(Facing) * 165.0 * FMath::SmoothStep(0.0f, 1.0f, D.Aside) * FMath::Clamp((D.Along - 100.0f) / 700.0f, 0.0f, 1.0f);
	}
	if (D.Pause > 0.0f)
	{
		D.Pause -= Dt;
		Room = 0.0f;
	}
	else if (bTaxi && !D.bTurning && !D.bHolds && D.Along > 1500.0f && Net.Roads[D.Road].Kind < ERANDRoad::Highway && FMath::FRand() < Dt * 0.035f)
	{
		// Somebody said "after robots". He stops where he is.
		D.Pause = FMath::FRandRange(2.5f, 5.5f);
	}
	Target = FMath::Min(Target, Room <= 0.0f ? 0.0f : FMath::Sqrt(2.0f * TrafficBraking * Room));
	D.Speed = FMath::FInterpConstantTo(D.Speed, Target, Dt, D.Speed > Target ? TrafficBraking * 1.6f : 280.0f);
	const float Step = D.Speed * Dt;
	D.Along += Step;
	D.Clear -= Step;
	TotalDistance += Step;

	Body->SetActorLocationAndRotation(FVector(At, TrafficRoadHeight + (bTaxi ? 82.0f : 0.0f)) + D.Off, FRotator(0.0f, FMath::RadiansToDegrees(FMath::Atan2(Facing.Y, Facing.X)) + D.OffYaw, 0.0f));
	Body->GetRootComponent()->ComponentVelocity = FVector(Facing * D.Speed, 0.0f); // moved by hand, so whoever hits it has to be told
	const float Straighten = FMath::Max(0.0f, 1.0f - Step / 500.0f);
	D.Off *= Straighten;
	D.OffYaw *= Straighten;
	if (ARANDTrafficCar* Car = Cast<ARANDTrafficCar>(Body))
	{
		Car->Speed = D.Speed;
		Car->Roll(Step);
	}

	D.Stuck = D.Speed < 30.0f ? D.Stuck + Dt : 0.0f;

	// Held up by somebody on foot, or by Andre in a car: they let him know. A queue at the robots is only a queue.
	const APawn* His = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
	const bool bHeldUp = D.InFront.IsValid() && (D.InFront == His || D.InFront->IsA<ARANDCharacter_NPC>());
	D.Waited = D.Speed < 30.0f && D.Clear < 600.0f && bHeldUp ? D.Waited + Dt : 0.0f;
	if (D.Waited > 2.5f)
	{
		D.Waited = -4.0f;
		// Somebody on foot and a car can wait for each other all day: the one on foot gives way.
		if (ARANDCharacter_NPC* Walker = Cast<ARANDCharacter_NPC>(D.InFront.Get()))
		{
			const FVector Side = Body->GetActorRightVector();
			Walker->Dodge(Side * (((Walker->GetActorLocation() - Body->GetActorLocation()) | Side) >= 0.0f ? 420.0f : -420.0f));
		}
		const APawn* Pawn = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
		if (Pawn && FVector::Dist(Pawn->GetActorLocation(), Body->GetActorLocation()) < 1400.0f)
		{
			static const TCHAR* const Lines[] = { TEXT("Hey wena! Suka!"), TEXT("Move, my bru!"), TEXT("Voetsek, man!"), TEXT("Some of us have to work!") };
			ARANDHUD::Say(this, Body, Lines[FMath::RandRange(0, 3)]);
			URANDAudio::Play(this, ERANDSound::Horn, Body->GetActorLocation());
		}
	}
}

void ARANDTraffic::MakeRoomForCrashes()
{
	// A coupe on rails cannot crumple. Swap it before anything reaches it.
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
	{
		const FVector Velocity = It->GetVelocity();
		if (Velocity.SizeSquared2D() < FMath::Square(150.0f)) continue;
		for (FParkedCar& P : Parked)
		{
			ARANDTrafficCar* Car = P.Body.Get();
			if (!Car) continue;
			// Only when the way he is going meets it, seen from its own side: driving past a row of them is not a crash.
			const FTransform Stands = Car->GetActorTransform();
			const FVector From = Stands.InverseTransformPosition(It->GetActorLocation()), To = From + Stands.InverseTransformVectorNoScale(Velocity) * 0.45;
			if (!FMath::LineBoxIntersection(FBox(FVector(-480.0, -235.0, -200.0), FVector(500.0, 235.0, 300.0)), From, To, To - From) && !FBox(FVector(-480.0, -235.0, -200.0), FVector(500.0, 235.0, 300.0)).IsInside(From)) continue;
			if (ARANDVehicle* Real = Car->BecomeReal()) Abandoned.Add(Real);
		}
		for (FDriver& D : Drivers)
		{
			ARANDTrafficCar* Car = Cast<ARANDTrafficCar>(D.Body.Get());
			if (!Car) continue;
			const FVector2D Gap(It->GetActorLocation() - Car->GetActorLocation());
			if (Gap.SizeSquared() > FMath::Square(3000.0f)) continue;
			const FVector2D Closing = FVector2D(Velocity) - FVector2D(Car->GetActorForwardVector()) * D.Speed;
			const float When = FMath::Clamp(-(Gap | Closing) / FMath::Max(1.0, Closing.SizeSquared()), 0.0, 0.45);
			if ((Gap + Closing * When).SizeSquared() > FMath::Square(430.0f)) continue;
			// Side by side in their own lanes is not a crash.
			if (FMath::Abs(Gap | FVector2D(Car->GetActorRightVector())) > 260.0f && FMath::Abs(Closing | FVector2D(Car->GetActorRightVector())) < 250.0f) continue;
			if (ARANDVehicle* Real = Car->BecomeReal()) Abandoned.Add(Real);
		}
	}
}

void ARANDTraffic::Tidy()
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	auto OutOfSight = [Player](const AActor* A) { return Player && !A->WasRecentlyRendered(1.0f) && FVector::Dist(A->GetActorLocation(), Player->GetActorLocation()) > 4000.0f; };
	for (int32 i = Drivers.Num() - 1; i >= 0; --i)
	{
		AActor* Body = Drivers[i].Body.Get();
		// A knot he is looking at comes undone too, only later: otherwise a blocked crossing stays blocked for as long as he sits in it.
		if (Body && Player && ((OutOfSight(Body) && (Drivers[i].Stuck > 20.0f || FVector::Dist2D(Body->GetActorLocation(), Player->GetActorLocation()) > Far))
			|| (Drivers[i].Stuck > 45.0f && FVector::Dist2D(Body->GetActorLocation(), Player->GetActorLocation()) > 1500.0)))
		{
			Body->Destroy(); // boxed in for good, or left behind, and nobody is looking
			Body = nullptr;
		}
		const ARANDTaxi* Taxi = Cast<ARANDTaxi>(Body);
		if (Body && !(Taxi && Taxi->IsKnockedAway())) continue;
		Drivers[i].bHolds = false;
		if (Taxi) Shaken.Add(Drivers[i]);
		Drivers.RemoveAt(i);
	}

	// Wrecks go when he cannot see them go, but never the car he came in.
	Abandoned.RemoveAll([](const TWeakObjectPtr<ARANDVehicle>& V) { return !V.IsValid() || V->bKept; });
	for (const TWeakObjectPtr<ARANDVehicle>& V : Abandoned)
	{
		if (V->bKept || V->IsOccupied() || !OutOfSight(V.Get()) || (Player && Player->GetLastVehicle() == V.Get())) continue;
		V->Destroy();
		break;
	}
}

void ARANDTraffic::Recover(float Dt)
{
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	for (int32 i = Shaken.Num() - 1; i >= 0; --i)
	{
		FDriver D = Shaken[i];
		ARANDTaxi* Taxi = Cast<ARANDTaxi>(D.Body.Get());
		if (!Taxi) { Shaken.RemoveAt(i); continue; }
		Shaken[i].Rest = Taxi->GetVelocity().Size() < 20.0f ? D.Rest + Dt : 0.0f;
		if (D.Rest < 4.0f) continue;

		// Still on its wheels, in its own lane and more or less facing the way it was going: the driver
		// swears, starts up and goes on. Otherwise it stays a wreck until nobody is looking.
		const FRANDRoads& Net = FRANDRoads::Get();
		const FVector Place = Taxi->GetActorLocation();
		const double Behind = Net.Back(D.Road, Net.Other(D.Road, D.To));
		FVector2D On;
		double Gone = 0.0;
		const bool bSame = Net.Nearest(FVector2D(Place), &On, &Gone) == D.Road;
		if (Net.Roads[D.Road].A == D.To) Gone = Net.Roads[D.Road].Length - Gone;
		D.Along = static_cast<float>(Gone - Behind);
		FVector2D Heading;
		const FVector2D Aside = FVector2D(Place) - OnLane(D.Road, D.To, Gone, D.Pick, &Heading);
		D.OffYaw = FMath::FindDeltaAngleDegrees(TrafficYaw(Heading), Taxi->GetActorRotation().Yaw);
		if (!D.bTurning && D.Along > 0.0f && D.Along < DriveLength(D.Road, D.To) - 100.0 && bSame && Aside.Size() < 220.0f
			&& FMath::Abs(D.OffYaw) < 35.0f && Taxi->GetActorUpVector().Z > 0.96f)
		{
			Taxi->Settle();
			D.Off = FVector(Aside, Place.Z - TrafficRoadHeight - 82.0f);
			D.Speed = D.Clear = D.Waited = D.NextLook = D.Stuck = D.Rest = 0.0f;
			Drivers.Add(D);
			Shaken.RemoveAt(i);
			if (Player && FVector::Dist(Player->GetActorLocation(), Place) < 2500.0f) ARANDHUD::Say(this, Taxi, TEXT("My taxi! You're paying for that!"));
			continue;
		}
		if (Player && !Taxi->WasRecentlyRendered(1.0f) && FVector::Dist(Place, Player->GetActorLocation()) > 4000.0f)
		{
			Taxi->Destroy();
			Shaken.RemoveAt(i);
		}
	}
}

void ARANDTraffic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Recover(FMath::Min(DeltaSeconds, 0.1f));
	Tidy();
	MakeRoomForCrashes();
	Tidy();
	const ARANDGameMode* GM = GetWorld()->GetAuthGameMode<ARANDGameMode>();
	bRobotsWork = !GM || !GM->GetWeatherComponent()->IsLoadShedding();
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	SirensIn -= DeltaSeconds;
	if (SirensIn <= 0.0f)
	{
		SirensIn = 0.25f;
		Sirens.Reset();
		for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->IsSirenOn()) Sirens.Add(FVector2D(It->GetActorLocation()));
	}
	for (int32 i = 0; i < Drivers.Num(); ++i) Drive(i, Dt);
	if (const ARANDCharacter* Andre = ARANDCharacter::Get(this))
	{
		const FVector Him = Andre->GetVehicle() ? Andre->GetVehicle()->GetActorLocation() : Andre->GetActorLocation();
		if (FVector::Dist2D(Him, Was) > 6000.0)
		{
			// Fast travel: these streets were busy before he got here.
			for (int32 i = 0; i < Cars && Drivers.Num() + Shaken.Num() < Cars; ++i) AddDriver(true);
			WatchKerbs(true);
		}
		Was = Him;
	}
	KerbIn -= DeltaSeconds;
	if (KerbIn <= 0.0f)
	{
		KerbIn = 0.4f;
		WatchKerbs(false);
	}
	RefillIn -= DeltaSeconds;
	if (RefillIn <= 0.0f)
	{
		RefillIn = 4.0f;
		// After a long drive the streets here are empty: fill them, not one car at a time.
		for (int32 i = 0; i < 4 && Drivers.Num() + Shaken.Num() < Cars && Abandoned.Num() < 6; ++i) AddDriver(false);
	}
}
