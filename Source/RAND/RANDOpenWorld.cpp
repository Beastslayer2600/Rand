// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDOpenWorld.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDAudio.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCity.h"
#include "RANDDriver.h"
#include "RANDEmpire.h"
#include "RANDEveryday.h"
#include "RANDGameMode.h"
#include "RANDHome.h"
#include "RANDHUD.h"
#include "RANDMissionManager.h"
#include "RANDMissionSteps.h"
#include "RANDNavigator.h"
#include "RANDNPCSpawner.h"
#include "RANDRoads.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "RANDWaypoint.h"
#include "WantedComponent.h"
#include "AIController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/** Place: a tag on the map instead of a position. Added at the end only: the save counts bits. */
	struct FSight { const TCHAR* Name; const TCHAR* Line; double X, Y; const TCHAR* Place; double Near; };
	const FSight Sights[] = {
		{ TEXT("Park Station"), TEXT("Everybody who ever came to this city came through here."), -9200.0, 5400.0, nullptr, 3500.0 },
		{ TEXT("Under Ponte"), TEXT("Fifty-four floors, and a hole down the middle."), 0.0, 0.0, TEXT("Place_Drop2"), 4500.0 },
		{ TEXT("The park"), TEXT("Smoke, meat, somebody's uncle with an opinion."), 0.0, 0.0, TEXT("Place_Braai"), 3000.0 },
		{ TEXT("Highveld Park"), TEXT("Ninety minutes of hope, twice a month."), -30000.0, -86000.0, nullptr, 10500.0 },
		{ TEXT("The factories"), TEXT("Half of them still make something."), 62000.0, -69500.0, nullptr, 5000.0 },
		{ TEXT("Alexandra"), TEXT("One square mile. You can see Sandton from every roof."), 100500.0, -102500.0, nullptr, 9000.0 },
		{ TEXT("The hostels"), TEXT("Built for men without families, by people with two houses."), 127000.0, -107500.0, nullptr, 6000.0 },
		{ TEXT("The big dump"), TEXT("This hill is what was left after they took the gold out."), 130000.0, -146000.0, nullptr, 9000.0 },
		{ TEXT("The power station"), TEXT("Three towers. On a good day, one of them works."), 198000.0, -158500.0, nullptr, 17000.0 },
		{ TEXT("The old suburbs"), TEXT("Jacarandas, and walls you cannot see over."), 10000.0, -161000.0, nullptr, 12000.0 },
		{ TEXT("The reservoir"), TEXT("The water for half a city. Nobody guards it."), 0.0, -247500.0, nullptr, 7000.0 },
		{ TEXT("Sandton station"), TEXT("The cleanest floor in Africa."), 26018.0, -267378.0, nullptr, 3500.0 },
		{ TEXT("The last garage before the veld"), TEXT("Pies, diesel, and a man asleep in a bakkie."), 71000.0, -362000.0, nullptr, 7000.0 },
		{ TEXT("The airfield"), TEXT("No tower, no questions."), 164000.0, -368500.0, nullptr, 12000.0 },
		{ TEXT("The river"), TEXT("Reeds, weavers, and somebody's fridge."), -22000.0, -377000.0, nullptr, 7000.0 },
		{ TEXT("The farm"), TEXT("Twenty-odd cows and a windpump. Oupa would have liked it."), -20000.0, -433000.0, nullptr, 9000.0 },
		{ TEXT("The mosque on the hill"), TEXT("You can see those minarets from two towns."), 139000.0, -437000.0, nullptr, 9000.0 },
		{ TEXT("The business parks"), TEXT("Glass, paving, and eleven kinds of consultant."), 170000.0, -479000.0, nullptr, 10000.0 },
		{ TEXT("Centurion station"), TEXT("The end of the line."), 128626.0, -605047.0, nullptr, 3500.0 },
		{ TEXT("City Deep"), TEXT("Everything you own has been through here in a box."), 0.0, 0.0, TEXT("Place_CityDeep"), 3500.0 } };
	constexpr float SightPay = 2500.0f, CoinPay = 3000.0f;
	constexpr float Between = 75.0f;
}

URANDOpenWorld::URANDOpenWorld()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics; // cars and people come and go in here
}

URANDOpenWorld* URANDOpenWorld::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetOpenWorld() : nullptr;
}

int32 URANDOpenWorld::NumSights() { return UE_ARRAY_COUNT(Sights); }

FVector URANDOpenWorld::GetSight(int32 Index) const
{
	if (Index < 0 || Index >= NumSights()) return FVector::ZeroVector;
	if (Sights[Index].Place) { const AActor* At = URANDMissionManager::FindPlace(this, Sights[Index].Place); return At ? At->GetActorLocation() : FVector::ZeroVector; }
	return FVector(Sights[Index].X, Sights[Index].Y, 0.0);
}

bool URANDOpenWorld::GetCamera(int32 Index, FVector& OutAt, FVector2D& OutWay) const
{
	if (!Cameras.IsValidIndex(Index)) return false;
	OutAt = FVector(Cameras[Index].At, 0.0);
	OutWay = Cameras[Index].Way;
	return true;
}

int32 URANDOpenWorld::GetPercent() const
{
	int32 Passed = 0;
	for (const float One : Found.Cameras) Passed += One > 0.0f;
	const int32 Have = FMath::CountBits(static_cast<uint32>(Found.Sights)) + Found.Coins.Num() + Passed;
	return FMath::FloorToInt32(100.0f * Have / (NumSights() + NumCoins + NumCameras));
}

void URANDOpenWorld::Load(const FRANDWorldFound& In)
{
	Stop();
	Found = In;
	Found.Cameras.SetNumZeroed(NumCameras);
	if (Coin.IsValid()) Coin->Destroy();
	CoinIndex = INDEX_NONE;
	NextAt = Seconds + 40.0f;
	Was = FVector::ZeroVector;
}

void URANDOpenWorld::BeginPlay()
{
	Super::BeginPlay();
	Found.Cameras.SetNumZeroed(NumCameras);
}

AStaticMeshActor* URANDOpenWorld::Thing(const TCHAR* Mesh, const FVector& At, const FRotator& Turn, const FVector& Scale, const FLinearColor& Color, float Glow) const
{
	AStaticMeshActor* Out = GetWorld()->SpawnActor<AStaticMeshActor>(At, Turn);
	if (!Out) return nullptr;
	Out->SetMobility(EComponentMobility::Movable);
	UStaticMeshComponent* Body = Out->GetStaticMeshComponent();
	Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Mesh));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCanEverAffectNavigation(false);
	Out->SetActorScale3D(Scale);
	if (UMaterialInstanceDynamic* Coat = Body->CreateDynamicMaterialInstance(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat"))))
	{
		Coat->SetVectorParameterValue(TEXT("Color"), Color);
		Coat->SetScalarParameterValue(TEXT("Glow"), Glow);
	}
	return Out;
}

/** The same places every time: the saves go by their numbers. */
void URANDOpenWorld::Lay()
{
	const FRANDRoads& Net = FRANDRoads::Get();
	TArray<int32> Long;
	for (int32 i = 0; i < Net.Roads.Num(); ++i) if (Net.Roads[i].Kind >= ERANDRoad::Street && Net.Roads[i].Length > 9000.0) Long.Add(i);
	Long.StableSort([&Net](int32 A, int32 B) { return Net.Roads[A].Length > Net.Roads[B].Length; });
	for (const double Apart : { 30000.0, 14000.0, 6000.0 })
	{
		for (const int32 i : Long)
		{
			for (const double Along : { 0.5, 0.2, 0.8 })
			{
				if (Cameras.Num() >= NumCameras) break;
				if (Along != 0.5 && Net.Roads[i].Length < 120000.0) continue;
				FCamera One;
				One.At = Net.PointAt(i, Net.Roads[i].Length * Along, &One.Way);
				One.Half = Net.Roads[i].Half;
				if (Cameras.ContainsByPredicate([&](const FCamera& O) { return FVector2D::Distance(O.At, One.At) < Apart; })) continue;
				Cameras.Add(One);
				const FVector2D Side = One.At + FVector2D(One.Way.Y, -One.Way.X) * (One.Half + 110.0);
				const FRotator Turn(0.0f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(One.Way.Y, One.Way.X))), 0.0f);
				Thing(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(Side, 160.0), Turn, FVector(0.09, 0.09, 3.2), FLinearColor(0.12f, 0.12f, 0.12f), 0.0f);
				Thing(TEXT("/Engine/BasicShapes/Cube.Cube"), FVector(Side, 345.0), Turn, FVector(0.55, 0.42, 0.5), FLinearColor(0.75f, 0.50f, 0.03f), 0.15f);
				Thing(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(Side - One.Way * 30.0, 345.0), FRotator(90.0f, Turn.Yaw, 0.0f), FVector(0.24, 0.24, 0.1), FLinearColor(0.01f, 0.01f, 0.012f), 0.0f);
			}
		}
	}
	FRandomStream Dice(1886); // the year they found it
	for (int32 i = 0; i < NumSights() && CoinSpots.Num() < 14; ++i)
	{
		const FVector At = GetSight(i);
		CoinSpots.Add(FVector2D(At) + FVector2D(Dice.FRandRange(2500.0f, 6000.0f), 0.0).GetRotated(Dice.FRandRange(0.0f, 360.0f)));
	}
	// The rest behind things in the streets: a good way off the tar.
	while (CoinSpots.Num() < NumCoins && Net.Roads.Num() > 0)
	{
		const FRANDRoad& Road = Net.Roads[Dice.RandHelper(Net.Roads.Num())];
		if (Road.Kind == ERANDRoad::Highway || Road.Length < 3000.0) continue;
		const int32 i = static_cast<int32>(&Road - Net.Roads.GetData());
		FVector2D Way;
		const FVector2D On = Net.PointAt(i, Road.Length * Dice.FRandRange(0.25f, 0.75f), &Way);
		CoinSpots.Add(On + FVector2D(-Way.Y, Way.X) * (Dice.FRand() < 0.5f ? 1.0 : -1.0) * (Road.Half + Dice.FRandRange(500.0f, 1500.0f)));
	}
}

// --- To see and to find ------------------------------------------------------------

void URANDOpenWorld::WatchSights(const ARANDCharacter& Him)
{
	for (int32 i = 0; i < NumSights(); ++i)
	{
		if (Found.Sights & (1 << i)) continue;
		const FVector At = GetSight(i);
		if (At.IsZero() || FVector::Dist2D(At, Him.GetActorLocation()) > Sights[i].Near) continue;
		Found.Sights |= 1 << i;
		Him.GetEconomyComponent()->AddFunds(SightPay, FString::Printf(TEXT("Seen: %s"), Sights[i].Name), false);
		ARANDHUD::Banner(this, Sights[i].Name, FString::Printf(TEXT("%s  %d of %d seen, %d%% of everything."), Sights[i].Line, FMath::CountBits(static_cast<uint32>(Found.Sights)), NumSights(), GetPercent()), RANDUI::Gold);
		URANDAudio::Play(this, ERANDSound::Good);
		return;
	}
}

void URANDOpenWorld::WatchCameras(const ARANDCharacter& Him)
{
	const ARANDVehicle* Car = Him.GetVehicle();
	const FVector At = Him.GetActorLocation();
	const FVector Before = Was;
	Was = At;
	if (!Car || Before.IsZero() || FVector::Dist2D(Before, At) > 3000.0) return;
	for (int32 i = 0; i < Cameras.Num(); ++i)
	{
		const FCamera& One = Cameras[i];
		const FVector2D A = FVector2D(Before) - One.At, B = FVector2D(At) - One.At;
		if (B.SizeSquared() > FMath::Square(4000.0) || FMath::Abs(B.X * One.Way.Y - B.Y * One.Way.X) > One.Half + 250.0 || (A | One.Way) * (B | One.Way) > 0.0) continue;
		const float Kmh = Car->GetSpeedKmh();
		const float Best = Found.Cameras[i];
		if (URANDEveryday* Days = URANDEveryday::Get(this)) Days->Flash(*Car, Kmh, FRANDRoads::TownAt(One.At) == ERANDTown::Highway ? 120.0f : 60.0f);
		if (Kmh < 60.0f) continue;
		if (Kmh <= Best + 1.0f) { ARANDHUD::Notify(this, FString::Printf(TEXT("Speed camera: %.0f km/h. Your best here is %.0f."), Kmh, Best), RANDUI::Dim); continue; }
		Found.Cameras[i] = Kmh;
		const float Pay = FMath::RoundToFloat((Kmh - FMath::Max(Best, 50.0f)) * 0.6f) * 100.0f;
		Him.GetEconomyComponent()->AddFunds(Pay, TEXT("Speed camera bets"), false);
		int32 Passed = 0;
		for (const float O : Found.Cameras) Passed += O > 0.0f;
		ARANDHUD::Banner(this, FString::Printf(TEXT("%.0f km/h"), Kmh), FString::Printf(TEXT("The boys bet on every picture that camera takes: %s. %d of %d cameras."), *ARANDHUD::Rand(Pay), Passed, NumCameras), RANDUI::Gold);
		URANDAudio::Play(this, ERANDSound::Cash);
	}
}

void URANDOpenWorld::WatchCoins(ARANDCharacter& Him)
{
	const FVector At = Him.GetActorLocation();
	if (Coin.IsValid())
	{
		Coin->SetActorRotation(FRotator(90.0f, Seconds * 140.0f, 0.0f));
		const double Dist = FVector::Dist2D(At, CoinAt);
		if (Dist < (Him.GetVehicle() ? 380.0 : 190.0) && FMath::Abs(At.Z - CoinAt.Z) < 350.0)
		{
			Coin->Destroy();
			Found.Coins.AddUnique(CoinIndex);
			CoinIndex = INDEX_NONE;
			Him.GetEconomyComponent()->AddFunds(CoinPay, TEXT("A Krugerrand"), false);
			const bool bAll = Found.Coins.Num() == NumCoins;
			if (bAll) Him.GetEconomyComponent()->AddFunds(150000.0f, TEXT("The whole collection"), false);
			ARANDHUD::Banner(this, TEXT("Krugerrand"), bAll ? FString(TEXT("All thirty. A collector in Sandton pays R150,000 for the set.")) : FString::Printf(TEXT("%d of %d. Somebody buried them in a hurry."), Found.Coins.Num(), NumCoins), RANDUI::Gold);
			URANDAudio::Play(this, ERANDSound::Cash);
		}
		else if (Dist > 20000.0)
		{
			Coin->Destroy();
			CoinIndex = INDEX_NONE;
		}
		return;
	}
	for (int32 i = 0; i < CoinSpots.Num(); ++i)
	{
		if (Found.Coins.Contains(i) || FVector2D::Distance(CoinSpots[i], FVector2D(At)) > 15000.0) continue;
		// The first clear piece of ground about there.
		for (int32 k = 0; k < 200; ++k)
		{
			const FVector2D Try = CoinSpots[i] + FVector2D(180.0 * (k / 8 + (k > 0)), 0.0).GetRotated(45.0 * k);
			FHitResult Ground;
			if (!GetWorld()->LineTraceSingleByObjectType(Ground, FVector(Try, 9000.0), FVector(Try, -600.0), FCollisionObjectQueryParams(ECC_WorldStatic)) || Ground.ImpactPoint.Z > 60.0) continue;
			if (GetWorld()->OverlapAnyTestByObjectType(Ground.ImpactPoint + FVector(0.0, 0.0, 130.0), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(95.0f))) continue;
			FVector2D On;
			const int32 Road = FRANDRoads::Get().Nearest(Try, &On, nullptr, 4000.0);
			if (Road != INDEX_NONE && FVector2D::Distance(On, Try) < FRANDRoads::Get().Roads[Road].Half) continue;
			CoinAt = Ground.ImpactPoint + FVector(0.0, 0.0, 95.0);
			CoinIndex = i;
			Coin = Thing(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), CoinAt, FRotator(90.0f, 0.0f, 0.0f), FVector(0.62, 0.62, 0.07), FLinearColor(0.95f, 0.58f, 0.08f), 1.6f);
			ARANDHUD::Hint(this, TEXT("Coins"), TEXT("Something gold is lying about near here. There are thirty of them"));
			return;
		}
		CoinSpots[i].X += 3000.0; // on top of something: a little further along next time
	}
}

void URANDOpenWorld::AddPlaces(TArray<FRANDPlace>& Out) const
{
	if (Now != ERANDHappening::None)
	{
		static const TCHAR* const Names[] = { TEXT(""), TEXT("Somebody wants a lift"), TEXT("A bag snatcher"), TEXT("A breakdown"), TEXT("Somebody wants to race") };
		FRANDPlace& P = Out.AddDefaulted_GetRef();
		P.Kind = ERANDPlace::Side;
		P.Name = Names[static_cast<int32>(Now)];
		P.Detail = TEXT("It is happening now.");
		P.At = Now == ERANDHappening::Snatch && Somebody.IsValid() ? Somebody->GetActorLocation() : Stage > 0 && !Goal.IsZero() ? Goal : Spot;
	}
	for (int32 i = 0; i < NumSights(); ++i)
	{
		if (!(Found.Sights & (1 << i)) || Sights[i].Place) continue;
		FRANDPlace& P = Out.AddDefaulted_GetRef();
		P.Kind = ERANDPlace::Sight;
		P.Name = Sights[i].Name;
		P.Detail = Sights[i].Line;
		P.At = GetSight(i);
	}
}

// --- What happens on the way -------------------------------------------------------

bool URANDOpenWorld::IsFree(const ARANDCharacter& Him) const
{
	const ARANDHUD* HUD = ARANDHUD::Get(this);
	const URANDMissionSteps* Steps = URANDMissionSteps::Get(this);
	const URANDEmpire* Empire = URANDEmpire::Get(this);
	return !Him.GetHealthComponent()->IsDead() && !Him.GetWantedComponent()->IsChased() && !Him.IsUnderRivalFire() && !(HUD && HUD->IsInDialogue())
		&& !(Steps && Steps->IsUrgent()) && !(Empire && Empire->IsFighting()) && !URANDHomeComponent::IsSafe(this);
}

bool URANDOpenWorld::FindKerb(const FVector& From, double Least, double Most, bool bHighway, FVector& OutKerb, FTransform& OutLane) const
{
	const FRANDRoads& Net = FRANDRoads::Get();
	TArray<int32> Near;
	Net.Near(FVector2D(From), Most, Near);
	for (int32 Try = 0; Try < 50 && Near.Num() > 0; ++Try)
	{
		const int32 i = Near[FMath::RandHelper(Near.Num())];
		const FRANDRoad& Road = Net.Roads[i];
		if (Road.Kind == ERANDRoad::Drive || (Road.Kind == ERANDRoad::Highway) != bHighway || Road.Length < 5000.0) continue;
		FVector2D Way;
		const FVector2D On = Net.PointAt(i, FMath::FRandRange(2200.0, Road.Length - 2200.0), &Way);
		const double Dist = FVector2D::Distance(On, FVector2D(From));
		if (Dist < Least || Dist > Most) continue;
		const FVector2D Left(Way.Y, -Way.X); // people drive there
		FHitResult Ground;
		const FVector2D Kerb = On + Left * (Road.Half + 130.0);
		if (!GetWorld()->LineTraceSingleByObjectType(Ground, FVector(Kerb, 2500.0), FVector(Kerb, -300.0), FCollisionObjectQueryParams(ECC_WorldStatic)) || Ground.ImpactPoint.Z > 60.0) continue;
		const FVector2D Lane = On + Left * (Road.Half - 130.0);
		if (GetWorld()->OverlapAnyTestByObjectType(Ground.ImpactPoint + FVector(0.0, 0.0, 120.0), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(75.0f))) continue;
		if (GetWorld()->OverlapAnyTestByObjectType(FVector(Lane, 130.0), FQuat(FRotator(0.0f, FVector(Way, 0.0).Rotation().Yaw, 0.0f)), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeBox(FVector(330.0, 120.0, 80.0)))) continue;
		OutKerb = Ground.ImpactPoint + FVector(0.0, 0.0, 100.0);
		OutLane = FTransform(FVector(Way, 0.0).Rotation(), FVector(Lane, 40.0));
		return true;
	}
	return false;
}

ARANDCharacter_NPC* URANDOpenWorld::Person(const FVector& At, uint8 Type, const TCHAR* Name)
{
	ARANDCharacter_NPC* Out = ARANDNPCSpawner::Spawn(GetWorld(), At, EDistrict::Hillbrow, Type);
	if (!Out) return nullptr;
	if (Name) Out->SetIdentity(Name, Type == 2 ? ENPCType::Criminal : ENPCType::Civilian, false);
	// They have one thing on their mind: none of the usual wandering about.
	if (AController* Old = Out->GetController()) { Old->UnPossess(); Old->Destroy(); }
	if (AAIController* New = GetWorld()->SpawnActor<AAIController>(AAIController::StaticClass(), At, FRotator::ZeroRotator)) New->Possess(Out);
	return Out;
}

void URANDOpenWorld::PutPoint(const FVector& At, const FString& Name)
{
	if (IsValid(Point)) Point->Destroy();
	Point = ARANDWaypoint::PlaceAt(this, FTransform(At), FString(), RANDUI::Good);
	if (Point) Point->Radius = 1.0f; // looked after in here
	if (URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this); Navigator && !Navigator->HasWaypoint())
	{
		Navigator->SetWaypoint(At, Name);
		bMyPin = true;
	}
}

void URANDOpenWorld::Stop()
{
	if (IsValid(Point)) Point->Destroy();
	Point = nullptr;
	// Only the pin it put there itself: he may have set another since.
	if (URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this); bMyPin && Navigator && Navigator->HasWaypoint() && FVector::Dist2D(Navigator->GetWaypoint(), Goal) < 50.0) Navigator->ClearWaypoint();
	bMyPin = false;
	for (const TWeakObjectPtr<ARANDCharacter_NPC>& One : { Somebody, Victim }) if (One.IsValid() && !One->GetHealthComponent()->IsDead()) One->WalkOff();
	if (Rival.IsValid() && Rival->GetCar() && !Rival->GetCar()->GetDriver()) Rival->GetCar()->SetLifeSpan(25.0f);
	else if (Their.IsValid() && !Their->GetDriver()) Their->SetLifeSpan(40.0f);
	Somebody = nullptr;
	Victim = nullptr;
	Rival = nullptr;
	Their = nullptr;
	Now = ERANDHappening::None;
	Stage = 0;
	Goal = Spot = FVector::ZeroVector;
	NextAt = Seconds + Between;
}

void URANDOpenWorld::Finish(bool bGood, const FString& Title, const FString& Line, float Pay)
{
	if (bGood) ++Found.Deeds;
	if (const ARANDCharacter* Him = ARANDCharacter::Get(this); Him && Pay > 0.0f) Him->GetEconomyComponent()->AddFunds(Pay, Title);
	ARANDHUD::Banner(this, Title, Line, bGood ? RANDUI::Gold : RANDUI::Bad);
	URANDAudio::Play(this, bGood ? ERANDSound::Cash : ERANDSound::Bad);
	Stop();
}

bool URANDOpenWorld::Start(ERANDHappening What)
{
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him || Now != ERANDHappening::None) return false;
	FVector Kerb;
	FTransform Lane;
	const FVector At = Him->GetActorLocation();
	const ERANDTown Town = FRANDRoads::TownAt(FVector2D(At));
	const bool bOpen = Town == ERANDTown::Highway;
	if (bOpen && What != ERANDHappening::Breakdown) return false;
	// Somewhere ahead of him rather than behind his back.
	const FVector Ahead = At + (Him->GetVehicle() ? Him->GetVehicle()->GetActorForwardVector() : Him->GetActorForwardVector()) * (bOpen ? 12000.0 : 4500.0);
	if (!FindKerb(Ahead, bOpen ? 3000.0 : 1500.0, bOpen ? 16000.0 : 8000.0, bOpen, Kerb, Lane) || FVector::Dist2D(Kerb, At) < 2500.0) return false;
	if (What == ERANDHappening::Snatch && FVector::Dist2D(Kerb, At) > 5500.0) return false; // near enough to be run down
	Spot = Kerb;
	Goal = FVector::ZeroVector;
	Stage = 0;
	StageFor = Far = 0.0f;
	switch (What)
	{
	case ERANDHappening::Lift:
		Somebody = Person(Kerb, 0, nullptr);
		if (!Somebody.IsValid()) return false;
		ARANDHUD::Notify(this, TEXT("Somebody at the kerb wants a lift. Stop a car beside them."), RANDUI::Gold);
		break;
	case ERANDHappening::Snatch:
		Victim = Person(Kerb, 0, nullptr);
		Somebody = Person(Kerb + Lane.GetRotation().GetForwardVector() * 260.0, 2, TEXT("Bag snatcher"));
		if (!Victim.IsValid() || !Somebody.IsValid()) { Stop(); return false; }
		Somebody->SetRunning(true);
		TimeLeft = 75.0f;
		ARANDHUD::Say(this, Victim.Get(), TEXT("My bag! He's got my bag! Vimba!"));
		ARANDHUD::Notify(this, TEXT("A bag snatcher. Run him down on foot, or cut him off."), RANDUI::Gold);
		break;
	case ERANDHappening::Breakdown:
		Their = ARANDVehicle::Create(GetWorld(), RANDCars::Hatch, RANDCars::PickPaint(RANDCars::Hatch), Lane);
		Somebody = Person(Kerb, 0, nullptr);
		if (!Their.IsValid() || !Somebody.IsValid()) { Stop(); return false; }
		Their->SetDriven(true); // it goes nowhere, and nobody else drives it off
		bTrap = !bOpen && FMath::FRand() < 0.22f;
		ARANDHUD::Notify(this, TEXT("A car has died beside the road. Get out and stand with them to push it."), RANDUI::Gold);
		break;
	case ERANDHappening::Race:
	{
		// He pulls away from here in a hurry: not with a parked car or a tree in front of his nose.
		FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		Solid.AddObjectTypesToQuery(ECC_Vehicle);
		Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
		TArray<FOverlapResult> Before;
		GetWorld()->OverlapMultiByObjectType(Before, Lane.TransformPosition(FVector(1150.0, 0.0, 90.0)), Lane.GetRotation(), Solid, FCollisionShape::MakeBox(FVector(800.0, 130.0, 60.0)));
		for (const FOverlapResult& One : Before) if (One.GetComponent() && One.GetComponent()->GetCollisionResponseToChannel(ECC_Vehicle) == ECR_Block) return false;
		// A kilometre or two off, by road.
		const FRANDRoads& Net = FRANDRoads::Get();
		for (int32 Try = 0; Try < 60 && Goal.IsZero(); ++Try)
		{
			const FRANDJunction& End = Net.Junctions[FMath::RandHelper(Net.Junctions.Num())];
			const double Dist = FVector2D::Distance(End.At, FVector2D(Kerb));
			if (Dist < 45000.0 * (Town == ERANDTown::Joburg ? 0.75 : 1.0) || Dist > 120000.0 || FRANDRoads::TownAt(End.At) != Town) continue;
			Goal = FVector(End.At, 20.0);
		}
		if (Goal.IsZero()) return false;
		Their = ARANDVehicle::Create(GetWorld(), FMath::RandBool() ? RANDCars::Coupe : RANDCars::Hatch, FLinearColor(0.42f, 0.02f, 0.015f), Lane);
		if (!Their.IsValid()) return false;
		Their->SetDriven(true);
		Their->EngineStage = 2;
		Their->TyreStage = 2;
		Their->ApplyTuning();
		ARANDHUD::Notify(this, TEXT("Somebody in a red car wants to race. Pull up beside him."), RANDUI::Gold);
		break;
	}
	default: return false;
	}
	Now = What;
	NextLine = Seconds + (What == ERANDHappening::Snatch ? 0.2f : 6.0f); // a thief does not wait to be asked
	return true;
}

void URANDOpenWorld::Happen(ARANDCharacter& Him, float DeltaTime)
{
	ARANDVehicle* Car = Him.GetVehicle();
	const FVector At = Him.GetActorLocation();
	StageFor += DeltaTime;
	if (Him.GetHealthComponent()->IsDead()) { Stop(); return; }
	if (Stage == 0 && FVector::Dist2D(At, Spot) > 22000.0 && Now != ERANDHappening::Snatch) { Stop(); return; }
	if (Stage == 0 && StageFor > 150.0f) { Stop(); return; }

	switch (Now)
	{
	case ERANDHappening::Lift:
		if (Stage == 0)
		{
			if (!Somebody.IsValid() || Somebody->GetHealthComponent()->IsDead()) { Stop(); return; }
			if (Seconds > NextLine && FVector::Dist2D(At, Spot) < 3000.0)
			{
				NextLine = Seconds + 9.0f;
				ARANDHUD::Say(this, Somebody.Get(), TEXT("Boss! Boss! I'm late, take me?"));
			}
			if (!Car || Car->GetSpeedKmh() > 6.0f || FVector::Dist2D(Car->GetActorLocation(), Somebody->GetActorLocation()) > 750.0) return;
			const FRANDRoads& Net = FRANDRoads::Get();
			TArray<FVector2D> Path;
			double Metres = 0.0;
			for (int32 Try = 0; Try < 60; ++Try)
			{
				const FVector2D To = Net.Junctions[FMath::RandHelper(Net.Junctions.Num())].At;
				if (FVector2D::Distance(To, FVector2D(At)) < 22000.0 || FVector2D::Distance(To, FVector2D(At)) > 75000.0 || FRANDRoads::TownAt(To) != FRANDRoads::TownAt(FVector2D(At))) continue;
				Path = URANDNavigatorComponent::Plan(FVector2D(At), To, FVector2D::ZeroVector);
				Metres = 0.0;
				for (int32 i = 1; i < Path.Num(); ++i) Metres += FVector2D::Distance(Path[i - 1], Path[i]) / 100.0;
				if (Metres < 200.0) continue;
				Goal = FVector(To, 20.0);
				break;
			}
			if (Goal.IsZero()) { Stop(); return; }
			Somebody->Destroy();
			Somebody = nullptr;
			Stage = 1;
			StageFor = Far = 0.0f;
			TimeLeft = static_cast<float>(Metres) / 10.5f + 18.0f;
			Stake = FMath::RoundToFloat((600.0f + static_cast<float>(Metres) * 2.2f) / 50.0f) * 50.0f;
			Health = Car->GetEngineHealth();
			NextLine = Seconds + 12.0f;
			Their = nullptr;
			PutPoint(Goal, TEXT("the drop-off"));
			ARANDHUD::Banner(this, TEXT("Passenger"), FString::Printf(TEXT("%.0f m, %.0f seconds, %s. More if you hurry and hit nothing."), Metres, TimeLeft, *ARANDHUD::Rand(Stake)), RANDUI::Gold);
			return;
		}
		TimeLeft -= DeltaTime;
		Far = Car ? 0.0f : Far + DeltaTime;
		if (Far > 15.0f) { Finish(false, TEXT("Passenger"), TEXT("You got out and left them sitting there. They took a taxi."), 0.0f); return; }
		if (TimeLeft < 0.0f) { Finish(false, TEXT("Too late"), TEXT("The interview was at nine. They got out at the robot without a word."), 0.0f); return; }
		if (Car && Seconds > NextLine)
		{
			NextLine = Seconds + 11.0f;
			static const TCHAR* const Chat[] = { TEXT("You drive like my cousin. He's in hospital."), TEXT("Is this your car? No, don't tell me."), TEXT("You know who owns this corner now? Nobody knows from week to week."), TEXT("Left at the robot. No, the other robot.") };
			ARANDHUD::Say(this, Car, FMath::RandBool() ? FString(Chat[FMath::RandHelper(UE_ARRAY_COUNT(Chat))]) : FString::Printf(TEXT("%.0f seconds, boss!"), TimeLeft));
		}
		if (Car && FVector::Dist2D(At, Goal) < 1900.0 && Car->GetSpeedKmh() < 30.0f)
		{
			const bool bWhole = Car->GetEngineHealth() > Health - 0.03f;
			const float Tip = (TimeLeft > 12.0f ? 400.0f : 0.0f) + (bWhole ? 300.0f : 0.0f);
			Finish(true, TEXT("Lift"), FString::Printf(TEXT("%s, %s of it a tip. %s"), *ARANDHUD::Rand(Stake + Tip), *ARANDHUD::Rand(Tip), bWhole ? TEXT("\"You are a good driver, hey.\"") : TEXT("\"I think I cracked a rib.\"")), Stake + Tip);
		}
		return;

	case ERANDHappening::Snatch:
	{
		ARANDCharacter_NPC* Thief = Somebody.Get();
		TimeLeft -= DeltaTime;
		if (!Thief) { Stop(); return; }
		const double Dist = FVector::Dist2D(At, Thief->GetActorLocation());
		if (Thief->GetHealthComponent()->IsDead()) { Finish(false, TEXT("The bag"), TEXT("She has it back. She is looking at you, not at the bag."), 0.0f); return; }
		if ((!Car && Dist < 190.0) || Thief->GetHealthComponent()->GetHealth() < Thief->GetHealthComponent()->GetMaxHealth() - 1.0f)
		{
			ARANDHUD::Say(this, Thief, TEXT("Okay! Okay! Take it, my bra!"));
			const float Pay = 1500.0f + 500.0f * FMath::RandHelper(6);
			Finish(true, TEXT("The bag"), FString::Printf(TEXT("She made you take %s for it, and your number for her cousin."), *ARANDHUD::Rand(Pay)), Pay);
			return;
		}
		if (TimeLeft < 0.0f || Dist > 14000.0) { Finish(false, TEXT("The bag"), TEXT("He is gone, and so is her rent."), 0.0f); return; }
		AAIController* Legs = Cast<AAIController>(Thief->GetController());
		if (Legs && Seconds > NextLine)
		{
			// Down the street, and away from whoever is after him.
			NextLine = Seconds + 1.6f;
			// Short stretches that can really be walked: a path across half the town is more than the search will do.
			UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
			const FVector Me = Thief->GetActorLocation(), Away = (Me - At).GetSafeNormal2D(), On = Thief->GetVelocity().GetSafeNormal2D();
			TArray<TPair<double, FVector>> Ways;
			for (int32 i = 0; i < 16 && Nav; ++i)
			{
				const FVector Dir = FRotator(0.0f, i * 22.5f, 0.0f).Vector();
				FNavLocation Spot2;
				if (Nav->ProjectPointToNavigation(Me + Dir * 2400.0, Spot2, FVector(300.0, 300.0, 250.0))) Ways.Emplace((Dir | Away) + 0.5 * (Dir | On), Spot2.Location);
			}
			Ways.Sort([](const TPair<double, FVector>& A, const TPair<double, FVector>& B) { return A.Key > B.Key; });
			for (const TPair<double, FVector>& One : Ways) if (Legs->MoveToLocation(One.Value, 60.0f, true, true, false, true, nullptr, false) != EPathFollowingRequestResult::Failed) break;
		}
		return;
	}

	case ERANDHappening::Breakdown:
	{
		if (!Their.IsValid() || (Stage == 0 && !Somebody.IsValid())) { Stop(); return; }
		if (FVector::Dist2D(At, Their->GetActorLocation()) > 9000.0 && Stage > 0) { Stop(); return; }
		const bool bWith = !Car && FVector::Dist2D(At, Their->GetActorLocation()) < 650.0;
		Far = bWith ? Far + DeltaTime : FMath::Max(0.0f, Far - DeltaTime);
		if (Far < 1.0f) return;
		if (Stage == 0)
		{
			Stage = 1;
			Goal = Their->GetActorLocation();
			if (bTrap)
			{
				bTrap = false;
				ARANDHUD::Say(this, Somebody.Get(), TEXT("Sorry, my friend. Nothing personal."));
				ARANDHUD::Notify(this, TEXT("It is a trap."), RANDUI::Bad);
				for (int32 i = 0; i < 2; ++i)
				{
					if (ARANDCharacter_NPC* Man = ARANDNPCSpawner::Spawn(GetWorld(), Their->GetActorLocation() + Their->GetActorForwardVector() * (i ? 700.0 : -700.0) + FVector(0.0, 0.0, 110.0), EDistrict::Hillbrow, 2))
					{
						Man->bHunter = true;
						Man->HuntUntil = GetWorld()->GetTimeSeconds() + 60.0;
						Man->Enrage(60.0f);
					}
				}
				const int32 Deeds = Found.Deeds;
				Stop();
				Found.Deeds = Deeds;
				return;
			}
			ARANDHUD::Say(this, Somebody.Get(), TEXT("Second gear! When I shout, push!"));
		}
		if (Far < 5.0f) return;
		const float Pay = 800.0f + 200.0f * FMath::RandHelper(7);
		Finish(true, TEXT("It runs"), FString::Printf(TEXT("Three coughs and a cloud. They pressed %s into your hand."), *ARANDHUD::Rand(Pay)), Pay);
		return;
	}

	case ERANDHappening::Race:
		if (Stage == 0)
		{
			if (!Their.IsValid()) { Stop(); return; }
			if (!Car || Car->GetSpeedKmh() > 8.0f || FVector::Dist2D(Car->GetActorLocation(), Their->GetActorLocation()) > 1100.0) return;
			Stake = 5000.0f;
			if (!Him.GetEconomyComponent()->DeductFunds(Stake, TEXT("Street race"))) Stake = 0.0f;
			Stage = 1;
			StageFor = 0.0f;
			NextLine = Seconds;
			PutPoint(Goal, TEXT("the finish"));
			ARANDHUD::Banner(this, TEXT("Street race"), Stake > 0.0f ? FString(TEXT("R5,000 each, and the first one there takes both. The way is on your map.")) : FString(TEXT("You have no money on you, so it is for your name.")), RANDUI::Gold);
			return;
		}
		if (Stage == 1)
		{
			if (Seconds > NextLine && StageFor < 3.9f) { NextLine = Seconds + 1.0f; ARANDHUD::Notify(this, FString::Printf(TEXT("%d"), FMath::Max(1, 4 - FMath::CeilToInt32(StageFor + 0.05f))), RANDUI::Gold); }
			if (StageFor < 3.9f) return;
			if (!Their.IsValid()) { Stop(); return; }
			const FTransform From = Their->GetActorTransform();
			const FLinearColor Paint = Their->PaintColor;
			const int32 Model = Their->Model;
			Their->Destroy();
			Their = nullptr;
			Rival = URANDTrip::Send(GetWorld(), Model, Paint, From, { { FVector2D(Goal), 0.0f } }, 92.0f, true);
			if (!Rival.IsValid())
			{
				if (Stake > 0.0f) Him.GetEconomyComponent()->AddFunds(Stake, TEXT("Street race: called off"), false);
				Stop();
				return;
			}
			Rival->GetCar()->EngineStage = 2;
			Rival->GetCar()->TyreStage = 2;
			Rival->GetCar()->ApplyTuning();
			Stage = 2;
			StageFor = Far = 0.0f;
			NextLine = Seconds + 8.0f;
			ARANDHUD::Notify(this, TEXT("GO!"), RANDUI::Good);
			URANDAudio::Play(this, ERANDSound::Horn);
			return;
		}
		if (Car && FVector::Dist2D(At, Goal) < 2200.0)
		{
			Finish(true, TEXT("You won"), Stake > 0.0f ? FString(TEXT("R10,000, and he is pretending to look at his tyres.")) : FString(TEXT("For your name. People will hear about it.")), Stake * 2.0f);
			return;
		}
		Far = Car ? 0.0f : Far + DeltaTime;
		if (!Rival.IsValid() || Rival->IsBeaten())
		{
			if (Seconds > NextLine) { NextLine = Seconds + 20.0f; ARANDHUD::Notify(this, TEXT("He is out of it. Bring it home."), RANDUI::Good); }
		}
		else if (Rival->IsThere() || Rival->GetLeft() < 14.0f) { Finish(false, TEXT("You lost"), TEXT("He was there first, and his friends were filming."), 0.0f); return; }
		else if (Seconds > NextLine) { NextLine = Seconds + 8.0f; ARANDHUD::Notify(this, FString::Printf(TEXT("He has %.0f m to go."), Rival->GetLeft()), RANDUI::Dim); }
		if (Far > 20.0f || StageFor > 240.0f) Finish(false, TEXT("You lost"), TEXT("He waited at the finish for a while, and then he went home."), 0.0f);
		return;
	default: return;
	}
}

void URANDOpenWorld::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him || GetWorld()->GetTimeSeconds() < 1.0) return;
	const float Before = Seconds;
	Seconds += DeltaTime;
	if (Cameras.Num() == 0) Lay();
	WatchCameras(*Him);
	WatchCoins(*Him);
	if (FMath::FloorToInt32(Seconds * 2.0f) != FMath::FloorToInt32(Before * 2.0f)) WatchSights(*Him);
	if (Now != ERANDHappening::None) { Happen(*Him, DeltaTime); return; }
	if (Seconds < NextAt) return;
	NextAt = Seconds + 4.0f;
	if (!IsFree(*Him)) return;
	static const ERANDHappening Kinds[] = { ERANDHappening::Lift, ERANDHappening::Snatch, ERANDHappening::Breakdown, ERANDHappening::Race };
	Start(Kinds[FMath::RandHelper(UE_ARRAY_COUNT(Kinds))]);
}
