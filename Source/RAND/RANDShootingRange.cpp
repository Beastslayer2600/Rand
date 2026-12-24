// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDShootingRange.h"
#include "RANDAudio.h"
#include "RANDCharacter.h"
#include "RANDCombatComponent.h"
#include "RANDHUD.h"
#include "RANDProperty.h"
#include "RANDUIStyle.h"
#include "EconomyComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Outside in: how wide each ring is, what it is worth, what colour. */
	const struct { float Radius; int32 Points; FLinearColor Paint; } RingTable[] = {
		{ 46.0f, 2, FLinearColor(0.60f, 0.56f, 0.46f) }, { 33.0f, 4, FLinearColor(0.02f, 0.02f, 0.022f) },
		{ 22.0f, 7, FLinearColor(0.60f, 0.56f, 0.46f) }, { 11.0f, 10, FLinearColor(0.55f, 0.03f, 0.02f) } };
	constexpr float FaceUp = 62.0f;   // hinge to the middle of the board
}

// --- Target -------------------------------------------------------------------------

ARANDRangeTarget::ARANDRangeTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Round(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Post = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Post"));
	Post->SetupAttachment(GetRootComponent());
	Post->SetStaticMesh(Cube.Object);
	Post->SetRelativeLocation(FVector(6.0f, 0.0f, 42.0f));
	Post->SetRelativeScale3D(FVector(0.08f, 0.08f, 0.84f));
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(GetRootComponent());
	Hinge->SetRelativeLocation(FVector(0.0f, 0.0f, 84.0f));
	for (int32 i = 0; i < UE_ARRAY_COUNT(RingTable); ++i)
	{
		UStaticMeshComponent* Ring = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Ring%d"), i));
		Ring->SetupAttachment(Hinge);
		Ring->SetStaticMesh(Round.Object);
		Ring->SetRelativeLocationAndRotation(FVector(-0.5f * i, 0.0f, FaceUp), FRotator(90.0f, 0.0f, 0.0f));
		Ring->SetRelativeScale3D(FVector(RingTable[i].Radius / 50.0f, RingTable[i].Radius / 50.0f, 0.02f));
		if (i > 0) Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision); // one board to hit; where decides what it is worth
		Ring->SetCastShadow(i == 0);
		Rings.Add(Ring);
	}
}

void ARANDRangeTarget::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat")))
	{
		for (int32 i = 0; i < Rings.Num(); ++i) if (UMaterialInstanceDynamic* Paint = Rings[i]->CreateDynamicMaterialInstance(0, Flat)) Paint->SetVectorParameterValue(TEXT("Color"), RingTable[i].Paint);
		if (UMaterialInstanceDynamic* Paint = Post->CreateDynamicMaterialInstance(0, Flat)) Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.05f, 0.055f));
	}
}

FVector ARANDRangeTarget::GetCentre() const { return Hinge->GetComponentTransform().TransformPosition(FVector(0.0f, 0.0f, FaceUp)); }

void ARANDRangeTarget::Stand(bool bUp)
{
	bStanding = bUp;
	SetActorTickEnabled(true);
}

void ARANDRangeTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Want = bStanding ? 0.0f : 1.0f;
	Fold = FMath::FInterpConstantTo(Fold, Want, DeltaSeconds, bStanding ? 6.0f : 7.0f);
	Hinge->SetRelativeRotation(FRotator(-88.0f * Fold, 0.0f, 0.0f)); // over backwards, away from the line
	if (Fold == Want) SetActorTickEnabled(false);
}

float ARANDRangeTarget::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!bStanding || !DamageEvent.IsOfType(FPointDamageEvent::ClassID)) return 0.0f;
	const FHitResult& Hit = static_cast<const FPointDamageEvent&>(DamageEvent).HitInfo;
	if (Hit.GetComponent() == Post) return 0.0f;
	const FVector Off = Hinge->GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint) - FVector(0.0f, 0.0f, FaceUp);
	const float From = FVector2D(Off.Y, Off.Z).Size();
	int32 Points = 0;
	for (const auto& Ring : RingTable) if (From <= Ring.Radius + 0.5f) Points = Ring.Points;
	if (Points == 0) return 0.0f;
	URANDAudio::Play(this, ERANDSound::Steel, GetActorLocation(), Points >= 10 ? 1.6f : 1.0f);
	OnStruck.ExecuteIfBound(this, Points);
	return DamageAmount;
}

// --- Range ----------------------------------------------------------------------------

ARANDShootingRange::ARANDShootingRange()
{
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Stand = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stand"));
	Stand->SetupAttachment(GetRootComponent());
	Stand->SetStaticMesh(Cube.Object);
	Stand->SetRelativeLocation(FVector(0.0f, 0.0f, 52.0f));
	Stand->SetRelativeScale3D(FVector(0.35f, 0.5f, 1.04f));
	Stand->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Stand->SetCollisionResponseToAllChannels(ECR_Overlap);
	Stand->SetGenerateOverlapEvents(true);
	Board = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Board"));
	Board->SetupAttachment(GetRootComponent());
	Board->SetHorizontalAlignment(EHTA_Center);
	Board->SetVerticalAlignment(EVRTA_TextCenter);
	Board->SetWorldSize(17.0f);
	Board->SetTextRenderColor(FColor(255, 214, 120));
	Board->SetRelativeLocationAndRotation(FVector(-18.5f, 0.0f, 74.0f), FRotator(0.0f, 180.0f, 0.0f));
}

void ARANDShootingRange::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RAND/Materials/M_Flat.M_Flat")))
	{
		if (UMaterialInstanceDynamic* Paint = Stand->CreateDynamicMaterialInstance(0, Flat)) Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.02f, 0.02f, 0.022f));
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 Lane = 0; Lane < Lanes; ++Lane)
	{
		for (int32 Row = 0; Row < Distances.Num(); ++Row)
		{
			// A little to one side of the one in front, so every board can be seen from the line.
			const float Side = (Lane - 0.5f * (Lanes - 1)) * LaneWidth + (Row - 0.5f * (Distances.Num() - 1)) * LaneWidth / Distances.Num();
			const FVector Where = GetActorTransform().TransformPosition(FVector(Distances[Row], Side, 0.0f));
			if (ARANDRangeTarget* Target = GetWorld()->SpawnActor<ARANDRangeTarget>(Where, GetActorRotation(), Params))
			{
				Target->OnStruck.BindUObject(this, &ARANDShootingRange::HandleStruck);
				Targets.Add(Target);
			}
		}
	}
	ShowBoard();
}

bool ARANDShootingRange::Covers(const UObject* WorldContext, const FVector& Where)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return false;
	for (TActorIterator<ARANDShootingRange> It(World); It; ++It)
	{
		const FVector In = It->GetActorTransform().InverseTransformPosition(Where);
		if (In.X > -It->Behind && In.X < It->Length && FMath::Abs(In.Y) < It->HalfWidth && FMath::Abs(In.Z) < 600.0f) return true;
	}
	return false;
}

bool ARANDShootingRange::IsHis() const { return ARANDProperty::IsHis(this, HouseName); }

FText ARANDShootingRange::GetInteractionPrompt_Implementation() const
{
	if (IsRunning()) return NSLOCTEXT("RANDRange", "Stop", "[E]  Stop the drill");
	return FText::FromString(FString::Printf(TEXT("[E]  Shooting drill, %d targets%s"), DrillTargets, IsHis() ? TEXT("") : *FString::Printf(TEXT(", %s"), *ARANDHUD::Rand(Fee))));
}

bool ARANDShootingRange::CanInteract_Implementation(const AActor*) const { return true; }

void ARANDShootingRange::OnInteract_Implementation(AActor* Interactor)
{
	ARANDCharacter* Player = Cast<ARANDCharacter>(Interactor);
	URANDCombatComponent* Combat = Player ? Player->GetCombatComponent() : nullptr;
	if (!Combat) return;
	if (IsRunning()) { Finish(true); return; }
	if (!Combat->HasAny())
	{
		ARANDHUD::Notify(this, IsHis() ? TEXT("Take a gun off the wall first.") : TEXT("You need a gun. The man at the taxi rank sells them."), RANDUI::Paper);
		return;
	}
	if (!IsHis() && !Player->GetEconomyComponent()->DeductFunds(Fee, TEXT("Shooting range")))
	{
		ARANDHUD::Notify(this, TEXT("Not enough money."), RANDUI::Bad);
		return;
	}
	if (!Combat->IsArmed()) Combat->Holster();
	Combat->HouseRounds(true);
	for (ARANDRangeTarget* Target : Targets) Target->Stand(false);
	Current = nullptr;
	Score = Downed = 0;
	Left = DrillTargets;
	CountIn = 3.0f;
	Gap = 0.0f;
	ShotsAtStart = Combat->GetShotsFired();
	URANDAudio::Play(this, ERANDSound::GunReload);
	ARANDHUD::Notify(this, TEXT("Rounds are on the house. Targets in three seconds. The red is worth ten."), RANDUI::Gold);
	ShowBoard();
}

void ARANDShootingRange::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsRunning()) return;
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	if (!Player || Player->GetVehicle() || !Covers(this, Player->GetActorLocation())) { Finish(true); return; }

	if (CountIn > 0.0f)
	{
		CountIn -= DeltaSeconds;
		if (CountIn <= 0.0f) { URANDAudio::Play(this, ERANDSound::Horn, 0.5f); ShowNext(); }
		return;
	}
	if (Gap > 0.0f)
	{
		Gap -= DeltaSeconds;
		if (Gap <= 0.0f) ShowNext();
		return;
	}
	ShowFor -= DeltaSeconds;
	if (ShowFor > 0.0f) return;
	if (Current.IsValid()) Current->Stand(false);
	Current = nullptr;
	--Left;
	Gap = 0.35f;
	ShowBoard();
	if (Left <= 0) Finish(false);
}

void ARANDShootingRange::ShowNext()
{
	ARANDRangeTarget* Next = Targets.IsEmpty() ? nullptr : Targets[FMath::RandRange(0, Targets.Num() - 1)].Get();
	if (!Next) { Finish(true); return; }
	Current = Next;
	Next->Stand(true);
	// Quicker as it goes on, with a little more time for the far ones.
	const float Far = FVector::Dist2D(Next->GetActorLocation(), GetActorLocation()) / 3800.0f;
	ShowFor = FMath::Lerp(1.7f, 2.9f, static_cast<float>(Left) / DrillTargets) + 0.6f * Far;
}

void ARANDShootingRange::HandleStruck(ARANDRangeTarget* Target, int32 Points)
{
	LastPoints = Points;
	if (!IsRunning())
	{
		++FreeHits;
		FreePoints += Points;
		ShowBoard();
		return;
	}
	if (Target != Current.Get()) return;
	Score += Points;
	++Downed;
	Target->Stand(false);
	Current = nullptr;
	--Left;
	Gap = 0.35f;
	ShowBoard();
	if (Left <= 0) Finish(false);
}

void ARANDShootingRange::Reset()
{
	Left = 0;
	CountIn = Gap = 0.0f;
	Current = nullptr;
	for (ARANDRangeTarget* Target : Targets) Target->Stand(true);
	FreeHits = FreePoints = 0;
	LastPoints = -1;
	ShowBoard();
}

void ARANDShootingRange::Finish(bool bWalkedOff)
{
	Reset();
	if (const ARANDCharacter* Shooter = ARANDCharacter::Get(this)) Shooter->GetCombatComponent()->HouseRounds(false);
	if (bWalkedOff)
	{
		ARANDHUD::Notify(this, TEXT("Drill stopped."), RANDUI::Dim);
		ShowBoard();
		return;
	}
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const int32 Shots = Player ? FMath::Max(1, Player->GetCombatComponent()->GetShotsFired() - ShotsAtStart) : 1;
	const bool bRecord = Score > Best;
	if (bRecord) Best = Score;
	const float Share = static_cast<float>(Score) / (DrillTargets * 10);
	const TCHAR* Verdict = Share >= 0.8f ? TEXT("Nobody is going to argue with you.") : Share >= 0.55f ? TEXT("You have done this before.") : Share >= 0.3f ? TEXT("Not bad for a consultant.") : TEXT("Stick to paperwork.");
	URANDAudio::Play(this, bRecord ? ERANDSound::Good : ERANDSound::Cash);
	ARANDHUD::Banner(this, FString::Printf(TEXT("%d of %d"), Score, DrillTargets * 10), FString::Printf(TEXT("%d of %d targets, %d shots. %s%s"), Downed, DrillTargets, Shots,
		bRecord ? TEXT("Your best yet. ") : *FString::Printf(TEXT("Best %d. "), Best), Verdict), RANDUI::Gold);
	ShowBoard();
}

void ARANDShootingRange::ShowBoard()
{
	FString Line;
	if (IsRunning()) Line = FString::Printf(TEXT("%d\n%d LEFT"), Score, Left);
	else if (FreeHits > 0) Line = FString::Printf(TEXT("LAST %d\nAVG %.1f"), LastPoints, static_cast<float>(FreePoints) / FreeHits);
	else Line = Best > 0 ? FString::Printf(TEXT("BEST\n%d"), Best) : TEXT("RANGE\nOPEN");
	Board->SetText(FText::FromString(Line));
}
