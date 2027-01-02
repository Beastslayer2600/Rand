// Copyright Fortitudo Studio. All Rights Reserved.

// The map and the way there. "map" checks it: the routes, left and right, the waypoint, who
// may travel home and where he lands, and a man who knows nothing but the directions.
// "maplook" photographs it, and clicks on it with a real mouse button.

#include "RANDPlaytest.h"
#include "RANDCharacter.h"
#include "RANDCity.h"
#include "RANDCharacter_NPC.h"
#include "RANDHUD.h"
#include "RANDMapWidget.h"
#include "RANDMinimapWidget.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDNavigator.h"
#include "RANDRoads.h"
#include "RANDNPCSpawner.h"
#include "RANDProperty.h"
#include "RANDGameMode.h"
#include "RANDSaveGame.h"
#include "RANDSaveGameManager.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "HealthComponent.h"
#include "WantedComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"

namespace
{
	void PressInMap(const FKey& Key)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		Slate.ProcessKeyDownEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
		Slate.ProcessKeyUpEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
	}

	void Click(const UWidget* Widget, const FVector2D& Local, const FKey& Button)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const FVector2D At(Widget->GetCachedGeometry().LocalToAbsolute(FVector2f(Local)));
		const FPointerEvent Down(0, At, At, TSet<FKey>({ Button }), Button, 0.0f, FModifierKeysState());
		const FPointerEvent Up(0, At, At, TSet<FKey>(), Button, 0.0f, FModifierKeysState());
		Slate.ProcessMouseMoveEvent(FPointerEvent(0, At, At - FVector2D(3.0, 0.0), TSet<FKey>(), EKeys::Invalid, 0.0f, FModifierKeysState()));
		Slate.ProcessMouseButtonDownEvent(nullptr, Down);
		Slate.ProcessMouseButtonUpEvent(Up);
	}

	int32 FindPlace(const TArray<FRANDPlace>& Places, const TCHAR* Name) { return Places.IndexOfByPredicate([Name](const FRANDPlace& P) { return P.Name.Contains(Name); }); }

	/** Clear of walls, with ground under it. */
	bool StandsFree(const ACharacter* Who)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Lands), false, Who);
		const FVector At = Who->GetActorLocation();
		FHitResult Floor;
		return !Who->GetWorld()->OverlapBlockingTestByChannel(At + FVector(0, 0, 6), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(30.0f, 84.0f), Params)
			&& Who->GetWorld()->LineTraceSingleByChannel(Floor, At, At - FVector(0, 0, 160), ECC_Pawn, Params);
	}
}

void URANDPlaytest::MapLab()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDMapWidget* Map = HUD ? HUD->GetMapWidget() : nullptr;
	URANDNavigatorComponent* Nav = URANDNavigatorComponent::Get(this);
	UWantedComponent* Heat = Andre->GetWantedComponent();
	LabTime += FApp::GetDeltaTime();
	const auto Go = [this]() { ++Lab; LabTime = 0.0f; bLabFresh = true; };
	const bool bStart = bLabFresh;
	bLabFresh = false;
	static TArray<ARANDProperty*> Homes;
	static int32 Trip;
	static float Walked, Longest;
	static FString Heard;
	static double WalkYaw;
	static TWeakObjectPtr<ARANDVehicle> Other;
	const auto House = [&]() -> ARANDProperty* { for (ARANDProperty* H : Homes) if (H->PropertyName == TEXT("Highveld House")) return H; return nullptr; };

	switch (Lab)
	{
	case 0:
	{
		if (LabTime < 2.0f) { bLabFresh = true; break; }
		Homes.Reset();
		for (TActorIterator<ARANDProperty> It(World); It; ++It) Homes.Add(*It);
		for (TActorIterator<ARANDNPCSpawner> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTraffic> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) It->Destroy();
		if (IsMode(TEXT("mapwalk"))) { Trip = 0; Lab = 6; Go(); Andre->GetHealthComponent()->bInvulnerable = true; break; }
		Andre->GetHealthComponent()->bInvulnerable = true;
		if (!Nav || !Map || !House()) { Check(false, TEXT("there is a map, a navigator and a house")); Lab = 99; break; }
		const TArray<FRANDPlace> Places = Nav->GetPlaces();
		FString Names;
		for (const FRANDPlace& P : Places) Names += P.Name + TEXT(", ");
		Say(FString::Printf(TEXT("%d places: %s"), Places.Num(), *Names));
		Check(Places.Num() >= 8 && FindPlace(Places, TEXT("Highveld House")) != INDEX_NONE, TEXT("the safehouse and the rest are on the map"));

		// Every way between every two places: on the streets, joined up, and not silly.
		int32 Bad = 0, Routes = 0;
		FString Longest1;
		double Worst = 0.0; // beyond the distance along the blocks, in centimetres
		for (const FRANDPlace& A : Places) for (const FRANDPlace& B : Places)
		{
			const FVector2D From(A.At), To(B.At);
			if (FVector2D::Distance(From, To) < 3500.0) continue;
			// The square streets of the old town; how the others run is the business of "towns".
			if (FRANDRoads::TownAt(From) != ERANDTown::Joburg || FRANDRoads::TownAt(To) != ERANDTown::Joburg) continue;
			const TArray<FVector2D> Path = URANDNavigatorComponent::Plan(From, To, FVector2D::ZeroVector);
			++Routes;
			double Length = 0.0;
			bool bOk = Path.Num() >= 4 && Path[0].Equals(From, 1.0) && Path.Last().Equals(To, 1.0);
			for (int32 i = 1; i < Path.Num(); ++i)
			{
				Length += FVector2D::Distance(Path[i], Path[i - 1]);
				if (i == 1 || i == Path.Num() - 1) continue;
				const FVector2D Off = Path[i] - Path[i - 1];
				bOk &= FMath::Min(FMath::Abs(Off.X), FMath::Abs(Off.Y)) < 1.0;
				bOk &= FVector2D::Distance(URANDNavigatorComponent::OnStreet((Path[i] + Path[i - 1]) * 0.5), (Path[i] + Path[i - 1]) * 0.5) < 1.0;
			}
			// Out of the estate there is one way, up the drive: that far and back again is nobody's fault.
			const double Drive = URANDCity::InGarden(From) != URANDCity::InGarden(To) ? 2.0 * (RANDStreets::DriveEnd - RANDStreets::DriveStart) : 0.0;
			const double Blocks = FMath::Abs(From.X - To.X) + FMath::Abs(From.Y - To.Y) + Drive;
			if (Length - Blocks > Worst) { Worst = Length - Blocks; Longest1 = A.Name + TEXT(" to ") + B.Name; }
			if (!bOk) { ++Bad; Say(A.Name + TEXT(" to ") + B.Name + TEXT(" is broken")); }
		}
		Check(Bad == 0 && Worst < 14400.0, FString::Printf(TEXT("%d ways between places, all on the streets; none goes further out of its way than %s, %.0f m"), Routes, *Longest1, Worst / 100.0));
		Go();
		break;
	}
	case 1: // left is left
		if (bStart)
		{
			Andre->TeleportTo(FVector(0.0f, -3600.0f, 110.0f), FRotator::ZeroRotator, false, true);
			PC->SetControlRotation(FRotator::ZeroRotator);
			Nav->SetWaypoint(FVector(3600.0f, 2500.0f, 100.0f));
			break;
		}
		if (LabTime < 0.6f) break;
		{
			const FRANDTurn Right = Nav->GetTurn();
			Nav->SetWaypoint(FVector(3600.0f, -9500.0f, 100.0f));
			const FRANDTurn Left = Nav->GetTurn();
			PC->SetControlRotation(FRotator(0.0f, 180.0f, 0.0f));
			Nav->SetWaypoint(FVector(3600.0f, -9500.0f, 100.0f));
			const FRANDTurn Round = Nav->GetTurn();
			// The right hand of a man who looks along +X points along +Y: Unreal's own word for it.
			const bool bRight = (Andre->GetActorRightVector() | FVector(0, 1, 0)) > 0.9;
			Check(bRight && Right.Angle > 60.0f && Right.Text == TEXT("Turn right into Loveday Street") && FMath::Abs(Right.Metres - 36.0f) < 3.0f, FString::Printf(TEXT("to his right: \"%s\" in %.0f m"), *Right.Text, Right.Metres));
			Check(Left.Angle < -60.0f && Left.Text == TEXT("Turn left into Loveday Street"), FString::Printf(TEXT("to his left: \"%s\""), *Left.Text));
			Check(Round.Angle == 180.0f, FString::Printf(TEXT("behind him: \"%s\""), *Round.Text));
			Nav->ClearWaypoint();
			Check(!Nav->HasWaypoint(), TEXT("the waypoint can be taken up again"));
			// The three places where the words were once wrong.
			const auto Ask = [&](const FVector2D& At, float Yaw, const FVector2D& To)
			{
				Andre->SetActorLocation(FVector(At, 112.0));
				PC->SetControlRotation(FRotator(0.0f, Yaw, 0.0f));
				Nav->SetWaypoint(FVector(To, 100.0), TEXT("It"));
				return Nav->GetTurn();
			};
			const FRANDTurn Drive = Ask(FVector2D(0.0, 10800.0), 0.0f, FVector2D(3400.0, 18986.0)), Past = Ask(FVector2D(6600.0, -3200.0), 180.0f, FVector2D(7140.0, -6940.0)), Lawn = Ask(FVector2D(7500.0, 24000.0), 180.0f, FVector2D(1880.0, 24000.0));
			Check(Drive.Text == TEXT("Turn right into the drive of Highveld House"), FString::Printf(TEXT("to the house from the west: \"%s\""), *Drive.Text));
			Check(Past.Angle > 45.0f && Past.Text.EndsWith(TEXT("right")), FString::Printf(TEXT("just past it, and it is on his right: \"%s\""), *Past.Text));
			Check(FMath::Abs(Lawn.Angle) < 2.0f && FMath::Abs(Lawn.Metres - 56.0f) < 2.0f, FString::Printf(TEXT("across the garden: straight ahead, %.0f m"), Lawn.Metres));
			Nav->ClearWaypoint();
			Andre->TeleportTo(FVector(0.0f, -3600.0f, 110.0f), FRotator::ZeroRotator, false, true);
			URANDSaveGameManager* Saves = World->GetAuthGameMode<ARANDGameMode>()->GetSaveManager();
			const bool bSaved = Saves->SaveGame();
			Nav->SetWaypoint(FVector(3600.0f, -9500.0f, 100.0f));
			Check(bSaved && Saves->LoadGame(URANDSaveGame::GetSlotName()) && !Nav->HasWaypoint(), TEXT("and a load does not bring along where he was going"));
		}
		Go();
		break;
	case 2: // the M key
		if (bStart) { Tap(EKeys::M); break; }
		if (LabTime < 0.5f) break;
		{
			Check(Map->IsOpen() && UGameplayStatics::IsGamePaused(this) && HUD->BlocksActions(), TEXT("M opens the map, and the world waits"));
			const URANDMinimapWidget* View = Map->GetView();
			const FVector2D North = View->ToLocal(FVector2D(0.0, -5000.0)), South = View->ToLocal(FVector2D(0.0, 5000.0)), East = View->ToLocal(FVector2D(5000.0, 0.0)), West = View->ToLocal(FVector2D(-5000.0, 0.0));
			Check(North.Y < South.Y && West.X < East.X && View->ToWorld(View->ToLocal(FVector2D(1234.0, -4321.0))).Equals(FVector2D(1234.0, -4321.0), 0.1), TEXT("north is up, east is right, and a click lands where it looks"));
			FString Why;
			const int32 WalkUp = FindPlace(Map->GetPlaces(), TEXT("walk-up"));
			Map->Pick(WalkUp);
			const bool bRefused = !Map->CanTravel() && !Nav->CanTravelTo(Map->GetPlaces()[WalkUp].Property.Get(), Why);
			Check(bRefused && Why.Contains(TEXT("180,000")), FString::Printf(TEXT("he cannot travel to a room he has not bought: \"%s\""), *Why));
			Map->Pick(FindPlace(Map->GetPlaces(), TEXT("Safehouse")));
			Check(!House()->bIsOwned && Map->CanTravel(), TEXT("but the safehouse button works from the start"));
			Map->HandleWaypoint();
			Check(Nav->HasWaypoint() && FVector::Dist2D(Nav->GetWaypoint(), House()->GetDoor()) < 1.0, FString::Printf(TEXT("and he can have the way there: %.0f m"), Nav->GetRouteMetres()));
			Map->HandleWaypoint();
			Check(!Nav->HasWaypoint(), TEXT("the same button takes it away"));
			Map->HandleMap(INDEX_NONE, FVector2D(3700.0, 4000.0), false);
			Check(Nav->HasWaypoint() && Map->GetPicked() == INDEX_NONE, TEXT("a click on bare ground puts a waypoint there"));
			Map->HandleMap(INDEX_NONE, FVector2D::ZeroVector, true);
			Check(!Nav->HasWaypoint(), TEXT("the right button takes it up"));
			int32 OnRoad = 0;
			for (const FVector2D& Far : { FVector2D(70000.0, 0.0), FVector2D(-90000.0, -60000.0), FVector2D(-8600.0, -8600.0), FVector2D(0.0, 1300.0) })
			{
				Map->HandleMap(INDEX_NONE, Far, false);
				const FVector2D Got(Nav->GetWaypoint());
				if (Got.Equals(URANDNavigatorComponent::OnStreet(Far), 1.0)) ++OnRoad;
				else Say(FString::Printf(TEXT("a click at (%.0f, %.0f) gave (%.0f, %.0f)"), Far.X, Far.Y, Got.X, Got.Y));
			}
			Map->HandleMap(INDEX_NONE, FVector2D(8000.0, 17000.0), false);
			Check(OnRoad == 4 && FVector2D(Nav->GetWaypoint()).Equals(FVector2D(8000.0, 17000.0), 1.0), TEXT("a click outside the city or inside a building means the street in front of it; one on the lawn means the lawn"));
			Nav->ClearWaypoint();
			// Windows repeats a key that is held.
			FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::M, FModifierKeysState(), 0, true, 0, 0));
			FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::M, FModifierKeysState(), 0, false, 0, 0));
			Check(Map->IsOpen(), TEXT("holding M does not shut it again"));
			PressInMap(EKeys::M);
			if (Map->IsOpen()) { Say(TEXT("the key did not reach the map; closing it by hand")); Map->Close(); }
			Check(!Map->IsOpen() && !UGameplayStatics::IsGamePaused(this), TEXT("and the world goes on"));
		}
		Go();
		break;
	case 3: // who may travel
		{
			FString Why;
			Check(Nav->CanTravelTo(House(), Why), TEXT("nobody after him: he may travel"));
			Heat->SetHeat(EAgency::SAPS, 60.0f);
			bool bNo = !Nav->TravelTo(House()) && !Nav->CanTravelTo(House(), Why);
			Check(bNo, FString::Printf(TEXT("wanted: \"%s\""), *Why));
			Heat->ClearAllHeat();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ARANDCharacter_NPC* Man = World->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), Andre->GetActorLocation() + FVector(1500, 0, 0), FRotator::ZeroRotator, Params);
			Man->SetIdentity(TEXT("Rank enforcer"), ENPCType::Criminal, false);
			Man->bHunter = true;
			Man->HuntUntil = World->GetTimeSeconds() + 60.0;
			bNo = !Nav->CanTravelTo(House(), Why);
			Check(bNo, FString::Printf(TEXT("hunted: \"%s\""), *Why));
			Man->Destroy();
			URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
			Steps->Begin(TEXT("MapTest"), TEXT("Map test"), { FRANDStep::Go(TEXT("Hurry"), TEXT("Place_Ponte"), 40.0f) });
		}
		Go();
		break;
	case 4:
		if (LabTime < 0.5f) break;
		{
			FString Why;
			const bool bNo = !Nav->CanTravelTo(House(), Why);
			Check(bNo, FString::Printf(TEXT("against the clock: \"%s\""), *Why));
			URANDMissionSteps::Get(this)->Cancel();
			Heat->ClearAllHeat();
			Trip = 0;
		}
		Go();
		break;
	case 5: // on foot to each home
		if (Trip >= Homes.Num()) { Trip = 0; Go(); break; }
		if (bStart)
		{
			Homes[Trip]->SetOwned(true);
			Andre->GetHealthComponent()->Revive();
			Andre->GetHealthComponent()->bInvulnerable = false;
			UGameplayStatics::ApplyDamage(Andre, 60.0f, nullptr, nullptr, UDamageType::StaticClass());
			Andre->GetHealthComponent()->bInvulnerable = true;
			MarkValue = Andre->GetHealthComponent()->GetHealth();
			Andre->TeleportTo(FVector(0.0f, -3600.0f, 110.0f), FRotator::ZeroRotator, false, true);
			Nav->SetWaypoint(Homes[Trip]->GetDoor(), Homes[Trip]->PropertyName);
			Check(Nav->TravelTo(Homes[Trip]) && MarkValue < 60.0f && Andre->GetHealthComponent()->GetHealth() < MarkValue + 2.0f, FString::Printf(TEXT("off to %s on foot, no healthier for it (%.0f)"), *Homes[Trip]->PropertyName, Andre->GetHealthComponent()->GetHealth()));
			break;
		}
		if (LabTime < 2.0f) break;
		{
			const FVector To = Homes[Trip]->GetDoor() - Andre->GetActorLocation();
			const float Facing = FRotator(0.0f, PC->GetControlRotation().Yaw, 0.0f).Vector() | To.GetSafeNormal2D();
			Check(To.Size2D() < 1000.0 && StandsFree(Andre) && Facing > 0.8f && !Nav->HasWaypoint(), FString::Printf(TEXT("he stands %.1f m from %s, facing it (%.2f), at (%.0f, %.0f, %.0f)"), To.Size2D() / 100.0, *Homes[Trip]->PropertyName, Facing, Andre->GetActorLocation().X, Andre->GetActorLocation().Y, Andre->GetActorLocation().Z));
		}
		++Trip;
		LabTime = 0.0f;
		bLabFresh = true;
		break;
	case 6: // and by car
		if (Trip >= Homes.Num()) { if (Car.IsValid()) Car->ExitVehicle(); Lab = 99; break; }
		if (bStart)
		{
			if (!Car.IsValid())
			{
				for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (!It->IsOccupied()) { Car = *It; break; }
				Car->bOwned = true;
				Car->OnInteract_Implementation(Andre);
			}
			Car->PlaceAt(FVector(-3930.0f, 0.0f, 60.0f), 90.0f);
			break;
		}
		if (LabTime < 1.5f) break;
		if (LabTime < 50.0f)
		{
			LabTime = 100.0f;
			MarkValue = Car->GetEngineHealth();
			// Somebody has left a car exactly where this one is going.
			for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (*It != Car && !It->IsOccupied()) { Other = *It; break; }
			Other->PlaceAt(Trip == 0 ? FVector(-7552.0f, -4160.0f, 45.0f) : Trip == 1 ? FVector(-8400.0f, 4160.0f, 45.0f) : FVector(3600.0f, 16600.0f, 45.0f), Trip == 0 ? 0.0f : Trip == 1 ? 180.0f : 90.0f);
			Check(Andre->GetVehicle() == Car && Nav->TravelTo(Homes[Trip]), FString::Printf(TEXT("off to %s in the car"), *Homes[Trip]->PropertyName));
			break;
		}
		if (LabTime < 103.0f) break;
		{
			const FVector At = Car->GetActorLocation();
			Check(Other.IsValid() && FVector::Dist2D(At, Other->GetActorLocation()) > 440.0, FString::Printf(TEXT("and clear of the car that stood there, by %.1f m from middle to middle"), Other.IsValid() ? FVector::Dist2D(At, Other->GetActorLocation()) / 100.0 : 0.0));
			Check(FVector::Dist2D(At, Homes[Trip]->GetDoor()) < 3500.0 && Andre->GetVehicle() == Car && Car->GetActorUpVector().Z > 0.98 && Car->GetSpeedKmh() < 2.0f && Car->GetEngineHealth() >= MarkValue - 0.1f,
				FString::Printf(TEXT("the car stands %.1f m from %s, on its wheels, at (%.0f, %.0f, %.0f) yaw %.0f"), FVector::Dist2D(At, Homes[Trip]->GetDoor()) / 100.0, *Homes[Trip]->PropertyName, At.X, At.Y, At.Z, Car->GetActorRotation().Yaw));
		}
		++Trip;
		LabTime = 0.0f;
		bLabFresh = true;
		break;
	case 7: // a man who knows nothing but the directions
	{
		static const TCHAR* const Trips[][2] = { { TEXT("Supply chain office"), TEXT("Highveld House") }, { TEXT("Highveld House"), TEXT("The park") }, { TEXT("The park"), TEXT("Marshalltown walk-up") }, { TEXT("Marshalltown walk-up"), TEXT("Hardware table") } };
		if (Trip >= UE_ARRAY_COUNT(Trips)) { Go(); break; }
		const TArray<FRANDPlace> Places = Nav->GetPlaces();
		if (bStart)
		{
			const int32 A = FindPlace(Places, Trips[Trip][0]), B = FindPlace(Places, Trips[Trip][1]);
			if (A == INDEX_NONE || B == INDEX_NONE) { Check(false, FString::Printf(TEXT("%s and %s are on the map"), Trips[Trip][0], Trips[Trip][1])); Lab = 99; break; }
			const FVector2D Road = URANDNavigatorComponent::OnStreet(FVector2D(Places[A].At));
			// A ghost: this is about the directions, not about who stands in the road.
			Andre->SetActorEnableCollision(false);
			Andre->GetCharacterMovement()->DisableMovement();
			Andre->SetActorLocation(FVector(Road, 110.0));
			WalkYaw = 0.0;
			PC->SetControlRotation(FRotator::ZeroRotator);
			Nav->SetWaypoint(Places[B].At, Places[B].Name);
			Longest = Nav->GetRouteMetres();
			Walked = 0.0f;
			Heard.Reset();
			break;
		}
		if (!Nav->HasWaypoint() || Walked > Longest * 1.4f + 60.0f)
		{
			Check(!Nav->HasWaypoint(), FString::Printf(TEXT("%s to %s, blind: %.0f m walked of %.0f.%s"), Trips[Trip][0], Trips[Trip][1], Walked, Longest, *Heard));
			if (Nav->HasWaypoint()) Say(FString::Printf(TEXT("he ended up at %s, heading %.0f, being told: %s, %.0f m"), *Andre->GetActorLocation().ToCompactString(), WalkYaw, *Nav->GetTurn().Text, Nav->GetTurn().Metres));
			++Trip;
			LabTime = 0.0f;
			bLabFresh = true;
			break;
		}
		const FRANDTurn& Turn = Nav->GetTurn();
		// Does as he is told when he gets there: turns, or in the last stretch makes for the thing itself.
		const bool bTold = Turn.Text.StartsWith(TEXT("Turn")) || Turn.Text.StartsWith(TEXT("Go "));
		if (LabTime > 0.3f && (Turn.Metres < 2.6f || Nav->GetRoute().Num() < 4))
		{
			if (bTold) Heard += TEXT(" ") + Turn.Text + TEXT(".");
			const bool bStraightThere = Nav->GetRoute().Num() < 4;
			WalkYaw = bStraightThere ? (Nav->GetWaypoint() - Andre->GetActorLocation()).Rotation().Yaw : FMath::GridSnap(WalkYaw + Turn.Angle, 90.0);
			LabTime = 0.0f;
		}
		static double SaidAt = 0.0;
		if (World->GetTimeSeconds() - SaidAt > 3.0) { SaidAt = World->GetTimeSeconds(); Say(FString::Printf(TEXT("   at %s, heading %.0f: %s, %.0f m"), *Andre->GetActorLocation().ToCompactString(), WalkYaw, *Turn.Text, Turn.Metres)); }
		const float Step1 = 800.0f * FApp::GetDeltaTime();
		if (LabTime > 0.0f || Nav->GetRoute().Num() < 4) { Andre->SetActorLocation(FVector(FVector2D(Andre->GetActorLocation() + FRotator(0.0, WalkYaw, 0.0).Vector() * Step1), 110.0)); Walked += Step1 / 100.0f; }
		PC->SetControlRotation(FRotator(0.0, WalkYaw, 0.0));
		break;
	}
	default:
		Step = 11;
		break;
	}
}

void URANDPlaytest::MapLook()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	ARANDCharacter* Andre = ARANDCharacter::Get(this);
	ARANDHUD* HUD = ARANDHUD::Get(this);
	URANDMapWidget* Map = HUD ? HUD->GetMapWidget() : nullptr;
	URANDNavigatorComponent* Nav = URANDNavigatorComponent::Get(this);
	if (!Map || !Nav) { Check(false, TEXT("there is a map")); Step = 11; return; }
	LabTime += FApp::GetDeltaTime();
	const bool bStart = bLabFresh;
	bLabFresh = false;
	ARANDProperty* House = nullptr;
	for (TActorIterator<ARANDProperty> It(World); It; ++It) if (It->PropertyName == TEXT("Highveld House")) House = *It;
	enum { Street, StreetWay, MapPlain, MapHouse, MapClicked, ButtonOff, MapZoom, Driving, MapOwned, Arrived1, Count };
	static const TCHAR* const Names[] = { TEXT("street"), TEXT("way"), TEXT("map"), TEXT("house"), TEXT("clicked"), TEXT("off"), TEXT("zoom"), TEXT("driving"), TEXT("owned"), TEXT("home") };
	if (Lab >= Count) { Step = 11; return; }
	if (bStart)
	{
		LabTime = 0.0f;
		Andre->GetHealthComponent()->bInvulnerable = true;
		const int32 Index = FindPlace(Map->GetPlaces(), TEXT("Highveld House"));
		switch (Lab)
		{
		case Street:
			Andre->TeleportTo(FVector(0.0f, -3250.0f, 110.0f), FRotator::ZeroRotator, false, true);
			PC->SetControlRotation(FRotator(-6.0f, 0.0f, 0.0f));
			break;
		case StreetWay: Nav->SetWaypoint(House->GetDoor(), House->PropertyName); break;
		case MapPlain: Nav->ClearWaypoint(); Tap(EKeys::M); break;
		case MapHouse: Map->Pick(Index); Map->HandleWaypoint(); break;
		case MapClicked: Click(Map->GetView(), Map->GetView()->ToLocal(FVector2D(-3700.0, 6100.0)), EKeys::LeftMouseButton); break;
		case ButtonOff: Click(Map->GetWaypointButton(), FVector2D(60.0, 18.0), EKeys::LeftMouseButton); break;
		case MapZoom: for (int32 i = 0; i < 4; ++i) Map->GetView()->ZoomBy(0.8f, Map->GetView()->ToLocal(FVector2D(-7200.0, 6500.0))); break;
		case Driving:
			PressInMap(EKeys::M);
			Check(!Map->IsOpen(), TEXT("M closes the map again, by the key"));
			Map->Close();
			for (TActorIterator<ARANDVehicle> It(World); It; ++It) if (!It->IsOccupied()) { Car = *It; break; }
			Car->bOwned = true;
			Car->OnInteract_Implementation(Andre);
			Car->PlaceAt(FVector(0.0f, -3930.0f, 60.0f), 0.0f);
			Nav->SetWaypoint(House->GetDoor(), House->PropertyName);
			Key(EKeys::W, true);
			break;
		case MapOwned:
			Key(EKeys::W, false);
			Car->PlaceAt(Car->GetActorLocation(), 0.0f);
			House->SetOwned(true);
			Map->Open();
			Map->Pick(FindPlace(Map->GetPlaces(), TEXT("Highveld House")));
			break;
		case Arrived1: Check(Map->CanTravel(), TEXT("the button is lit")); Map->HandleTravel(); break;
		}
		return;
	}
	if (Lab == Driving) Key(EKeys::W, true);
	if (LabTime < (Lab == Street ? 3.0f : Lab == Driving || Lab == Arrived1 ? 3.0f : 1.2f)) return;
	if (Lab == MapClicked) Check(Nav->HasWaypoint() && FVector::Dist2D(Nav->GetWaypoint(), FVector(-3700.0, 6100.0, 0.0)) < 60.0, FString::Printf(TEXT("a real click put the waypoint at (%.0f, %.0f)"), Nav->GetWaypoint().X, Nav->GetWaypoint().Y));
	if (Lab == ButtonOff) Check(!Nav->HasWaypoint(), TEXT("a real click on the button took it away"));
	Snap(FString(TEXT("map_")) + Names[Lab]);
	++Lab;
	bLabFresh = true;
}
