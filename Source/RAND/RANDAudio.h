// Copyright Fortitudo Studio. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "Containers/Queue.h"
#include <atomic>
#include "RANDAudio.generated.h"

enum class ERANDSound : uint8 { Crash, Gun, Punch, Step, Door, Phone, Cash, Good, Bad, Horn, Thunder, GunSmall, GunShotgun, GunRifle, GunClick, GunReload, Steel, Whizz };

/** What the city sounds like this instant. Written by the game, read by the audio thread. */
struct FRANDSoundState
{
	std::atomic<float> Volume{ 0.8f };
	std::atomic<float> Beat{ 3.0f }, Spool{ 0.0f };
	std::atomic<float> Rpm{ 0.0f }, Load{ 0.0f };                 // the car he is in; 0 = none
	std::atomic<float> Skid{ 0.0f }, Wind{ 0.0f }, Passing{ 0.0f };
	std::atomic<float> Crowd{ 0.3f }, Traffic{ 0.5f }, Rain{ 0.0f };
	std::atomic<float> Siren{ 0.0f }, Music{ 0.0f };
	std::atomic<int32> Station{ 0 };
};

/** Every sound in the game, made from sines and noise: there are no audio files. */
class RAND_API FRANDMixer
{
public:
	void Reset(float InRate);
	void Render(float* Out, int32 Frames, const FRANDSoundState& State);
	void Start(ERANDSound Kind, float Gain);

private:
	struct FVoice { ERANDSound Kind = ERANDSound::Step; float T = -1.0f, Gain = 0.0f, Low = 0.0f; double Phase = 0.0; };
	struct FBand { float Low = 0.0f, Band = 0.0f; float Step(float In, float Freq, float Damp, float Rate); };

	float Rate = 48000.0f;
	uint32 Seed = 22222;
	double Clock = 0.0;
	double EnginePhase = 0.0, SirenPhase = 0.0, HootPhase = 0.0, MusicClock = 0.0;
	double SpoolPhase = 0.0;
	float SpoolNow = 0.0f;
	float Rpm = 0.0f, Load = 0.0f, Skid = 0.0f, Wind = 0.0f, Passing = 0.0f, Rain = 0.0f, Siren = 0.0f, Music = 0.0f;
	float EngineLow = 0.0f, WindLow = 0.0f, Brown = 0.0f, PassLow = 0.0f, RainLow = 0.0f, RadioLow = 0.0f, RadioHigh = 0.0f, Murmur = 0.0f;
	float HootAt = 4.0f, HootLeft = 0.0f, HootTone = 400.0f, HootGain = 0.0f;
	FBand SkidBand, CrowdBand, VowelA, VowelB;
	float VowelFreqA = 500.0f, VowelFreqB = 1500.0f, Syllable = 0.0f, SyllableGain = 0.0f, BuzzPitch = 120.0f;
	double BuzzPhase = 0.0;
	FVoice Voices[14];

	float Noise();
	float PlayVoice(FVoice& V);
	float PlayRadio(int32 Station);
};

/** Feeds the mixer from the game: engine speed, tyres, weather, who is after him. */
UCLASS(ClassGroup = "RAND")
class RAND_API URANDAudio : public USynthComponent
{
	GENERATED_BODY()

public:
	URANDAudio(const FObjectInitializer& ObjectInitializer);

	static URANDAudio* Get(const UObject* WorldContext);

	/** A sound with no place, or quieter the further he is from where it happened. */
	static void Play(const UObject* WorldContext, ERANDSound Kind, float Gain = 1.0f);
	static void Play(const UObject* WorldContext, ERANDSound Kind, const FVector& Where, float Gain = 1.0f);

	/** Renders a tour of every sound to a WAV file, so levels can be checked without ears. */
	static bool WriteDemo(const FString& Path);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
	FRANDSoundState State;
	FRANDMixer Mixer;
	struct FCue { ERANDSound Kind; float Gain; };
	TQueue<FCue, EQueueMode::Mpsc> Cues;
	float Walked = 0.0f;
	float SlowIn = 0.0f;
};
