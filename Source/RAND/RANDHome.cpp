// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDHome.h"
#include "RANDGarage.h"
#include "BusinessManager.h"
#include "DialogueComponent.h"
#include "HealthComponent.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDCombatComponent.h"
#include "RANDCrashSim.h"
#include "RANDGameMode.h"
#include "RANDHomePlot.h"
#include "RANDHUD.h"
#include "RANDProperty.h"
#include "RANDShopWidget.h"
#include "RANDUIStyle.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "WantedComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"

const TCHAR* const URANDHomeComponent::House = TEXT("Highveld House");
const TCHAR* const URANDHomeComponent::Plot = TEXT("Parktown plot");

namespace
{
	/** The middle of the front door wall. Everything about the estate is measured from it: Scripts/house_kit.py. */
	constexpr double DoorX = 3600.0, DoorY = 19000.0;
	/** The garage in the grounds, from house_kit's BAYS_U, BAYS_V and MORE_V; and the one that is part of the house. */
	const FBox2D GroundsGarage(FVector2D(DoorX - 5500.0, DoorY - 3700.0), FVector2D(DoorX - 4640.0, DoorY - 1300.0));
	const FBox2D ExtraGarage(FVector2D(DoorX - 5500.0, DoorY - 1300.0), FVector2D(DoorX - 4640.0, DoorY + 300.0));
	const FBox2D HouseGarage(FVector2D(DoorX - 2400.0, DoorY - 40.0), FVector2D(DoorX - 1000.0, DoorY + 1000.0));

	struct FWallPaint { const TCHAR* Name; FLinearColor Tint; };
	const FWallPaint WallPaints[] = { { TEXT("White"), FLinearColor(0.86f, 0.845f, 0.81f) }, { TEXT("Sand"), FLinearColor(0.70f, 0.57f, 0.39f) }, { TEXT("Charcoal"), FLinearColor(0.085f, 0.085f, 0.09f) },
		{ TEXT("Terracotta"), FLinearColor(0.56f, 0.25f, 0.13f) }, { TEXT("Sage"), FLinearColor(0.36f, 0.42f, 0.31f) } };
	constexpr float PaintPrice = 20000.0f;
	const TCHAR* const SolarName = TEXT("Solar, sold to the grid");
}

const FRANDUpgradeInfo& URANDHomeComponent::Info(ERANDUpgrade What)
{
	static const FRANDUpgradeInfo Table[] = {
		{ TEXT("Guards at the gate"), TEXT("Two men, day and night. The other rank cools off three times as fast."), 120000.0f, TEXT("") },
		{ TEXT("Solar panels"), TEXT("On the roof. What you don't use is sold: R600 an hour."), 95000.0f, TEXT("UpSolar") },
		{ TEXT("Armoury"), TEXT("A cabinet in the gun room. Rest here and leave with body armour and every gun full."), 150000.0f, TEXT("UpArmoury") },
		{ TEXT("Car workshop"), TEXT("Beside the garage. Bent cars left in a bay are straightened for nothing."), 180000.0f, TEXT("UpWorkshop") },
		{ TEXT("Four more bays"), TEXT("The garage goes on to the north. Room for 12 cars."), 140000.0f, TEXT("UpBays") },
		{ TEXT("Gym"), TEXT("A pavilion on the lawn. Health goes up from 100 to 125."), 60000.0f, TEXT("UpGym") },
		{ TEXT("Fountain and garden lights"), TEXT("No use at all. Looks very good after dark."), 45000.0f, TEXT("UpGarden") } };
	return Table[static_cast<int32>(What)];
}

URANDHomeComponent::URANDHomeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // it may remove cars and people: never while the physics is using them
	PrimaryComponentTick.TickInterval = 0.5f;
}

URANDHomeComponent* URANDHomeComponent::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetHome() : nullptr;
}

void URANDHomeComponent::BeginPlay()
{
	Super::BeginPlay();
	ShowParts();
}

bool URANDHomeComponent::IsHisGround(const UObject* WorldContext, const FVector& At)
{
	if (URANDCity::InGarden(FVector2D(At))) return ARANDProperty::IsHis(WorldContext, House);
	const ARANDHomePlot* Own = ARANDHomePlot::Get(WorldContext);
	return Own && Own->IsInside(At) && ARANDProperty::IsHis(WorldContext, Plot);
}

bool URANDHomeComponent::IsSafe(const UObject* WorldContext)
{
	const ARANDCharacter* Him = ARANDCharacter::Get(WorldContext);
	return Him && IsHisGround(WorldContext, Him->GetActorLocation());
}

// --- Upgrades ---------------------------------------------------------------

void URANDHomeComponent::Add(ERANDUpgrade What)
{
	Upgrades |= 1 << static_cast<int32>(What);
	ShowParts();
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him) return;
	if (What == ERANDUpgrade::Solar)
	{
		FRANDBusiness Sun;
		Sun.BusinessName = SolarName;
		Sun.PassiveIncomePerHour = 600.0f;
		Him->GetBusinessManager()->AddBusiness(Sun);
	}
	if (What == ERANDUpgrade::Gym) Him->GetHealthComponent()->Revive();
}

void URANDHomeComponent::Load(int32 InUpgrades, int32 InWalls)
{
	Upgrades = InUpgrades & ((1 << static_cast<int32>(ERANDUpgrade::Num)) - 1);
	for (ARANDCharacter_NPC* Guard : Guards) if (IsValid(Guard)) Guard->Destroy();
	Guards.Reset();
	SetWalls(InWalls);
	ShowParts();
}

void URANDHomeComponent::ShowParts()
{
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		for (int32 i = 0; i < static_cast<int32>(ERANDUpgrade::Num); ++i)
		{
			const FRANDUpgradeInfo& One = Info(static_cast<ERANDUpgrade>(i));
			if (!*One.Part || !It->ActorHasTag(FName(*(FString(TEXT("Home_")) + One.Part)))) continue;
			const bool bThere = Has(static_cast<ERANDUpgrade>(i));
			It->SetActorHiddenInGame(!bThere);
			It->SetActorEnableCollision(bThere);
		}
	}
	if (const ARANDCharacter* Him = ARANDCharacter::Get(this)) Him->GetHealthComponent()->MaxHealth = Has(ERANDUpgrade::Gym) ? 125.0f : 100.0f;
}

void URANDHomeComponent::SetWalls(int32 Paint)
{
	Walls = FMath::Clamp(Paint, 0, static_cast<int32>(UE_ARRAY_COUNT(WallPaints)) - 1);
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("Home_House")) && !It->ActorHasTag(TEXT("Home_Estate")) && !It->ActorHasTag(TEXT("Home_Garage")) && !It->ActorHasTag(TEXT("Home_UpBays"))) continue;
		UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
		const int32 Slot = Mesh->GetMaterialIndex(TEXT("White"));
		if (Slot == INDEX_NONE) continue;
		UMaterialInstanceDynamic* Coat = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Slot));
		if (!Coat && Walls == 0) continue; // as it was built
		if (!Coat) Coat = Mesh->CreateAndSetMaterialInstanceDynamic(Slot);
		if (Coat) Coat->SetVectorParameterValue(TEXT("Tint"), WallPaints[Walls].Tint);
	}
}

void URANDHomeComponent::FillBook(TArray<FRANDOffer>& Out)
{
	for (int32 i = 0; i < static_cast<int32>(ERANDUpgrade::Num); ++i)
	{
		const ERANDUpgrade What = static_cast<ERANDUpgrade>(i);
		FRANDOffer& One = Out.AddDefaulted_GetRef();
		One.Name = Info(What).Name;
		One.Detail = Info(What).Line;
		One.Price = Info(What).Price;
		if (Has(What)) One.Blocked = TEXT("Done");
		One.Take = [this, What](FString& Said) { Add(What); Said = FString::Printf(TEXT("%s: done."), Info(What).Name); return true; };
	}
	{
		FRANDOffer& One = Out.AddDefaulted_GetRef();
		One.Name = TEXT("Bring your cars home");
		One.Detail = FString::Printf(TEXT("A driver puts every car of yours in the garage. You keep %d; there is room for %d."), CountKept(), GetBays());
		One.Price = 2000.0f;
		One.Take = [this](FString& Said)
		{
			const int32 Came = BringCarsHome();
			Said = Came == 0 ? FString(TEXT("Nothing to bring, or nowhere to put it.")) : FString::Printf(TEXT("%d in the garage."), Came);
			return Came > 0;
		};
	}
	for (int32 i = 0; i < UE_ARRAY_COUNT(WallPaints); ++i)
	{
		FRANDOffer& One = Out.AddDefaulted_GetRef();
		One.Name = FString::Printf(TEXT("Paint the walls: %s"), *FString(WallPaints[i].Name).ToLower());
		One.Detail = TEXT("The house, the garage and the garden walls.");
		One.Price = PaintPrice;
		if (i == Walls) One.Blocked = TEXT("As it is");
		One.Take = [this, i](FString& Said) { SetWalls(i); Said = TEXT("Painted. Go and look."); return true; };
	}
}

void URANDHomeComponent::HandleRested(ARANDCharacter& Him)
{
	if (!Has(ERANDUpgrade::Armoury)) return;
	Him.GetHealthComponent()->SetArmour(100.0f);
	Him.GetCombatComponent()->Restock();
	ARANDHUD::Notify(this, TEXT("Armour on, every gun full."), RANDUI::Good);
}

// --- Cars -------------------------------------------------------------------

bool URANDHomeComponent::InGarage(const FVector& At) const
{
	const FVector2D P(At);
	if (ARANDProperty::IsHis(this, House) && (GroundsGarage.IsInside(P) || HouseGarage.IsInside(P) || (Has(ERANDUpgrade::Bays) && ExtraGarage.IsInside(P)))) return true;
	const ARANDHomePlot* Own = ARANDHomePlot::Get(this);
	return Own && ARANDProperty::IsHis(this, Plot) && Own->IsGarage(At);
}

int32 URANDHomeComponent::GetBays() const
{
	const ARANDHomePlot* Own = ARANDHomePlot::Get(this);
	return (ARANDProperty::IsHis(this, House) ? (Has(ERANDUpgrade::Bays) ? 12 : 8) : 0) + (Own && ARANDProperty::IsHis(this, Plot) ? Own->Count(TEXT('G')) : 0);
}

int32 URANDHomeComponent::CountKept() const
{
	int32 Out = 0;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) Out += It->bKept;
	return Out;
}

TArray<FTransform> URANDHomeComponent::FreeBays() const
{
	TArray<FTransform> Out;
	const auto Add = [&](double X, double Y, float Yaw)
	{
		for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (FVector2D::Distance(FVector2D(It->GetActorLocation()), FVector2D(X, Y)) < 330.0) return;
		Out.Add(FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(X, Y, 45.0)));
	};
	if (ARANDProperty::IsHis(this, House))
	{
		// Nose out, so he can drive straight off.
		for (int32 i = 0; i < 6; ++i) Add(DoorX - 5120.0, DoorY - 3500.0 + i * 400.0, 0.0f);
		for (int32 i = 0; Has(ERANDUpgrade::Bays) && i < 4; ++i) Add(DoorX - 5120.0, DoorY - 1100.0 + i * 400.0, 0.0f);
		for (const double U : { -2000.0, -1400.0 }) Add(DoorX + U, DoorY + 420.0, -90.0f);
	}
	if (const ARANDHomePlot* Own = ARANDHomePlot::Get(this); Own && ARANDProperty::IsHis(this, Plot))
	{
		for (const FVector& At : Own->GetGarages()) Add(At.X, At.Y, 90.0f);
	}
	return Out;
}

int32 URANDHomeComponent::BringCarsHome()
{
	TArray<FTransform> Free = FreeBays();
	int32 Came = 0;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It && Free.Num() > 0; ++It)
	{
		if (!It->bKept || It->IsOccupied() || InGarage(It->GetActorLocation())) continue;
		It->PlaceAt(Free[0].GetLocation(), Free[0].Rotator().Yaw);
		Free.RemoveAt(0);
		++Came;
	}
	return Came;
}

TArray<FRANDSavedCar> URANDHomeComponent::DescribeCars() const
{
	TArray<FRANDSavedCar> Out;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It) if (It->bKept) Out.Add(It->Describe());
	return Out;
}

void URANDHomeComponent::RestoreCars(const TArray<FRANDSavedCar>& Cars)
{
	// Whatever he bought or kept since that save has not happened. Also when it lists nothing: otherwise
	// he buys a car, loads, and has both the car and the money.
	TArray<ARANDVehicle*> Gone;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
	{
		if (!It->bKept) continue;
		if (!It->IsFromMap()) { Gone.Add(*It); continue; }
		It->bKept = false;
		It->bOwned = It->bOwnedAtFirst;
		It->ForgetWork();
		for (TActorIterator<ARANDProperty> Home(GetWorld()); Home; ++Home) if (Home->bIsOwned && It->ActorHasTag(FName(*Home->PropertyName))) It->bOwned = true;
	}
	for (ARANDVehicle* Car : Gone) Car->Destroy();
	// Anybody parked there since makes way, and the map's own cars move to their places before the others are put down.
	for (TActorIterator<ARANDTrafficCar> It(GetWorld()); It; ++It)
	{
		if (It->bParked && Cars.ContainsByPredicate([&It](const FRANDSavedCar& Car) { return FVector::Dist2D(Car.At.GetLocation(), It->GetActorLocation()) < 550.0; })) It->Destroy();
	}
	for (const bool bMap : { true, false }) for (const FRANDSavedCar& Car : Cars) if (Car.MapName.IsNone() != bMap) ARANDVehicle::Restore(GetWorld(), Car);
}

void URANDHomeComponent::WatchGarage()
{
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
	{
		if (It->IsOccupied() || It->GetSpeedKmh() > 3.0f || !InGarage(It->GetActorLocation())) continue;
		if (!It->bKept && It->bOwned)
		{
			if (CountKept() >= GetBays())
			{
				if (!bToldFull) ARANDHUD::Notify(this, FString::Printf(TEXT("The garage is full: %d of %d. This one won't be here tomorrow."), CountKept(), GetBays()), RANDUI::Bad);
				bToldFull = true;
				continue;
			}
			It->bKept = true;
			bToldFull = false;
			ARANDHUD::Hint(this, TEXT("GarageT"), TEXT("Sit in a car in your garage and press T to work on it."));
			ARANDHUD::Notify(this, FString::Printf(TEXT("The %s is yours to keep. %d of %d."), *It->DisplayName, CountKept(), GetBays()), RANDUI::Good);
		}
		if (Has(ERANDUpgrade::Workshop) && It->bKept && It->IsBent() && It->Repair()) ARANDHUD::Notify(this, FString::Printf(TEXT("The %s has been straightened."), *It->DisplayName), RANDUI::Good);
	}
}

void URANDHomeComponent::WatchEgoli()
{
	// Not at once: a save that is being loaded brings its own.
	EgoliIn -= PrimaryComponentTick.TickInterval;
	if (EgoliIn > 0.0f) return;
	EgoliIn = 1.5f;
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him) return;
	ARANDVehicle* Mine = nullptr;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It && !Mine; ++It) if (It->Model == RANDCars::Egoli) Mine = *It;
	const FVector Here = Him->GetActorLocation();
	const bool bHome = IsHisGround(this, Here);
	if (Mine && (!bHome || Mine->IsOccupied() || Him->GetVehicle() || FVector::Dist2D(Mine->GetActorLocation(), Here) < 15000.0)) return;
	TArray<FTransform> Free = FreeBays();
	if (Free.IsEmpty())
	{
		if (!Mine && GetBays() > 0 && !bToldNoRoom) ARANDHUD::Notify(this, TEXT("There is a car for you, and no room for it. Clear a place in your garage."), RANDUI::Gold);
		bToldNoRoom |= GetBays() > 0;
		return;
	}
	Free.Sort([&Here](const FTransform& A, const FTransform& B) { return FVector::DistSquared2D(A.GetLocation(), Here) < FVector::DistSquared2D(B.GetLocation(), Here); });
	if (Mine)
	{
		if (FVector::Dist2D(Free[0].GetLocation(), Here) < 9000.0) Mine->PlaceAt(Free[0].GetLocation(), Free[0].Rotator().Yaw);
		return;
	}
	if (!RANDCars::LoadMesh(RANDCars::Egoli)) return;
	Mine = ARANDVehicle::Create(GetWorld(), RANDCars::Egoli, FLinearColor::Black, Free[0]);
	if (!Mine) return;
	Mine->bOwned = Mine->bKept = true;
	RANDGarage::DressEgoli(*Mine);
	ARANDHUD::Notify(this, TEXT("The Egoli GT is in your garage. There is only one."), RANDUI::Gold);
	ARANDHUD::Hint(this, TEXT("EgoliGT"), TEXT("Sit in a car in your garage and press T to work on it."));
}

void URANDHomeComponent::WatchGuards()
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	Guards.RemoveAll([](const TObjectPtr<ARANDCharacter_NPC>& One) { return !IsValid(One); });
	const bool bWanted = Him && Has(ERANDUpgrade::Guards) && FVector::Dist2D(Him->GetActorLocation(), FVector(DoorX, DoorY - 4300.0, 0.0)) < 11000.0;
	if (!bWanted)
	{
		for (ARANDCharacter_NPC* One : Guards) One->Destroy();
		Guards.Reset();
		return;
	}
	for (int32 i = Guards.Num(); i < 2; ++i)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		ARANDCharacter_NPC* One = GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), FVector(DoorX + (i ? 460.0 : -470.0), DoorY - 3980.0, 108.0), FRotator(0.0f, -90.0f, 0.0f), Params);
		if (!One) return;
		One->SetIdentity(TEXT("Guard"), ENPCType::Official, false);
		One->GetHealthComponent()->bInvulnerable = true;
		One->bPosted = true;
		Guards.Add(One);
	}
}

void URANDHomeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him) return;
	const bool bSafe = IsSafe(this);
	UWantedComponent* Wanted = Him->GetWantedComponent();
	if (bSafe && !bWasSafe && Wanted->GetHeatLevel(EAgency::SAPS) >= EHeatLevel::Wanted) ARANDHUD::Notify(this, TEXT("Behind your own walls. They can't come in here."), RANDUI::Good);
	else if (bSafe && !bWasSafe) ARANDHUD::Hint(this, TEXT("HomeSafe"), TEXT("Nobody follows you in here: not the police, not the other rank."));
	bWasSafe = bSafe;
	if (bSafe && Wanted->GetRawHeat(EAgency::SAPS) > 0.0f) Wanted->SetHeat(EAgency::SAPS, Wanted->GetRawHeat(EAgency::SAPS) - 6.0f * DeltaTime);
	if (Has(ERANDUpgrade::Guards) && Wanted->GetRawHeat(EAgency::Rivals) > 0.0f) Wanted->SetHeat(EAgency::Rivals, Wanted->GetRawHeat(EAgency::Rivals) - 2.0f * Wanted->RivalsDecayPerGameHour / 60.0f * DeltaTime);
	WatchGarage();
	WatchEgoli();
	WatchGuards();
	// Whoever was in the garden when he came through the gate is not there for long.
	TArray<ARANDCharacter_NPC*> Out;
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It; ++It)
	{
		if (It->bPosted || It->GetHealthComponent()->IsDead() || It->GetDialogueComponent()->HasDialogue() || !IsHisGround(this, It->GetActorLocation())) continue;
		if (!It->WasRecentlyRendered(0.7f)) Out.Add(*It);
		else if (!It->IsLeaving()) It->WalkOff();
	}
	for (ARANDCharacter_NPC* One : Out) One->Destroy();
}

// --- The gate ---------------------------------------------------------------

ARANDGate::ARANDGate()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaf"));
	Leaf->SetupAttachment(RootComponent);
	Leaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Leaf->SetCanEverAffectNavigation(false);
	Bar = CreateDefaultSubobject<UBoxComponent>(TEXT("Bar"));
	Bar->SetupAttachment(Leaf);
	Bar->SetBoxExtent(FVector(555.0f, 6.0f, 119.0f));
	Bar->SetRelativeLocation(FVector(0.0f, 0.0f, 119.0f));
	Bar->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Bar->SetCanEverAffectNavigation(false);
}

void ARANDGate::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* const Path = TEXT("/Game/RAND/City/House/SM_Gate");
	if (FPackageName::DoesPackageExist(Path)) Leaf->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RAND/City/House/SM_Gate.SM_Gate")));
	Open = 1.0f;
	Leaf->SetRelativeLocation(FVector(1130.0, 0.0, 0.0));
}

void ARANDGate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	bool bWant = !ARANDProperty::IsHis(this, HouseName);
	if (const ARANDCharacter* Him = ARANDCharacter::Get(this); Him && !bWant)
	{
		const FVector To = Him->GetActorLocation() - GetActorLocation();
		const ARANDVehicle* Car = Him->GetVehicle();
		// The faster he comes, the sooner it starts.
		const double Reach = Car ? 1500.0 + Car->GetVelocity().Size2D() * 1.1 : 700.0;
		bWant = To.SizeSquared2D() < Reach * Reach;
	}
	for (TActorIterator<ARANDCharacter_NPC> It(GetWorld()); It && !bWant; ++It)
	{
		// Whoever is still inside gets out.
		if (It->bPosted || It->GetHealthComponent()->IsDead() || !URANDHomeComponent::IsHisGround(this, It->GetActorLocation())) continue;
		bWant = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation()) < FMath::Square(500.0);
	}
	if (!bWant && Open > 0.0f)
	{
		// Never on to a car that is standing in it.
		for (TActorIterator<ARANDVehicle> It(GetWorld()); It && !bWant; ++It)
		{
			const FVector At = GetActorTransform().InverseTransformPosition(It->GetActorLocation());
			bWant = FMath::Abs(At.X) < 700.0 && FMath::Abs(At.Y) < 330.0;
		}
	}
	const float Was = Open;
	Open = FMath::FInterpConstantTo(Open, bWant ? 1.0f : 0.0f, DeltaSeconds, 0.75f);
	const bool bMoves = Open != Was;
	if (bMoves) Leaf->SetRelativeLocation(FVector(1130.0 * FMath::SmoothStep(0.0f, 1.0f, Open), 0.0, 0.0));
	if (bMoves && !bMoving) URANDAudio::Play(this, ERANDSound::Door);
	bMoving = bMoves;
}

// --- The house book ---------------------------------------------------------

ARANDHouseBook::ARANDHouseBook()
{
	PrimaryActorTick.bCanEverTick = false;
	Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
	SetRootComponent(Reach);
	Reach->SetBoxExtent(FVector(70.0f, 60.0f, 60.0f));
	Reach->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Reach->SetCollisionResponseToAllChannels(ECR_Overlap);
	Reach->SetGenerateOverlapEvents(true);
	Book = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Book"));
	Book->SetupAttachment(Reach);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Book->SetStaticMesh(Cube.Object);
	Book->SetRelativeScale3D(FVector(0.30f, 0.22f, 0.04f));
	Book->SetRelativeLocationAndRotation(FVector(0.0f, 0.0f, -6.0f), FRotator(0.0f, 14.0f, 0.0f));
	Book->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Book->SetCullDistance(4000.0f);
}

FText ARANDHouseBook::GetInteractionPrompt_Implementation() const { return NSLOCTEXT("RANDHome", "Book", "[E]  Work on the house"); }
bool ARANDHouseBook::CanInteract_Implementation(const AActor*) const { return ARANDProperty::IsHis(this, HouseName); }

void ARANDHouseBook::OnInteract_Implementation(AActor*)
{
	if (!ARANDProperty::IsHis(this, HouseName)) return;
	URANDShopWidget::Show(this, HouseName, TEXT("What has been done, and what could be."), [Home = TWeakObjectPtr<URANDHomeComponent>(URANDHomeComponent::Get(this))](TArray<FRANDOffer>& Out)
	{
		if (Home.IsValid()) Home->FillBook(Out);
	});
}
