// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDEveryday.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDAudio.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDGameMode.h"
#include "RANDHome.h"
#include "RANDHUD.h"
#include "RANDNavigator.h"
#include "RANDNPCSpawner.h"
#include "RANDOpenWorld.h"
#include "RANDPhoneWidget.h"
#include "RANDRoads.h"
#include "RANDShop.h"
#include "RANDShopWidget.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "TimeComponent.h"
#include "WantedComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float BringPrice = 1500.0f, CanPrice = 900.0f, CoverPrice = 6000.0f, GuardTip = 20.0f;
	constexpr int32 CoverDays = 5;
	/** How near a pump he has to stop. */
	constexpr double AtThePump = 520.0;

	void Slab(UWorld* World, const FVector& At, float Yaw, const FVector& Size, const FLinearColor& Color, float Glow, bool bSolid)
	{
		AStaticMeshActor* Out = World->SpawnActor<AStaticMeshActor>(At, FRotator(0.0f, Yaw, 0.0f));
		if (!Out) return;
		Out->SetMobility(EComponentMobility::Movable);
		UStaticMeshComponent* Body = Out->GetStaticMeshComponent();
		Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Body->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
		Body->SetCullDistance(22000.0f);
		Out->SetActorScale3D(Size / 100.0);
		if (UMaterialInstanceDynamic* Coat = Body->CreateDynamicMaterialInstance(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat"))))
		{
			Coat->SetVectorParameterValue(TEXT("Color"), Color);
			Coat->SetScalarParameterValue(TEXT("Glow"), Glow);
		}
	}

	void Letters(UWorld* World, const FVector& At, float Yaw, const TCHAR* Words, float Size, const FColor& Color)
	{
		AActor* Out = World->SpawnActor<AActor>();
		UTextRenderComponent* Text = NewObject<UTextRenderComponent>(Out);
		Out->SetRootComponent(Text);
		Text->RegisterComponent();
		Text->SetWorldLocationAndRotation(At, FRotator(0.0f, Yaw, 0.0f));
		Text->SetHorizontalAlignment(EHTA_Center);
		Text->SetVerticalAlignment(EVRTA_TextCenter);
		Text->SetWorldSize(Size);
		Text->SetTextRenderColor(Color);
		Text->SetText(FText::FromString(Words));
		Text->SetCullDistance(12000.0f);
	}
}

URANDEveryday::URANDEveryday()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // cars are moved and people come in here
}

URANDEveryday* URANDEveryday::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetEveryday() : nullptr;
}

void URANDEveryday::BeginPlay()
{
	Super::BeginPlay();
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) Clock->OnHourPassed.AddDynamic(this, &URANDEveryday::HandleHourPassed);
}

void URANDEveryday::Load(const FRANDEverydayState& In)
{
	State = In;
	if (Guard.IsValid()) Guard->WalkOff();
	Guard = nullptr;
	Last = nullptr;
	bBroken = false;
	Filling = Litres = 0.0f;
	Minutes = 0;
	Left = -1.0f;
	Was = FVector::ZeroVector;
	NextHijack = Seconds + 420.0f;
}

bool URANDEveryday::IsInsured() const
{
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	return Clock && State.InsuredUntil >= Clock->GetCurrentDay();
}

/** A pump at the kerb by every workshop, and at the garage in the veld. */
void URANDEveryday::Lay()
{
	bLaid = true;
	const FRANDRoads& Net = FRANDRoads::Get();
	const FVector Veld(71000.0, -362000.0, 0.0);
	TArray<FVector> Near = { Veld };
	for (TActorIterator<ARANDShop> It(GetWorld()); It; ++It) if (It->Kind == ERANDShopKind::Workshop || It->Kind == ERANDShopKind::Dealer) Near.Add(It->GetDoor());
	for (const FVector& By : Near)
	{
		TArray<int32> Roads;
		Net.Near(FVector2D(By), 9000.0, Roads);
		double Best = 1.0e12;
		FVector2D Spot = FVector2D::ZeroVector, Along = FVector2D::ZeroVector;
		for (const int32 i : Roads)
		{
			const FRANDRoad& Road = Net.Roads[i];
			if (Road.Kind == ERANDRoad::Drive) continue;
			for (double At = 1900.0; At < Road.Length - 1900.0; At += 240.0)
			{
				FVector2D Way;
				const FVector2D On = Net.PointAt(i, At, &Way);
				for (const double Side : { 1.0, -1.0 })
				{
					if (Side < 0.0 && Road.bOneWay) continue;
					const FVector2D Out = FVector2D(Way.Y, -Way.X) * Side, Try = On + Out * (Road.Half + 150.0);
					if (By != Veld && FMath::Abs((Try - FVector2D(By)) | Way) < 1250.0) continue; // not across the door he drives in by
					const double Far = FVector2D::DistSquared(Try, FVector2D(By));
					if (Far > Best || Pumps.ContainsByPredicate([&](const FVector& One) { return FVector2D::Distance(FVector2D(One), Try) < 4000.0; })) continue;
					FHitResult Ground;
					if (!GetWorld()->LineTraceSingleByObjectType(Ground, FVector(Try, 2500.0), FVector(Try, -300.0), FCollisionObjectQueryParams(ECC_WorldStatic)) || Ground.ImpactPoint.Z > 60.0) continue;
					if (GetWorld()->OverlapAnyTestByObjectType(FVector(Try, 190.0), FQuat(FRotator(0.0f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X))), 0.0f)), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(360.0, 75.0, 130.0)))) continue;
					Best = Far;
					Spot = Try;
					Along = Way * Side;
				}
			}
		}
		if (Spot.IsZero()) continue;
		const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X)));
		const FVector At(Spot, 14.0), Way(Along, 0.0);
		for (const double By2 : { -130.0, 130.0 })
		{
			Slab(GetWorld(), At + Way * By2 + FVector(0, 0, 80), Yaw, FVector(75, 52, 160), FLinearColor(0.62f, 0.05f, 0.03f), 0.0f, true);
			Slab(GetWorld(), At + Way * By2 + FVector(0, 0, 128), Yaw, FVector(52, 56, 34), FLinearColor(0.75f, 0.80f, 0.70f), 1.2f, false);
		}
		Slab(GetWorld(), At + Way * 300.0 + FVector(0, 0, 175), Yaw, FVector(12, 12, 350), FLinearColor(0.35f, 0.35f, 0.35f), 0.0f, true);
		Slab(GetWorld(), At + Way * 300.0 + FVector(0, 0, 400), Yaw, FVector(10, 120, 110), FLinearColor(0.62f, 0.05f, 0.03f), 0.5f, false);
		for (const float Turn : { 0.0f, 180.0f }) Letters(GetWorld(), At + Way * (Turn > 0.0f ? 294.0 : 306.0) + FVector(0, 0, 405), Yaw + Turn, TEXT("PETROL"), 30.0f, FColor(255, 240, 200));
		Pumps.Add(At);
	}
}

// --- Driving it ------------------------------------------------------------------------

void URANDEveryday::Burn(ARANDVehicle& Car, float DeltaTime)
{
	const FVector At = Car.GetActorLocation();
	const double Metres = Was.IsZero() ? 0.0 : FVector::Dist2D(At, Was) / 100.0;
	Was = At;
	if (Metres > 40.0) return; // carried, not driven
	const float Before = Car.Fuel;
	const float Thirst = FMath::Clamp(Car.GetTorque() / 400.0f, 0.55f, 1.9f) * (1.0f + 0.5f * Car.GetEngineLoad()) * (Car.IsBoosting() ? 2.0f : 1.0f);
	Car.Fuel = FMath::Max(0.0f, Car.Fuel - static_cast<float>(Metres) * Thirst / FullTank - DeltaTime * 0.00004f);
	if (Before >= 0.15f && Car.Fuel < 0.15f) ARANDHUD::Notify(this, TEXT("The fuel light is on. There is a pump by every workshop: see the map."), RANDUI::Bad);
	if (Before > 0.0f && Car.Fuel <= 0.0f)
	{
		Car.ApplyTuning();
		ARANDHUD::Notify(this, TEXT("Running on fumes. Limp to a pump, or ring for a can: [J], then Services."), RANDUI::Bad);
	}
}

void URANDEveryday::AtPump(ARANDCharacter& Him, ARANDVehicle& Car, float DeltaTime)
{
	const bool bThere = Car.GetSpeedKmh() < 4.0f && Car.Fuel < 0.97f && Pumps.ContainsByPredicate([&](const FVector& One) { return FVector::Dist2D(One, Car.GetActorLocation()) < AtThePump; }) && !Him.GetWantedComponent()->IsChased();
	if (!bThere)
	{
		Settle(Him);
		return;
	}
	if (Filling == 0.0f) ARANDHUD::Say(this, &Car, TEXT("Full tank, boss? Oil and water?"));
	Filling += DeltaTime;
	if (Filling < 1.2f) return;
	const float Most = FMath::Min(1.0f - Car.Fuel, DeltaTime * 0.16f), Bill = Most * 60.0f * PerLitre;
	if (!Him.GetEconomyComponent()->CanAfford(Litres * PerLitre + Bill)) return;
	const bool bWasDry = Car.Fuel <= 0.0f;
	Car.Fuel += Most;
	Litres += Most * 60.0f;
	if (bWasDry) Car.ApplyTuning();
}

void URANDEveryday::Settle(ARANDCharacter& Him)
{
	// One slip for the whole tank.
	if (Litres > 0.5f)
	{
		const float Bill = FMath::Min(FMath::RoundToFloat(Litres * PerLitre), Him.GetEconomyComponent()->GetBalance());
		Him.GetEconomyComponent()->DeductFunds(Bill, TEXT("Petrol"));
		ARANDHUD::Notify(this, FString::Printf(TEXT("%.0f litres, %s. \"Sharp, boss. Tyres are fine.\""), Litres, *ARANDHUD::Rand(Bill)), RANDUI::Good);
	}
	Filling = Litres = 0.0f;
}

bool URANDEveryday::Hijack()
{
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	ARANDVehicle* Car = Him ? Him->GetVehicle() : nullptr;
	if (!Car) return false;
	int32 Came = 0;
	for (const double Side : { -1.0, 1.0 })
	{
		const FVector Spot = Car->GetActorLocation() - Car->GetActorForwardVector() * 900.0 + Car->GetActorRightVector() * 520.0 * Side + FVector(0, 0, 110);
		ARANDCharacter_NPC* Man = ARANDNPCSpawner::Spawn(GetWorld(), Spot, EDistrict::Hillbrow, 2);
		if (!Man) continue;
		Man->SetIdentity(TEXT("Hijacker"), ENPCType::Criminal, false);
		Man->bHunter = true;
		Man->HuntUntil = GetWorld()->GetTimeSeconds() + 40.0;
		Man->Enrage(40.0f);
		if (Came++ == 0) ARANDHUD::Say(this, Man, TEXT("Out! Get out of the car! Keys!"));
	}
	if (Came) ARANDHUD::Notify(this, TEXT("A hijacking. Drive, or get out and deal with it."), RANDUI::Bad);
	return Came > 0;
}

void URANDEveryday::AtRobot(ARANDCharacter& Him, ARANDVehicle& Car, float DeltaTime)
{
	Halted = Car.GetSpeedKmh() < 4.0f ? Halted + DeltaTime : 0.0f;
	if (Halted < 2.5f || Halted - DeltaTime >= 2.5f) return;
	const FVector2D At(Car.GetActorLocation());
	const bool bCorner = FRANDRoads::Get().Junctions.ContainsByPredicate([&](const FRANDJunction& J) { return J.bRobots && FVector2D::Distance(J.At, At) < 3200.0; });
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	const URANDOpenWorld* Life = URANDOpenWorld::Get(this);
	if (!bCorner || !Clock || !Life || !Life->IsFree(Him)) return;
	const int32 Hour = Clock->GetCurrentHour();
	const bool bDark = Hour >= 21 || Hour < 5;
	if (bDark && Seconds > NextHijack && FMath::FRand() < 0.3f)
	{
		NextHijack = Seconds + 900.0f;
		Hijack();
		return;
	}
	if (bDark || Seconds < NextHawker) return;
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
	{
		if (It->NPCType != ENPCType::Civilian || It->GetHealthComponent()->IsDead() || FVector::Dist2D(It->GetActorLocation(), Car.GetActorLocation()) > 1600.0) continue;
		static const TCHAR* const Lines[] = { TEXT("Phone charger, boss? Sunglasses?"), TEXT("Clean the window? Just R5!"), TEXT("Avos! Four for fifty!"), TEXT("Newspaper! They caught another one!"), TEXT("Nice car, my king. Anything small?") };
		ARANDHUD::Say(this, *It, Lines[FMath::RandHelper(UE_ARRAY_COUNT(Lines))]);
		NextHawker = Seconds + 75.0f;
		return;
	}
}

// --- Leaving it ------------------------------------------------------------------------

void URANDEveryday::GotOut(ARANDCharacter& Him, ARANDVehicle& Car)
{
	Settle(Him);
	Left = 0.0f;
	bBroken = false;
	const URANDTimeComponent* Clock = URANDTimeComponent::Get(this);
	const URANDOpenWorld* Life = URANDOpenWorld::Get(this);
	if (!Car.bKept || !Clock || !Life || !Life->IsFree(Him) || Guard.IsValid() || FRANDRoads::TownAt(FVector2D(Car.GetActorLocation())) == ERANDTown::Highway) return;
	const int32 Hour = Clock->GetCurrentHour();
	if (Hour < 7 || Hour > 21 || FMath::FRand() > 0.45f) return;
	const FVector Spot = Car.GetActorLocation() - Car.GetActorForwardVector() * 420.0 - Car.GetActorRightVector() * 190.0 + FVector(0, 0, 110);
	ARANDCharacter_NPC* Man = ARANDNPCSpawner::Spawn(GetWorld(), Spot, EDistrict::Hillbrow, 0);
	if (!Man) return;
	Man->SetIdentity(TEXT("Car guard"), ENPCType::Civilian, false);
	Man->bPosted = true;
	Guard = Man;
	ARANDHUD::Say(this, Man, TEXT("I'll look after it nicely, boss."));
}

void URANDEveryday::GotIn(ARANDCharacter& Him, ARANDVehicle& Car)
{
	Was = FVector::ZeroVector;
	if (bBroken && Last == &Car)
	{
		Him.GetEconomyComponent()->DeductFunds(FMath::Min(900.0f, Him.GetEconomyComponent()->GetBalance()), TEXT("Smash and grab"));
		ARANDHUD::Notify(this, TEXT("Somebody has been in the car. R900 gone from the cubbyhole. A car guard costs R20."), RANDUI::Bad);
	}
	bBroken = false;
	if (Guard.IsValid())
	{
		if (Last == &Car && !Guard->GetHealthComponent()->IsDead() && FVector::Dist2D(Guard->GetActorLocation(), Car.GetActorLocation()) < 1500.0 && Him.GetEconomyComponent()->CanAfford(GuardTip))
		{
			Him.GetEconomyComponent()->DeductFunds(GuardTip, TEXT("Car guard"));
			ARANDHUD::Say(this, Guard.Get(), TEXT("God bless, boss. Come, come, come... stop."));
		}
		Guard->bPosted = false;
		Guard->WalkOff();
		Guard = nullptr;
	}
	Last = &Car;
}

void URANDEveryday::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him || GetWorld()->GetTimeSeconds() < 1.0) return;
	Seconds += DeltaTime;
	if (!bLaid) Lay();
	if (Minutes > 0)
	{
		const int32 Passed = Minutes;
		Minutes = 0;
		if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) Clock->Advance(Passed);
	}
	if (ARANDVehicle* Car = Him->GetVehicle())
	{
		if (Last != Car || Left >= 0.0f)
		{
			GotIn(*Him, *Car);
			Left = -1.0f;
		}
		Burn(*Car, DeltaTime);
		AtPump(*Him, *Car, DeltaTime);
		AtRobot(*Him, *Car, DeltaTime);
		return;
	}
	if (!Last.IsValid()) return;
	if (Left < 0.0f) { GotOut(*Him, *Last); return; }
	const float Before = Left;
	Left += DeltaTime;
	// Out of sight for a minute and a half, in town, with nobody watching it.
	if (Before < 90.0f && Left >= 90.0f && Last->bKept && !Guard.IsValid() && !URANDHomeComponent::IsHisGround(this, Last->GetActorLocation()) && FVector::Dist2D(Last->GetActorLocation(), Him->GetActorLocation()) > 4000.0) bBroken = FMath::FRand() < 0.12f;
	if (Guard.IsValid() && FVector::Dist2D(Him->GetActorLocation(), Guard->GetActorLocation()) > 30000.0) { Guard->bPosted = false; Guard->WalkOff(); Guard = nullptr; }
}

// --- Paper ------------------------------------------------------------------------------

void URANDEveryday::Flash(const ARANDVehicle& Car, float Kmh, float Limit)
{
	if (!Car.bKept || Kmh < Limit + 10.0f) return;
	State.FinesDue += FMath::RoundToFloat((Kmh - Limit) / 10.0f) * 150.0f;
	++State.Fines;
}

void URANDEveryday::HandleHourPassed(int32 Day, int32 Hour)
{
	if (Hour != 8 || State.Fines == 0) return;
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	URANDPhoneWidget* Phone = URANDPhoneWidget::GetPhone(this);
	if (!Him || !Phone) return;
	const bool bFedUp = State.FinesDue > 10000.0f;
	Phone->ReceiveMessage(TEXT("Metro traffic"), FText::FromString(FString::Printf(TEXT("%d speeding fine%s, %s in all. Pay on [J], under Services.%s"), State.Fines, State.Fines == 1 ? TEXT("") : TEXT("s"), *ARANDHUD::Rand(State.FinesDue), bFedUp ? TEXT(" There is a warrant out until you do.") : TEXT(""))));
	if (bFedUp && Him->GetWantedComponent()->GetRawHeat(EAgency::SAPS) < 15.0f) Him->GetWantedComponent()->SetHeat(EAgency::SAPS, 15.0f);
}

// --- Services ---------------------------------------------------------------------------

ARANDVehicle* URANDEveryday::FindMine() const
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	ARANDVehicle* Best = nullptr;
	if (!Him || Him->GetVehicle()) return nullptr;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
	{
		if (!It->bKept || It->IsOccupied()) continue;
		if (*It == Last.Get()) return *It; // the one he last drove
		if (!Best || FVector::DistSquared(It->GetActorLocation(), Him->GetActorLocation()) < FVector::DistSquared(Best->GetActorLocation(), Him->GetActorLocation())) Best = *It;
	}
	return Best;
}

bool URANDEveryday::BringCar(FString& Said)
{
	ARANDVehicle* Car = FindMine();
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	if (!Car || !Him || !Navigator || !Navigator->CanLeave(Said)) { if (Said.IsEmpty()) Said = TEXT("You have no car to bring."); return false; }
	// At the kerb on the left, somewhere near with room for it.
	const FRANDRoads& Net = FRANDRoads::Get();
	TArray<int32> Roads;
	Net.Near(FVector2D(Him->GetActorLocation()), 9000.0, Roads);
	double Best = 1.0e12;
	FTransform Spot;
	for (const int32 i : Roads)
	{
		const FRANDRoad& Road = Net.Roads[i];
		if (Road.Kind == ERANDRoad::Highway) continue;
		for (double At = 900.0; At < Road.Length - 900.0; At += 300.0)
		{
			FVector2D Way;
			const FVector2D On = Net.PointAt(i, At, &Way);
			const FVector2D Stand = On + FVector2D(Way.Y, -Way.X) * (Road.Half - 150.0);
			const double Far = FVector2D::DistSquared(Stand, FVector2D(Him->GetActorLocation()));
			if (Far > Best || Far < FMath::Square(350.0)) continue;
			const FRotator Turn = FVector(Way, 0.0).Rotation();
			if (GetWorld()->OverlapAnyTestByObjectType(FVector(Stand, 140.0), Turn.Quaternion(), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeBox(FVector(330.0, 115.0, 85.0)))) continue;
			Best = Far;
			Spot = FTransform(Turn, FVector(Stand, 45.0));
		}
	}
	if (Best > 1.0e11) { Said = TEXT("There is no street near you to bring it to."); return false; }
	Car->PlaceAt(Spot.GetLocation(), Spot.Rotator().Yaw);
	Said = FString::Printf(TEXT("The %s is at the kerb, %.0f m from you."), *Car->DisplayName, FMath::Sqrt(Best) / 100.0);
	return true;
}

float URANDEveryday::RideCost() const
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	if (!Him || !Navigator || !Navigator->HasWaypoint()) return 0.0f;
	return FMath::RoundToFloat((40.0f + static_cast<float>(FVector::Dist2D(Navigator->GetWaypoint(), Him->GetActorLocation())) / 100.0f * 0.08f) / 5.0f) * 5.0f;
}

bool URANDEveryday::Ride(FString& Said)
{
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	if (!Him || !Navigator || !Navigator->HasWaypoint()) { Said = TEXT("Put a pin on the map first."); return false; }
	if (Him->GetVehicle()) { Said = TEXT("You are sitting in a car."); return false; }
	if (!Navigator->CanLeave(Said)) return false;
	const FRANDRoads& Net = FRANDRoads::Get();
	FVector2D On;
	double Along = 0.0;
	const int32 Road = Net.Nearest(FVector2D(Navigator->GetWaypoint()), &On, &Along);
	if (Road == INDEX_NONE) return false;
	FVector2D Way;
	On = Net.PointAt(Road, FMath::Clamp(Along, 900.0, FMath::Max(900.0, Net.Roads[Road].Length - 900.0)), &Way);
	const FVector Spot(On + FVector2D(Way.Y, -Way.X) * (Net.Roads[Road].Half + 130.0), 130.0);
	const double Metres = FVector::Dist2D(Spot, Him->GetActorLocation()) / 100.0;
	if (!Him->TeleportTo(Spot, FRotator::ZeroRotator)) Him->TeleportTo(Spot, FRotator::ZeroRotator, false, true);
	Minutes = FMath::Clamp(FMath::RoundToInt32(Metres / 400.0), 2, 25);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, 1.6f, FLinearColor::Black, false, false);
	Said = TEXT("\"Five stars, hey?\"");
	return true;
}

void URANDEveryday::Fill(TArray<FRANDOffer>& Out)
{
	const TWeakObjectPtr<URANDEveryday> Me(this);
	const auto Row = [&Out](const FString& Name, const FString& Detail, float Price, const FString& Blocked, TFunction<bool(FString&)> Take)
	{
		FRANDOffer& One = Out.AddDefaulted_GetRef();
		One.Name = Name;
		One.Detail = Detail;
		One.Price = Price;
		One.Blocked = Blocked;
		One.Take = MoveTemp(Take);
	};
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him) return;
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	const ARANDVehicle* Mine = FindMine();
	const bool bPin = Navigator && Navigator->HasWaypoint();
	Row(TEXT("A ride to the pin on your map"), TEXT("A stranger with four and a half stars drives you there. No chase, no clock."), RideCost(), !bPin ? TEXT("No pin on the map") : Him->GetVehicle() ? TEXT("You have a car") : TEXT(""), [Me](FString& Said) { return Me.IsValid() && Me->Ride(Said); });
	Row(Mine ? FString::Printf(TEXT("Have your %s brought to you"), *Mine->DisplayName) : FString(TEXT("Have your car brought to you")), TEXT("Left at the nearest kerb, keys on the wheel."), BringPrice, Mine ? TEXT("") : Him->GetVehicle() ? TEXT("You are in a car") : TEXT("You own no car"), [Me](FString& Said) { return Me.IsValid() && Me->BringCar(Said); });
	ARANDVehicle* Now = Him->GetVehicle();
	Row(TEXT("A can of petrol"), TEXT("Twenty litres, by motorbike, to where you are."), CanPrice, !Now ? TEXT("Sit in the car first") : Now->Fuel > 0.6f ? TEXT("It is not empty") : TEXT(""), [Which = TWeakObjectPtr<ARANDVehicle>(Now)](FString& Said)
	{
		if (!Which.IsValid()) return false;
		Which->Fuel = FMath::Min(1.0f, Which->Fuel + 0.34f);
		Which->ApplyTuning();
		Said = TEXT("He did not even take his helmet off.");
		return true;
	});
	Row(TEXT("Car insurance, five days"), TEXT("Whatever happens to your own cars costs you 30% of the bill."), CoverPrice, IsInsured() ? TEXT("Covered") : TEXT(""), [Me](FString& Said)
	{
		const URANDTimeComponent* Clock = URANDTimeComponent::Get(Me.Get());
		if (!Me.IsValid() || !Clock) return false;
		Me->State.InsuredUntil = Clock->GetCurrentDay() + CoverDays;
		Said = TEXT("They played you music for eleven minutes, and then they said yes.");
		return true;
	});
	Row(TEXT("Pay your traffic fines"), State.Fines ? FString::Printf(TEXT("%d of them."), State.Fines) : FString(TEXT("You owe them nothing.")), State.FinesDue, State.Fines ? TEXT("") : TEXT("Nothing due"), [Me](FString& Said)
	{
		if (!Me.IsValid()) return false;
		Me->State.FinesDue = 0.0f;
		Me->State.Fines = 0;
		Said = TEXT("Paid. They will write to you about it in March.");
		return true;
	});
}

void URANDEveryday::AddPlaces(TArray<FRANDPlace>& Out) const
{
	for (const FVector& One : Pumps)
	{
		FRANDPlace& P = Out.AddDefaulted_GetRef();
		P.Kind = ERANDPlace::Petrol;
		P.Name = TEXT("Petrol");
		P.Detail = TEXT("Stop beside the pump. He does the rest.");
		P.At = One;
	}
}
