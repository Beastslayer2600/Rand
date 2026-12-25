// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDTraffic.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDHUD.h"
#include "RANDVehicle.h"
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
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	const FVector Size(4.8f, 1.85f, 1.05f);
	Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
	SetRootComponent(Shell);
	Shell->SetStaticMesh(Cube.Object);
	Shell->SetRelativeScale3D(Size);
	Shell->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Shell->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Shell->SetCanEverAffectNavigation(false);
	Shell->ComponentTags.Add(TEXT("Taxi"));

	auto Add = [&](const TCHAR* Name, UStaticMesh* Mesh, FVector At, FVector Dim, FRotator Turn = FRotator::ZeroRotator)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Shell);
		Part->SetStaticMesh(Mesh);
		Part->SetUsingAbsoluteScale(true);
		Part->SetRelativeLocationAndRotation(At / Size, Turn);
		Part->SetRelativeScale3D(Dim / 100.0f);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Parts.Add(Part);
	};
	// Measured from the middle of the body box, which rides 30 cm up. Glass, roof, stripe, lights, wheels.
	Add(TEXT("Windows"), Cube.Object, FVector(-25.0f, 0.0f, 88.0f), FVector(410.0f, 174.0f, 78.0f));
	Add(TEXT("Roof"), Cube.Object, FVector(-30.0f, 0.0f, 134.0f), FVector(395.0f, 172.0f, 14.0f));
	Add(TEXT("Stripe"), Cube.Object, FVector(0.0f, 0.0f, 14.0f), FVector(484.0f, 188.0f, 16.0f));
	Add(TEXT("Nose"), Cube.Object, FVector(238.0f, 0.0f, -12.0f), FVector(10.0f, 150.0f, 22.0f));
	Add(TEXT("Tail"), Cube.Object, FVector(-239.0f, 0.0f, 0.0f), FVector(8.0f, 176.0f, 16.0f));
	for (int32 i = 0; i < 4; ++i)
	{
		static const TCHAR* const Names[] = { TEXT("W0"), TEXT("W1"), TEXT("W2"), TEXT("W3") };
		Add(Names[i], Tube.Object, FVector(i < 2 ? 155.0f : -155.0f, i % 2 ? 86.0f : -86.0f, -49.0f), FVector(68.0f, 68.0f, 26.0f), FRotator(0.0f, 0.0f, 90.0f));
	}
}

void ARANDTaxi::BeginPlay()
{
	Super::BeginPlay();
	auto Skin = [](UStaticMeshComponent* Part, const TCHAR* Name)
	{
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/RAND/Materials/%s.%s"), Name, Name))) Part->SetMaterial(0, M);
	};
	Skin(Shell, TEXT("MI_White"));
	static const TCHAR* const Skins[] = { TEXT("MI_Dark"), TEXT("MI_White"), TEXT("MI_Yellow"), TEXT("MI_Dark"), TEXT("MI_Red"), TEXT("MI_Dark"), TEXT("MI_Dark"), TEXT("MI_Dark"), TEXT("MI_Dark") };
	for (int32 i = 0; i < Parts.Num(); ++i) Skin(Parts[i], Skins[i]);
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
		Real->FinishSpawning(At);
		Real->GetMesh()->SetPhysicsLinearVelocity(Velocity);
	}
	Destroy();
	return Real;
}

FText ARANDTrafficCar::GetInteractionPrompt_Implementation() const { return FText::FromString(TEXT("[E]  Pull the driver out and take the car")); }
bool ARANDTrafficCar::CanInteract_Implementation(const AActor*) const { return Speed < 200.0f; }

void ARANDTrafficCar::OnInteract_Implementation(AActor* Interactor)
{
	if (ARANDVehicle* Real = BecomeReal())
	{
		for (TActorIterator<ARANDTraffic> It(GetWorld()); It; ++It) It->Adopt(Real);
		Real->TheftHeat = 30.0f; // with somebody in it, that is a hijacking
		IInteractable::Execute_OnInteract(Real, Interactor);
	}
}

// --- The streets --------------------------------------------------------------

namespace
{
	const FVector2D TrafficHeading[] = { FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0), FVector2D(0, -1) };
	/** Keep left. */
	FVector2D TrafficLeft(int32 Dir) { return FVector2D(TrafficHeading[Dir].Y, -TrafficHeading[Dir].X); }
	constexpr float TrafficRoadHeight = 4.0f;
	constexpr float TrafficBraking = 650.0f;
}

ARANDTraffic::ARANDTraffic()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ARANDTraffic::BeginPlay()
{
	Super::BeginPlay();
	for (int32 i = 0; i < Cars; ++i) AddDriver(true);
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
		const int32* Holder = Junctions.Find(D.Y * RANDStreets::N + D.X);
		Out.Add(FString::Printf(TEXT("%d %s at %.0f,%.0f dir %d to junction %d,%d%s speed %.0f clear %.0f waited %.0f stuck %.0f for %s, junction held by %d"), i, *D.Body->GetName(), D.Body->GetActorLocation().X, D.Body->GetActorLocation().Y,
			D.Dir, D.X, D.Y, D.bTurning ? TEXT(" (turning)") : TEXT(""), D.Speed, FMath::Min(D.Clear, 9999.0f), D.Waited, D.Stuck, D.InFront.IsValid() ? *D.InFront->GetName() : TEXT("nobody"), Holder ? *Holder : -1));
	}
	return Out;
}

AActor* ARANDTraffic::FindDriving(TSubclassOf<AActor> Kind) const
{
	for (const FDriver& D : Drivers) if (D.Body.IsValid() && D.Body->IsA(Kind) && !D.bTurning && D.Speed > 500.0f && D.Along > 1200.0f && D.Along < 2400.0f) return D.Body.Get();
	return nullptr;
}

FVector2D ARANDTraffic::Entry(int32 X, int32 Y, int32 Dir) const
{
	return FVector2D(RANDStreets::X[X], RANDStreets::Y[Y]) + TrafficLeft(Dir) * LaneOffset - TrafficHeading[Dir] * JunctionHalf;
}

FVector2D ARANDTraffic::Exit(int32 X, int32 Y, int32 Dir) const
{
	return FVector2D(RANDStreets::X[X], RANDStreets::Y[Y]) + TrafficLeft(Dir) * LaneOffset + TrafficHeading[Dir] * JunctionHalf;
}

int32 ARANDTraffic::PickTurn(int32 X, int32 Y, int32 Dir) const
{
	TArray<int32, TInlineAllocator<4>> Ways;
	for (int32 d = 0; d < 4; ++d)
	{
		if (d != (Dir + 2) % 4 && URANDCity::CanGo(X, Y, d)) Ways.Add(d);
	}
	return Ways[FMath::RandRange(0, Ways.Num() - 1)];
}

bool ARANDTraffic::AddDriver(bool bAnywhere)
{
	const AActor* Player = ARANDCharacter::Get(this);
	const FVector2D Him = Player ? FVector2D(Player->GetActorLocation()) : FVector2D::ZeroVector;
	// The streets round him, both ways.
	TArray<FIntVector> Pieces;
	for (int32 X = 0; X < RANDStreets::N; ++X) for (int32 Y = 0; Y < RANDStreets::N; ++Y) for (int32 d = 0; d < 4; ++d)
	{
		if (!URANDCity::CanGo(X, Y, d)) continue;
		const FVector2D A(RANDStreets::X[X], RANDStreets::Y[Y]), B(RANDStreets::X[X + FMath::RoundToInt(TrafficHeading[d].X)], RANDStreets::Y[Y + FMath::RoundToInt(TrafficHeading[d].Y)]);
		if (FVector2D::Distance(FMath::ClosestPointOnSegment2D(Him, A, B), Him) < Near) Pieces.Add(FIntVector(X, Y, d));
	}
	for (int32 Try = 0; Try < 16 && Pieces.Num() > 0; ++Try)
	{
		FDriver D;
		const FIntVector From = Pieces[FMath::RandRange(0, Pieces.Num() - 1)];
		const int32 FromX = From.X, FromY = From.Y;
		D.Dir = From.Z;
		D.X = FromX + FMath::RoundToInt(TrafficHeading[D.Dir].X);
		D.Y = FromY + FMath::RoundToInt(TrafficHeading[D.Dir].Y);
		const FVector2D Start = Exit(FromX, FromY, D.Dir);
		D.Along = FMath::FRandRange(200.0f, FVector2D::Distance(Start, Entry(D.X, D.Y, D.Dir)) - 600.0f);
		const FVector At(Start + TrafficHeading[D.Dir] * D.Along, TrafficRoadHeight);
		const double Away = FVector2D::Distance(FVector2D(At), Him);
		if (Away > Near || (Player && Away < (bAnywhere ? 1500.0 : 6000.0))) continue;
		if (GetWorld()->OverlapAnyTestByObjectType(At + FVector(0, 0, 90), FQuat(FRotator(0.0f, TrafficHeading[D.Dir].X == 0.0f ? 90.0f : 0.0f, 0.0f)),
			FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), FCollisionShape::MakeBox(FVector(700.0f, 120.0f, 60.0f)))) continue;
		D.NextDir = PickTurn(D.X, D.Y, D.Dir);
		D.Cruise = FMath::FRandRange(900.0f, 1250.0f);
		D.Speed = D.Cruise * 0.7f;

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FRotator Facing(0.0f, FMath::RadiansToDegrees(FMath::Atan2(TrafficHeading[D.Dir].Y, TrafficHeading[D.Dir].X)), 0.0f);
		if (FMath::FRand() < 0.5f)
		{
			ARANDTaxi* Taxi = GetWorld()->SpawnActor<ARANDTaxi>(ARANDTaxi::StaticClass(), At + FVector(0.0f, 0.0f, 82.0f), Facing, Params);
			D.Cruise *= 1.15f; // of course
			D.Body = Taxi;
		}
		else if (ARANDTrafficCar* Car = GetWorld()->SpawnActor<ARANDTrafficCar>(ARANDTrafficCar::StaticClass(), At, Facing, Params))
		{
			static const FLinearColor Paints[] = { FLinearColor(0.55f, 0.55f, 0.53f), FLinearColor(0.06f, 0.06f, 0.07f), FLinearColor(0.2f, 0.21f, 0.23f), FLinearColor(0.3f, 0.02f, 0.02f), FLinearColor(0.02f, 0.06f, 0.2f), FLinearColor(0.35f, 0.3f, 0.2f) };
			Car->Paint = Paints[FMath::RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(Paints)) - 1)];
			Car->ApplyPaint();
			D.Body = Car;
		}
		if (!D.Body.IsValid()) return false;
		Drivers.Add(D);
		return true;
	}
	return false;
}

float ARANDTraffic::LookAhead(FDriver& D) const
{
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
	FDriver& D = Drivers[Index];
	AActor* Body = D.Body.Get();
	const int32 Junction = D.X + D.Y * RANDStreets::N;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now >= D.NextLook)
	{
		D.NextLook = Now + 0.12f;
		D.Clear = LookAhead(D);
	}

	float Room = D.Clear;
	float Target = D.Cruise;
	FVector2D At, Facing;
	if (!D.bTurning)
	{
		const FVector2D From = Exit(D.X - FMath::RoundToInt(TrafficHeading[D.Dir].X), D.Y - FMath::RoundToInt(TrafficHeading[D.Dir].Y), D.Dir);
		const float Left = FVector2D::Distance(From, Entry(D.X, D.Y, D.Dir)) - D.Along;
		const float TurnSpeed = D.NextDir == D.Dir ? 800.0f : 430.0f;
		Target = FMath::Min(Target, FMath::Sqrt(TurnSpeed * TurnSpeed + 2.0f * TrafficBraking * 0.6f * FMath::Max(Left, 0.0f)));
		if (Left < 1300.0f)
		{
			// Only whoever is first in the lane, with nothing in the way, may take the junction. Anyone
			// else holding it would block the very car that has to move first.
			const bool bMayGo = D.Clear > Left && !Drivers.ContainsByPredicate([&D](const FDriver& O)
				{ return O.X == D.X && O.Y == D.Y && O.Dir == D.Dir && !O.bTurning && O.Along > D.Along; });
			const int32* Holder = Junctions.Find(Junction);
			const bool bMine = Holder && *Holder == Index;
			if (!Holder && bMayGo) Junctions.Add(Junction, Index);
			else if (bMine && !bMayGo)
			{
				Junctions.Remove(Junction);
				Room = FMath::Min(Room, Left - 60.0f);
			}
			else if (!bMine) Room = FMath::Min(Room, Left - 60.0f);
		}
		if (Left <= 0.0f && Room > 0.0f)
		{
			D.bTurning = true;
			D.Along = 0.0f;
		}
		At = From + TrafficHeading[D.Dir] * D.Along;
		Facing = TrafficHeading[D.Dir];
	}
	if (D.bTurning)
	{
		const FVector2D A = Entry(D.X, D.Y, D.Dir), C = Exit(D.X, D.Y, D.NextDir);
		// Where the two lanes cross; halfway when going straight on.
		const FVector2D Lane = FVector2D(RANDStreets::X[D.X], RANDStreets::Y[D.Y]);
		const FVector2D B = D.NextDir == D.Dir ? (A + C) * 0.5f : Lane + TrafficLeft(D.Dir) * LaneOffset + TrafficLeft(D.NextDir) * LaneOffset;
		const float Length = (FVector2D::Distance(A, B) + FVector2D::Distance(B, C) + FVector2D::Distance(A, C)) * 0.5f;
		const float T = FMath::Clamp(D.Along / Length, 0.0f, 1.0f);
		At = FMath::Lerp(FMath::Lerp(A, B, T), FMath::Lerp(B, C, T), T);
		Facing = ((B - A) * (1.0f - T) + (C - B) * T).GetSafeNormal();
		Target = FMath::Min(Target, D.NextDir == D.Dir ? 900.0f : 450.0f);
		if (T >= 1.0f)
		{
			Junctions.Remove(Junction);
			D.bTurning = false;
			D.Along = 0.0f;
			D.Dir = D.NextDir;
			D.X += FMath::RoundToInt(TrafficHeading[D.Dir].X);
			D.Y += FMath::RoundToInt(TrafficHeading[D.Dir].Y);
			D.NextDir = PickTurn(D.X, D.Y, D.Dir);
		}
	}

	Target = FMath::Min(Target, Room <= 0.0f ? 0.0f : FMath::Sqrt(2.0f * TrafficBraking * Room));
	D.Speed = FMath::FInterpConstantTo(D.Speed, Target, Dt, D.Speed > Target ? TrafficBraking * 1.6f : 280.0f);
	const float Step = D.Speed * Dt;
	D.Along += Step;
	D.Clear -= Step;
	TotalDistance += Step;

	const bool bTaxi = Body->IsA<ARANDTaxi>();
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

	// Held up by Andre himself: they let him know.
	D.Waited = D.Speed < 30.0f && D.Clear < 600.0f ? D.Waited + Dt : 0.0f;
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
		if (Body && Player && OutOfSight(Body) && (Drivers[i].Stuck > 40.0f || FVector::Dist2D(Body->GetActorLocation(), Player->GetActorLocation()) > Far))
		{
			Body->Destroy(); // boxed in for good, or left behind, and nobody is looking
			Body = nullptr;
		}
		const ARANDTaxi* Taxi = Cast<ARANDTaxi>(Body);
		if (Body && !(Taxi && Taxi->IsKnockedAway())) continue;
		if (Taxi) Shaken.Add(Drivers[i]);
		Drivers.RemoveAt(i);
		// Everybody after it has moved up a number.
		for (auto Hold = Junctions.CreateIterator(); Hold; ++Hold)
		{
			if (Hold.Value() == i) Hold.RemoveCurrent();
			else if (Hold.Value() > i) --Hold.Value();
		}
	}

	// Wrecks go when he cannot see them go, but never the car he came in.
	Abandoned.RemoveAll([](const TWeakObjectPtr<ARANDVehicle>& V) { return !V.IsValid(); });
	for (const TWeakObjectPtr<ARANDVehicle>& V : Abandoned)
	{
		if (V->IsOccupied() || !OutOfSight(V.Get()) || (Player && Player->GetLastVehicle() == V.Get())) continue;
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
		const FVector2D Heading = TrafficHeading[D.Dir], From = Exit(D.X - FMath::RoundToInt(Heading.X), D.Y - FMath::RoundToInt(Heading.Y), D.Dir);
		const FVector Place = Taxi->GetActorLocation();
		D.Along = (FVector2D(Place) - From) | Heading;
		const FVector2D Aside = FVector2D(Place) - From - Heading * D.Along;
		D.OffYaw = FMath::FindDeltaAngleDegrees(FMath::RadiansToDegrees(FMath::Atan2(Heading.Y, Heading.X)), Taxi->GetActorRotation().Yaw);
		if (!D.bTurning && D.Along > 0.0f && D.Along < FVector2D::Distance(From, Entry(D.X, D.Y, D.Dir)) - 100.0f && Aside.Size() < 220.0f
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
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	for (int32 i = 0; i < Drivers.Num(); ++i) Drive(i, Dt);
	RefillIn -= DeltaSeconds;
	if (RefillIn <= 0.0f)
	{
		RefillIn = 4.0f;
		// After a long drive the streets here are empty: fill them, not one car at a time.
		for (int32 i = 0; i < 4 && Drivers.Num() + Shaken.Num() < Cars && Abandoned.Num() < 6; ++i) AddDriver(false);
	}
}
