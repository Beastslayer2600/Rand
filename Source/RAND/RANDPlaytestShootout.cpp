// Copyright Fortitudo Studio. All Rights Reserved.

// People who shoot back: "shootout" measures them, "turf" walks into the yard behind the
// rank, and "shootlook" photographs both.

#include "RANDPlaytest.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCombatComponent.h"
#include "RANDGameMode.h"
#include "RANDGunman.h"
#include "RANDHUD.h"
#include "RANDNPCSpawner.h"
#include "RANDSaveGame.h"
#include "RANDSaveGameManager.h"
#include "RANDTraffic.h"
#include "RANDTurf.h"
#include "RANDVehicle.h"
#include "RANDWantedResponseComponent.h"
#include "DialogueComponent.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "TimeComponent.h"
#include "WantedComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"

namespace
{
	const FVector Middle(-600.0f, -3000.0f, 112.0f); // the street in front of the office

	ARANDCharacter_NPC* Send(UWorld* World, const FVector& At, ERANDGun Gun, ENPCType Type, bool bHunter)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		ARANDCharacter_NPC* Man = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), At, (Middle - At).GetSafeNormal2D().Rotation(), Params);
		Man->SetIdentity(Type == ENPCType::Police ? TEXT("SAPS Constable") : TEXT("Rank enforcer"), Type, false);
		Man->Carries = Gun;
		Man->bHunter = bHunter;
		Man->HuntUntil = World->GetTimeSeconds() + 300.0;
		return Man;
	}

	struct FTally { int32 Shots = 0, Hits = 0, Reloads = 0, Hides = 0, Out = 0; };
	FTally Tally(UWorld* World)
	{
		FTally Sum;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It)
		{
			const URANDGunmanComponent* Gun = It->GetGunman();
			if (!Gun) continue;
			Sum.Shots += Gun->GetShotsFired();
			Sum.Hits += Gun->GetHits();
			Sum.Reloads += Gun->GetReloads();
			Sum.Hides += Gun->GetHides();
			Sum.Out += Gun->IsOut() && !It->GetHealthComponent()->IsDead();
		}
		return Sum;
	}

	void SendHome(UWorld* World)
	{
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (!It->GetDialogueComponent()->HasDialogue() && It->Leash <= 0.0f) It->Destroy();
	}

	void EmptyStreets(UWorld* World)
	{
		for (TActorIterator<ARANDTraffic> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTaxi> It(World); It; ++It) if (!It->ActorHasTag(TEXT("Parked"))) It->Destroy();
		for (TActorIterator<ARANDNPCSpawner> It(World); It; ++It) It->Destroy();
	}
}

void URANDPlaytest::Shootout()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	UHealthComponent* Health = Andre->GetHealthComponent();
	UWantedComponent* Heat = Andre->GetWantedComponent();
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDSaveGameManager* Saves = World->GetAuthGameMode<ARANDGameMode>()->GetSaveManager();
	static float SawAt, ShotAt, DiedAt, FootRate;
	static int32 MostFiring, Before;
	LabTime += FApp::GetDeltaTime();
	auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	const bool bStart = bLabFresh;
	bLabFresh = false;
	const FTally Now = Tally(World);

	switch (Lab)
	{
	case 0: // the ones they send, and a load that makes them go away
		if (IsMode(TEXT("shootout2"))) { EmptyStreets(World); SendHome(World); Health->bInvulnerable = true; Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true); Lab = 6; LabTime = 0.0f; bLabFresh = true; break; }
		if (LabTime < 3.0f) break;
		EmptyStreets(World);
		SendHome(World);
		{
			Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true);
			const bool bSaved = Saves->SaveGame();
			World->GetAuthGameMode<ARANDGameMode>()->GetWantedResponse()->SendEnforcers(EHeatLevel::Burned);
			int32 Sent = 0;
			float Near = MAX_flt;
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->bHunter) { ++Sent; Near = FMath::Min(Near, FVector::Dist(It->GetActorLocation(), Andre->GetActorLocation())); }
			Check(Sent == 4 && Near > 1700.0f, FString::Printf(TEXT("burned with the rivals: %d men, the nearest %.0f m off"), Sent, Near / 100.0f));
			const bool bLoaded = Saves->LoadGame(URANDSaveGame::GetSlotName());
			int32 Still = 0;
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->bHunter) ++Still;
			Check(bSaved && bLoaded && Still == 0, FString::Printf(TEXT("loading a save leaves them behind (%d still here)"), Still));
		}
		Go();
		break;
	case 1: // two pistols, and he stands there
		if (bStart)
		{
			SendHome(World);
			Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true);
			Heat->ClearAllHeat();
			SawAt = ShotAt = DiedAt = -1.0f;
			Send(World, Middle + FVector(1500.0f, 200.0f, 0.0f), ERANDGun::Pistol, ENPCType::Criminal, true);
			Send(World, Middle + FVector(-1400.0f, -500.0f, 0.0f), ERANDGun::Pistol, ENPCType::Criminal, true);
			break;
		}
		for (TActorIterator<ARANDCharacter_NPC> It(World); It && SawAt < 0.0f; ++It) if (It->GetGunman() && It->GetGunman()->GetSinceSaw() < 0.3f) SawAt = LabTime;
		if (ShotAt < 0.0f && Now.Shots > 0) ShotAt = LabTime;
		if (!Health->IsDead() && LabTime < 60.0f) break;
		DiedAt = LabTime;
		Check(SawAt > 0.0f && ShotAt - SawAt > 0.7f && ShotAt - SawAt < 4.0f, FString::Printf(TEXT("they see him, and shoot %.1f s later"), ShotAt - SawAt));
		Check(Health->IsDead() && DiedAt - ShotAt > 5.0f && DiedAt - ShotAt < 35.0f, FString::Printf(TEXT("two pistols at fifteen metres kill a man who just stands there in %.1f s (%d shots, %d hits)"), DiedAt - ShotAt, Now.Shots, Now.Hits));
		Before = Now.Shots;
		Go();
		break;
	case 2: // they are done
	{
		if (LabTime < 2.0f) break;
		int32 Leaving = 0;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->bHunter && !It->IsLeaving()) ++Leaving;
		// Somebody already out of sight may be gone altogether, and his shots with him.
		Check(Now.Shots <= Before + 1 && Now.Out == 0 && Leaving == 0, FString::Printf(TEXT("once he is down they stop, put the guns away and leave (%d staying)"), Leaving));
		Go();
		break;
	}
	case 3: // four of them, for half a minute, and nothing can hurt him
		if (Health->IsDead()) { bLabFresh = true; LabTime = 0.0f; break; }
		if (bStart)
		{
			SendHome(World);
			Health->bInvulnerable = true;
			Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true);
			for (int32 i = 0; i < 4; ++i) Send(World, Middle + FVector(i % 2 ? 1500.0f : -1500.0f, -500.0f + 260.0f * i, 0.0f), static_cast<ERANDGun>(i), ENPCType::Criminal, true);
			MostFiring = 0;
			break;
		}
		MostFiring = FMath::Max(MostFiring, URANDGunmanComponent::CountFiring(World));
		if (LabTime < 35.0f) break;
		FootRate = Now.Shots > 0 ? static_cast<float>(Now.Hits) / Now.Shots : 0.0f;
		Check(MostFiring > 0 && MostFiring <= URANDGunmanComponent::MaxFiring, FString::Printf(TEXT("four gunmen, at most %d firing at once"), MostFiring));
		Check(Now.Shots > 25 && FootRate > 0.1f && FootRate < 0.8f, FString::Printf(TEXT("%d shots in 35 s, %.0f%% hit"), Now.Shots, FootRate * 100.0f));
		Check(Now.Reloads > 1 && Now.Hides > 1, FString::Printf(TEXT("they reload (%d) and run for cover (%d)"), Now.Reloads, Now.Hides));
		Go();
		break;
	case 4: // a wall between them
		if (bStart)
		{
			SendHome(World);
			AStaticMeshActor* Wall = World->SpawnActor<AStaticMeshActor>(Middle + FVector(500.0f, 0.0f, 100.0f), FRotator::ZeroRotator);
			Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Wall->GetStaticMeshComponent()->SetCollisionObjectType(ECC_WorldStatic);
			Wall->SetActorScale3D(FVector(0.3f, 40.0f, 6.0f));
			LabProp = Wall;
			Send(World, Middle + FVector(1100.0f, 0.0f, 0.0f), ERANDGun::Rifle, ENPCType::Criminal, true)->GetCharacterMovement()->DisableMovement();
			break;
		}
		if (LabTime < 6.0f) break;
		Check(Now.Out == 1 && Now.Shots == 0, FString::Printf(TEXT("nobody shoots through a wall (%d out, %d shots)"), Now.Out, Now.Shots));
		if (LabProp.IsValid()) LabProp->Destroy();
		SendHome(World);
		Go();
		break;
	case 5: // talking
	{
		if (bStart)
		{
			for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->GetDialogueComponent()->HasDialogue()) LabProp = *It;
			break;
		}
		ARANDCharacter_NPC* Talker = Cast<ARANDCharacter_NPC>(LabProp.Get());
		if (!Talker) { Check(false, TEXT("there is somebody to talk to")); Go(); break; }
		if (LabTime < 6.0f) { if (LabTime < 5.9f) Before = 0; break; } // until the last fight is forgotten
		if (Before == 0)
		{
			Before = 1;
			Andre->TeleportTo(Talker->GetActorLocation() + Talker->GetActorForwardVector() * 130.0f, FRotator::ZeroRotator, false, true);
			IInteractable::Execute_OnInteract(Talker, Andre);
			Send(World, Talker->GetActorLocation() + FVector(0.0f, -1100.0f, 0.0f), ERANDGun::Pistol, ENPCType::Criminal, true);
			break;
		}
		if (Before == 1)
		{
			if (LabTime < 12.0f) break;
			Check(HUD->IsInDialogue() && Now.Out == 1 && Now.Shots == 0, FString::Printf(TEXT("they hold their fire while he talks (%d out, %d shots)"), Now.Out, Now.Shots));
			HUD->DropDialogue();
			Before = 2;
			break;
		}
		if (Now.Shots == 0 && LabTime < 25.0f) break;
		Check(Now.Shots > 0, TEXT("and not a moment longer"));
		Lab = 99; // the rest is shootout2
		break;
	}
	case 6: // the police: cuffs first
		Heat->SetHeat(EAgency::SAPS, 40.0f);
		if (bStart) { Send(World, Middle + FVector(1500.0f, 0.0f, 0.0f), ERANDGun::Pistol, ENPCType::Police, false); break; }
		if (LabTime < 4.0f) break;
		Check(Now.Out == 0 && Now.Shots == 0, TEXT("at Wanted the police keep their guns holstered"));
		Go();
		break;
	case 7: // then not
		Heat->SetHeat(EAgency::SAPS, 70.0f);
		if (Now.Shots == 0 && LabTime < 20.0f) break;
		Check(Now.Shots > 0, FString::Printf(TEXT("at Manhunt they shoot (%.1f s, %d with a gun out)"), LabTime, Now.Out));
		Heat->ClearAllHeat();
		Go();
		break;
	case 8:
		if (LabTime < 1.0f) break;
		Check(Now.Out == 0, TEXT("and holster again when it is over"));
		World->GetAuthGameMode<ARANDGameMode>()->GetWantedResponse()->Reset();
		SendHome(World);
		Go();
		break;
	case 9: // a man on the street, and his friend
	{
		if (bStart)
		{
			LabProp = Send(World, Middle + FVector(900.0f, 0.0f, 0.0f), ERANDGun::Pistol, ENPCType::Criminal, false);
			Send(World, Middle + FVector(1000.0f, 400.0f, 0.0f), ERANDGun::Pistol, ENPCType::Criminal, false);
			break;
		}
		if (LabTime < 1.5f) break;
		if (LabTime - FApp::GetDeltaTime() < 1.5f)
		{
			Check(Now.Out == 0, TEXT("street criminals mind their own business"));
			UGameplayStatics::ApplyDamage(LabProp.Get(), 20.0f, PC, Andre, UDamageType::StaticClass());
			break;
		}
		if ((Now.Out < 2 || Now.Shots == 0) && LabTime < 12.0f) break;
		Check(Now.Out == 2 && Now.Shots > 0, FString::Printf(TEXT("until he shoots one: he and his friend shoot back after %.1f s"), LabTime - 1.5f));
		Go();
		break;
	}
	case 10: // shooting back costs less
		if (bStart)
		{
			Andre->GetCombatComponent()->SetArmed(true);
			PC->SetControlRotation(FRotator(20.0f, 180.0f, 0.0f));
			break;
		}
		if (LabTime < 1.0f || (!Andre->IsUnderRivalFire() && LabTime < 15.0f)) { MarkValue = Heat->GetRawHeat(EAgency::SAPS); Before = Andre->GetCombatComponent()->GetShotsFired(); break; }
		if (Andre->GetCombatComponent()->GetShotsFired() == Before) { if (!KeysDown.Contains(EKeys::LeftMouseButton)) Hold(EKeys::LeftMouseButton, true); if (LabTime < 20.0f) break; }
		Hold(EKeys::LeftMouseButton, false);
		Check(Andre->GetCombatComponent()->GetShotsFired() > Before && Heat->GetRawHeat(EAgency::SAPS) - MarkValue < 5.0f, FString::Printf(TEXT("a shot fired back costs %.1f heat, not 18"), Heat->GetRawHeat(EAgency::SAPS) - MarkValue));
		{
			// The same fight, but a woman on the pavement; then an officer.
			const float Was = Heat->GetRawHeat(EAgency::SAPS);
			Andre->AnswerForViolence(18.0f, Was, false);
			Check(Heat->GetRawHeat(EAgency::SAPS) - Was > 17.0f, TEXT("a bystander costs the full price, whoever else is shooting"));
			Heat->SetHeat(EAgency::SAPS, 10.0f);
			ARANDCharacter_NPC* Cop = Send(World, Middle + FVector(0.0f, 700.0f, 0.0f), ERANDGun::Pistol, ENPCType::Police, false);
			UGameplayStatics::ApplyDamage(Cop, 20.0f, PC, Andre, UDamageType::StaticClass());
			Andre->AnswerForViolence(18.0f, 10.0f, false);
			Check(Heat->GetHeatLevel(EAgency::SAPS) == EHeatLevel::Manhunt, FString::Printf(TEXT("hurting an officer is a manhunt, no more (%.0f)"), Heat->GetRawHeat(EAgency::SAPS)));
			Cop->Destroy();
			Heat->ClearAllHeat();
		}
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) if (It->IsHostile()) UGameplayStatics::ApplyDamage(*It, 500.0f, PC, Andre, UDamageType::StaticClass());
		Before = Tally(World).Shots;
		Go();
		break;
	case 11:
		if (LabTime < 3.0f) break;
		Check(Now.Shots == Before && Now.Out == 0, TEXT("dead men do not shoot"));
		SendHome(World);
		Heat->ClearAllHeat();
		Go();
		break;
	case 12: // in the car
		if (bStart)
		{
			for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (It->bOwned) Car = *It;
			if (!Car.IsValid()) { Check(false, TEXT("he has a car")); Go(); break; }
			IInteractable::Execute_OnInteract(Car.Get(), Andre);
			Send(World, Car->GetActorLocation() + Car->GetActorRightVector() * -700.0f + Car->GetActorForwardVector() * 700.0f + FVector(0.0f, 0.0f, 60.0f), ERANDGun::Rifle, ENPCType::Criminal, true);
			break;
		}
		if (LabTime < 22.0f) break;
		Check(Andre->GetVehicle() && Now.Shots > 8 && Now.Hits > 0 && static_cast<float>(Now.Hits) / Now.Shots < FMath::Max(0.45f, FootRate), FString::Printf(TEXT("in the car most of it stops in the door (%d shots, %d reached him)"), Now.Shots, Now.Hits));
		if (Andre->GetVehicle()) Andre->GetVehicle()->ExitVehicle();
		SendHome(World);
		Go();
		break;
	case 13: // an officer on his way home, until somebody shoots him
	{
		static TWeakObjectPtr<ARANDCharacter_NPC> Officer;
		static bool bQuiet;
		const auto Drawn = [](const ARANDCharacter_NPC* Man) { return Man->GetGunman() && Man->GetGunman()->IsOut(); };
		Heat->SetHeat(EAgency::SAPS, 60.0f);
		if (bStart)
		{
			Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true);
			Officer = Send(World, Middle + FVector(1300.0f, 0.0f, 0.0f), ERANDGun::Pistol, ENPCType::Police, false);
			Officer->WalkOff();
			MarkValue = 0.0f;
			break;
		}
		if (LabTime < 4.0f) { bQuiet = Officer.IsValid() && !Drawn(Officer.Get()); break; }
		if (LabTime - FApp::GetDeltaTime() < 4.0f && Officer.IsValid()) UGameplayStatics::ApplyDamage(Officer.Get(), 5.0f, PC, Andre, UDamageType::StaticClass());
		if (LabTime < 14.0f && Officer.IsValid() && !Drawn(Officer.Get())) { MarkValue = LabTime; break; }
		if (LabTime < MarkValue + 4.0f)
		{
			// Back out of his sight, further than a man going home is kept.
			if (LabTime < 14.0f && Andre->GetActorLocation().X > Middle.X - 1000.0f) Andre->TeleportTo(Middle - FVector(1700.0f, 0.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), false, true);
			break;
		}
		Check(bQuiet && Officer.IsValid(), FString::Printf(TEXT("an officer on his way home walks on, draws once he is hit (%.1f s), and does not vanish"), MarkValue - 4.0f));
		Heat->ClearAllHeat();
		World->GetAuthGameMode<ARANDGameMode>()->GetWantedResponse()->Reset();
		SendHome(World);
		Go();
		break;
	}
	default:
		LetGo();
		Health->bInvulnerable = false;
		Step = 11;
		break;
	}
}

void URANDPlaytest::TurfLab()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	URANDSaveGameManager* Saves = World->GetAuthGameMode<ARANDGameMode>()->GetSaveManager();
	URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	ARANDTurf* Turf = nullptr;
	for (TActorIterator<ARANDTurf> It(World); It; ++It) Turf = *It;
	LabTime += FApp::GetDeltaTime();
	auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	const bool bStart = bLabFresh;
	bLabFresh = false;
	const FTally Now = Tally(World);
	const FVector Gate = Turf ? Turf->GetActorLocation() + FVector(0.0f, -900.0f, 20.0f) : Middle;

	switch (Lab)
	{
	case 0:
		if (LabTime < 2.0f) { bLabFresh = true; break; }
		if (!Turf) { Check(false, TEXT("there is a yard behind the rank")); Lab = 99; break; }
		if (bStart) { LabTime = 2.0f; EmptyStreets(World); Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true); Andre->GetHealthComponent()->bInvulnerable = true; break; }
		if (LabTime < 3.5f) break;
		Check(Turf->IsManned() && Turf->CountAlive() == 4 && IInteractable::Execute_CanInteract(Turf, Andre), FString::Printf(TEXT("%d men in the yard, and a bag on the table"), Turf->CountAlive()));
		Go();
		break;
	case 1: // walks in, is told, walks out
		if (bStart) { Andre->TeleportTo(Gate, FRotator(0.0f, 90.0f, 0.0f), false, true); break; }
		if (LabTime < 5.0f) break;
		if (LabTime - FApp::GetDeltaTime() < 5.0f)
		{
			Check(Turf->GetMood() == ARANDTurf::EMood::Warned && Now.Out == 0, TEXT("they tell him to leave, guns in their jackets"));
			Andre->TeleportTo(Gate - FVector(0.0f, 1600.0f, 0.0f), FRotator::ZeroRotator, false, true);
		}
		if (LabTime < 10.0f) break;
		Check(Turf->GetMood() == ARANDTurf::EMood::Calm && Now.Shots == 0, TEXT("he leaves, and that is the end of it"));
		Go();
		break;
	case 2: // shoots at them from across the city
	{
		ARANDCharacter_NPC* Man = Turf->GetCrew()[0].Get();
		if (!Man) { Check(false, TEXT("a man to shoot at")); Go(); break; }
		if (bStart)
		{
			Andre->TeleportTo(Turf->GetActorLocation() + FVector(0.0f, -6500.0f, 20.0f), FRotator::ZeroRotator, false, true);
			UGameplayStatics::ApplyDamage(Man, 10.0f, PC, Andre, UDamageType::StaticClass());
			break;
		}
		if (LabTime < 8.0f) break;
		{
			int32 Strayed = 0;
			for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : Turf->GetCrew()) if (One.IsValid() && FVector::Dist2D(One->GetActorLocation(), Turf->GetActorLocation()) > 2600.0) ++Strayed;
			Check(Now.Out == 4 && Now.Hides > 0 && Strayed == 0, FString::Printf(TEXT("shot at from 65 m they get behind something and stay in the yard (%d out, %d runs for cover, %d strayed)"), Now.Out, Now.Hides, Strayed));
		}
		Turf->Reset(0);
		Go();
		break;
	}
	case 3: // walks in and stays
		if (LabTime < 1.0f) break; // they take their places again
		if (LabTime - FApp::GetDeltaTime() < 1.0f) { Andre->TeleportTo(Gate, FRotator(0.0f, 90.0f, 0.0f), false, true); break; }
		if (Now.Shots == 0 && LabTime < 25.0f) break;
		Check(Now.Shots > 0 && LabTime > ARANDTurf::WarnSeconds, FString::Printf(TEXT("he stays, and they shoot after %.1f s"), LabTime));
		Go();
		break;
	case 4: // half a minute in the yard with them
		if (LabTime < 20.0f) break;
		Check(Now.Out >= 3 && Now.Hides > 0, FString::Printf(TEXT("%d of them out, %d shots, %d hits, %d runs for cover, %d reloads"), Now.Out, Now.Shots, Now.Hits, Now.Hides, Now.Reloads));
		MarkValue = Andre->GetEconomyComponent()->GetBalance();
		Andre->TeleportTo(Turf->GetActorLocation() + FVector(0.0f, -120.0f, 20.0f), FRotator::ZeroRotator, false, true);
		IInteractable::Execute_OnInteract(Turf, Andre);
		IInteractable::Execute_OnInteract(Turf, Andre);
		Check(FMath::IsNearlyEqual(Andre->GetEconomyComponent()->GetBalance() - MarkValue, Turf->Cash, 1.0f) && !IInteractable::Execute_CanInteract(Turf, Andre), FString::Printf(TEXT("the bag is worth %s, once"), *ARANDHUD::Rand(Andre->GetEconomyComponent()->GetBalance() - MarkValue)));
		for (const TWeakObjectPtr<ARANDCharacter_NPC>& Man : Turf->GetCrew()) if (Man.IsValid()) UGameplayStatics::ApplyDamage(Man.Get(), 500.0f, PC, Andre, UDamageType::StaticClass());
		Go();
		break;
	case 5: // empty for the rest of the day, in a save too
		if (LabTime < 1.0f) break;
		if (bStart || LabTime - FApp::GetDeltaTime() < 1.0f)
		{
			Andre->GetWantedComponent()->ClearAllHeat();
			Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true);
			const bool bSaved = Saves->SaveGame();
			Turf->Reset(0);
			Check(bSaved && Saves->LoadGame(URANDSaveGame::GetSlotName()) && Turf->GetTakenDay() == Clock->GetCurrentDay(), TEXT("a save knows he has been"));
			break;
		}
		if (LabTime < 4.0f) break;
		{
			// The other way it can end: all of them down, and the money left lying.
			const int32 Day = Clock->GetCurrentDay();
			Turf->Reset(0, Day);
			const bool bSaved = Saves->SaveGame();
			Turf->Reset(Day);
			Check(bSaved && Saves->LoadGame(URANDSaveGame::GetSlotName()) && Turf->GetFellDay() == Day && Turf->CountAlive() == 0 && IInteractable::Execute_CanInteract(Turf, Andre), TEXT("a bag left behind is still there after a load"));
			Turf->Reset(Day);
		}
		Check(!Turf->IsManned(), TEXT("the yard stays empty that day"));
		Clock->SetTime(Clock->GetCurrentDay() + 1, 7, 0);
		Go();
		break;
	case 6:
		if (LabTime < 2.0f) break;
		Check(Turf->IsManned() && Turf->CountAlive() == 4 && IInteractable::Execute_CanInteract(Turf, Andre), TEXT("and the next morning they are back, with another bag"));
		Go();
		break;
	case 7: // one of them falls; the gap is filled the morning after
		if (bStart)
		{
			UGameplayStatics::ApplyDamage(Turf->GetCrew()[0].Get(), 500.0f, PC, Andre, UDamageType::StaticClass());
			break;
		}
		if (LabTime < 30.0f) break;
		if (LabTime - FApp::GetDeltaTime() < 30.0f)
		{
			Check(Turf->CountAlive() == 3 && Turf->GetMood() == ARANDTurf::EMood::Calm && !Saves->AreRivalsAfterHim(), FString::Printf(TEXT("%d left, and calm again"), Turf->CountAlive()));
			Clock->SetTime(Clock->GetCurrentDay() + 1, 7, 0);
			break;
		}
		if (LabTime < 32.0f) break;
		Check(Turf->CountAlive() == 4, FString::Printf(TEXT("the next morning there are %d"), Turf->CountAlive()));
		Go();
		break;
	case 8: // saved at the gate, loaded at the gate; and no save in the middle of a fight
		if (bStart)
		{
			Andre->GetWantedComponent()->ClearAllHeat();
			Andre->TeleportTo(Gate, FRotator(0.0f, 90.0f, 0.0f), false, true);
			const bool bSaved = Saves->SaveGame();
			Check(bSaved && Saves->LoadGame(URANDSaveGame::GetSlotName()) && Turf->CountAlive() == 4 && IInteractable::Execute_CanInteract(Turf, Andre), FString::Printf(TEXT("loaded a save made at the gate: %d men there, and the bag"), Turf->CountAlive()));
			Turf->SetTold(true);
			break;
		}
		if (LabTime < 1.0f) break;
		{
			const FString Slot = URANDSaveGame::GetSlotName();
			const auto SavedDay = [&Slot]() { const URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0)); return Save ? Save->TurfTakenDay : -5; };
			const int32 Was = SavedDay();
			IInteractable::Execute_OnInteract(Turf, Andre);
			Tap(EKeys::F5);
			MarkValue = static_cast<float>(Was);
			Check(Saves->AreRivalsAfterHim(), TEXT("he takes the bag, and they are after him"));
		}
		Go();
		break;
	case 9:
		if (LabTime < 1.0f) break;
		{
			const URANDSaveGame* Save = Cast<URANDSaveGame>(UGameplayStatics::LoadGameFromSlot(URANDSaveGame::GetSlotName(), 0));
			Check(Save && Save->TurfTakenDay == FMath::RoundToInt(MarkValue) && Save->TurfTakenDay != Turf->GetTakenDay(), TEXT("F5 does not bank it while they shoot"));
		}
		Go();
		break;
	default:
		Andre->GetHealthComponent()->bInvulnerable = false;
		Step = 11;
		break;
	}
}

void URANDPlaytest::ShootLook()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDTurf* Turf = nullptr;
	for (TActorIterator<ARANDTurf> It(World); It; ++It) Turf = *It;
	LabTime += FApp::GetDeltaTime();
	const bool bStart = bLabFresh;
	bLabFresh = false;
	const FVector Yard = Turf ? Turf->GetActorLocation() : Middle;
	// Four men with four guns, from the front and the side; the fight as he sees it; the police; the yard.
	enum { Line, Side, Fight, Police, YardHigh, YardIn, YardWar, Count };
	static const TCHAR* const Names[] = { TEXT("line"), TEXT("side"), TEXT("fight"), TEXT("police"), TEXT("yard"), TEXT("yard_in"), TEXT("yard_war") };
	static int32 Taken;
	if (Lab >= Count) { Step = 11; return; }
	if (bStart)
	{
		LabTime = 0.0f;
		Taken = 0;
		Andre->GetHealthComponent()->bInvulnerable = true;
		if (!LabCamera.IsValid())
		{
			EmptyStreets(World);
			LabCamera = World->SpawnActor<ACameraActor>();
			CastChecked<ACameraActor>(LabCamera.Get())->GetCameraComponent()->SetFieldOfView(60.0f);
		}
		auto Look = [this](const FVector& From, const FVector& At) { LabCamera->SetActorLocationAndRotation(From, (At - From).Rotation()); };
		if (Lab != YardIn && Lab != YardWar && Lab != Side) SendHome(World);
		Andre->GetWantedComponent()->ClearAllHeat();
		if (Lab == Line)
		{
			Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true);
			for (int32 i = 0; i < 4; ++i) Send(World, Middle + FVector(900.0f, -225.0f + 150.0f * i, 0.0f), static_cast<ERANDGun>(i), ENPCType::Criminal, true)->GetCharacterMovement()->MaxAcceleration = 0.0f;
			Look(Middle + FVector(420.0f, 60.0f, 60.0f), Middle + FVector(900.0f, 0.0f, 10.0f));
		}
		else if (Lab == Side) Look(Middle + FVector(700.0f, -560.0f, 50.0f), Middle + FVector(880.0f, 0.0f, 10.0f));
		else if (Lab == Fight || Lab == Police)
		{
			Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true);
			PC->SetControlRotation(FRotator(-4.0f, 0.0f, 0.0f));
			Andre->GetCombatComponent()->Give(ERANDGun::Rifle);
			for (int32 i = 0; i < 3; ++i) Send(World, Middle + FVector(i == 2 ? 100.0f : 1100.0f, i == 2 ? 900.0f : -350.0f + 500.0f * i, 0.0f), static_cast<ERANDGun>(i == 0 ? 3 : 0), Lab == Police ? ENPCType::Police : ENPCType::Criminal, Lab != Police);
		}
		else
		{
			if (Lab == YardHigh) Andre->TeleportTo(Middle, FRotator::ZeroRotator, false, true);
			else Andre->TeleportTo(Yard + FVector(0.0f, -780.0f, 20.0f), FRotator(0.0f, 90.0f, 0.0f), false, true);
			PC->SetControlRotation(FRotator(-6.0f, 90.0f, 0.0f));
			Look(Yard + FVector(-300.0f, -1500.0f, 900.0f), Yard);
		}
		PC->SetViewTarget(Lab == Line || Lab == Side || Lab == YardHigh ? LabCamera.Get() : Andre);
		return;
	}
	if (Lab == Police) Andre->GetWantedComponent()->SetHeat(EAgency::SAPS, 80.0f);
	if (Lab == YardWar && Turf && LabTime < 1.0f) for (const TWeakObjectPtr<ARANDCharacter_NPC>& Man : Turf->GetCrew()) if (Man.IsValid()) Man->Enrage(30.0f);
	if ((Lab == Fight || Lab == Police || Lab == YardWar) ? (LabTime > 3.0f + 1.1f * Taken) : (LabTime > (Lab == Side ? 0.6f : 3.5f)))
	{
		Snap(FString::Printf(TEXT("shoot_%s%d"), Names[Lab], Taken));
		if (++Taken < ((Lab == Fight || Lab == Police || Lab == YardWar) ? 5 : 1)) return;
		Say(FString::Printf(TEXT("%s: %.1f ms a frame"), Names[Lab], FApp::GetDeltaTime() * 1000.0));
		++Lab;
		bLabFresh = true;
	}
}
