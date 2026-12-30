// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDShop.h"
#include "RANDRoads.h"
#include "EconomyComponent.h"
#include "HealthComponent.h"
#include "RANDCars.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDCombatComponent.h"
#include "RANDGuns.h"
#include "RANDHUD.h"
#include "RANDInventoryComponent.h"
#include "RANDNavigator.h"
#include "RANDShopWidget.h"
#include "RANDVehicle.h"
#include "WantedComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	struct FSpray { const TCHAR* Name; FLinearColor Color; };
	const FSpray Sprays[] = { { TEXT("white"), FLinearColor(0.62f, 0.62f, 0.60f) }, { TEXT("black"), FLinearColor(0.012f, 0.012f, 0.016f) }, { TEXT("silver"), FLinearColor(0.34f, 0.35f, 0.36f) },
		{ TEXT("red"), FLinearColor(0.42f, 0.02f, 0.015f) }, { TEXT("midnight blue"), FLinearColor(0.012f, 0.035f, 0.16f) }, { TEXT("bottle green"), FLinearColor(0.008f, 0.055f, 0.030f) },
		{ TEXT("orange"), FLinearColor(0.60f, 0.16f, 0.0f) }, { TEXT("gold"), FLinearColor(0.42f, 0.27f, 0.06f) } };
	constexpr float EnginePrices[] = { 35000.0f, 60000.0f, 95000.0f }, TyrePrices[] = { 12000.0f, 22000.0f, 38000.0f };
	constexpr float SprayPrice = 4500.0f;

	/** What there is on the wall behind the till, and on the showroom floor. */
	bool IsExotic(const FString& Name) { return Name.Contains(TEXT("Exotic")); }
	TArray<int32> Range(const FString& Name)
	{
		TArray<int32> Out;
		for (int32 i = 0; i < RANDCars::Num; ++i) if (RANDCars::Info(i).Price > 0.0f && IsExotic(Name) == (RANDCars::Info(i).Price >= 500000.0f)) Out.Add(i);
		Out.Sort([](int32 A, int32 B) { return RANDCars::Info(A).Price < RANDCars::Info(B).Price; });
		return Out;
	}
}

ARANDShop::ARANDShop()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1.0f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
	Reach->SetupAttachment(RootComponent);
	Reach->SetBoxExtent(FVector(300.0f, 110.0f, 100.0f));
	Reach->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Reach->SetCollisionResponseToAllChannels(ECR_Ignore);
	Reach->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Reach->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	Reach->SetGenerateOverlapEvents(true);
	const auto Sign = [this](const TCHAR* Name, const FVector& At, float Yaw)
	{
		UTextRenderComponent* Text = CreateDefaultSubobject<UTextRenderComponent>(Name);
		Text->SetupAttachment(RootComponent);
		Text->SetRelativeLocationAndRotation(At, FRotator(0.0f, Yaw, 0.0f));
		Text->SetHorizontalAlignment(EHTA_Center);
		Text->SetVerticalAlignment(EVRTA_TextCenter);
		Text->SetTextRenderColor(FColor(250, 240, 215));
		Text->SetCullDistance(9000.0f);
		return Text;
	};
	Front = Sign(TEXT("Front"), FVector(0.0, -1066.0, 361.0), -90.0f);
	Side = Sign(TEXT("Side"), FVector(1066.0, -425.0, 361.0), 0.0f);
	for (int32 i = 0; i < 2; ++i)
	{
		UPointLightComponent* Bulb = CreateDefaultSubobject<UPointLightComponent>(i ? TEXT("Bulb1") : TEXT("Bulb0"));
		Bulb->SetupAttachment(RootComponent);
		Bulb->SetRelativeLocation(FVector(i ? 420.0 : -420.0, i ? -350.0 : 250.0, 300.0));
		// Even, like a ceiling full of tubes: a real bulb this close would burn out the ceiling.
		Bulb->bUseInverseSquaredFalloff = false;
		Bulb->LightFalloffExponent = 2.0f;
		Bulb->SetIntensity(3.6f);
		Bulb->SetAttenuationRadius(1250.0f);
		Bulb->SetLightColor(FLinearColor(1.0f, 0.86f, 0.68f));
		Bulb->SetCastShadows(false);
		Bulb->MaxDrawDistance = 5500.0f;
		Bulb->MaxDistanceFadeRange = 1000.0f;
	}
}

FVector ARANDShop::GetDoor() const { return GetActorTransform().TransformPosition(FVector(Kind == ERANDShopKind::Workshop ? -300.0 : 0.0, -1260.0, 60.0)); }
FVector ARANDShop::GetTill() const { return GetActorTransform().TransformPosition(FVector(Kind == ERANDShopKind::Workshop ? 740.0 : 0.0, 255.0, 60.0)); }

FVector ARANDShop::GetShelf(int32 Which) const
{
	static const FVector Spots[] = { FVector(-300.0, -420.0, 60.0), FVector(300.0, -640.0, 60.0), FVector(-120.0, -820.0, 60.0), FVector(330.0, 170.0, 60.0) };
	return GetActorTransform().TransformPosition(Spots[Which % 4]);
}

const TCHAR* ARANDShop::GetLine() const
{
	switch (Kind)
	{
	case ERANDShopKind::Food: return TEXT("Something to eat. It mends you a little.");
	case ERANDShopKind::Medic: return TEXT("First-aid kits to carry, and patching up at the counter.");
	case ERANDShopKind::Guns: return TEXT("Guns, rounds and body armour.");
	case ERANDShopKind::Clothes: return TEXT("A different suit. The description no longer fits.");
	case ERANDShopKind::Dealer: return IsExotic(ShopName) ? TEXT("Cars worth looking at. Delivered to the door.") : TEXT("Cars for people who work. Delivered to the door.");
	default: return TEXT("Repairs, paint, engine and tyres. Park outside or drive in.");
	}
}

void ARANDShop::Show(UStaticMesh* Mesh, const FVector& At, const FRotator& Turn, const FLinearColor* Paint)
{
	if (!Mesh) return;
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(RootComponent);
	Part->SetStaticMesh(Mesh);
	Part->SetRelativeLocationAndRotation(At, Turn);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCullDistance(Paint ? 9000.0f : 3500.0f);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->RegisterComponent();
	for (int32 i = 0; Paint && i < Part->GetNumMaterials(); ++i)
	{
		if (UMaterialInstanceDynamic* Coat = Part->CreateAndSetMaterialInstanceDynamic(i)) Coat->SetVectorParameterValue(TEXT("Paint Tint"), *Paint);
	}
	Stock.Add(Part);
}

void ARANDShop::BeginPlay()
{
	Super::BeginPlay();
	Reach->SetRelativeLocation(FVector(Kind == ERANDShopKind::Workshop ? 740.0 : 0.0, 250.0, 100.0));
	Reach->UpdateOverlaps();
	for (UTextRenderComponent* Text : { Front.Get(), Side.Get() })
	{
		Text->SetText(FText::FromString(ShopName.ToUpper()));
		Text->SetWorldSize(FMath::Min(72.0f, (Text == Front ? 1900.0f : 1150.0f) / (0.62f * FMath::Max(1, ShopName.Len()))));
	}
	if (Kind == ERANDShopKind::Guns)
	{
		// Along the wall behind the till, muzzles to the left.
		for (int32 i = 0; i < 12; ++i)
		{
			UStaticMesh* Mesh = RANDGuns::LoadMesh(static_cast<ERANDGun>(i % RANDGuns::Num));
			if (!Mesh) continue;
			const FRotator Turn(0.0f, 90.0f, 0.0f);
			const FVector At(-600.0 + (i % 4) * 400.0, 1000.0, 130.0 + (i / 4) * 70.0);
			Show(Mesh, At - Turn.RotateVector(Mesh->GetBounds().Origin), Turn);
		}
	}
	else if (Kind == ERANDShopKind::Dealer)
	{
		const TArray<int32> Have = Range(ShopName);
		const FLinearColor Red(0.36f, 0.012f, 0.01f), Pale(0.60f, 0.60f, 0.58f);
		if (Have.Num() > 1)
		{
			const auto Mesh = [](int32 Model) { return Model == RANDCars::Coupe ? LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Vehicles/SportsCar/SM_SportsCar.SM_SportsCar")) : RANDCars::LoadMesh(Model); };
			Show(Mesh(Have.Last()), FVector(-560.0, -370.0, 17.0), FRotator(0.0f, -105.0f, 0.0f), &Red);
			Show(Mesh(Have[Have.Num() / 2]), FVector(560.0, -370.0, 17.0), FRotator(0.0f, -75.0f, 0.0f), &Pale);
			UStaticMesh* Wheel = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Vehicles/SportsCar/SM_SportsCar_Wheel.SM_SportsCar_Wheel"));
			for (int32 Car = 0; Car < 2 && Wheel; ++Car) for (int32 i = 0; i < 4; ++i)
			{
				const FTransform Body(FRotator(0.0f, Car ? -75.0f : -105.0f, 0.0f), FVector(Car ? 560.0 : -560.0, -370.0, 17.0));
				const FTransform At = FTransform(FRotator(0.0f, i % 2 == 0 ? 180.0f : 0.0f, 0.0f), FVector(i < 2 ? 135.0 : -129.0, i % 2 ? 80.4 : -80.4, 34.0)) * Body;
				Show(Wheel, At.GetLocation(), At.Rotator());
			}
		}
	}
}

void ARANDShop::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ARANDCharacter* Him = ARANDCharacter::Get(this);
	const double Away = Him ? FVector::Dist2D(Him->GetActorLocation(), GetActorLocation()) : 1.0e9;
	if (IsValid(Keeper) && Away > 9500.0)
	{
		Keeper->Destroy();
		Keeper = nullptr;
	}
	if (!IsValid(Keeper) && Away < 7000.0)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector At = GetActorTransform().TransformPosition(FVector(Kind == ERANDShopKind::Workshop ? 700.0 : -60.0, 500.0, 110.0));
		Keeper = GetWorld()->SpawnActor<ARANDCharacter_NPC>(ARANDCharacter_NPC::StaticClass(), At, GetActorRotation() + FRotator(0.0f, -90.0f, 0.0f), Params);
		if (!Keeper) return;
		const bool bWoman = Kind == ERANDShopKind::Medic || Kind == ERANDShopKind::Clothes || (Kind == ERANDShopKind::Food && ShopName.Len() % 2 == 0);
		Keeper->SetIdentity(TEXT("Behind the counter"), Kind == ERANDShopKind::Dealer || Kind == ERANDShopKind::Clothes || Kind == ERANDShopKind::Medic ? ENPCType::Official : ENPCType::Civilian, bWoman);
		Keeper->GetHealthComponent()->bInvulnerable = true;
		Keeper->bPosted = true;
	}
}

FText ARANDShop::GetInteractionPrompt_Implementation() const { return FText::FromString(FString::Printf(TEXT("[E]  %s: see what there is"), *ShopName)); }

void ARANDShop::OnInteract_Implementation(AActor* Interactor)
{
	if (!Cast<ARANDCharacter>(Interactor)) return;
	URANDShopWidget::Show(this, ShopName, GetLine(), [Shop = TWeakObjectPtr<ARANDShop>(this)](TArray<FRANDOffer>& Out) { if (Shop.IsValid()) Shop->FillList(Out); });
}

ARANDVehicle* ARANDShop::GetCarOutside() const
{
	ARANDVehicle* Best = nullptr;
	double Nearest = 3200.0;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
	{
		const double Away = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
		if (It->bOwned && !It->IsOccupied() && Away < Nearest) { Nearest = Away; Best = *It; }
	}
	return Best;
}

bool ARANDShop::Deliver(int32 Model, const FLinearColor& Paint, FString& Said)
{
	// At the kerb on the side of the street the shop is on, as near the door as there is room.
	FVector2D Along;
	const FVector2D Road = URANDNavigatorComponent::OnStreet(FVector2D(GetDoor()), &Along);
	const FVector2D Out = (Road - FVector2D(GetDoor())).GetSafeNormal();
	const FVector2D Way(-Out.Y, Out.X);
	const float Yaw = static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Out.X, Out.Y)));
	const FVector Half(RANDCars::Size(Model).GetExtent().X + 30.0, 125.0, 60.0);
	const FRANDRoads& Net = FRANDRoads::Get();
	const int32 Street = Net.Nearest(FVector2D(GetDoor()));
	const double Kerb = (Street == INDEX_NONE ? 800.0 : Net.Roads[Street].Half) - 240.0;
	for (const double Off : { 0.0, 620.0, -620.0, 1240.0, -1240.0, 1860.0, -1860.0 })
	{
		const FVector At(Road - Out * Kerb + Way * Off, 45.0);
		TArray<FOverlapResult> Hits;
		FCollisionObjectQueryParams Things;
		Things.AddObjectTypesToQuery(ECC_WorldDynamic);
		Things.AddObjectTypesToQuery(ECC_Vehicle);
		Things.AddObjectTypesToQuery(ECC_PhysicsBody);
		Things.AddObjectTypesToQuery(ECC_Pawn);
		GetWorld()->OverlapMultiByObjectType(Hits, At + FVector(0.0, 0.0, 60.0), FRotator(0.0f, Yaw, 0.0f).Quaternion(), Things, FCollisionShape::MakeBox(Half));
		if (Hits.ContainsByPredicate([](const FOverlapResult& Hit) { return Hit.GetComponent() && (Hit.GetActor() && (Hit.GetActor()->IsA<APawn>() || Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Vehicle) == ECR_Block)); })) continue;
		ARANDVehicle* Car = ARANDVehicle::Create(GetWorld(), Model, Paint, FTransform(FRotator(0.0f, Yaw, 0.0f), At));
		if (!Car) break;
		Car->bOwned = Car->bKept = true;
		Said = FString::Printf(TEXT("The %s is at the kerb outside. It is yours, and it will be saved."), RANDCars::Info(Model).Name);
		return true;
	}
	Said = TEXT("There is no room at the kerb outside. Come back when the street is clear.");
	return false;
}

void ARANDShop::FillList(TArray<FRANDOffer>& Out)
{
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	if (!Him) return;
	const auto Add = [&Out](const FString& Name, const FString& Detail, float Price, const FString& Blocked, TFunction<bool(FString&)> Take)
	{
		FRANDOffer& One = Out.AddDefaulted_GetRef();
		One.Name = Name;
		One.Detail = Detail;
		One.Price = Price;
		One.Blocked = Blocked;
		One.Take = MoveTemp(Take);
	};
	UHealthComponent* Health = Him->GetHealthComponent();
	switch (Kind)
	{
	case ERANDShopKind::Food:
	{
		struct FMeal { const TCHAR* Name; const TCHAR* Line; float Price, Heals; };
		static const FMeal Meals[] = { { TEXT("Coffee"), TEXT("Moer coffee, too much sugar. Health +10."), 28.0f, 10.0f }, { TEXT("Steak pie"), TEXT("Hot since this morning. Health +25."), 38.0f, 25.0f },
			{ TEXT("Kota"), TEXT("Quarter loaf, polony, chips, atchar. Health +50."), 65.0f, 50.0f }, { TEXT("Pap and wors"), TEXT("A whole plate, with chakalaka. Health back to full."), 110.0f, 200.0f } };
		for (const FMeal& Meal : Meals)
		{
			Add(Meal.Name, Meal.Line, Meal.Price, Health->GetHealth() >= Health->GetMaxHealth() ? TEXT("Not hungry") : TEXT(""), [Health, Meal](FString& Said) { Health->Heal(Meal.Heals); Said = TEXT("That's better."); return true; });
		}
		break;
	}
	case ERANDShopKind::Medic:
		Add(TEXT("First-aid kit"), FString::Printf(TEXT("To carry. G uses it: health +60. You have %d of %d."), Him->Kits, ARANDCharacter::MaxKits), 450.0f, Him->Kits >= ARANDCharacter::MaxKits ? TEXT("Hands full") : TEXT(""),
			[Him](FString& Said) { ++Him->Kits; Said = TEXT("Press G when you need it."); return true; });
		Add(TEXT("Patched up at the counter"), TEXT("Stitches, tape and no questions. Health back to full."), 900.0f, Health->GetHealth() >= Health->GetMaxHealth() ? TEXT("Not hurt") : TEXT(""),
			[Health](FString& Said) { Health->Revive(); Said = TEXT("Good as new."); return true; });
		break;
	case ERANDShopKind::Guns:
		for (int32 i = 0; i < RANDGuns::Num; ++i)
		{
			const ERANDGun Gun = static_cast<ERANDGun>(i);
			const FRANDGunInfo& Info = RANDGuns::Info(Gun);
			const bool bHas = Him->GetCombatComponent()->Has(Gun);
			Add(bHas ? FString::Printf(TEXT("%d rounds for the %s"), Info.AmmoRounds, *FString(Info.Name).ToLower()) : FString(Info.Name), bHas ? TEXT("In a plain box.") : TEXT("Cleaned, zeroed and loaded."), bHas ? Info.AmmoPrice : Info.Price, TEXT(""),
				[Him, Gun, bHas](FString& Said)
				{
					Him->GetCombatComponent()->Give(Gun);
					if (Gun == ERANDGun::Pistol && !bHas) Him->GetInventoryComponent()->AddItem(ERANDItem::Sidearm);
					Said = bHas ? TEXT("Rounds in your pocket.") : TEXT("Right mouse to aim. Wheel to change guns, H to put it away.");
					return true;
				});
		}
		for (const bool bHeavy : { false, true })
		{
			const float Worth = bHeavy ? 100.0f : 50.0f;
			Add(bHeavy ? TEXT("Plate carrier") : TEXT("Soft vest"), bHeavy ? TEXT("Body armour 100. Takes two thirds of every hit until it is spent.") : TEXT("Body armour 50, under a jacket."), bHeavy ? 18000.0f : 8500.0f,
				Health->GetArmour() >= Worth - 0.5f ? TEXT("Wearing it") : TEXT(""), [Health, Worth](FString& Said) { Health->SetArmour(Worth); Said = TEXT("It pinches. That is how you know it is on."); return true; });
		}
		break;
	case ERANDShopKind::Clothes:
		for (int32 i = 0; i < ARANDCharacter::NumOutfits; ++i)
		{
			Add(ARANDCharacter::OutfitName(i), i ? TEXT("The police look for what you were wearing.") : TEXT("Pressed, and as good as it was."), i ? 3800.0f + 700.0f * i : 600.0f, i == Him->GetOutfit() ? TEXT("Wearing it") : TEXT(""),
				[Him, i](FString& Said)
				{
					Him->SetOutfit(i);
					UWantedComponent* Wanted = Him->GetWantedComponent();
					const float Heat = Wanted->GetRawHeat(EAgency::SAPS);
					if (Heat > 0.0f) Wanted->SetHeat(EAgency::SAPS, Heat - 25.0f);
					Said = Heat > 0.0f ? TEXT("Suits you. And the description no longer fits.") : TEXT("Suits you.");
					return true;
				});
		}
		break;
	case ERANDShopKind::Dealer:
		for (const int32 Model : Range(ShopName))
		{
			const FRANDCarInfo& Info = RANDCars::Info(Model);
			Add(Info.Title, Info.Line, Info.Price, TEXT(""), [this, Model](FString& Said) { return Deliver(Model, RANDCars::PickPaint(Model), Said); });
		}
		if (ARANDVehicle* Car = GetCarOutside())
		{
			const float Worth = FMath::RoundToFloat(Car->GetInfo().Price * 0.4f * (Car->IsBent() ? 0.6f : 1.0f));
			Add(FString::Printf(TEXT("Sell them the %s"), *Car->DisplayName), FString::Printf(TEXT("The one outside. They give you %s for it."), *ARANDHUD::Rand(Worth)), 0.0f,
				Car->IsFromMap() ? TEXT("Not for sale") : !Car->bKept ? TEXT("No papers") : TEXT(""), [Him, Worth, Which = TWeakObjectPtr<ARANDVehicle>(Car)](FString& Said)
				{
					if (!Which.IsValid()) return false;
					Which->Destroy();
					Him->GetEconomyComponent()->AddFunds(Worth, TEXT("Car sold"));
					Said = TEXT("Money's in. Mind the step.");
					return true;
				});
		}
		break;
	default:
	{
		ARANDVehicle* Car = GetCarOutside();
		if (!Car)
		{
			Add(TEXT("No car of yours here"), TEXT("Park it in front, or drive it on to the lift, and come back to the counter."), 0.0f, TEXT("Bring one"), nullptr);
			break;
		}
		const TWeakObjectPtr<ARANDVehicle> Which(Car);
		const FString It = Car->DisplayName;
		Add(FString::Printf(TEXT("Straighten the %s"), *It), TEXT("Panels, glass, wheels and whatever is left of the engine."), Car->IsBent() ? FMath::Max(300.0f, Car->GetRepairCost()) : 0.0f, Car->IsBent() ? TEXT("") : TEXT("Nothing bent"),
			[Which](FString& Said) { const bool bDone = Which.IsValid() && Which->Repair(); Said = bDone ? TEXT("Straight as the day it was made.") : TEXT("No room to work on it where it stands."); return bDone; });
		const auto Stage = [&](const TCHAR* Name, const TCHAR* Line, int32 Now, const float* Prices, bool bEngine)
		{
			const bool bMost = Now >= ARANDVehicle::MaxStage;
			Add(FString::Printf(TEXT("%s, stage %d"), Name, FMath::Min(Now + 1, ARANDVehicle::MaxStage)), Line, bMost ? 0.0f : Prices[Now], bMost ? TEXT("As good as it gets") : TEXT(""), [Which, bEngine](FString& Said)
			{
				if (!Which.IsValid()) return false;
				++(bEngine ? Which->EngineStage : Which->TyreStage);
				Which->ApplyTuning();
				Said = bEngine ? TEXT("You'll hear the difference. So will they.") : TEXT("Warm them up before you trust them.");
				return true;
			});
		};
		Stage(TEXT("Engine"), TEXT("18% more pull with every stage."), Car->EngineStage, EnginePrices, true);
		Stage(TEXT("Tyres"), TEXT("7% more grip with every stage."), Car->TyreStage, TyrePrices, false);
		for (const FSpray& Spray : Sprays)
		{
			const FLinearColor Color = Spray.Color;
			Add(FString::Printf(TEXT("Respray: %s"), Spray.Name), TEXT("New paint, new plates. The police were looking for the old ones."), SprayPrice, Car->PaintColor.Equals(Color, 0.004f) ? TEXT("As it is") : TEXT(""), [Which, Him, Color](FString& Said)
			{
				if (!Which.IsValid()) return false;
				Which->SetPaint(Color);
				UWantedComponent* Wanted = Him->GetWantedComponent();
				if (Wanted->GetRawHeat(EAgency::SAPS) > 0.0f) Wanted->SetHeat(EAgency::SAPS, Wanted->GetRawHeat(EAgency::SAPS) - 25.0f);
				Said = TEXT("Still wet. Don't lean on it.");
				return true;
			});
		}
		break;
	}
	}
}
