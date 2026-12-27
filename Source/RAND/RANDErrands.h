// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ARANDCharacter_NPC;

/** What somebody does once they get where they were going. */
enum class ERANDErrand : uint8 { Stroll, Look, Shop, Queue, Talk, Loiter, Beat };

/** Somewhere to go, the way there corner by corner, and what for. */
struct FRANDErrand
{
	ERANDErrand Kind = ERANDErrand::Stroll;
	TArray<FVector> Legs;
	/** Leg i goes over a road: look first. */
	TArray<bool> Crosses;
	/** What to look at on arrival. */
	FVector Face = FVector::ZeroVector;
	float StayMin = 3.0f, StayMax = 6.0f;
	TWeakObjectPtr<ARANDCharacter_NPC> Friend;
};

/**
 * Where people go. Nobody wanders: they walk along the pavements, round the corners and
 * over at the crossings, to a shop, a window, the taxi rank, a friend or the next corner
 * of their beat. Which of those depends on who they are.
 */
namespace RANDErrands
{
	/** Something to do for this one, from where he stands. */
	RAND_API FRANDErrand Next(const ARANDCharacter_NPC& Who, const FVector& Home);
	/** Along the pavement from one point to another, crossing at corners. Inset is how far in from the kerb. */
	RAND_API void Walk(const FVector2D& From, const FVector2D& To, double Inset, TArray<FVector2D>& OutLegs, TArray<bool>& OutCrosses);
	/** Is anything coming that would reach this crossing before he is over it? */
	RAND_API bool IsClear(const UWorld* World, const FVector& From, const FVector& To);
	/** Something for two people to say to each other. bAnswer: the other one's line. */
	RAND_API FString Chat(int32 Which, bool bAnswer);
}
