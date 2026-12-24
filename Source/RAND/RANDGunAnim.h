// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "RANDGunAnim.generated.h"

class UAnimSequence;
class UAimOffsetBlendSpace;

/** One frame's worth of what the arms (and, aiming, the legs) should be doing. */
USTRUCT()
struct FRANDGunPose
{
	GENERATED_BODY()

	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Idle;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Reload;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Fire;
	UPROPERTY(Transient) TObjectPtr<UAimOffsetBlendSpace> Aim;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Legs;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> LegsBefore;
	float Weight = 0.0f, IdleTime = 0.0f, Pitch = 0.0f;
	float ReloadWeight = 0.0f, ReloadTime = 0.0f, FireTime = -1.0f;
	float LegsWeight = 0.0f, LegsTime = 0.0f, LegsBeforeTime = 0.0f, LegsFade = 1.0f;
	float Ready = 0.0f;                       // 0 at rest, 1 aiming
	FTransform Grip;                          // the gun, seen from the right hand
	FVector Hold = FVector::ZeroVector;       // where the left hand belongs on it; zero for a pistol
};

USTRUCT()
struct FRANDGunAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FRANDGunAnimProxy() {}
	explicit FRANDGunAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

protected:
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;

private:
	FRANDGunPose Pose;
	void Hold(FPoseContext& Output) const;
	void Support(FPoseContext& Output, float Weight) const;
};

/**
 * URANDGunAnim — lays a gun over whatever the ordinary walk graph is doing: hands on
 * the grip, barrel up and down with the camera, reloading, and, while he aims, legs
 * that can go sideways and backwards. Scripts/make_weapons.py puts it under a copy of
 * the template's walk blueprint, so none of that graph had to be drawn again.
 */
UCLASS()
class RAND_API URANDGunAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** A round just left. */
	void Kick() { State.FireTime = 0.0f; }

	UPROPERTY(Transient) FRANDGunPose State;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FRANDGunAnimProxy(this); }

private:
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;   // idle, reload, fire, aim, then eight walks and eight jogs; pistol first, then long guns
	UObject* Get(bool bLong, int32 Index) const;
};
