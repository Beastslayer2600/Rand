// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDStation.h"
#include "RANDCharacter.h"
#include "RANDHUD.h"
#include "RANDNavigator.h"
#include "RANDRoads.h"
#include "RANDShopWidget.h"
#include "RANDUIStyle.h"
#include "RANDVehicle.h"
#include "TimeComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Misc/PackageName.h"

ARANDStation::ARANDStation()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
	Reach->SetupAttachment(RootComponent);
	Reach->SetRelativeLocation(FVector(0.0f, -150.0f, 100.0f));
	Reach->SetBoxExtent(FVector(190.0f, 120.0f, 100.0f));
	Reach->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Reach->SetCollisionResponseToAllChannels(ECR_Ignore);
	Reach->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Reach->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	Reach->SetGenerateOverlapEvents(true);
	Sign = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Sign"));
	Sign->SetupAttachment(RootComponent);
	Sign->SetRelativeLocationAndRotation(FVector(0.0f, -131.0f, 283.0f), FRotator(0.0f, -90.0f, 0.0f));
	Sign->SetHorizontalAlignment(EHTA_Center);
	Sign->SetVerticalAlignment(EVRTA_TextCenter);
	Sign->SetTextRenderColor(FColor(250, 240, 215));
	Sign->SetWorldSize(30.0f);
	Sign->SetCullDistance(9000.0f);
}

void ARANDStation::BeginPlay()
{
	Super::BeginPlay();
	if (FPackageName::DoesPackageExist(TEXT("/Game/RAND/City/Street/SM_Station"))) Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/RAND/City/Street/SM_Station.SM_Station")));
	Sign->SetText(FText::FromString(StationName.ToUpper()));
}

FVector ARANDStation::GetStep() const { return GetActorTransform().TransformPosition(FVector(0.0, -260.0, 105.0)); }

FText ARANDStation::GetInteractionPrompt_Implementation() const { return NSLOCTEXT("RANDStation", "Prompt", "[E]  Take the fast train"); }

void ARANDStation::OnInteract_Implementation(AActor* Interactor)
{
	if (!Cast<ARANDCharacter>(Interactor)) return;
	URANDShopWidget::Show(this, StationName + TEXT(" station"), TEXT("The fast train. Every twelve minutes, and never on the highway."), [Here = TWeakObjectPtr<ARANDStation>(this)](TArray<FRANDOffer>& Out) { if (Here.IsValid()) Here->FillList(Out); });
}

ARANDVehicle* ARANDStation::GetCarBeside() const
{
	ARANDVehicle* Best = nullptr;
	double Nearest = 3500.0;
	for (TActorIterator<ARANDVehicle> It(GetWorld()); It; ++It)
	{
		const double Away = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
		if (It->bOwned && !It->IsOccupied() && Away < Nearest) { Nearest = Away; Best = *It; }
	}
	return Best;
}

void ARANDStation::FillList(TArray<FRANDOffer>& Out)
{
	const URANDNavigatorComponent* Navigator = URANDNavigatorComponent::Get(this);
	FString Why;
	if (Navigator) Navigator->CanLeave(Why);
	const ARANDVehicle* Car = GetCarBeside();
	for (TActorIterator<ARANDStation> It(GetWorld()); It; ++It)
	{
		if (*It == this) continue;
		const double Km = FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) / 100000.0;
		for (const bool bWithCar : { false, true })
		{
			if (bWithCar && !Car) continue;
			FRANDOffer& One = Out.AddDefaulted_GetRef();
			One.Name = bWithCar ? FString::Printf(TEXT("%s, and the %s with you"), *It->StationName, *Car->DisplayName) : It->StationName;
			One.Detail = bWithCar ? TEXT("It rides on the wagon behind and is waiting at the kerb.") : TEXT("One way. A quarter of an hour, door to door.");
			One.Price = FMath::RoundToFloat(38.0 + Km * 12.0) + (bWithCar ? 350.0f : 0.0f);
			One.Blocked = Why;
			One.Take = [Here = TWeakObjectPtr<ARANDStation>(this), To = TWeakObjectPtr<ARANDStation>(*It), bWithCar](FString& Said)
			{
				if (!Here.IsValid() || !To.IsValid() || !Here->Travel(To.Get(), bWithCar)) { Said = TEXT("Not just now."); return false; }
				if (URANDShopWidget* List = URANDShopWidget::Get(To.Get())) List->Close();
				return true;
			};
		}
	}
}

bool ARANDStation::Travel(ARANDStation* To, bool bWithCar)
{
	ARANDCharacter* Him = ARANDCharacter::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!Him || !PC || !To || Him->GetVehicle()) return false;
	if (ARANDVehicle* Car = bWithCar ? GetCarBeside() : nullptr)
	{
		// At the kerb on the left, the way the street runs there.
		FVector2D Way;
		const FVector2D Step(To->GetStep());
		const FVector2D Road = URANDNavigatorComponent::OnStreet(Step, &Way);
		const FVector2D Side = (Road - Step).GetSafeNormal(), Nose(Side.Y, -Side.X);
		const FRANDRoads& Net = FRANDRoads::Get();
		const int32 Street = Net.Nearest(Step);
		Car->PlaceAt(FVector(Road - Side * ((Street == INDEX_NONE ? 800.0 : Net.Roads[Street].Half) - 240.0), 45.0), static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Nose.Y, Nose.X))));
	}
	Him->StandUp(false);
	const FRotator Out(0.0f, To->GetActorRotation().Yaw - 90.0f, 0.0f);
	if (!Him->TeleportTo(To->GetStep(), Out)) Him->TeleportTo(To->GetStep(), Out, false, true);
	PC->SetControlRotation(FRotator(-8.0f, Out.Yaw, 0.0f));
	if (URANDTimeComponent* Clock = URANDTimeComponent::Get(this)) Clock->Advance(15); // now that he is there: the hour may save the game
	if (PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, 1.6f, FLinearColor::Black, false, false);
	ARANDHUD::Notify(this, FString::Printf(TEXT("%s station."), *To->StationName), RANDUI::Gold);
	return true;
}
