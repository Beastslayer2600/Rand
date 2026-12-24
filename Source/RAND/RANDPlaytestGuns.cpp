// Copyright Fortitudo Studio. All Rights Reserved.

// The gun lab: every gun bought, fired, reloaded, changed and saved with the real keys,
// a drill on the range, and the house. "gunlook" photographs him holding each of them.

#include "RANDPlaytest.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCombatComponent.h"
#include "RANDGameMode.h"
#include "RANDGunDisplay.h"
#include "RANDGuns.h"
#include "RANDHUD.h"
#include "RANDInventoryComponent.h"
#include "RANDProperty.h"
#include "RANDSaveGameManager.h"
#include "RANDShootingRange.h"
#include "RANDVehicle.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "InputKeyEventArgs.h"
#include "RANDSaveGame.h"
#include "WantedComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/App.h"

namespace
{
	const FVector GunSpot(-600.0f, -3000.0f, 112.0f); // the middle of the street in front of the office

	template <typename T> T* Find(UWorld* World, TFunctionRef<bool(T*)> Fits)
	{
		for (TActorIterator<T> It(World); It; ++It) if (Fits(*It)) return *It;
		return nullptr;
	}
}

void URANDPlaytest::GunLook()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	URANDCombatComponent* Combat = Andre->GetCombatComponent();
	LabTime += FApp::GetDeltaTime();
	if (!LabCamera.IsValid())
	{
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) It->Destroy();
		for (int32 i = 0; i < RANDGuns::Num; ++i) Combat->Give(static_cast<ERANDGun>(i));
		LabCamera = World->SpawnActor<ACameraActor>();
		CastChecked<ACameraActor>(LabCamera.Get())->GetCameraComponent()->SetFieldOfView(52.0f);
	}
	const int32 Views = 6;
	const int32 Gun = Lab / Views, View = Lab % Views;
	if (Gun >= RANDGuns::Num) { Key(EKeys::RightMouseButton, false); Step = 11; return; }
	if (bLabFresh)
	{
		bLabFresh = false;
		LabTime = 0.0f;
		Combat->Select(static_cast<ERANDGun>(Gun));
		Andre->TeleportTo(GunSpot, FRotator(0.0f, 0.0f, 0.0f), false, true);
		PC->SetControlRotation(FRotator(View == 5 ? -14.0f : 0.0f, 0.0f, 0.0f));
		Key(EKeys::RightMouseButton, View > 0);
		Key(EKeys::W, View == 4);
		// At rest from the front, aiming from the side, front and behind, walking, and what the player sees.
		static const FVector From[] = { FVector(300, 170, 30), FVector(60, -330, 40), FVector(300, 60, 60), FVector(-230, 190, 90), FVector(330, -260, 40), FVector::ZeroVector };
		if (View < 5)
		{
			const FVector At = GunSpot + From[View], Look = GunSpot + FVector(View == 4 ? 140 : 20, 0, 25);
			LabCamera->SetActorLocationAndRotation(At, (Look - At).Rotation());
		}
		PC->SetViewTarget(View < 5 ? LabCamera.Get() : Andre);
		return;
	}
	if (LabTime < (View == 4 ? 1.1f : 1.4f)) return;
	{
		TInlineComponentArray<UStaticMeshComponent*> Parts(Andre);
		for (const UStaticMeshComponent* Part : Parts)
		{
			if (Part->GetFName() != TEXT("GunMesh")) continue;
			const FTransform Held = Part->GetComponentTransform();
			const FRotator Points = Held.TransformVectorNoScale(FVector::YAxisVector).Rotation();
			const FTransform Hand = Andre->GetMesh()->GetSocketTransform(TEXT("hand_l")).GetRelativeTransform(Held);
			Say(FString::Printf(TEXT("%s view %d: barrel yaw %.1f pitch %.1f, roll %.1f; left wrist on the gun at %s, knuckles at %s"), RANDGuns::Info(Combat->GetGun()).Name, View, Points.Yaw - Andre->GetActorRotation().Yaw, Points.Pitch,
				FMath::RadiansToDegrees(FMath::Acos(Held.TransformVectorNoScale(FVector::ZAxisVector).Z)), *Hand.GetLocation().ToCompactString(), *Andre->GetMesh()->GetSocketTransform(TEXT("middle_01_l")).GetRelativeTransform(Held).GetLocation().ToCompactString()));
		}
	}
	Snap(FString::Printf(TEXT("gun%d_%d"), Gun, View));
	Key(EKeys::W, false);
	++Lab;
	bLabFresh = true;
}

void URANDPlaytest::HouseLook()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	const FVector Door(3600.0f, 19000.0f, 0.0f);
	// Local to the front door, as in Scripts/house_kit.py. Where he stands, and where the picture is taken from and towards.
	static const struct { const TCHAR* Name; FVector Stand, At, Look; float Wide; } Views[] = {
		{ TEXT("street"), FVector(0, -8300, 100), FVector(0, -9300, 190), FVector(0, 0, 420), 70 },
		{ TEXT("gate"), FVector(150, -4900, 100), FVector(-180, -5500, 200), FVector(60, 0, 330), 75 },
		{ TEXT("front"), FVector(-500, -1200, 100), FVector(-1500, -2900, 210), FVector(150, 0, 330), 80 },
		{ TEXT("door"), FVector(100, -420, 100), FVector(520, -900, 180), FVector(-60, 0, 210), 80 },
		{ TEXT("lounge"), FVector(500, 880, 120), FVector(200, 1000, 200), FVector(1200, 330, 130), 90 },
		{ TEXT("kitchen"), FVector(-420, 900, 120), FVector(200, 560, 210), FVector(-900, 1150, 130), 90 },
		{ TEXT("stairs"), FVector(-500, 300, 120), FVector(-60, 180, 200), FVector(-950, 700, 210), 90 },
		{ TEXT("gunroom"), FVector(1820, 820, 120), FVector(2600, 330, 200), FVector(1900, 1090, 160), 90 },
		{ TEXT("bedroom"), FVector(120, 760, 480), FVector(690, 460, 560), FVector(180, 1250, 440), 95 },
		{ TEXT("study"), FVector(1000, 760, 480), FVector(900, 20, 560), FVector(1330, 1000, 450), 90 },
		{ TEXT("bedview"), FVector(300, -120, 480), FVector(700, 1000, 570), FVector(250, -900, 480), 95 },
		{ TEXT("pool"), FVector(900, 2000, 120), FVector(-900, 4000, 330), FVector(500, 1400, 260), 80 },
		{ TEXT("range"), FVector(3990, 640, 100), FVector(4300, 180, 220), FVector(3700, 3000, 130), 85 },
		{ TEXT("berm"), FVector(3990, 640, 100), FVector(3300, 4300, 230), FVector(4000, 700, 150), 80 },
		{ TEXT("garage"), FVector(-1350, -200, 100), FVector(-1000, -900, 190), FVector(-1800, 500, 110), 85 },
		{ TEXT("over"), FVector(0, -600, 100), FVector(-7600, -6800, 5200), FVector(600, 1500, 0), 70 },
		{ TEXT("dealer"), FVector(-8480, -13150, 110), FVector(-8560, -13290, 215), FVector(-8760, -13000, 100), 80 },
	};
	if (Lab >= UE_ARRAY_COUNT(Views)) { Step = 11; return; }
	LabTime += FApp::GetDeltaTime();
	const auto& View = Views[Lab];
	if (Lab == 7 && bLabFresh)   // from the gun room on, the house is his and so is one of everything
	{
		for (TActorIterator<ARANDProperty> It(World); It; ++It) if (It->PropertyName == TEXT("Highveld House")) It->SetOwned(true);
		for (int32 Gun = 0; Gun < int32(ERANDGun::Count); ++Gun) Andre->GetCombatComponent()->Give(ERANDGun(Gun));
	}
	if (bLabFresh)
	{
		bLabFresh = false;
		LabTime = 0.0f;
		if (!LabCamera.IsValid()) LabCamera = World->SpawnActor<ACameraActor>();
		const FVector Facing = View.Look - View.Stand;
		Andre->TeleportTo(Door + View.Stand, FRotator(0.0f, Facing.Rotation().Yaw, 0.0f), false, true);
		LabCamera->SetActorLocationAndRotation(Door + View.At, (View.Look - View.At).Rotation());
		CastChecked<ACameraActor>(LabCamera.Get())->GetCameraComponent()->SetFieldOfView(View.Wide);
		PC->SetViewTarget(LabCamera.Get());
		return;
	}
	if (LabTime < 1.6f) return;
	Say(FString::Printf(TEXT("%s: %.1f ms a frame"), View.Name, FApp::GetDeltaTime() * 1000.0));
	Snap(FString::Printf(TEXT("house_%s"), View.Name));
	++Lab;
	bLabFresh = true;
}

void URANDPlaytest::GunLab()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDCombatComponent* Combat = Andre->GetCombatComponent();
	URANDEconomyComponent* Econ = Andre->GetEconomyComponent();
	UWantedComponent* Heat = Andre->GetWantedComponent();
	URANDSaveGameManager* Saves = World->GetAuthGameMode<ARANDGameMode>()->GetSaveManager();
	static int32 Which, Fired, Loose;
	static bool bTold;
	LabTime += FApp::GetDeltaTime();
	auto Go = [this](int32 To = -1) { Lab = To < 0 ? Lab + 1 : To; LabTime = 0.0f; bLabFresh = true; };
	const bool bStart = bLabFresh;
	bLabFresh = false;
	const ERANDGun Gun = static_cast<ERANDGun>(FMath::Clamp(Which, 0, RANDGuns::Num - 1));
	const FRANDGunInfo& Info = RANDGuns::Info(Gun);
	ARANDShootingRange* Range = Find<ARANDShootingRange>(World, [](ARANDShootingRange*) { return true; });
	ARANDProperty* House = Range ? Find<ARANDProperty>(World, [&](ARANDProperty* P) { return P->PropertyName == Range->HouseName; }) : nullptr;

	switch (Lab)
	{
	case 0: // nothing in his hands
		if (LabTime < 3.0f) break;
		Which = 0;
		bTold = false;
		for (TActorIterator<ARANDCharacter_NPC> It(World); It; ++It) It->Destroy();
		Tap(EKeys::LeftMouseButton);
		Check(!Combat->HasAny() && Combat->GetShotsFired() == 0, TEXT("he starts without a gun, and clicking does nothing"));
		Econ->DeductFunds(Econ->GetBalance(), TEXT("Playtest"));
		Go();
		break;
	case 1: // the dealer
	{
		ARANDGunDisplay* Sale = Find<ARANDGunDisplay>(World, [&](ARANDGunDisplay* D) { return D->Gun == Gun && D->HouseName.IsEmpty(); });
		if (!Sale)
		{
			if (Which == 0) Check(false, TEXT("a dealer sells guns"));
			Combat->Give(Gun);
		}
		else
		{
			IInteractable::Execute_OnInteract(Sale, Andre);
			IInteractable::Execute_OnInteract(Sale, Andre);
			const bool bRefused = !Combat->Has(Gun);
			Econ->AddFunds(Info.Price + 100.0f, TEXT("Playtest"));
			IInteractable::Execute_OnInteract(Sale, Andre);
			const bool bAsked = !Combat->Has(Gun);
			IInteractable::Execute_OnInteract(Sale, Andre);
			Check(bRefused && bAsked && Combat->Has(Gun) && Combat->GetGun() == Gun && FMath::IsNearlyEqual(Econ->GetBalance(), 100.0f, 1.0f),
				FString::Printf(TEXT("%s: refused without money, asks first, then costs %s"), Info.Name, *ARANDHUD::Rand(Info.Price)));
			Econ->AddFunds(Info.AmmoPrice, TEXT("Playtest"));
			const int32 Before = Combat->GetReserve();
			IInteractable::Execute_OnInteract(Sale, Andre);
			Check(Combat->GetReserve() == Before + Info.AmmoRounds && FMath::IsNearlyEqual(Econ->GetBalance(), 100.0f, 1.0f), FString::Printf(TEXT("%s: %d more rounds for %s"), Info.Name, Info.AmmoRounds, *ARANDHUD::Rand(Info.AmmoPrice)));
			Econ->DeductFunds(100.0f, TEXT("Playtest"));
		}
		if (++Which >= RANDGuns::Num) { Which = 0; Go(); }
		break;
	}
	case 2: // hold the trigger for a second, aimed down the empty street
		if (bStart)
		{
			Andre->TeleportTo(GunSpot, FRotator::ZeroRotator, false, true);
			PC->SetControlRotation(FRotator(2.0f, 0.0f, 0.0f));
			Combat->Select(Gun);
			Combat->Restock();
			Heat->ClearAllHeat();
			Key(EKeys::RightMouseButton, true);
			break;
		}
		if (LabTime < 0.8f) break;
		if (!KeysDown.Contains(EKeys::LeftMouseButton))
		{
			Check(Andre->IsAimHeld() && PC->PlayerCameraManager->GetFOVAngle() < 80.0f, FString::Printf(TEXT("%s: the right mouse button aims (view %.0f degrees)"), Info.Name, PC->PlayerCameraManager->GetFOVAngle()));
			Fired = Combat->GetShotsFired();
			MarkValue = PC->GetControlRotation().Pitch;
			Hold(EKeys::LeftMouseButton, true);
		}
		if (LabTime < 1.8f) break;
		Hold(EKeys::LeftMouseButton, false);
		{
			const int32 Shots = Combat->GetShotsFired() - Fired;
			const int32 Most = Info.bAuto ? FMath::CeilToInt32(1.0f / Info.Cooldown) + 1 : 1;
			const int32 Least = Info.bAuto ? FMath::FloorToInt32(0.75f / Info.Cooldown) : 1;
			Check(Shots >= Least && Shots <= Most && Combat->GetMag() == Info.Mag - Shots, FString::Printf(TEXT("%s: %d shots with the trigger held for a second (%d to %d expected), %d left in it"), Info.Name, Shots, Least, Most, Combat->GetMag()));
			Check(FRotator::NormalizeAxis(PC->GetControlRotation().Pitch - MarkValue) > 0.3f && Heat->GetRawHeat(EAgency::SAPS) > 0.0f, FString::Printf(TEXT("%s: kicks (%.1f degrees) and draws heat in the street (%.0f)"), Info.Name, FRotator::NormalizeAxis(PC->GetControlRotation().Pitch - MarkValue), Heat->GetRawHeat(EAgency::SAPS)));
		}
		Heat->ClearAllHeat(); // or they come and take the lot
		Loose = Combat->GetReserve() + Combat->GetMag();
		Tap(EKeys::R);
		Go();
		break;
	case 3: // no shooting halfway through a reload
		if (LabTime > 0.3f && LabTime - FApp::GetDeltaTime() <= 0.3f) { Fired = Combat->GetShotsFired(); Tap(EKeys::LeftMouseButton); }
		if (LabTime < Info.Reload + 0.6f) break;
		Check(Combat->GetMag() == Info.Mag && Combat->GetMag() + Combat->GetReserve() == Loose && Combat->GetShotsFired() == Fired, FString::Printf(TEXT("%s: R fills it (%d, %d loose), and it cannot fire while he does"), Info.Name, Combat->GetMag(), Combat->GetReserve()));
		if (++Which < RANDGuns::Num) { Go(2); break; }
		Key(EKeys::RightMouseButton, false);
		Which = 0;
		Go();
		break;
	case 4: // the wheel and H
		if (bStart) { Combat->Select(ERANDGun::Pistol); PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseWheelAxis, IE_Axis, -1.0f, 1)); break; }
		if (LabTime < 0.4f) break;
		Check(Combat->GetGun() == ERANDGun::SMG, FString::Printf(TEXT("the wheel changes guns (now: %s)"), RANDGuns::Info(Combat->GetGun()).Name));
		Tap(EKeys::H);
		Go();
		break;
	case 5:
		if (LabTime < 0.4f) break;
		Check(!Combat->IsArmed() && Combat->Has(ERANDGun::SMG), TEXT("H puts it away"));
		Fired = Combat->GetShotsFired();
		Tap(EKeys::LeftMouseButton);
		Go();
		break;
	case 6:
		if (LabTime < 0.4f) break;
		Check(Combat->GetShotsFired() == Fired, TEXT("nothing fires while it is away"));
		Tap(EKeys::H);
		Go();
		break;
	case 7: // save, lose, load
	{
		if (LabTime < 0.4f) break;
		Heat->ClearAllHeat();
		Check(Combat->IsArmed(), TEXT("H takes it out again"));
		const int32 Mag = Combat->GetMag(), Rest = Combat->GetReserve();
		const bool bSaved = Saves->SaveGame();
		Combat->SetArmed(false);
		const bool bGone = !Combat->HasAny();
		const bool bLoaded = Saves->LoadGame(URANDSaveGame::GetSlotName());
		bool bAll = true;
		for (int32 i = 0; i < RANDGuns::Num; ++i) bAll &= Combat->Has(static_cast<ERANDGun>(i));
		Check(bSaved && bGone && bLoaded && bAll && Combat->GetGun() == ERANDGun::SMG && Combat->GetMag() == Mag && Combat->GetReserve() == Rest, FString::Printf(TEXT("a save keeps all four, the one in his hand and its rounds (%d, %d)"), Combat->GetMag(), Combat->GetReserve()));
		Go();
		break;
	}
	case 8: // somebody in the way
		if (bStart)
		{
			Andre->TeleportTo(GunSpot, FRotator::ZeroRotator, false, true);
			PC->SetControlRotation(FRotator::ZeroRotator);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			LabProp = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), GunSpot + FVector(700.0f, 0.0f, 0.0f), FRotator(0.0f, 180.0f, 0.0f), Params);
			if (AController* Brain = LabProp.IsValid() ? Cast<APawn>(LabProp.Get())->GetController() : nullptr) Brain->Destroy();
			Combat->Select(ERANDGun::Rifle);
			Combat->Restock();
			Key(EKeys::RightMouseButton, true);
			break;
		}
		if (LabTime < 1.0f) break;
		if (const ARANDCharacter_NPC* Him = Cast<ARANDCharacter_NPC>(LabProp.Get()); Him && LabTime < 6.0f && !Him->GetHealthComponent()->IsDead())
		{
			const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
			PC->SetControlRotation((Him->GetActorLocation() + FVector(0.0f, 0.0f, 15.0f) - Eye).Rotation());
			Hold(EKeys::LeftMouseButton, true);
			break;
		}
		Hold(EKeys::LeftMouseButton, false);
		Key(EKeys::RightMouseButton, false);
		Check(LabTime < 5.0f, FString::Printf(TEXT("a man at seven metres goes down (%.1f s, heat %.0f)"), LabTime - 1.0f, Heat->GetRawHeat(EAgency::SAPS)));
		Heat->ClearAllHeat();
		Go();
		break;
	case 9: // the house: somebody else's, then his
	{
		if (!Range || !House) { Check(false, TEXT("there is a house with a shooting range")); Go(20); break; }
		ARANDVehicle* Extra = Find<ARANDVehicle>(World, [&](ARANDVehicle* V) { return V->ActorHasTag(FName(*House->PropertyName)); });
		ARANDGunDisplay* Hook = Find<ARANDGunDisplay>(World, [&](ARANDGunDisplay* D) { return D->HouseName == House->PropertyName && D->Gun == ERANDGun::Shotgun; });
		Check(Extra && !Extra->bOwned && Hook, TEXT("the house has a car in the garage and a gun wall, neither of them his"));
		const FVector Sign = House->GetActorLocation();
		Econ->AddFunds(House->PurchasePrice - 1.0f - Econ->GetBalance(), TEXT("Playtest"));
		IInteractable::Execute_OnInteract(House, Andre);
		IInteractable::Execute_OnInteract(House, Andre);
		const bool bRefused = !House->bIsOwned;
		Econ->AddFunds(1.0f, TEXT("Playtest"));
		IInteractable::Execute_OnInteract(House, Andre);
		const bool bAsked = !House->bIsOwned;
		IInteractable::Execute_OnInteract(House, Andre);
		Check(bRefused && bAsked && House->bIsOwned && Econ->GetBalance() < 1.0f && Extra && Extra->bOwned && FVector::Dist(Sign, House->GetActorLocation()) > 200.0f,
			FString::Printf(TEXT("%s for %s: refused R1 short, asks first, then it and the car are his and the bed is %.0f m from the sign"), *House->PropertyName, *ARANDHUD::Rand(House->PurchasePrice), FVector::Dist(Sign, House->GetActorLocation()) / 100.0f));
		// The police take everything; the wall has it back.
		Combat->SetArmed(false);
		if (Hook) IInteractable::Execute_OnInteract(Hook, Andre);
		Check(Combat->Has(ERANDGun::Shotgun) && Combat->GetReserve() > 0 && Econ->GetBalance() < 1.0f, TEXT("disarmed: the wall gives the shotgun back for nothing"));
		Saves->SaveGame();
		House->SetOwned(false);
		Saves->LoadGame(URANDSaveGame::GetSlotName());
		Check(House->bIsOwned && Extra && Extra->bOwned, TEXT("a load gives the house and its car back"));
		Go();
		break;
	}
	case 10: // a drill with the rifle, aimed by hand
		if (bStart)
		{
			for (int32 i = 0; i < RANDGuns::Num; ++i) if (!Combat->Has(static_cast<ERANDGun>(i))) Combat->Give(static_cast<ERANDGun>(i));
			Combat->Select(ERANDGun::Rifle);
			Heat->ClearAllHeat();
			Andre->TeleportTo(Range->GetActorTransform().TransformPosition(FVector(-60.0f, 90.0f, 100.0f)), Range->GetActorRotation(), false, true);
			PC->SetControlRotation(Range->GetActorRotation());
			Key(EKeys::RightMouseButton, true);
			break;
		}
		if (LabTime < 1.0f) break;
		if (!bTold)
		{
			bTold = true;
			int32 A, B, C;
			bool bOutNow;
			TArray<int32> Mags, Loose1, Loose2;
			Combat->SaveState(A, B, C, bOutNow, Mags, Loose1);
			LabMag = Combat->GetMag();
			LabLoose = Combat->GetReserve();
			IInteractable::Execute_OnInteract(Range, Andre);
			Combat->SaveState(A, B, C, bOutNow, Mags, Loose2);
			Check(Range->IsRunning() && Combat->GetReserve() > ARANDShootingRange::DrillTargets && Loose1 == Loose2, TEXT("the drill starts, with rounds from the house that never reach a save"));
			break;
		}
		if (Range->IsRunning() && LabTime < 100.0f)
		{
			const TObjectPtr<ARANDRangeTarget>* Up = Range->GetTargets().FindByPredicate([](const TObjectPtr<ARANDRangeTarget>& T) { return T->IsUp(); });
			if (Up && LabTime > 4.5f)
			{
				const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
				PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), ((*Up)->GetCentre() - Eye).Rotation(), FApp::GetDeltaTime(), 9.0f));
				if (FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(PC->GetControlRotation().Vector(), ((*Up)->GetCentre() - Eye).GetSafeNormal()))) < 0.35f && LabTime > LabPeak)
				{
					Tap(EKeys::LeftMouseButton);
					LabPeak = LabTime + 0.35f;
				}
				if (Combat->GetMag() == 0 && Combat->GetReloadProgress() < 0.0f) Tap(EKeys::R);
			}
			if (Range->GetScore() > 40 && Shot < 3) { Snap(TEXT("drill")); Shot = 3; }
			break;
		}
		Key(EKeys::RightMouseButton, false);
		Check(!Range->IsRunning() && Range->GetBest() >= 60, FString::Printf(TEXT("drill done in %.0f s, best score %d of 200"), LabTime, Range->GetBest()));
		Check(Combat->GetMag() == LabMag && Combat->GetReserve() == LabLoose, FString::Printf(TEXT("he leaves with the rounds he came with (%d, %d)"), LabMag, LabLoose));
		Check(Heat->GetRawHeat(EAgency::SAPS) < 1.0f, FString::Printf(TEXT("nobody calls the police about a shooting range (heat %.0f)"), Heat->GetRawHeat(EAgency::SAPS)));
		Go();
		break;
	default:
		LetGo();
		Step = 11;
		break;
	}
}
