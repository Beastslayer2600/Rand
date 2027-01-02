// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDCrashSim.h"
#include "RANDScatter.h"
#include "RANDVehicle.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Async/ParallelFor.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "KismetProceduralMeshLibrary.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "Misc/ScopeExit.h"

DEFINE_LOG_CATEGORY_STATIC(LogRANDCrash, Log, All);

namespace
{
	// Centimetres, kilograms, seconds: 1 N = 100 kg cm/s^2.
	constexpr float NewtonCm = 100.0f;
	constexpr float CrashStepRate = 2000.0f;
	constexpr float NodeMass = 1.0f;          // kg
	constexpr float NodeRadius = 15.0f;       // cm, so 33 cm node spacing leaves no gap a pole fits through
	constexpr float BeamStiffness = 300000.0f;    // N/m, which is also kg/s^2
	constexpr float BeamDamping = 110.0f;     // kg/s
	constexpr float BaseYield = 14500.0f * NewtonCm;
	constexpr float DiagonalShare = 1.0f;     // the braces keep the columns from simply buckling sideways
	constexpr float SoftNose = 0.5f;
	constexpr float SpringBack = 0.3f;        // share of elastic force left while unloading: steel stays where it was put
	constexpr float ContactFriction = 0.45f;
	constexpr float LampMass = 130.0f, TaxiMass = 1900.0f;
	constexpr float LampShear = 4500.0f * NewtonCm;   // N s: a post costs a car about 11 km/h
	constexpr float PersonDent = 8.0f;       // cm. A body under the car would otherwise snag a corner and drag it metres out
	constexpr float KerbHeight = 30.0f;       // anything lower is the suspension's business
	constexpr float EarthGravity = 981.0f;

	float Wrinkle(const FVector3f& P)
	{
		return FMath::Sin(0.21f * P.X + 1.7f * FMath::Sin(0.09f * P.Y)) * FMath::Sin(0.17f * P.Y + 0.26f * P.Z + 0.8f)
			+ 0.5f * FMath::Sin(0.47f * P.X - 0.39f * P.Y + 0.31f * P.Z);
	}
}

const FBox URANDCrashComponent::CabinCell(FVector(-100.0f, -72.0f, 14.0f), FVector(90.0f, 72.0f, 84.0f));

// --- Building ---------------------------------------------------------------

void URANDCrashComponent::Initialise(USkeletalMeshComponent* InBody, const TArray<UStaticMeshComponent*>& InPanels)
{
	Body = InBody;
	for (UStaticMeshComponent* Panel : InPanels) Panels.Add(Panel);
	BuildLattice();
	if (URANDCrashSubsystem* Sim = GetWorld()->GetSubsystem<URANDCrashSubsystem>()) Sim->Register(this);
}

void URANDCrashComponent::BuildLattice()
{
	// The bodywork, once, both to shape the lattice and to be skinned to it.
	TArray<FVector3f> Cloud;
	Sections.Reset();
	for (int32 p = 0; p < Panels.Num(); ++p)
	{
		UStaticMesh* Mesh = Panels[p]->GetStaticMesh();
		for (int32 s = 0; Mesh && s < Mesh->GetNumSections(0); ++s)
		{
			FSkinSection& Skin = Sections.AddDefaulted_GetRef();
			Skin.Panel = p;
			Skin.Section = s;
			UKismetProceduralMeshLibrary::GetSectionFromStaticMesh(Mesh, 0, s, Skin.Vertices, Skin.Triangles, Skin.Normals, Skin.UVs, Skin.Tangents);
			for (const FVector& V : Skin.Vertices) Cloud.Add(FVector3f(V));
			for (int32 t = 0; t + 2 < Skin.Triangles.Num(); t += 3)
			{
				const FVector A = Skin.Vertices[Skin.Triangles[t]], B = Skin.Vertices[Skin.Triangles[t + 1]], C = Skin.Vertices[Skin.Triangles[t + 2]];
				Cloud.Append({ FVector3f((A + B) / 2), FVector3f((B + C) / 2), FVector3f((C + A) / 2), FVector3f((A + B + C) / 3) });
			}
		}
	}
	if (Cloud.IsEmpty())
	{
		UE_LOG(LogRANDCrash, Warning, TEXT("Car mesh has no CPU data (run Scripts/make_marshalltown.py); crashes will not deform it"));
		Cloud = { FVector3f(-223, -114, 0), FVector3f(247, 114, 110) };
	}

	const FBox3f Bounds(Cloud);
	X0 = Bounds.Min.X + NodeRadius;
	DX = (Bounds.Max.X - NodeRadius - X0) / (NX - 1);

	// Fit the lattice to the car: width per slice, floor and roof line per column.
	for (int32 i = 0; i < NX; ++i)
	{
		HalfWidth[i] = 0.0f;
		for (const FVector3f& V : Cloud)
		{
			if (FMath::Abs(V.X - (X0 + i * DX)) < DX * 0.7f) HalfWidth[i] = FMath::Max(HalfWidth[i], FMath::Abs(V.Y));
		}
		HalfWidth[i] = FMath::Max(HalfWidth[i], 60.0f) - NodeRadius;
	}
	for (int32 i = 0; i < NX; ++i)
	{
		for (int32 j = 0; j < NY; ++j)
		{
			const float Cx = X0 + i * DX, DY = 2.0f * HalfWidth[i] / (NY - 1), Cy = -HalfWidth[i] + j * DY;
			float Low = Bounds.Max.Z, High = Bounds.Min.Z;
			for (const FVector3f& V : Cloud)
			{
				if (FMath::Abs(V.X - Cx) > DX * 0.7f || FMath::Abs(V.Y - Cy) > DY * 0.7f + (j == 0 || j == NY - 1 ? NodeRadius : 0.0f)) continue;
				Low = FMath::Min(Low, V.Z);
				High = FMath::Max(High, V.Z);
			}
			if (High - Low < 40.0f) { const float Mid = High > Low ? (High + Low) / 2 : 45.0f; Low = Mid - 20.0f; High = Mid + 20.0f; }
			ZLow[i][j] = Low + 8.0f;
			ZHigh[i][j] = High - 10.0f;
		}
	}

	Nodes.SetNum(NX * NY * NZ);
	const FBox3f Cell(CabinCell);
	for (int32 i = 0; i < NX; ++i) for (int32 j = 0; j < NY; ++j) for (int32 k = 0; k < NZ; ++k)
	{
		FNode& N = Nodes[Index(i, j, k)];
		N.Rest = FVector3f(X0 + i * DX, -HalfWidth[i] + j * 2.0f * HalfWidth[i] / (NY - 1), FMath::Lerp(ZLow[i][j], ZHigh[i][j], k / float(NZ - 1)));
		N.Local = N.Rest;
		N.LocalVel = FVector3f::ZeroVector;
		N.bAnchor = Cell.ExpandBy(4.0f).IsInside(N.Rest);
		N.bShell = !N.bAnchor && (i == 0 || i == NX - 1 || j == 0 || j == NY - 1 || k == 0 || k == NZ - 1);
	}

	Beams.Reset();
	for (int32 i = 0; i < NX; ++i) for (int32 j = 0; j < NY; ++j) for (int32 k = 0; k < NZ; ++k)
	{
		for (int32 di = 0; di <= 1; ++di) for (int32 dj = -1; dj <= 1; ++dj) for (int32 dk = -1; dk <= 1; ++dk)
		{
			if (di == 0 && (dj < 0 || (dj == 0 && dk <= 0))) continue;
			if (di + FMath::Abs(dj) + FMath::Abs(dk) == 3) continue; // body diagonals add cost, not stiffness
			const int32 i2 = i + di, j2 = j + dj, k2 = k + dk;
			if (i2 >= NX || j2 < 0 || j2 >= NY || k2 < 0 || k2 >= NZ) continue;
			FBeam Beam;
			Beam.A = Index(i, j, k);
			Beam.B = Index(i2, j2, k2);
			if (Nodes[Beam.A].bAnchor && Nodes[Beam.B].bAnchor) continue;
			Beam.Factory = Beam.Length = FVector3f::Dist(Nodes[Beam.A].Rest, Nodes[Beam.B].Rest);
			// Soft at the bumpers, stiff at the bulkheads, so it folds from the outside in.
			const float Mid = (Nodes[Beam.A].Rest.X + Nodes[Beam.B].Rest.X) / 2;
			const float Out = Mid > Cell.Max.X ? (Mid - Cell.Max.X) / (Bounds.Max.X - Cell.Max.X) : Mid < Cell.Min.X ? (Cell.Min.X - Mid) / (Cell.Min.X - Bounds.Min.X) : 0.0f;
			const int32 Diagonal = di + FMath::Abs(dj) + FMath::Abs(dk);
			Beam.Yield = BaseYield * FMath::Lerp(1.5f, SoftNose, Out) * (Diagonal == 1 ? 1.0f : DiagonalShare);
			Beams.Add(Beam);
		}
	}

	for (FSkinSection& Skin : Sections)
	{
		Skin.OutVertices = Skin.Vertices;
		Skin.OutNormals = Skin.Normals;
		Skin.Samples.SetNum(Skin.Vertices.Num() * 4);
		for (int32 v = 0; v < Skin.Vertices.Num(); ++v)
		{
			const FVector3f P(Skin.Vertices[v]);
			Skin.Samples[v * 4] = MakeSample(P);
			for (int32 a = 0; a < 3; ++a)
			{
				FVector3f Step = FVector3f::ZeroVector;
				Step[a] = 1.0f;
				Skin.Samples[v * 4 + 1 + a] = MakeSample(P + Step);
			}
		}
	}
	UE_LOG(LogRANDCrash, Verbose, TEXT("%s: %d nodes, %d beams, %d skin points"), *GetNameSafe(GetOwner()), Nodes.Num(), Beams.Num(), Cloud.Num());
}

URANDCrashComponent::FSample URANDCrashComponent::MakeSample(const FVector3f& Local) const
{
	FSample S;
	const float U = FMath::Clamp((Local.X - X0) / DX, 0.0f, NX - 1.001f);
	S.I = FMath::FloorToInt(U);
	S.T.X = U - S.I;
	const float Half = FMath::Lerp(HalfWidth[S.I], HalfWidth[S.I + 1], S.T.X);
	const float W = FMath::Clamp((Local.Y / Half + 1.0f) * 0.5f * (NY - 1), 0.0f, NY - 1.001f);
	S.J = FMath::FloorToInt(W);
	S.T.Y = W - S.J;
	const float Low = FMath::BiLerp(ZLow[S.I][S.J], ZLow[S.I + 1][S.J], ZLow[S.I][S.J + 1], ZLow[S.I + 1][S.J + 1], S.T.X, S.T.Y);
	const float High = FMath::BiLerp(ZHigh[S.I][S.J], ZHigh[S.I + 1][S.J], ZHigh[S.I][S.J + 1], ZHigh[S.I + 1][S.J + 1], S.T.X, S.T.Y);
	const float H = FMath::Clamp((Local.Z - Low) / (High - Low) * (NZ - 1), 0.0f, NZ - 1.001f);
	S.K = FMath::FloorToInt(H);
	S.T.Z = H - S.K;
	S.Noise = Wrinkle(Local);
	return S;
}

FVector3f URANDCrashComponent::Deform(const FSample& S, const FVector3f& Base, const FVector3f& Normal) const
{
	FVector3f Move = FVector3f::ZeroVector;
	float Damage = 0.0f;
	for (int32 c = 0; c < 8; ++c)
	{
		const FNode& N = Nodes[Index(S.I + (c & 1), S.J + ((c >> 1) & 1), S.K + (c >> 2))];
		const float W = ((c & 1) ? S.T.X : 1 - S.T.X) * (((c >> 1) & 1) ? S.T.Y : 1 - S.T.Y) * ((c >> 2) ? S.T.Z : 1 - S.T.Z);
		Move += (N.Local - N.Rest) * W;
		Damage += N.Damage * W;
	}
	// Sheet metal buckles finer than the lattice can: ripple it where beams have yielded.
	return Base + Move + Normal * (S.Noise * FMath::Min(Damage * 9.0f, 3.5f));
}

FVector URANDCrashComponent::GetDisplacement(const FVector& Local) const
{
	if (MaxCrush <= 0.0f || Nodes.IsEmpty()) return FVector::ZeroVector;
	const FVector3f P(Local);
	return FVector(Deform(MakeSample(P), P, FVector3f::ZeroVector) - P);
}

void URANDCrashComponent::Repair()
{
	for (FNode& N : Nodes) { N.Local = N.Rest; N.LocalVel = FVector3f::ZeroVector; N.Damage = 0.0f; }
	for (FBeam& B : Beams) B.Length = B.Factory;
	MaxCrush = 0.0f;
	bAwake = false;
	QuietTime = PeakG = ReportedG = 0.0f;
	CrashDeltaV = 0.0f;
	ShowSkin(false);
}

// --- One frame of one car ---------------------------------------------------

void URANDCrashComponent::BeginStep(const FVector& Origin)
{
	const FBodyInstance* Rigid = Body->GetBodyInstance();
	const FTransform World = Body->GetComponentTransform();
	X = FVector3f(World.GetLocation() - Origin);
	Q = FQuat4f(World.GetRotation());
	StartX = X;
	StartQ = Q;
	const FTransform Mass = Rigid->GetMassSpaceToWorldSpace();
	MassFrame = Q.Inverse() * FQuat4f(Mass.GetRotation());
	ComLocal = Q.UnrotateVector(FVector3f(Rigid->GetCOMPosition() - World.GetLocation()));
	const FVector3f Inertia(Rigid->GetBodyInertiaTensor());
	InvInertia = FVector3f(1.0f / FMath::Max(Inertia.X, 1.0f), 1.0f / FMath::Max(Inertia.Y, 1.0f), 1.0f / FMath::Max(Inertia.Z, 1.0f));
	InvMass = 1.0f / FMath::Max(Rigid->GetBodyMass(), 1.0f);
	StartVel = Vel = FVector3f(Rigid->GetUnrealWorldVelocity());
	MostDeltaV = 0.0f;
	StartOmega = Omega = FVector3f(Rigid->GetUnrealWorldAngularVelocityInRadians());
	const FVector3f Com = X + Q.RotateVector(ComLocal);
	for (FNode& N : Nodes)
	{
		N.P = X + Q.RotateVector(N.Local);
		N.V = Vel + (Omega ^ (N.P - Com)) + Q.RotateVector(N.LocalVel);
	}
}

void URANDCrashComponent::EndStep(float Dt)
{
	const FVector3f Com = X + Q.RotateVector(ComLocal);
	for (FNode& N : Nodes)
	{
		if (N.bAnchor) continue;
		N.Local = Q.UnrotateVector(N.P - X);
		N.LocalVel = Q.UnrotateVector(N.V - Vel - (Omega ^ (N.P - Com)));
		MaxCrush = FMath::Max(MaxCrush, FVector3f::Dist(N.Local, N.Rest));
		N.Damage = 0.0f;
	}
	TArray<int32, TInlineAllocator<512>> Count;
	Count.SetNumZeroed(Nodes.Num());
	for (const FBeam& B : Beams)
	{
		const float Strain = FMath::Abs(B.Length / B.Factory - 1.0f);
		Nodes[B.A].Damage += Strain; ++Count[B.A];
		Nodes[B.B].Damage += Strain; ++Count[B.B];
	}
	for (int32 i = 0; i < Nodes.Num(); ++i) Nodes[i].Damage /= FMath::Max(Count[i], 1);

	// Two cars that start out inside each other are pushed apart by springs that were never wound up. No crash
	// changes a car's speed by more than the speed the two met at, shared out by weight, and a little rebound.
	CrashMostDeltaV = FMath::Max(CrashMostDeltaV, MostDeltaV);
	const float Most = CrashMostDeltaV * 1.12f + 150.0f;
	const FVector3f Push = (CrashPush + Vel - StartVel).GetClampedToMaxSize(Most);
	Vel = StartVel + Push - CrashPush;
	CrashPush = Push;
	Omega = Omega.GetClampedToMaxSize(FMath::Max(StartOmega.Size(), 9.0f));
	const FVector3f DeltaV = Vel - StartVel, DeltaW = Omega - StartOmega;
	if (!DeltaV.IsNearlyZero(0.01f) || !DeltaW.IsNearlyZero(0.0001f))
	{
		Body->SetPhysicsLinearVelocity(FVector(DeltaV), true);
		Body->SetPhysicsAngularVelocityInRadians(FVector(DeltaW), true);
	}
	// Chaos will carry the body at its final speed for the whole of the next frame;
	// the solver slowed it down along the way. Shift it so it lands where the lattice
	// did, or a slow frame rate would set the car back from the wall every frame.
	const FVector3f Drift = X - (StartX + Vel * Dt);
	const float Turned = Omega.Size() * Dt;
	const FQuat4f Carried = Turned > 1.e-7f ? FQuat4f(Omega.GetSafeNormal(), Turned) * StartQ : StartQ;
	const FQuat4f Twist = (Q * Carried.Inverse()).GetNormalized();
	if (Drift.SizeSquared() > 0.0025f || Twist.GetAngle() > 0.0005f)
	{
		Body->SetWorldLocationAndRotation(Body->GetComponentLocation() + FVector(Drift.GetClampedToMaxSize(60.0f)), FQuat(Twist) * Body->GetComponentQuat(),
			false, nullptr, ETeleportType::TeleportPhysics);
	}
	CrashDeltaV = FMath::Max(CrashDeltaV, (Vel - CrashStartVel).Size());
	const double Began = FPlatformTime::Seconds();
	UpdateSkin();
	URANDCrashSubsystem* Sim = GetWorld()->GetSubsystem<URANDCrashSubsystem>();
	Sim->SkinMs += (FPlatformTime::Seconds() - Began) * 1000.0;
	++Sim->SkinFrames;
}

void URANDCrashComponent::ShowSkin(bool bShow)
{
	if (bShow && Skins.IsEmpty() && Sections.Num() && Sections[0].Vertices.Num())
	{
		for (UStaticMeshComponent* Panel : Panels)
		{
			UProceduralMeshComponent* Skin = NewObject<UProceduralMeshComponent>(GetOwner());
			Skin->SetupAttachment(Body);
			Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Skin->RegisterComponent();
			for (int32 m = 0; m < Panel->GetNumMaterials(); ++m) Skin->SetMaterial(m, Panel->GetMaterial(m));
			Skins.Add(Skin);
		}
		for (const FSkinSection& S : Sections)
		{
			Skins[S.Panel]->CreateMeshSection_LinearColor(S.Section, S.Vertices, S.Triangles, S.Normals, S.UVs, TArray<FLinearColor>(), S.Tangents, false);
			const FStaticMeshSection& Source = Panels[S.Panel]->GetStaticMesh()->GetRenderData()->LODResources[0].Sections[S.Section];
			Skins[S.Panel]->SetMaterial(S.Section, Panels[S.Panel]->GetMaterial(Source.MaterialIndex));
		}
	}
	const bool bSkinned = bShow && Skins.Num() > 0;
	for (UProceduralMeshComponent* Skin : Skins) Skin->SetVisibility(bSkinned);
	for (UStaticMeshComponent* Panel : Panels) Panel->SetVisibility(!bSkinned);
}

void URANDCrashComponent::UpdateSkin()
{
	if (MaxCrush < 0.5f) return;
	if (Skins.IsEmpty() || !Skins[0]->IsVisible()) ShowSkin(true);
	if (Skins.IsEmpty()) return;
	for (FSkinSection& S : Sections)
	{
		ParallelFor(TEXT("RANDCrashSkin"), S.Vertices.Num(), 256, [this, &S](int32 v)
		{
			const FVector3f P(S.Vertices[v]), N(S.Normals[v]);
			const FVector3f Moved = Deform(S.Samples[v * 4], P, N);
			const FVector3f A = Deform(S.Samples[v * 4 + 1], P + FVector3f(1, 0, 0), N) - Moved;
			const FVector3f B = Deform(S.Samples[v * 4 + 2], P + FVector3f(0, 1, 0), N) - Moved;
			const FVector3f C = Deform(S.Samples[v * 4 + 3], P + FVector3f(0, 0, 1), N) - Moved;
			const FVector3f BC = B ^ C;
			const FVector3f Turned = (BC * N.X + (C ^ A) * N.Y + (A ^ B) * N.Z) * ((A | BC) < 0.0f ? -1.0f : 1.0f);
			S.OutVertices[v] = FVector(Moved);
			S.OutNormals[v] = FVector(Turned.GetSafeNormal(1.e-8f, N));
		});
		Skins[S.Panel]->UpdateMeshSection_LinearColor(S.Section, S.OutVertices, S.OutNormals, S.UVs, TArray<FLinearColor>(), S.Tangents);
	}
}

// --- Obstacles --------------------------------------------------------------

bool URANDCrashSubsystem::FObstacle::Contact(const FVector3f& P, FVector3f& OutNormal, float& OutDistance) const
{
	if (Radius >= 0.0f)
	{
		const FVector3f AB = B - A;
		const float T = AB.IsNearlyZero() ? 0.0f : FMath::Clamp(((P - A) | AB) / AB.SizeSquared(), 0.0f, 1.0f);
		const FVector3f Away = P - (A + AB * T);
		const float Length = Away.Size();
		OutNormal = Length > KINDA_SMALL_NUMBER ? Away / Length : FVector3f::UpVector;
		OutDistance = Length - Radius;
		return true;
	}
	OutDistance = -FLT_MAX;
	for (const FPlane4f& Plane : Planes)
	{
		const float D = Plane.PlaneDot(P);
		if (D > OutDistance) { OutDistance = D; OutNormal = FVector3f(Plane); }
	}
	return Planes.Num() > 0;
}

void URANDCrashSubsystem::GatherObstacles(const URANDCrashComponent& Car, const FVector& Origin, float Dt, TArray<FObstacle>& Out) const
{
	const FTransform World = Car.Body->GetComponentTransform();
	const FVector Reach(270.0f + Car.Vel.Size() * Dt, 150.0f + Car.Vel.Size() * Dt, 100.0f + FMath::Abs(Car.Vel.Z) * Dt);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RANDCrash), false, Car.GetOwner());
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	TArray<FOverlapResult> Hits;
	GetWorld()->OverlapMultiByObjectType(Hits, World.TransformPosition(FVector(12.0f, 0.0f, 60.0f)), World.GetRotation(), Objects, FCollisionShape::MakeBox(Reach), Params);

	const bool bUpright = World.GetUnitAxis(EAxis::Z).Z > 0.5f;
	const float GroundLine = World.GetLocation().Z - 15.0f;
	TSet<TPair<UPrimitiveComponent*, int32>> Seen;
	TArray<TPair<ARANDScatter*, int32>> Flying;
	ON_SCOPE_EXIT
	{
		// The last ones first: taking one out moves up those behind it.
		Flying.Sort([](const TPair<ARANDScatter*, int32>& A, const TPair<ARANDScatter*, int32>& B) { return A.Value > B.Value; });
		for (const TPair<ARANDScatter*, int32>& One : Flying) One.Key->Knock(One.Value, FVector(Car.Vel));
	};
	for (const FOverlapResult& Hit : Hits)
	{
		UPrimitiveComponent* Comp = Hit.GetComponent();
		bool bAlready = false;
		// Garden walls and tree trunks are many to a component: each counts for itself.
		const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(Comp);
		FTransform One;
		if (Many && !Many->GetInstanceTransform(Hit.ItemIndex, One, true)) continue;
		if (Comp) Seen.Add({ Comp, Many ? Hit.ItemIndex : 0 }, &bAlready);
		if (!Comp || bAlready || Cast<ARANDVehicle>(Comp->GetOwner())) continue;
		if (Comp->GetCollisionResponseToChannel(ECC_Vehicle) != ECR_Block) continue;
		if (const FBoxSphereBounds Bounds = Many ? Many->GetStaticMesh()->GetBounds().TransformBy(One) : Comp->Bounds; bUpright && Bounds.Origin.Z + Bounds.BoxExtent.Z < GroundLine + KerbHeight) continue;
		UBodySetup* Setup = Comp->GetBodySetup();
		if (!Setup) continue;
		// Bins, tables and signs are no match for a car that is moving. At walking pace they stop it.
		if (ARANDScatter* Street = Many ? Cast<ARANDScatter>(Comp->GetOwner()) : nullptr; Street && Street->IsLoose() && Car.Vel.SizeSquared() > FMath::Square(330.0f))
		{
			const FVector Local = World.InverseTransformPosition(One.GetLocation());
			const FBoxSphereBounds B = Many->GetStaticMesh()->GetBounds();
			const float Girth = static_cast<float>(FMath::Max(B.BoxExtent.X, B.BoxExtent.Y));
			if (FMath::Abs(Local.Y) < 100.0 + Girth && FMath::Abs(Local.X) < 250.0 + Girth + Car.Vel.Size() * Dt * 1.5) Flying.Add({ Street, Hit.ItemIndex });
			continue;
		}

		const bool bLoose = Comp->IsSimulatingPhysics();
		if (bLoose && Comp->GetMass() < 40.0f) continue; // litter
		// A thrown pedestrian's shape belongs to a bone, not to the component.
		const USkeletalMeshComponent* Person = Cast<USkeletalMeshComponent>(Comp);
		const int32 First = Out.Num();
		ON_SCOPE_EXIT
		{
			for (int32 o = First; o < Out.Num(); ++o)
			{
				FObstacle& O = Out[o];
				O.Comp = Comp;
				O.bLoose = bLoose;
				O.bPerson = Person != nullptr;
				// The speed of its middle: read at the car's middle, a tumbling body would seem to come at 100 km/h.
				if (bLoose) { O.Mass = Comp->GetMass(); O.V = FVector3f(Comp->GetPhysicsLinearVelocity(Person ? Setup->BoneName : NAME_None)); }
				else if (Comp->ComponentHasTag(TEXT("Lamp"))) { O.Mass = LampMass; O.BreakImpulse = LampShear; if (const FVector3f* Load = Loads.Find(Comp)) O.Impulse = *Load; }
				else if (Comp->ComponentHasTag(TEXT("Taxi"))) { O.Mass = TaxiMass; O.bLoose = true; O.V = FVector3f(Comp->GetComponentVelocity()); }
			}
		};
		const FTransform Frame = Person ? Person->GetSocketTransform(Setup->BoneName) : Many ? One : Comp->GetComponentTransform();
		const FVector Scale = Frame.GetScale3D();
		auto ToWorld = [&](const FVector& Local) { return FVector3f(Frame.TransformPosition(Local) - Origin); };
		auto AddPlane = [&](FObstacle& O, const FVector& Normal, const FVector& Point)
		{
			// Normals scale inversely.
			const FVector N = Frame.GetRotation().RotateVector(Normal / Scale).GetSafeNormal();
			O.Planes.Add(FPlane4f(ToWorld(Point), FVector3f(N)));
		};
		const FVector Middle = Frame.InverseTransformPosition(World.TransformPosition(FVector(12.0f, 0.0f, 60.0f)));
		for (const FKBoxElem& Box : Setup->AggGeom.BoxElems)
		{
			// A house is one mesh with dozens of walls: only those the car could reach.
			const FVector In = Box.GetTransform().InverseTransformPosition(Middle), Edge(Box.X / 2, Box.Y / 2, Box.Z / 2);
			if (((In - In.BoundToBox(-Edge, Edge)) * Scale).SizeSquared() > Reach.SizeSquared()) continue;
			FObstacle& O = Out.AddDefaulted_GetRef();
			const FTransform T = Box.GetTransform();
			const FVector Half(Box.X / 2, Box.Y / 2, Box.Z / 2);
			for (int32 a = 0; a < 3; ++a) for (const float Side : { -1.0f, 1.0f })
			{
				FVector N = FVector::ZeroVector;
				N[a] = Side;
				AddPlane(O, T.TransformVectorNoScale(N), T.TransformPosition(N * Half[a]));
			}
		}
		for (const FKConvexElem& Convex : Setup->AggGeom.ConvexElems)
		{
			TArray<FPlane> Planes;
			Convex.GetPlanes(Planes);
			FObstacle& O = Out.AddDefaulted_GetRef();
			const FTransform T = Convex.GetTransform();
			for (const FPlane& P : Planes) AddPlane(O, T.TransformVectorNoScale(P.GetNormal()), T.TransformPosition(P.GetNormal() * P.W));
		}
		for (const FKSphylElem& Capsule : Setup->AggGeom.SphylElems)
		{
			FObstacle& O = Out.AddDefaulted_GetRef();
			const FVector Half = Capsule.GetTransform().GetUnitAxis(EAxis::Z) * Capsule.Length / 2;
			O.A = ToWorld(Capsule.Center - Half);
			O.B = ToWorld(Capsule.Center + Half);
			O.Radius = Capsule.Radius * FMath::Min(Scale.X, Scale.Y);
		}
		for (const FKSphereElem& Ball : Setup->AggGeom.SphereElems)
		{
			FObstacle& O = Out.AddDefaulted_GetRef();
			O.A = O.B = ToWorld(Ball.Center);
			O.Radius = Ball.Radius * Scale.GetMin();
		}
	}
}

// --- Solver -----------------------------------------------------------------

void URANDCrashSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Began = FPlatformTime::Seconds();
	// The same limit Chaos uses, so both live through the same stretch of time.
	const float Dt = FMath::Min(DeltaTime, UPhysicsSettings::Get()->MaxPhysicsDeltaTime);
	if (Dt <= 0.0f) return;

	struct FActive
	{
		URANDCrashComponent* Car;
		TArray<FObstacle> Obstacles;
		bool bNear = false;
	};
	struct FPair { URANDCrashComponent::FNode* A; URANDCrashComponent::FNode* B; int32 CarA, CarB; };

	Cars.RemoveAll([](const TWeakObjectPtr<URANDCrashComponent>& C) { return !C.IsValid(); });
	bool bAnyMoving = false;
	for (const TWeakObjectPtr<URANDCrashComponent>& C : Cars)
	{
		bAnyMoving |= C->bAwake || C->Body->GetPhysicsLinearVelocity().SizeSquared() > FMath::Square(30.0f);
	}
	if (!bAnyMoving) return;

	const FVector Origin = Cars[0]->Body->GetComponentLocation();
	TArray<FActive> Active;
	for (const TWeakObjectPtr<URANDCrashComponent>& C : Cars)
	{
		FActive& A = Active.AddDefaulted_GetRef();
		A.Car = C.Get();
		A.Car->BeginStep(Origin);
		A.bNear = A.Car->bAwake;
		if (!A.Car->bAwake && A.Car->Vel.SizeSquared() < FMath::Square(30.0f)) continue;
		GatherObstacles(*A.Car, Origin, Dt, A.Obstacles);
		const float Travel = A.Car->Vel.Size() * Dt + NodeRadius + 4.0f;
		for (int32 o = A.Obstacles.Num() - 1; o >= 0; --o)
		{
			bool bClose = false;
			for (const URANDCrashComponent::FNode& N : A.Car->Nodes)
			{
				FVector3f Normal;
				float Distance;
				if (N.bShell && A.Obstacles[o].Contact(N.P, Normal, Distance) && Distance < Travel) { bClose = true; break; }
			}
			if (!bClose) A.Obstacles.RemoveAtSwap(o);
		}
		A.bNear |= A.Obstacles.Num() > 0;
		// As fast as it would be without this crash: else a car flung about would be allowed more and more.
		if (!A.Car->bAwake) A.Car->CrashPush = FVector3f::ZeroVector;
		A.Car->MostDeltaV = A.Obstacles.Num() > 0 ? (A.Car->Vel - A.Car->CrashPush).Size() : 0.0f;
	}

	// Car against car: node spheres that could meet this frame.
	TArray<FPair> Pairs;
	for (int32 a = 0; a < Active.Num(); ++a) for (int32 b = a + 1; b < Active.Num(); ++b)
	{
		URANDCrashComponent& A = *Active[a].Car;
		URANDCrashComponent& B = *Active[b].Car;
		const float Closing = (A.Vel - B.Vel).Size() * Dt;
		if (FVector3f::Dist(A.X, B.X) > 620.0f + Closing) continue;
		if (!A.bAwake && !B.bAwake && A.Vel.SizeSquared() < 900.0f && B.Vel.SizeSquared() < 900.0f) continue;
		const float Range = FMath::Square(2.0f * NodeRadius + 8.0f + Closing);
		const int32 Before = Pairs.Num();
		for (URANDCrashComponent::FNode& Na : A.Nodes)
		{
			if (!Na.bShell) continue;
			for (URANDCrashComponent::FNode& Nb : B.Nodes)
			{
				if (Nb.bShell && FVector3f::DistSquared(Na.P, Nb.P) < Range) Pairs.Add({ &Na, &Nb, a, b });
			}
		}
		if (Pairs.Num() > Before)
		{
			Active[a].bNear = Active[b].bNear = true;
			const float Meeting = ((A.Vel - A.CrashPush) - (B.Vel - B.CrashPush)).Size(), Share = B.InvMass / (A.InvMass + B.InvMass);
			A.MostDeltaV = FMath::Max(A.MostDeltaV, Meeting * (1.0f - Share));
			B.MostDeltaV = FMath::Max(B.MostDeltaV, Meeting * Share);
		}
	}
	Active.RemoveAll([](const FActive& A) { return !A.bNear; });
	if (Active.IsEmpty()) return;

	const int32 Steps = FMath::CeilToInt(Dt * CrashStepRate);
	const float H = Dt / Steps;
	TArray<bool, TInlineAllocator<8>> Touched;
	Touched.SetNumZeroed(Active.Num());
	bool bPairTouched = false;
	for (FActive& A : Active) if (!A.Car->bAwake) { A.Car->GWindowVel = A.Car->Vel; A.Car->GWindowTime = 0.0f; A.Car->PeakG = A.Car->ReportedG = 0.0f; }

	auto Slide = [](FVector3f& Velocity, const FVector3f& Normal, float Into)
	{
		// Coulomb friction: the tangential loss is bounded by the normal one.
		const FVector3f Tangent = Velocity - Normal * (Velocity | Normal);
		const float Speed = Tangent.Size();
		if (Speed > KINDA_SMALL_NUMBER) Velocity -= Tangent * FMath::Min(1.0f, ContactFriction * Into / Speed);
	};

	for (int32 Step = 0; Step < Steps; ++Step)
	{
		// Each car's own structure is independent; only the contact pairs below are shared.
		ParallelFor(TEXT("RANDCrashBeams"), Active.Num(), 1, [&](int32 a)
		{
			URANDCrashComponent& Car = *Active[a].Car;
			const FVector3f Com = Car.X + Car.Q.RotateVector(Car.ComLocal);
			Car.ForceSum = Car.TorqueSum = FVector3f::ZeroVector;
			for (URANDCrashComponent::FNode& N : Car.Nodes)
			{
				N.F = FVector3f::ZeroVector;
				if (!N.bAnchor) continue;
				N.P = Car.X + Car.Q.RotateVector(N.Rest);
				N.V = Car.Vel + (Car.Omega ^ (N.P - Com));
			}

			for (URANDCrashComponent::FBeam& B : Car.Beams)
			{
				URANDCrashComponent::FNode& Na = Car.Nodes[B.A];
				URANDCrashComponent::FNode& Nb = Car.Nodes[B.B];
				FVector3f Dir = Nb.P - Na.P;
				const float Length = FMath::Max(Dir.Size(), 0.5f);
				Dir /= Length;

				// Folded metal packs solid: resistance climbs steeply past about half length.
				const float Ratio = B.Length / B.Factory;
				const float Packed = FMath::Max(0.0f, 0.5f - Ratio) / 0.3f + FMath::Max(0.0f, Ratio - 1.15f) / 0.15f;
				const float Yield = B.Yield * (1.0f + 10.0f * Packed * Packed);
				float Force = BeamStiffness * (Length - B.Length);
				if (FMath::Abs(Force) > Yield)
				{
					Force = FMath::Sign(Force) * Yield;
					B.Length = FMath::Clamp(Length - Force / BeamStiffness, 0.15f * B.Factory, 1.4f * B.Factory);
				}
				const float Rate = (Nb.V - Na.V) | Dir;
				if (Rate * Force < 0.0f) Force *= SpringBack;
				Force += FMath::Clamp(BeamDamping * Rate, -Yield * 0.5f, Yield * 0.5f);
				Na.F += Dir * Force;
				Nb.F -= Dir * Force;
			}

			for (URANDCrashComponent::FNode& N : Car.Nodes)
			{
				if (N.bAnchor)
				{
					Car.ForceSum += N.F;
					Car.TorqueSum += (N.P - Com) ^ N.F;
					continue;
				}
				N.V += N.F * (H / NodeMass);
				if (!N.bShell) continue;
				for (FObstacle& O : Active[a].Obstacles)
				{
					FVector3f Normal;
					float Distance;
					if (!O.Contact(N.P - O.Offset, Normal, Distance) || Distance >= NodeRadius) continue;
					if (O.bPerson && FVector3f::DistSquared(N.P, Car.X + Car.Q.RotateVector(N.Rest)) > FMath::Square(PersonDent)) continue;
					Touched[a] = O.bTouched = true;
					N.P += Normal * FMath::Min(NodeRadius - Distance, 2.0f);
					const FVector3f Before = N.V - O.V;
					const float Into = -(Before | Normal);
					if (Into <= 0.0f) continue;
					FVector3f Relative = Before + Normal * Into;
					Slide(Relative, Normal, Into);
					const FVector3f Change = (Relative - Before) * (O.bLoose ? 1.0f / (1.0f + NodeMass / O.Mass) : 1.0f);
					N.V += Change;
					if (O.Mass <= 0.0f) continue;
					const FVector3f Given = Change * -NodeMass;
					O.Impulse += Given;
					O.PointSum += N.P * Given.Size();
					O.Weight += Given.Size();
					if (O.bLoose) O.V += Given / O.Mass;
					else if (O.Impulse.SizeSquared() > FMath::Square(O.BreakImpulse)) O.bLoose = true;
				}
			}
			for (FObstacle& O : Active[a].Obstacles) if (O.bLoose) O.Offset += O.V * H;
		}, Active.Num() > 1 ? EParallelForFlags::None : EParallelForFlags::ForceSingleThread);

		for (const FPair& Pair : Pairs)
		{
			FVector3f Normal = Pair.A->P - Pair.B->P;
			const float Distance = Normal.Size();
			if (Distance >= 2.0f * NodeRadius || Distance < KINDA_SMALL_NUMBER) continue;
			Normal /= Distance;
			bPairTouched = true;
			const FVector3f Push = Normal * FMath::Min((2.0f * NodeRadius - Distance) * 0.25f, 1.0f);
			Pair.A->P += Push;
			Pair.B->P -= Push;
			FVector3f Relative = Pair.A->V - Pair.B->V;
			const float Into = -(Relative | Normal);
			if (Into <= 0.0f) continue;
			const FVector3f Before = Relative;
			Relative += Normal * Into;
			Slide(Relative, Normal, Into);
			// Equal and opposite, so what one car loses the other gains.
			const FVector3f Half = (Relative - Before) * 0.5f;
			Pair.A->V += Half;
			Pair.B->V -= Half;
		}

		for (int32 a = 0; a < Active.Num(); ++a)
		{
			URANDCrashComponent& Car = *Active[a].Car;
			for (URANDCrashComponent::FNode& N : Car.Nodes) if (!N.bAnchor) N.P += N.V * H;
			const FVector3f Com = Car.X + Car.Q.RotateVector(Car.ComLocal);
			Car.Vel += Car.ForceSum * (Car.InvMass * H);
			const FQuat4f Principal = Car.Q * Car.MassFrame;
			Car.Omega += Principal.RotateVector(Principal.UnrotateVector(Car.TorqueSum) * Car.InvInertia) * H;
			const FVector3f NewCom = Com + Car.Vel * H;
			const float Angle = Car.Omega.Size() * H;
			if (Angle > 1.e-7f) Car.Q = (FQuat4f(Car.Omega.GetSafeNormal(), Angle) * Car.Q).GetNormalized();
			Car.X = NewCom - Car.Q.RotateVector(Car.ComLocal);
			Car.GWindowTime += H;
			if (Car.GWindowTime >= 0.01f)
			{
				Car.PeakG = FMath::Max(Car.PeakG, (Car.Vel - Car.GWindowVel).Size() / (Car.GWindowTime * EarthGravity));
				Car.GWindowVel = Car.Vel;
				Car.GWindowTime = 0.0f;
			}
		}
	}

	for (int32 a = 0; a < Active.Num(); ++a)
	{
		URANDCrashComponent& Car = *Active[a].Car;
		const bool bTouching = Touched[a] || (bPairTouched && Active.Num() > 1);
		for (const FObstacle& O : Active[a].Obstacles)
		{
			if (O.Mass <= 0.0f || O.Weight <= 0.0f) continue;
			if (!O.bLoose) { Loads.Add(O.Comp, O.Impulse); continue; }
			FVector3f Shove = O.Impulse;
			if (!O.Comp->IsSimulatingPhysics())
			{
				const FVector Rolling = O.Comp->GetComponentVelocity();
				O.Comp->SetMobility(EComponentMobility::Movable);
				O.Comp->SetSimulatePhysics(true);
				O.Comp->SetMassOverrideInKg(NAME_None, O.Mass, true);
				O.Comp->SetPhysicsLinearVelocity(Rolling);
				// Most of a post's load went into the bolts; what is left is what it flies off with.
				if (O.BreakImpulse > 0.0f) Shove = O.V * O.Mass;
			}
			O.Comp->AddImpulseAtLocation(FVector(Shove), Origin + FVector(O.PointSum / O.Weight));
		}
		if (bTouching && !Car.bAwake)
		{
			Car.bAwake = true;
			Car.CrashDeltaV = Car.CrashMostDeltaV = Car.QuietTime = 0.0f;
			Car.Struck.Reset();
			Car.CrashStartVel = Car.QuietVel = Car.StartVel;
			Car.Body->WakeAllRigidBodies();
		}
		if (!Car.bAwake) continue; // near miss: nothing to write back
		for (const FObstacle& O : Active[a].Obstacles)
		{
			const FString Name = O.bTouched && O.Comp ? GetNameSafe(O.Comp->GetOwner()) : FString();
			if (!Name.IsEmpty() && Car.Struck.Len() < 120 && !Car.Struck.Contains(Name)) Car.Struck += (Car.Struck.IsEmpty() ? TEXT("") : TEXT(", ")) + Name;
		}
		Car.EndStep(Dt);
		if (Car.PeakG > FMath::Max(3.0f, Car.ReportedG * 1.35f))
		{
			Car.ReportedG = Car.PeakG;
			Car.OnImpact.Broadcast(Car.PeakG, FVector((Car.Vel - Car.StartVel).GetSafeNormal()));
		}
		// A car leaning on a wall is quiet too: the hit is over once a fifth of a
		// second goes by with less speed change than hard braking would cause.
		if ((Car.Vel - Car.QuietVel).Size() > EarthGravity * 0.26f) { Car.QuietVel = Car.Vel; Car.QuietTime = 0.0f; }
		Car.QuietTime += Dt;
		if (Car.QuietTime < 0.2f) continue;
		Car.QuietTime = 0.0f;
		Car.bAwake = false;
		for (URANDCrashComponent::FNode& N : Car.Nodes) N.LocalVel = FVector3f::ZeroVector;
		const float DeltaKmh = Car.CrashDeltaV * 0.036f;
		if (DeltaKmh > 3.0f)
		{
			UE_LOG(LogRANDCrash, Log, TEXT("%s: impact %.0f km/h change, %.0f g, structure moved %.0f cm, against %s"), *GetNameSafe(Car.GetOwner()), DeltaKmh, Car.PeakG, Car.MaxCrush, Car.Struck.IsEmpty() ? TEXT("another car") : *Car.Struck);
			Car.OnCrash.Broadcast(DeltaKmh, Car.PeakG);
		}
	}
	const double Ms = (FPlatformTime::Seconds() - Began) * 1000.0;
	WorstMs = FMath::Max(WorstMs, static_cast<float>(Ms));
	TotalMs += Ms;
	TotalSteps += Steps * Active.Num();
}
