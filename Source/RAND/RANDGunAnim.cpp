// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDGunAnim.h"
#include "RANDCharacter.h"
#include "RANDCombatComponent.h"
#include "RANDGunman.h"
#include "RANDCharacter_NPC.h"
#include "RANDGuns.h"
#include "Animation/AimOffsetBlendSpace.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMeshSocket.h"
#include "TwoBoneIK.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	constexpr int32 PerSet = 20;
	const TCHAR* const Strafes[8] = { TEXT("Fwd"), TEXT("Fwd_Right"), TEXT("Right"), TEXT("Bwd_Right"), TEXT("Bwd"), TEXT("Bwd_Left"), TEXT("Left"), TEXT("Fwd_Left") };
	/** What the walks and jogs were animated at. */
	constexpr float WalkPace = 300.0f, JogPace = 610.0f;

	void Sample(const UAnimSequence* Clip, float Time, bool bLoop, FPoseContext& Out)
	{
		FAnimationPoseData Data(Out);
		const float Length = Clip->GetPlayLength();
		Clip->GetAnimationPose(Data, FAnimExtractContext(static_cast<double>(bLoop ? FMath::Fmod(Time, Length) : FMath::Min(Time, Length - 0.001f)), false));
	}
}

// --- Instance (game thread) -----------------------------------------------------

void URANDGunAnim::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	if (!Kept.IsEmpty()) return;
	for (const TCHAR* Kind : { TEXT("Pistol"), TEXT("Rifle") })
	{
		const FString Root = FString::Printf(TEXT("/Game/Characters/Mannequins/Anims/%s/"), Kind);
		auto Add = [this](const FString& Path) { Kept.Add(LoadObject<UObject>(nullptr, *(Path + TEXT(".") + FPaths::GetBaseFilename(Path)))); };
		Add(Root + FString::Printf(TEXT("MF_%s_Idle_ADS"), Kind));
		Add(Root + FString::Printf(TEXT("MM_%s_Reload"), Kind));
		Add(Root + FString::Printf(TEXT("MM_%s_Fire"), Kind));
		Add(Root + FString::Printf(TEXT("Aim/AO_%s"), Kind));
		for (const TCHAR* Gait : { TEXT("Walk"), TEXT("Jog") })
		{
			for (const TCHAR* Way : Strafes) Add(Root + FString::Printf(TEXT("%s/MF_%s_%s_%s"), Gait, Kind, Gait, Way));
		}
	}
}

UObject* URANDGunAnim::Get(bool bLong, int32 Index) const
{
	const int32 At = Index + (bLong ? PerSet : 0);
	return Kept.IsValidIndex(At) ? Kept[At].Get() : nullptr;
}

void URANDGunAnim::NativeUpdateAnimation(float Dt)
{
	Super::NativeUpdateAnimation(Dt);
	const ACharacter* Body = Cast<ACharacter>(TryGetPawnOwner());
	const ARANDCharacter* Andre = Cast<ARANDCharacter>(Body);
	const URANDCombatComponent* Combat = Andre ? Andre->GetCombatComponent() : nullptr;
	const ARANDCharacter_NPC* Other = Cast<ARANDCharacter_NPC>(Body);
	const URANDGunmanComponent* Gunman = Other ? Other->GetGunman() : nullptr;
	if ((!Combat && !Gunman) || Kept.IsEmpty()) return;

	const bool bGun = Combat ? Combat->IsArmed() && !Andre->GetVehicle() : Gunman->IsOut();
	const bool bReady = bGun && (Combat ? Andre->IsAiming() : Gunman->IsAiming());
	State.Weight = FMath::FInterpConstantTo(State.Weight, bGun ? 1.0f : 0.0f, Dt, 5.0f);
	if (State.Weight <= 0.0f) return;
	if (bGun)
	{
		const FRANDGunInfo& Info = RANDGuns::Info(Combat ? Combat->GetGun() : Gunman->GetGun());
		const bool bLong = Info.bLong;
		State.Hold = bLong ? FVector(0.0f, Info.Hold, Info.HoldUp) : FVector::ZeroVector;
		if (const USkeletalMeshSocket* Socket = Body->GetMesh()->GetSocketByName(TEXT("HandGrip_R"))) State.Grip = Socket->GetSocketLocalTransform();
		State.Idle = Cast<UAnimSequence>(Get(bLong, 0));
		State.Reload = Cast<UAnimSequence>(Get(bLong, 1));
		State.Fire = Cast<UAnimSequence>(Get(bLong, 2));
		State.Aim = Cast<UAimOffsetBlendSpace>(Get(bLong, 3));

		// Legs: the walk nearest the way he is going, faded in over the last one.
		const FVector Going = Body->GetActorRotation().UnrotateVector(Body->GetVelocity() * FVector(1.0f, 1.0f, 0.0f));
		const float Speed = Going.Size();
		const bool bLegs = bReady && Speed > 20.0f && !Body->GetCharacterMovement()->IsFalling();
		State.LegsWeight = FMath::FInterpConstantTo(State.LegsWeight, bLegs ? 1.0f : 0.0f, Dt, 6.0f);
		if (bLegs)
		{
			const bool bJog = Speed > 330.0f;
			const int32 Way = (FMath::RoundToInt32(FMath::RadiansToDegrees(FMath::Atan2(Going.Y, Going.X)) / 45.0f) + 8) % 8;
			UAnimSequence* Clip = Cast<UAnimSequence>(Get(bLong, 4 + (bJog ? 8 : 0) + Way));
			if (Clip && Clip != State.Legs)
			{
				const float Phase = State.Legs ? FMath::Frac(State.LegsTime / State.Legs->GetPlayLength()) : 0.0f;
				State.LegsBefore = State.Legs;
				State.LegsBeforeTime = State.LegsTime;
				State.Legs = Clip;
				State.LegsTime = Phase * Clip->GetPlayLength();
				State.LegsFade = State.LegsBefore ? 0.0f : 1.0f;
			}
			const float Step = Dt * Speed / (bJog ? JogPace : WalkPace);
			State.LegsTime += Step;
			State.LegsBeforeTime += Step;
		}
		State.LegsFade = FMath::Min(1.0f, State.LegsFade + Dt * 5.0f);
	}
	else State.LegsWeight = FMath::FInterpConstantTo(State.LegsWeight, 0.0f, Dt, 6.0f);

	State.IdleTime += Dt;
	// At rest the muzzle points at the pavement; aiming it follows the camera.
	// The aim poses hold every gun a little high; this brings the barrel level.
	const float High = State.Hold.IsZero() ? 9.0f : 12.5f;
	const float Pitch = bReady ? (Combat ? static_cast<float>(FRotator::NormalizeAxis(Andre->GetControlRotation().Pitch)) : Gunman->GetAimPitch()) - High : -38.0f;
	State.Ready = FMath::FInterpConstantTo(State.Ready, bReady ? 1.0f : 0.0f, Dt, 5.0f);
	State.Pitch = FMath::FInterpTo(State.Pitch, Pitch, Dt, bReady ? 22.0f : 8.0f);
	const float Into = Combat ? Combat->GetReloadProgress() : Gunman->GetReloadProgress();
	State.ReloadWeight = FMath::FInterpConstantTo(State.ReloadWeight, Into >= 0.0f && Into < 0.9f ? 1.0f : 0.0f, Dt, 6.0f);
	if (Into >= 0.0f && State.Reload) State.ReloadTime = Into * State.Reload->GetPlayLength();
	if (State.FireTime >= 0.0f) State.FireTime += Dt;
	if (State.Fire && State.FireTime > State.Fire->GetPlayLength()) State.FireTime = -1.0f;
}

// --- Proxy (worker thread) --------------------------------------------------------

void FRANDGunAnimProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
	Pose = CastChecked<URANDGunAnim>(InAnimInstance)->State;
}

bool FRANDGunAnimProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	if (InRootNode != GetRootNode() || Pose.Weight <= 0.0f || !Pose.Idle) return false;
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	Hold(Output);
	return true;
}

void FRANDGunAnimProxy::Hold(FPoseContext& Output) const
{
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	FAnimationPoseData Out(Output);

	if (Pose.LegsWeight > 0.0f && Pose.Legs)
	{
		FPoseContext Legs(Output);
		Sample(Pose.Legs, Pose.LegsTime, true, Legs);
		if (Pose.LegsFade < 1.0f && Pose.LegsBefore)
		{
			FPoseContext Before(Output);
			Sample(Pose.LegsBefore, Pose.LegsBeforeTime, true, Before);
			FAnimationRuntime::LerpPoses(Legs.Pose, Before.Pose, Legs.Curve, Before.Curve, 1.0f - Pose.LegsFade);
		}
		Legs.Pose[FCompactPoseBoneIndex(0)] = Output.Pose[FCompactPoseBoneIndex(0)];
		FAnimationRuntime::LerpPoses(Output.Pose, Legs.Pose, Output.Curve, Legs.Curve, Pose.LegsWeight * Pose.Weight);
	}

	FPoseContext Gun(Output);
	Sample(Pose.Idle, Pose.IdleTime, true, Gun);
	FAnimationPoseData GunData(Gun);
	if (Pose.Aim)
	{
		TArray<FBlendSampleData> Samples;
		int32 Triangle = INDEX_NONE;
		if (Pose.Aim->GetSamplesFromBlendInput(FVector(0.0f, FMath::Clamp(Pose.Pitch / 90.0f, -1.0f, 1.0f), 0.0f), Samples, Triangle, true))
		{
			FPoseContext Tilt(Output, true);
			FAnimationPoseData TiltData(Tilt);
			Pose.Aim->GetAnimationPose(Samples, FAnimExtractContext(0.0, false), TiltData);
			FAnimationRuntime::AccumulateAdditivePose(GunData, TiltData, 1.0f - Pose.ReloadWeight, AAT_RotationOffsetMeshSpace);
			Gun.Pose.NormalizeRotations();
		}
	}
	if (Pose.ReloadWeight > 0.0f && Pose.Reload)
	{
		FPoseContext Reload(Output);
		Sample(Pose.Reload, Pose.ReloadTime, false, Reload);
		FAnimationRuntime::LerpPoses(Gun.Pose, Reload.Pose, Gun.Curve, Reload.Curve, Pose.ReloadWeight);
	}
	if (Pose.FireTime >= 0.0f && Pose.Fire && Pose.Fire->IsValidAdditive())
	{
		FPoseContext Jolt(Output, true);
		Sample(Pose.Fire, Pose.FireTime, false, Jolt);
		FAnimationRuntime::AccumulateAdditivePose(GunData, FAnimationPoseData(Jolt), 1.0f, Pose.Fire->GetAdditiveAnimType());
		Gun.Pose.NormalizeRotations();
	}

	// From the waist up, a third at a time, so the spine does not snap at one joint.
	const FReferenceSkeleton& BoneNames = Bones.GetReferenceSkeleton();
	TArray<FPerBoneBlendWeight> Weights;
	Weights.SetNumZeroed(Output.Pose.GetNumBones());
	for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
	{
		const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone);
		float W = Parent.IsValid() ? Weights[Parent.GetInt()].BlendWeight : 0.0f;
		const FName Name = BoneNames.GetBoneName(Bones.MakeMeshPoseIndex(Bone).GetInt());
		if (Name == TEXT("spine_01")) W = 0.34f;
		else if (Name == TEXT("spine_02")) W = 0.67f;
		else if (Name == TEXT("spine_03")) W = 1.0f;
		else if (Name == TEXT("neck_01")) W = 0.25f + 0.75f * Pose.Ready; // at rest he looks where he is going, not at the gun
		Weights[Bone.GetInt()].SourceIndex = 0;
		Weights[Bone.GetInt()].BlendWeight = W;
	}
	for (FPerBoneBlendWeight& W : Weights) W.BlendWeight *= Pose.Weight;

	FPoseContext Base(Output);
	Base = Output;
	FAnimationRuntime::BlendPosesPerBoneFilter(Base.Pose, MakeConstArrayView(&Gun.Pose, 1), Base.Curve, MakeConstArrayView(&Gun.Curve, 1),
		Base.CustomAttributes, MakeArrayView(&Gun.CustomAttributes, 1), Out, Weights, FAnimationRuntime::EBlendPosesPerBoneFilterFlags::MeshSpaceRotation, ECurveBlendOption::UseBasePose);
	if (!Pose.Hold.IsZero()) Support(Output, Pose.Weight * (1.0f - Pose.ReloadWeight));
}

/** Left hand under the fore-end: every body here has arms of its own length, so the animation alone leaves it in the air. */
void FRANDGunAnimProxy::Support(FPoseContext& Output, float Weight) const
{
	if (Weight <= 0.0f) return;
	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	const FReferenceSkeleton& Names = Bones.GetReferenceSkeleton();
	auto Find = [&](const TCHAR* Name) { return Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Names.FindBoneIndex(Name))); };
	const FCompactPoseBoneIndex Right = Find(TEXT("hand_r")), Upper = Find(TEXT("upperarm_l")), Lower = Find(TEXT("lowerarm_l")), Hand = Find(TEXT("hand_l")),
		Middle = Find(TEXT("middle_01_l")), Index = Find(TEXT("index_01_l")), Pinky = Find(TEXT("pinky_01_l"));
	for (const FCompactPoseBoneIndex Bone : { Right, Upper, Lower, Hand, Middle, Index, Pinky }) if (!Bone.IsValid()) return;

	FCSPose<FCompactPose> Whole;
	Whole.InitPose(Output.Pose);
	const FTransform Gun = Pose.Grip * Whole.GetComponentSpaceTransform(Right);
	FTransform A = Whole.GetComponentSpaceTransform(Upper), B = Whole.GetComponentSpaceTransform(Lower), C = Whole.GetComponentSpaceTransform(Hand);
	const FVector Knuckles = Whole.GetComponentSpaceTransform(Middle).GetLocation() - C.GetLocation();
	const FVector Thumbward = Whole.GetComponentSpaceTransform(Index).GetLocation() - Whole.GetComponentSpaceTransform(Pinky).GetLocation();
	const double Reach = Knuckles.Size();

	// Palm up, fingers forward and a little across to the far side.
	const FVector Along = Gun.TransformVectorNoScale(FVector(-0.50, 0.84, 0.16).GetSafeNormal());
	const FVector Out = Gun.TransformVectorNoScale(FVector(0.84, 0.54, 0.0).GetSafeNormal());
	const FQuat Turn = FRotationMatrix::MakeFromXY(Along, Out).ToQuat() * FRotationMatrix::MakeFromXY(Knuckles, Thumbward).ToQuat().Inverse();
	const FVector Palm = Gun.TransformPositionNoScale(Pose.Hold - FVector(0.0, 0.0, 2.6));
	const FVector Wrist = FMath::Lerp(C.GetLocation(), Palm - Along * Reach * 0.72, static_cast<double>(Weight));
	const FQuat Held = FQuat::Slerp(C.GetRotation(), Turn * C.GetRotation(), Weight);

	const FVector Elbow = B.GetLocation() + (B.GetLocation() - (A.GetLocation() + C.GetLocation()) * 0.5).GetSafeNormal() * 30.0;
	AnimationCore::SolveTwoBoneIK(A, B, C, Elbow, Wrist, false, 1.0, 1.0);
	C.SetRotation(Held);
	// Back to what each bone is to its parent.
	const FTransform Shoulder = Whole.GetComponentSpaceTransform(Bones.GetParentBoneIndex(Upper));
	Output.Pose[Upper] = A.GetRelativeTransform(Shoulder);
	Output.Pose[Lower] = B.GetRelativeTransform(A);
	Output.Pose[Hand] = C.GetRelativeTransform(B);
	Output.Pose.NormalizeRotations();
}
