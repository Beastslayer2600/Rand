// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HealthComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnHealthChanged, float, NewHealth, float, Delta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDeath);

UCLASS(ClassGroup = "RAND", meta = (BlueprintSpawnableComponent))
class RAND_API UHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHealthComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
	float MaxHealth = 100.0f;

	/** Story characters: the campaign needs them alive. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
	bool bInvulnerable = false;

	/** Slow recovery once nothing has hurt him for RegenDelay seconds; stops at RegenCeiling of full. 0 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health|Regen")
	float RegenPerSecond = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health|Regen")
	float RegenDelay = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health|Regen")
	float RegenCeiling = 0.8f;

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthPercent() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintCallable, Category = "Health")
	void Heal(float Amount);

	UFUNCTION(BlueprintCallable, Category = "Health")
	void Revive(float Amount = -1.0f);

	/** Body armour, 0 to 100. It takes two thirds of every hit until it is spent. */
	float GetArmour() const { return Armour; }
	void SetArmour(float Amount);

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FOnDeath OnDeath;

protected:
	virtual void BeginPlay() override;

private:
	float CurrentHealth = 0.0f;
	float Armour = 0.0f;
	bool bDead = false;
	double LastHurt = -100.0;
	FTimerHandle RegenTimer;

	void Regenerate();

	UFUNCTION()
	void HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType,
		AController* InstigatedBy, AActor* DamageCauser);
};
