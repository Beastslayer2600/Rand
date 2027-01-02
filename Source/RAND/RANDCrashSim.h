// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ProceduralMeshComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "RANDCrashSim.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * URANDCrashComponent — a node-and-beam cage inside a car body.
 *
 * The cabin is a rigid cell carried by the Chaos body. Around it a lattice of
 * nodes joined by beams forms the crumple zones. Nodes, not the rigid body, meet
 * walls, poles and other cars: beams load up, yield past their limit and stay
 * bent, and whatever force they carry is what slows the car. The visible bodywork
 * is skinned to the lattice. The lattice sleeps unless something is about to
 * touch it, so an ordinary parked or driving car costs next to nothing.
 *
 * Stepped by URANDCrashSubsystem at 2000 Hz.
 */
UCLASS(ClassGroup = (RAND))
class RAND_API URANDCrashComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Speed change of a finished impact in km/h, and its hardest 10 ms in g. */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCrash, float /*DeltaVKmh*/, float /*PeakG*/);
	FOnCrash OnCrash;
	/** Something has run into it that stood, or as good as: where it goes now is not its driver's doing. */
	bool IsShoved() const { return bAwake && CrashStartVel.SizeSquared() < 280.0f * 280.0f; }

	/** The moment of contact, and again each time the hit gets harder: g so far and where the push came from (world). */
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnImpact, float /*G*/, FVector /*Direction*/);
	FOnImpact OnImpact;

	void Initialise(USkeletalMeshComponent* InBody, const TArray<UStaticMeshComponent*>& InPanels);

	/** Straightens every beam and puts the factory bodywork back. */
	void Repair();

	/** How far the structure at a car-space point has been pushed, cm. */
	FVector GetDisplacement(const FVector& Local) const;

	float GetMaxCrush() const { return MaxCrush; }
	bool IsSimulating() const { return bAwake; }

	/** Rigid cabin cell in car space; the only part Chaos itself collides. */
	static const FBox CabinCell;

private:
	friend class URANDCrashSubsystem;

	struct FNode
	{
		FVector3f Rest, Local, LocalVel;   // car space
		FVector3f P, V, F;                 // solver space, valid during a step
		float Damage = 0.0f;
		bool bAnchor = false, bShell = false;
	};
	struct FBeam
	{
		int32 A, B;
		float Factory, Length, Yield;
	};
	/** A point in lattice coordinates. */
	struct FSample { int32 I, J, K; FVector3f T; float Noise; };
	struct FSkinSection
	{
		int32 Panel = 0, Section = 0;
		TArray<FVector> Vertices, Normals, OutVertices, OutNormals;
		TArray<int32> Triangles;
		TArray<FVector2D> UVs;
		TArray<FProcMeshTangent> Tangents;
		TArray<FSample> Samples;           // four per vertex: the point and a step along each axis
	};

	enum { NX = 13, NY = 7, NZ = 4 };
	static int32 Index(int32 I, int32 J, int32 K) { return K + NZ * (J + NY * I); }

	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Body;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Panels;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Skins;

	TArray<FNode> Nodes;
	TArray<FBeam> Beams;
	TArray<FSkinSection> Sections;
	float X0 = 0.0f, DX = 1.0f;
	float HalfWidth[NX];
	float ZLow[NX][NY], ZHigh[NX][NY];

	// Rigid state in solver space.
	FVector3f X, Vel, Omega, ForceSum, TorqueSum, ComLocal, InvInertia, StartX, StartVel, StartOmega;
	FQuat4f Q, StartQ, MassFrame;
	float InvMass = 0.0f;

	bool bAwake = false;
	float QuietTime = 0.0f;
	float MaxCrush = 0.0f;
	FVector3f CrashStartVel = FVector3f::ZeroVector;
	FString Struck;                        // what it has been touching, for the log
	FVector3f CrashPush = FVector3f::ZeroVector; // all that this crash has done to the speed so far; not what engine, road and gravity did meanwhile
	float MostDeltaV = 0.0f, CrashMostDeltaV = 0.0f; // what the meeting speeds can account for: this frame, and since the crash began
	float CrashDeltaV = 0.0f;              // largest change from CrashStartVel so far, cm/s
	float PeakG = 0.0f;
	float ReportedG = 0.0f;
	FVector3f GWindowVel = FVector3f::ZeroVector, QuietVel = FVector3f::ZeroVector;
	float GWindowTime = 0.0f;

	void BuildLattice();
	FSample MakeSample(const FVector3f& Local) const;
	FVector3f Deform(const FSample& S, const FVector3f& Base, const FVector3f& Normal) const;
	void BeginStep(const FVector& Origin);
	void EndStep(float Dt);
	void UpdateSkin();
	void ShowSkin(bool bShow);
};

/** Steps every car that is in, or about to be in, a collision. */
UCLASS()
class RAND_API URANDCrashSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(URANDCrashSubsystem, STATGROUP_Tickables); }

	void Register(URANDCrashComponent* Car) { Cars.AddUnique(Car); }

	/** Worst solver cost of a frame so far, ms (for the playtest bot). */
	float WorstMs = 0.0f;
	double TotalMs = 0.0, SkinMs = 0.0;
	int64 SkinFrames = 0;
	int64 TotalSteps = 0;

private:
	/**
	 * A solid obstacle as inward half-spaces, or a capsule. Buildings never move.
	 * Things tagged Lamp shear off at the base past a load; things tagged Taxi, and
	 * anything already loose, are shoved with the momentum the car loses.
	 */
	struct FObstacle
	{
		TArray<FPlane4f, TInlineAllocator<8>> Planes;
		FVector3f A, B;
		float Radius = -1.0f;
		UPrimitiveComponent* Comp = nullptr;
		float Mass = 0.0f;                 // kg, 0 = part of the city
		float BreakImpulse = 0.0f;         // kg cm/s it takes before it lets go
		bool bLoose = false;
		bool bTouched = false;
		bool bPerson = false;
		FVector3f V = FVector3f::ZeroVector, Offset = FVector3f::ZeroVector;
		FVector3f Impulse = FVector3f::ZeroVector, PointSum = FVector3f::ZeroVector;
		float Weight = 0.0f;
		bool Contact(const FVector3f& P, FVector3f& OutNormal, float& OutDistance) const;
	};

	TArray<TWeakObjectPtr<URANDCrashComponent>> Cars;

	/** Load each lamp post has taken so far. */
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FVector3f> Loads;

	void GatherObstacles(const URANDCrashComponent& Car, const FVector& Origin, float Dt, TArray<FObstacle>& Out) const;
};
