// Copyright Fortitudo Studio. All Rights Reserved.

#include "HealthComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"
#include "Engine/World.h"
#include "TimerManager.h"

UHealthComponent::UHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	CurrentHealth = MaxHealth;
	if (AActor* Owner = GetOwner())
	{
		Owner->OnTakeAnyDamage.AddDynamic(this, &UHealthComponent::HandleTakeAnyDamage);
	}
	if (RegenPerSecond > 0.0f) GetWorld()->GetTimerManager().SetTimer(RegenTimer, this, &UHealthComponent::Regenerate, 0.5f, true);
}

void UHealthComponent::Regenerate()
{
	const float Room = MaxHealth * RegenCeiling - CurrentHealth;
	if (Room > 0.0f && GetWorld()->GetTimeSeconds() - LastHurt > RegenDelay) Heal(FMath::Min(Room, RegenPerSecond * 0.5f));
}

float UHealthComponent::GetHealthPercent() const
{
	return (MaxHealth > 0.0f) ? (CurrentHealth / MaxHealth) : 0.0f;
}

void UHealthComponent::Heal(float Amount)
{
	if (bDead || Amount <= 0.0f) return;
	const float Previous = CurrentHealth;
	CurrentHealth = FMath::Clamp(CurrentHealth + Amount, 0.0f, MaxHealth);
	const float Delta = CurrentHealth - Previous;
	if (Delta != 0.0f) OnHealthChanged.Broadcast(CurrentHealth, Delta);
}

void UHealthComponent::Revive(float Amount)
{
	bDead = false;
	const float Target = (Amount < 0.0f) ? MaxHealth : Amount;
	const float Previous = CurrentHealth;
	CurrentHealth = FMath::Clamp(Target, 1.0f, MaxHealth);
	OnHealthChanged.Broadcast(CurrentHealth, CurrentHealth - Previous);
}

void UHealthComponent::SetArmour(float Amount)
{
	Armour = FMath::Clamp(Amount, 0.0f, 100.0f);
	OnHealthChanged.Broadcast(CurrentHealth, 0.0f);
}

void UHealthComponent::HandleTakeAnyDamage(AActor* /*DamagedActor*/, float Damage,
	const UDamageType* /*DamageType*/, AController* /*InstigatedBy*/, AActor* /*DamageCauser*/)
{
	if (bDead || bInvulnerable || Damage <= 0.0f) return;
	LastHurt = GetWorld()->GetTimeSeconds();
	const float Previous = CurrentHealth;
	const float Stopped = FMath::Min(Armour, Damage * 0.65f);
	Armour -= Stopped;
	CurrentHealth = FMath::Clamp(CurrentHealth - (Damage - Stopped), 0.0f, MaxHealth);
	OnHealthChanged.Broadcast(CurrentHealth, CurrentHealth - Previous);
	if (CurrentHealth <= 0.0f)
	{
		bDead = true;
		OnDeath.Broadcast();
	}
}
