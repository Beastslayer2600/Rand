// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "GameFramework/Character.h"
#include "IInteractable.h"
#include "WantedComponent.h"
#include "RANDLanguageTypes.h"
#include "RANDGuns.h"
#include "RANDCharacter_NPC.generated.h"

class URANDDialogueComponent;
class UHealthComponent;
class URANDGunmanComponent;

UENUM(BlueprintType)
enum class ENPCType : uint8
{
	Civilian	UMETA(DisplayName = "Civilian"),
	Official	UMETA(DisplayName = "Official"),
	Criminal	UMETA(DisplayName = "Criminal"),
	Police		UMETA(DisplayName = "Police"),
	Contact		UMETA(DisplayName = "Contact"),
};

/** A body and, for its second look, what to dress it in. */
USTRUCT()
struct FRANDBody
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<class USkeletalMesh> Mesh;
	UPROPERTY() TArray<TObjectPtr<class UMaterialInterface>> Look;
};

UCLASS()
class RAND_API ARANDCharacter_NPC : public ACharacter, public IInteractable
{
	GENERATED_BODY()

public:
	ARANDCharacter_NPC();


	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual void OnInteract_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(const AActor* Interactor) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC")
	FString NPCName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC")
	ENPCType NPCType = ENPCType::Civilian;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC")
	ELanguageGroup LanguageGroup = ELanguageGroup::English;

	UFUNCTION(BlueprintCallable, Category = "NPC|Language")
	void AssignLanguageFromDistrict(EDistrict District);

	UFUNCTION(BlueprintCallable, Category = "NPC|Language")
	FText GetReactionLine(ESituationType Situation) const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "NPC|Witness")
	float WitnessRadius = 1500.0f;

	UFUNCTION(BlueprintCallable, Category = "NPC|Witness")
	bool ReportCrime(EAgency Agency, float HeatAmount);

	UFUNCTION(BlueprintCallable, Category = "NPC|Witness")
	bool WitnessCrime(float HeatAmount);

	UFUNCTION(BlueprintPure, Category = "NPC|Witness")
	EAgency GetDefaultReportingAgency() const;

	UFUNCTION(BlueprintPure, Category = "NPC")
	URANDDialogueComponent* GetDialogueComponent() const { return DialogueComponent; }

	UFUNCTION(BlueprintPure, Category = "NPC")
	UHealthComponent* GetHealthComponent() const { return HealthComponent; }

protected:
	virtual void BeginPlay() override;

public:
	/** Swing at someone: the move only, the damage is the controller's business. */
	void Swing();

	/** Sent for him by the other rank: comes after him whatever the police think, until HuntUntil. */
	bool bHunter = false;
	/** One of his own: never turns on him. */
	bool bFriend = false;
	double HuntUntil = 0.0;

	/** What he has under his jacket, if it comes to that. */
	ERANDGun Carries = ERANDGun::Pistol;
	/** The gun and the use of it, once he has needed it. */
	URANDGunmanComponent* GetGunman() const { return Gunman; }
	void SetGunman(URANDGunmanComponent* InGunman) { Gunman = InGunman; }

	/** Somebody Andre has made an enemy of: he shoots until this wears off. Nobody with a line in the story does. */
	void Enrage(float Seconds);
	void CalmDown() { AngryUntil = 0.0; }
	/** After Andre, and not in uniform. */
	bool IsHostile() const;
	/** Guards a place: goes no further from his post than this. 0 for everyone else. */
	float Leash = 0.0f;
	/** Stands where he was put and goes nowhere: behind a counter, at a gate. */
	bool bPosted = false;
	/** A hawker: which ERANDSpot's wares. Nothing: he only stands there. */
	int32 Sells = INDEX_NONE;
	/** How fast he walks when nothing is the matter. */
	float Pace = 165.0f;
	/** The police car he came in, while he is being called back to it (URANDPursuitDriver). */
	TWeakObjectPtr<AActor> Ride;
	/** When Andre last hurt him. */
	double HurtAt = -100.0;

	/** Pace: strolling, or running away / running someone down. */
	void SetRunning(bool bRunning);

	virtual float TakeDamage(float Damage, const struct FDamageEvent& Event, AController* By, AActor* With) override;

	/** Play one particular person, for the playtest line-up. */
	void SetBody(int32 Index);
	/** Falls over: starts with the animation, and lets go into a ragdoll before it ends, because it stops half way down. */
	static void Collapse(ACharacter* Who, const TCHAR* Animation, FTimerHandle& Timer);
	static void GoLimp(class USkeletalMeshComponent* Mesh);
	/** Has this body been imported? Never while make_people.py is remaking them (-RemakingPeople): what a class holds cannot be rebuilt. */
	static bool HasBody(const FString& Package);
	int32 GetNumBodies() const { return Bodies.Num(); }

	/** Hit by a car. A fatal hit throws a ragdoll; returns false if he cannot be hurt. */
	bool Strike(const FVector& CarVelocity, float Damage, AController* Driver, AActor* CarActor);

	/** Steps out of the way of something that will not stop. */
	void Dodge(const FVector& Push);

	/** Nothing more to say: strolls off, and is only gone once nobody is looking. */
	void WalkOff();
	/** An officer on his way home who has been hurt, or seen a colleague hurt, turns round. He still goes once it is over. */
	bool bRecalled = false;
	bool IsLeaving() const { return GetWorldTimerManager().IsTimerActive(LeaveTimer); }
	/** Wanted again before he had left. */
	void Stay();

	/** Everyone within Radius saw that: civilians scatter. */
	static void AlertNearby(const UObject* WorldContext, const FVector& Where, float Radius);

	/** Set who this is and dress them for it. */
	void SetIdentity(const FString& InName, ENPCType InType, bool bFeminine);

protected:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NPC", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URANDDialogueComponent> DialogueComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "NPC", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UHealthComponent> HealthComponent;

	UFUNCTION()
	void HandleDeath();

private:
	/** Body and clothing colours by role: police blue, everyone else varied. */
	void ApplyLook();

	/** Everyone who can turn up, in the order of the table in the cpp. The mannequin stands in for anyone not imported. */
	UPROPERTY() TArray<FRANDBody> Bodies;
	FTimerHandle FallTimer;
	FTimerHandle LeaveTimer;
	bool bFeminine = false;

	UPROPERTY() TObjectPtr<URANDGunmanComponent> Gunman;
	double AngryUntil = 0.0;

	float LastStrike = -10.0f;
	FVector StrikeVelocity = FVector::ZeroVector;
};
