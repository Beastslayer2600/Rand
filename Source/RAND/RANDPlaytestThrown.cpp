// Copyright Fortitudo Studio. All Rights Reserved.

// "thrown": a story run once found him 1.7 km up. Cars hit him from every side and at every speed, bounce
// and spin with him on the roof, and turn up where he stands. Then somebody stands in the only way through.

#include "RANDPlaytest.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDNPCSpawner.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "WantedComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void URANDPlaytest::ThrownLab()
{
	UWorld* World = GetWorld();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	APlayerController* PC = World->GetFirstPlayerController();
	if (!Andre || !PC) return;
	LabTime += FApp::GetDeltaTime();
	constexpr int32 Tries = 56;
	const FVector Spot(-7200.0, 500.0, 112.0);
	static int32 Try, High;
	static float Top, Fastest, Highest;
	static bool bSet;
	static TWeakObjectPtr<ARANDVehicle> Ram;
	static TWeakObjectPtr<ARANDCharacter_NPC> Block;

	if (Lab == 0)
	{
		if (LabTime < 1.0f) return;
		for (TActorIterator<ARANDNPCSpawner> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTraffic> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) It->Destroy();
		Andre->GetHealthComponent()->bInvulnerable = true;
		// The way it was before, to see what the fix is worth.
		if (FParse::Param(FCommandLine::Get(), TEXT("RANDOldBounce"))) Andre->GetCharacterMovement()->bImpartBaseVelocityZ = Andre->GetCharacterMovement()->bImpartBaseAngularVelocity = true;
		Ram = ARANDVehicle::Create(World, RANDCars::Sedan, FLinearColor::Gray, FTransform(Spot + FVector(0.0, 2500.0, 0.0)));
		Try = High = 0;
		if (FParse::Param(FCommandLine::Get(), TEXT("RANDSqueeze"))) { Ram->Destroy(); Lab = 3; LabTime = 0.0f; bSet = false; return; }
		Fastest = Highest = 0.0f;
		bSet = false;
		Lab = 1;
		LabTime = 0.0f;
		return;
	}
	if (Lab == 1)
	{
		ARANDVehicle* Hit = Ram.Get();
		if (!Hit) { Check(false, TEXT("there is a car")); Step = 11; return; }
		const int32 Kind = Try % 4, Turn = Try / 4;
		if (!bSet)
		{
			bSet = true;
			Top = 0.0f;
			Hit->Repair();
			const float Yaw = Turn * 51.4f;
			const FVector Course = FRotator(0.0f, Yaw, 0.0f).Vector();
			const float Speed = 700.0f + (Turn * 5 % 7) * 620.0f; // 25 to 160 km/h
			Andre->TeleportTo(Spot, FRotator::ZeroRotator, false, true);
			Andre->GetCharacterMovement()->StopMovementImmediately();
			if (Kind == 0 || Kind == 1) // hit while he stands there, and while he jumps
			{
				Hit->PlaceAt(FVector(Spot.X, Spot.Y, 45.0) - Course * 700.0, Yaw);
				Hit->GetMesh()->SetPhysicsLinearVelocity(Course * Speed);
				if (Kind == 1) Andre->Jump();
			}
			else if (Kind == 2) // on the roof of one that bounces and spins
			{
				Hit->PlaceAt(FVector(Spot.X, Spot.Y, 45.0), Yaw);
				Andre->TeleportTo(Spot + FVector(0.0, 0.0, 170.0), FRotator::ZeroRotator, false, true);
			}
			else // one that turns up where he is, already rolling
			{
				Hit->PlaceAt(FVector(Spot.X, Spot.Y, 45.0) + Course * 60.0, Yaw);
				Hit->GetMesh()->SetPhysicsLinearVelocity(Course * Speed);
			}
			LabTime = 0.0f;
			return;
		}
		if (Kind == 2 && LabTime > 0.5f && LabTime < 0.54f)
		{
			Hit->GetMesh()->SetPhysicsLinearVelocity(FVector(300.0, 0.0, 700.0 + 100.0 * Turn));
			Hit->GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector(260.0 + 30.0 * Turn, 200.0, 90.0));
		}
		if (Kind == 2 && LabTime > 0.6f && LabTime < 0.64f) Andre->Jump();
		Top = FMath::Max(Top, static_cast<float>(Andre->GetActorLocation().Z));
		Fastest = FMath::Max(Fastest, static_cast<float>(Andre->GetVelocity().Z));
		if (LabTime < 1.5f) return;
		Andre->StopJumping();
		if (Top > 2500.0f) { ++High; Say(FString::Printf(TEXT("try %d, kind %d: %.0f m up"), Try, Kind, Top / 100.0f)); }
		bSet = false;
		Highest = FMath::Max(Highest, Top);
		if (++Try < Tries) return;
		Say(FString::Printf(TEXT("the highest he got was %.0f m"), Highest / 100.0f));
		Check(High == 0, FString::Printf(TEXT("%d cars against him: %d threw him more than 25 m up, %d times he had to be held down, %.1f m/s upwards at most"), Tries, High, Andre->TimesThrown, Fastest / 100.0f));
		Hit->Destroy();
		Lab = 2;
		LabTime = 0.0f;
		bSet = false;
		return;
	}
	if (Lab == 2) // and if he is ever up there, he comes back
	{
		if (!bSet) { bSet = true; Andre->TeleportTo(Spot + FVector(0.0, 0.0, 168000.0), FRotator::ZeroRotator, false, true); return; }
		if (LabTime < 2.0f) return;
		Check(Andre->GetActorLocation().Z < 200.0, FString::Printf(TEXT("put 1.7 km up, he is back on the street at %s"), *Andre->GetActorLocation().ToCompactString()));
		Lab = 3;
		LabTime = 0.0f;
		bSet = false;
		return;
	}
	// Somebody stands still right in his way.
	if (!bSet)
	{
		bSet = true;
		Andre->TeleportTo(Spot, FRotator(0.0f, 90.0f, 0.0f), false, true);
		PC->SetControlRotation(FRotator(0.0f, 90.0f, 0.0f));
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Block = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Spot + FVector(0.0, 160.0, 0.0), FRotator(0.0f, -90.0f, 0.0f), Params);
		if (Block.IsValid()) { Block->bPosted = true; Block->GetCharacterMovement()->DisableMovement(); }
		// Two more close behind, shoulder to shoulder.
		for (const double Side : { -45.0, 45.0 })
		{
			ARANDCharacter_NPC* One = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Spot + FVector(Side, 250.0, 0.0), FRotator(0.0f, -90.0f, 0.0f), Params);
			if (One) { One->bPosted = true; One->GetCharacterMovement()->DisableMovement(); }
		}
		return;
	}
	Hold(EKeys::W, LabTime > 0.5f);
	const double Past = Andre->GetActorLocation().Y - Spot.Y;
	if (LabTime > 4.0f && FMath::Frac(LabTime) < 0.03f) // it ought to be over by now
	{
		const UCharacterMovementComponent* M = Andre->GetCharacterMovement();
		Say(FString::Printf(TEXT("%.1f s: %.0f cm on, doing %s, wants %s, mode %d, %s"), LabTime, Past, *M->Velocity.ToCompactString(), *M->GetCurrentAcceleration().ToCompactString(), static_cast<int32>(M->MovementMode), *Andre->DescribeWay()));
		TArray<FHitResult> Hits;
		World->SweepMultiByChannel(Hits, Andre->GetActorLocation(), Andre->GetActorLocation() + FVector(0.0, 40.0, 0.0), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(42.0f, 90.0f), FCollisionQueryParams(SCENE_QUERY_STAT(RANDSqueeze), false, Andre));
		for (const FHitResult& One : Hits) Say(FString::Printf(TEXT("    %s %s, %.0f cm off"), *GetNameSafe(One.GetActor()), *GetNameSafe(One.GetComponent()), One.Distance));
	}
	if (Past < 420.0 && LabTime < 8.0f) return;
	Hold(EKeys::W, false);
	if (Past < 420.0) Say(FString::Printf(TEXT("he is at %s doing %s, the other at %s"), *Andre->GetActorLocation().ToCompactString(), *Andre->GetVelocity().ToCompactString(), Block.IsValid() ? *Block->GetActorLocation().ToCompactString() : TEXT("-")));
	Check(Block.IsValid() && Past >= 420.0 && LabTime > 1.2f, FString::Printf(TEXT("he squeezes past three people who will not move, in %.1f s"), LabTime));
	Step = 11;
	StepTime = 0.0f;
}
