// Copyright Fortitudo Studio. All Rights Reserved.

#include "RANDAudio.h"
#include "RANDAmbientSoundManager.h"
#include "RANDCharacter.h"
#include "RANDCharacter_NPC.h"
#include "RANDGameMode.h"
#include "RANDHUD.h"
#include "RANDOptions.h"
#include "RANDRadioComponent.h"
#include "RANDTraffic.h"
#include "RANDVehicle.h"
#include "RANDWeatherComponent.h"
#include "WantedComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"

// --- Mixer --------------------------------------------------------------------

namespace
{
	constexpr float SynthTau = 6.2831853f;
	float SynthSin(double Cycles) { return FMath::Sin(static_cast<float>(FMath::Frac(Cycles)) * SynthTau); }
	float SynthNote(float Semitones) { return 440.0f * FMath::Pow(2.0f, (Semitones - 69.0f) / 12.0f); }
	/** One-pole low-pass coefficient. */
	float SynthPole(float Freq, float Rate) { return 1.0f - FMath::Exp(-SynthTau * Freq / Rate); }
}

float FRANDMixer::FBand::Step(float In, float Freq, float Damp, float Rate)
{
	const float F = 2.0f * FMath::Sin(PI * FMath::Min(Freq, Rate * 0.2f) / Rate);
	Low += F * Band;
	Band += F * (In - Low - Damp * Band);
	return Band;
}

void FRANDMixer::Reset(float InRate) { Rate = InRate; }

float FRANDMixer::Noise()
{
	Seed ^= Seed << 13;
	Seed ^= Seed >> 17;
	Seed ^= Seed << 5;
	return static_cast<int32>(Seed) / 2147483648.0f;
}

void FRANDMixer::Start(ERANDSound Kind, float Gain)
{
	FVoice* Free = &Voices[0];
	for (FVoice& V : Voices)
	{
		if (V.T < 0.0f) { Free = &V; break; }
		if (V.T > Free->T) Free = &V; // the oldest gives way
	}
	*Free = FVoice();
	Free->Kind = Kind;
	Free->T = 0.0f;
	Free->Gain = Gain;
}

float FRANDMixer::PlayVoice(FVoice& V)
{
	const float T = V.T;
	V.T += 1.0f / Rate;
	auto Decay = [T](float Seconds) { return FMath::Exp(-T / Seconds); };
	auto Tone = [T](float Freq) { return FMath::Sin(SynthTau * FMath::Frac(Freq * T)); };
	auto Muffled = [&](float Freq) { V.Low += SynthPole(Freq, Rate) * (Noise() - V.Low); return V.Low; };
	auto Notes = [&](std::initializer_list<float> Semis, float Gap, float Length)
	{
		float Sum = 0.0f;
		int32 i = 0;
		for (const float S : Semis)
		{
			const float Since = T - Gap * i++;
			if (Since < 0.0f) continue;
			const float F = SynthNote(S);
			Sum += (FMath::Sin(SynthTau * FMath::Frac(F * Since)) + 0.3f * FMath::Sin(SynthTau * FMath::Frac(2.0f * F * Since))) * FMath::Exp(-Since / Length) * FMath::Min(1.0f, Since * 400.0f);
		}
		return Sum;
	};

	float Out = 0.0f, Ends = 0.5f;
	switch (V.Kind)
	{
	case ERANDSound::Crash:
		// The thump you feel, the sheet metal, then the glass landing.
		Out = Tone(52.0f - 14.0f * FMath::Min(T, 1.0f)) * Decay(0.16f) * 1.1f + Muffled(2600.0f) * Decay(0.2f) * 2.2f
			+ (Tone(523.0f) + 0.8f * Tone(1187.0f) + 0.6f * Tone(1733.0f)) * Decay(0.13f) * 0.22f;
		if (T > 0.12f) Out += Noise() * FMath::Pow(FMath::Abs(SynthSin(T * 17.3f) * SynthSin(T * 29.1f)), 6.0f) * Decay(0.4f) * 0.5f;
		Ends = 2.0f;
		break;
	case ERANDSound::Gun:
		Out = Noise() * Decay(0.018f) * 1.2f + Muffled(1100.0f) * Decay(0.16f) * 2.0f + Tone(85.0f) * Decay(0.05f);
		Ends = 1.0f;
		break;
	case ERANDSound::GunSmall:
		Out = Noise() * Decay(0.011f) * 1.0f + Muffled(1700.0f) * Decay(0.075f) * 1.7f + Tone(120.0f) * Decay(0.03f) * 0.7f;
		Ends = 0.5f;
		break;
	case ERANDSound::GunShotgun:
		Out = Noise() * Decay(0.03f) * 1.1f + Muffled(620.0f) * Decay(0.30f) * 3.4f + Tone(58.0f - 12.0f * T) * Decay(0.12f) * 1.2f;
		// The pump: back, and forward.
		if (T > 0.42f) Out += Noise() * (FMath::Exp(-(T - 0.42f) / 0.02f) + (T > 0.58f ? FMath::Exp(-(T - 0.58f) / 0.016f) : 0.0f)) * 0.30f;
		Ends = 1.5f;
		break;
	case ERANDSound::GunRifle:
		Out = Noise() * Decay(0.014f) * 1.5f + Muffled(1350.0f) * Decay(0.14f) * 2.2f + Tone(74.0f) * Decay(0.07f) * 1.1f + Muffled(500.0f) * Decay(0.4f) * 0.4f;
		Ends = 1.2f;
		break;
	case ERANDSound::GunClick:
		Out = (Noise() * 0.5f + Tone(2300.0f) * 0.4f) * Decay(0.006f);
		Ends = 0.1f;
		break;
	case ERANDSound::GunReload:
		Out = (Noise() * 0.5f + Tone(1500.0f) * 0.25f) * Decay(0.012f) * 0.7f;
		if (T > 0.16f) Out += (Noise() * 0.6f + Tone(980.0f) * 0.3f) * FMath::Exp(-(T - 0.16f) / 0.018f) * 0.7f;
		Ends = 0.4f;
		break;
	case ERANDSound::Steel:
		Out = (Tone(1420.0f) + 0.7f * Tone(2310.0f) + 0.5f * Tone(3870.0f)) * Decay(0.22f) * 0.16f + Noise() * Decay(0.006f) * 0.5f;
		Ends = 1.2f;
		break;
	case ERANDSound::Whizz:
		// One that missed: the crack, and what it does to the air going past.
		Out = Noise() * Decay(0.004f) * 0.9f + (Muffled(5200.0f - 9000.0f * FMath::Min(T, 0.4f)) * 0.7f + Tone(2100.0f - 3600.0f * FMath::Min(T, 0.3f)) * 0.10f) * FMath::Min(1.0f, T * 90.0f) * Decay(0.07f);
		Ends = 0.4f;
		break;
	case ERANDSound::Punch:
		Out = Muffled(700.0f) * Decay(0.05f) * 2.2f + Tone(95.0f) * Decay(0.05f) * 0.7f;
		break;
	case ERANDSound::Step:
		Out = Muffled(850.0f) * Decay(0.022f) * 1.1f;
		Ends = 0.15f;
		break;
	case ERANDSound::Door:
		Out = Muffled(420.0f) * Decay(0.06f) * 3.0f + Tone(110.0f) * Decay(0.04f) * 0.5f;
		break;
	case ERANDSound::Phone: Out = Notes({ 81.0f, 88.0f }, 0.11f, 0.12f) * 0.3f; Ends = 1.0f; break;
	case ERANDSound::Cash: Out = Notes({ 91.0f, 95.0f }, 0.07f, 0.09f) * 0.22f; break;
	case ERANDSound::Good: Out = Notes({ 62.0f, 66.0f, 69.0f, 74.0f }, 0.13f, 0.55f) * 0.2f; Ends = 3.0f; break;
	case ERANDSound::Bad: Out = Notes({ 50.0f, 49.0f, 43.0f }, 0.22f, 0.5f) * 0.3f; Ends = 3.0f; break;
	case ERANDSound::Horn:
	{
		const float Env = FMath::Min(T * 60.0f, 1.0f) * FMath::Clamp((0.42f - T) * 30.0f, 0.0f, 1.0f);
		Out = FMath::Tanh(2.5f * (Tone(392.0f) + Tone(494.0f))) * 0.4f * Env;
		break;
	}
	case ERANDSound::Thunder:
		Out = Muffled(140.0f) * 7.0f * FMath::Min(T * 3.0f, 1.0f) * Decay(1.4f) * (0.7f + 0.3f * SynthSin(T * 3.7f));
		Ends = 6.0f;
		break;
	}
	if (V.T > Ends) V.T = -1.0f;
	return Out * V.Gain;
}

float FRANDMixer::PlayRadio(int32 Station)
{
	// Four stations, each a bar of music that never quite repeats: chords by the bar, a tune by dice.
	MusicClock += 1.0 / Rate;
	if (Station == 3)
	{
		// Talk: a buzz through two moving formants. You can hear that it is an argument, not what about.
		Syllable -= 1.0f / Rate;
		if (Syllable <= 0.0f)
		{
			Syllable = 0.09f + 0.12f * FMath::Abs(Noise());
			SyllableGain = Noise() > -0.6f ? 0.5f + 0.5f * FMath::Abs(Noise()) : 0.0f;
			VowelFreqA = 320.0f + 480.0f * FMath::Abs(Noise());
			VowelFreqB = 950.0f + 1300.0f * FMath::Abs(Noise());
			BuzzPitch = (FMath::Fmod(MusicClock, 14.0) < 8.0 ? 108.0f : 176.0f) * (1.0f + 0.12f * Noise());
		}
		Murmur += SynthPole(18.0f, Rate) * (SyllableGain - Murmur);
		BuzzPhase += BuzzPitch / Rate;
		const float Buzz = 1.0f - 2.0f * static_cast<float>(FMath::Frac(BuzzPhase)) + 0.15f * Noise();
		return (VowelA.Step(Buzz, VowelFreqA, 0.18f, Rate) + 0.6f * VowelB.Step(Buzz, VowelFreqB, 0.14f, Rate)) * Murmur * 0.35f;
	}

	static const float Tempo[] = { 118.0f, 113.0f, 104.0f };
	static const int32 BeatsPerBar[] = { 4, 4, 3 };
	static const float Chords[3][4][3] = {
		{ { 60, 64, 67 }, { 55, 59, 62 }, { 57, 60, 64 }, { 53, 57, 60 } },   // pop
		{ { 57, 60, 64 }, { 53, 57, 60 }, { 50, 53, 57 }, { 52, 55, 59 } },   // amapiano
		{ { 55, 59, 62 }, { 60, 64, 67 }, { 62, 66, 69 }, { 55, 59, 62 } } }; // waltz

	const double Beats = MusicClock * Tempo[Station] / 60.0;
	const int32 Bar = FMath::FloorToInt32(Beats / BeatsPerBar[Station]);
	const float InBar = static_cast<float>(Beats - static_cast<double>(Bar) * BeatsPerBar[Station]);
	const int32 Sixteenth = FMath::FloorToInt32(InBar * 4.0f);
	const float BeatSeconds = 60.0f / Tempo[Station];
	const float SinceBeat = FMath::Frac(InBar) * BeatSeconds;
	const float Since16 = FMath::Frac(InBar * 4.0f) * BeatSeconds * 0.25f;
	const float* Chord = Chords[Station][Bar & 3];
	const uint32 Dice = HashCombine(GetTypeHash(Bar * 16 + Sixteenth), 0x9E3779B9u);
	const float T = static_cast<float>(FMath::Fmod(MusicClock, 64.0));

	float Out = 0.0f;
	for (int32 i = 0; i < 3; ++i) Out += FMath::Sin(SynthTau * FMath::Frac(SynthNote(Chord[i]) * T)) * 0.07f;
	if (Station == 2) Out *= 1.0f + 0.35f * SynthSin(MusicClock * 5.5); // concertina

	if (Station == 1)
	{
		// Shaker on every sixteenth, log drum where the kick would be too polite.
		Out += Noise() * FMath::Exp(-Since16 / 0.012f) * (Sixteenth % 4 == 2 ? 0.16f : 0.07f);
		static const bool LogDrum[16] = { 1,0,0,1, 0,0,1,0, 0,1,0,1, 0,0,1,0 };
		if (LogDrum[Sixteenth & 15]) Out += FMath::Tanh(3.0f * FMath::Sin(SynthTau * SynthNote(Chord[0] - 24.0f + (Dice % 3 == 0 ? 7.0f : 0.0f)) * Since16 * (1.0f + 0.5f * FMath::Exp(-Since16 / 0.02f)))) * FMath::Exp(-Since16 / 0.12f) * 0.34f;
		if (FMath::FloorToInt32(InBar) % 1 == 0) Out += FMath::Sin(SynthTau * 52.0f * SinceBeat * (1.0f + FMath::Exp(-SinceBeat / 0.02f))) * FMath::Exp(-SinceBeat / 0.1f) * 0.25f;
	}
	else if (Station == 0)
	{
		Out += FMath::Sin(SynthTau * 55.0f * SinceBeat * (1.0f + FMath::Exp(-SinceBeat / 0.02f))) * FMath::Exp(-SinceBeat / 0.1f) * 0.32f;
		if (FMath::FloorToInt32(InBar) & 1) Out += Noise() * FMath::Exp(-SinceBeat / 0.07f) * 0.16f;
		Out += FMath::Sin(SynthTau * FMath::Frac(SynthNote(Chord[0] - 24.0f) * T)) * 0.16f;
	}
	else
	{
		if (InBar < 1.0f) Out += FMath::Sin(SynthTau * FMath::Frac(SynthNote(Chord[0] - 24.0f) * T)) * FMath::Exp(-SinceBeat / 0.25f) * 0.3f;
		else Out += Noise() * FMath::Exp(-SinceBeat / 0.02f) * 0.07f;
	}
	// The tune: a chord note an octave up, on about half the eighths.
	if (Sixteenth % 2 == 0 && (Dice & 3) != 0)
	{
		const float F = SynthNote(Chord[(Dice >> 4) % 3] + 12.0f);
		Out += (FMath::Sin(SynthTau * F * Since16) + 0.4f * FMath::Sin(SynthTau * 2.0f * F * Since16)) * FMath::Exp(-Since16 / 0.09f) * FMath::Min(1.0f, Since16 * 300.0f) * 0.13f;
	}
	return Out;
}

void FRANDMixer::Render(float* Out, int32 Frames, const FRANDSoundState& S)
{
	const float Volume = S.Volume, WantRpm = S.Rpm, WantLoad = S.Load, WantSkid = S.Skid, WantWind = S.Wind, WantPass = S.Passing;
	const float WantRain = S.Rain, WantSiren = S.Siren, WantMusic = S.Music, Crowd = S.Crowd, Traffic = S.Traffic;
	const int32 Station = FMath::Clamp(S.Station.load(), 0, 3);
	const float Glide = SynthPole(9.0f, Rate), RpmGlide = SynthPole(5.0f, Rate);

	for (int32 i = 0; i < Frames; ++i)
	{
		Clock += 1.0 / Rate;
		Rpm += RpmGlide * (WantRpm - Rpm);
		Load += Glide * (WantLoad - Load);
		Skid += Glide * (WantSkid - Skid);
		Wind += Glide * (WantWind - Wind);
		Passing += Glide * (WantPass - Passing);
		Rain += Glide * 0.2f * (WantRain - Rain);
		Siren += Glide * 0.2f * (WantSiren - Siren);
		Music += Glide * (WantMusic - Music);
		float Mix = 0.0f;

		if (Rpm > 50.0f)
		{
			// Six cylinders fire three times a turn, four twice, ten five times; the half orders under that are the growl.
			const float Beat = S.Beat;
			EnginePhase += Rpm / 60.0 * Beat / Rate;
			// The turbo whistles over it.
			SpoolNow += Glide * 0.4f * (S.Spool - SpoolNow);
			SpoolPhase += (1900.0 + 5200.0 * SpoolNow) / Rate;
			Mix += SynthSin(SpoolPhase) * SpoolNow * SpoolNow * 0.016f;
			float Wave = 0.0f;
			for (int32 k = 1; k <= 6; ++k) Wave += SynthSin(EnginePhase * k) / (0.6f + 0.55f * k);
			Wave += 0.55f * SynthSin(EnginePhase * 0.5) + 0.35f * SynthSin(EnginePhase * 1.5 + 0.2) + Noise() * (0.10f + 0.25f * Load);
			EngineLow += SynthPole(260.0f + Rpm * 0.16f + Load * 1500.0f, Rate) * (FMath::Tanh(Wave * (0.7f + Load)) - EngineLow);
			Mix += EngineLow * (0.13f + 0.17f * Load + Rpm / 60000.0f) * FMath::Min(1.0f, Rpm / 600.0f);
		}
		if (Skid > 0.01f) Mix += SkidBand.Step(Noise(), 980.0f + 130.0f * SynthSin(Clock * 6.1), 0.07f, Rate) * Skid * 0.12f;
		if (Wind > 0.01f)
		{
			WindLow += SynthPole(420.0f + 500.0f * Wind, Rate) * (Noise() - WindLow);
			Mix += WindLow * Wind * 0.6f;
		}
		if (Passing > 0.01f)
		{
			PassLow += SynthPole(330.0f, Rate) * (Noise() + 0.8f * SynthSin(Clock * 74.0) - PassLow);
			Mix += PassLow * Passing * 0.5f;
		}

		// The city: a low hum, voices, and somewhere a taxi looking for passengers.
		Brown += SynthPole(130.0f, Rate) * (Noise() - Brown);
		Mix += Brown * (0.25f + 0.5f * Traffic) * (0.85f + 0.15f * SynthSin(Clock * 0.07));
		Mix += CrowdBand.Step(Noise(), 520.0f + 160.0f * SynthSin(Clock * 1.3), 0.7f, Rate) * Crowd * 0.022f * (0.6f + 0.4f * SynthSin(Clock * 2.7) * SynthSin(Clock * 0.9));
		HootAt -= 1.0f / Rate;
		if (HootAt <= 0.0f)
		{
			HootAt = (3.0f + 9.0f * FMath::Abs(Noise())) / FMath::Max(Traffic, 0.15f);
			HootLeft = Noise() > 0.0f ? 0.34f : 0.13f;
			HootTone = 340.0f + 160.0f * FMath::Abs(Noise());
			HootGain = 0.012f + 0.02f * FMath::Abs(Noise());
		}
		if (HootLeft > 0.0f)
		{
			HootLeft -= 1.0f / Rate;
			HootPhase += HootTone / Rate;
			const bool bGap = HootLeft > 0.15f && HootLeft < 0.21f; // beep-beep
			if (!bGap) Mix += (SynthSin(HootPhase) + SynthSin(HootPhase * 1.26) + 0.4f * SynthSin(HootPhase * 3.0)) * HootGain * FMath::Min(1.0f, HootLeft * 80.0f);
		}
		if (Rain > 0.01f)
		{
			const float N = Noise();
			RainLow += SynthPole(1400.0f, Rate) * (N - RainLow);
			Mix += (N - RainLow) * Rain * 0.075f + RainLow * Rain * 0.05f;
		}
		if (Siren > 0.005f)
		{
			SirenPhase += (930.0 + 370.0 * SynthSin(Clock * 0.23)) / Rate;
			Mix += FMath::Tanh(2.0f * SynthSin(SirenPhase)) * Siren * 0.14f;
		}
		if (Music > 0.01f)
		{
			// Through door speakers.
			const float Raw = PlayRadio(Station) * Music;
			RadioLow += SynthPole(4800.0f, Rate) * (Raw - RadioLow);
			RadioHigh += SynthPole(90.0f, Rate) * (RadioLow - RadioHigh);
			Mix += (RadioLow - RadioHigh) * 0.8f;
		}
		for (FVoice& V : Voices) if (V.T >= 0.0f) Mix += PlayVoice(V) * 0.6f;
		Out[i] = FMath::Tanh(Mix * Volume * 1.3f) * 0.9f;
	}
}

// --- Component ----------------------------------------------------------------

URANDAudio::URANDAudio(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = true; // the volume setting is changed in a paused menu
	NumChannels = 1;
	bAllowSpatialization = false;
	bIsUISound = true;
	bAlwaysPlay = true;
}

URANDAudio* URANDAudio::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const ARANDGameMode* GM = World ? World->GetAuthGameMode<ARANDGameMode>() : nullptr;
	return GM ? GM->GetAudio() : nullptr;
}

void URANDAudio::Play(const UObject* WorldContext, ERANDSound Kind, float Gain)
{
	if (URANDAudio* Audio = Get(WorldContext)) Audio->Cues.Enqueue({ Kind, Gain });
}

void URANDAudio::Play(const UObject* WorldContext, ERANDSound Kind, const FVector& Where, float Gain)
{
	const APlayerController* PC = WorldContext && WorldContext->GetWorld() ? WorldContext->GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	const float Far = FMath::Max(0.0f, FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), Where) - 500.0f) / 1000.0f;
	const float Heard = Gain / (1.0f + Far * Far * 0.6f + Far * 0.5f);
	if (Heard > 0.02f) Play(WorldContext, Kind, Heard);
}

bool URANDAudio::Init(int32& SampleRate)
{
	NumChannels = 1;
	Mixer.Reset(SampleRate);
	return true;
}

int32 URANDAudio::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	FCue Cue;
	while (Cues.Dequeue(Cue)) Mixer.Start(Cue.Kind, Cue.Gain);
	Mixer.Render(OutAudio, NumSamples, State);
	return NumSamples;
}

void URANDAudio::BeginPlay()
{
	Super::BeginPlay();
	State.Volume = FRANDOptions::Get().Volume;
	Start();
}

void URANDAudio::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const UWorld* World = GetWorld();
	State.Volume = FRANDOptions::Get().Volume;
	if (World->IsPaused())
	{
		// Only the city murmurs on behind a menu.
		State.Rpm = State.Load = State.Skid = State.Wind = State.Passing = State.Siren = State.Music = 0.0f;
		SlowIn = 0.0f;
		return;
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const ARANDCharacter* Player = ARANDCharacter::Get(this);
	const ARANDGameMode* GM = World->GetAuthGameMode<ARANDGameMode>();
	if (!PC || !Player || !GM) return;

	const ARANDVehicle* Car = Player->GetVehicle();
	State.Rpm = Car ? Car->GetEngineRpm() : 0.0f;
	State.Load = Car ? Car->GetEngineLoad() : 0.0f;
	State.Beat = Car ? Car->GetBeat() : 3.0f;
	State.Spool = Car ? FMath::Max(0.0f, Car->GetSpool()) : 0.0f;
	State.Skid = Car ? Car->GetTyreSlip() : 0.0f;
	State.Wind = Car ? FMath::Clamp(Car->GetSpeedKmh() / 160.0f, 0.0f, 1.0f) : 0.0f;
	const URANDRadioComponent* Radio = Car ? Car->GetRadioComponent() : nullptr;
	State.Music = Radio && Radio->IsPlaying() ? 0.8f : 0.0f;
	if (Radio) State.Station = static_cast<int32>(Radio->GetStation());

	// A footfall every so many centimetres, whatever the pace.
	const UCharacterMovementComponent* Legs = Player->GetCharacterMovement();
	if (!Car && Legs && Legs->IsMovingOnGround())
	{
		const float Pace = Player->GetVelocity().Size2D();
		Walked += Pace * DeltaTime;
		if (Walked > (Pace > 350.0f ? 165.0f : 95.0f))
		{
			Walked = 0.0f;
			Play(this, ERANDSound::Step, Pace > 350.0f ? 0.32f : 0.18f);
		}
	}

	SlowIn -= DeltaTime;
	if (SlowIn > 0.0f) return;
	SlowIn = 0.15f;
	const FVector Ears = PC->PlayerCameraManager->GetCameraLocation();
	const float Inside = Car ? 0.45f : 1.0f;
	const URANDAmbientSoundManager* Zone = URANDAmbientSoundManager::Get(this);
	const FAmbientProfile Here = Zone ? Zone->GetCurrentProfile() : FAmbientProfile();
	State.Crowd = Here.CrowdDensity * Here.BaseVolume * Inside;
	State.Traffic = Here.TrafficDensity * Here.BaseVolume * Inside;

	float Nearest = 1.e9f;
	for (TActorIterator<ARANDTaxi> It(World); It; ++It) if (It->GetActorTickInterval() >= 0.0f && !It->IsKnockedAway() && !It->ActorHasTag(TEXT("Parked"))) Nearest = FMath::Min(Nearest, FVector::Dist(It->GetActorLocation(), Ears));
	for (TActorIterator<ARANDTrafficCar> It(World); It; ++It) if (!It->bParked) Nearest = FMath::Min(Nearest, FVector::Dist(It->GetActorLocation(), Ears));
	State.Passing = Inside / (1.0f + FMath::Square(Nearest / 900.0f));

	const EWeatherState Sky = GM->GetWeatherComponent()->GetWeather();
	State.Rain = Sky == EWeatherState::Thunderstorm ? 1.0f : Sky == EWeatherState::HeavyRain ? 0.8f : Sky == EWeatherState::LightRain ? 0.35f : 0.0f;

	// The nearest one with its lights on: he hears them coming streets away.
	float Blue = 0.0f;
	for (TActorIterator<ARANDVehicle> It(World); It; ++It)
	{
		if (It->IsSirenOn()) Blue = FMath::Max(Blue, 0.85f / (1.0f + FMath::Square(FVector::Dist(It->GetActorLocation(), Ears) / 3600.0f)));
	}
	State.Siren = Blue * Inside;
}

bool URANDAudio::WriteDemo(const FString& Path)
{
	const int32 Rate = 48000;
	FRANDMixer Mixer;
	FRANDSoundState S;
	Mixer.Reset(Rate);
	TArray<float> Buffer;
	auto Run = [&](float Seconds)
	{
		const int32 N = FMath::RoundToInt32(Seconds * Rate);
		const int32 At = Buffer.AddZeroed(N);
		Mixer.Render(Buffer.GetData() + At, N, S);
	};
	// Two seconds each: city, idle, full throttle, skid at speed, rain, siren, four stations; then one a second: every cue.
	S.Crowd = 0.5f; S.Traffic = 0.8f; Run(2.0f);
	S.Rpm = 900.0f; Run(2.0f);
	S.Rpm = 5500.0f; S.Load = 1.0f; S.Wind = 0.5f; Run(2.0f);
	S.Skid = 1.0f; S.Load = 0.0f; S.Rpm = 3000.0f; Run(2.0f);
	S.Skid = S.Wind = S.Rpm = 0.0f; S.Rain = 1.0f; Run(2.0f);
	S.Rain = 0.0f; S.Siren = 0.8f; Run(2.0f);
	S.Siren = 0.0f; S.Crowd = S.Traffic = 0.1f; S.Music = 0.8f;
	for (int32 i = 0; i < 4; ++i) { S.Station = i; Run(2.0f); }
	S.Music = 0.0f; Run(0.5f);
	for (int32 i = 0; i <= static_cast<int32>(ERANDSound::Whizz); ++i) { Mixer.Start(static_cast<ERANDSound>(i), 1.0f); Run(1.0f); }

	TArray<uint8> File;
	auto Put = [&File](const void* Data, int32 Size) { File.Append(static_cast<const uint8*>(Data), Size); };
	auto Put32 = [&Put](uint32 V) { Put(&V, 4); };
	auto Put16 = [&Put](uint16 V) { Put(&V, 2); };
	const uint32 Bytes = Buffer.Num() * 2;
	Put("RIFF", 4); Put32(36 + Bytes); Put("WAVEfmt ", 8); Put32(16); Put16(1); Put16(1); Put32(Rate); Put32(Rate * 2); Put16(2); Put16(16); Put("data", 4); Put32(Bytes);
	for (const float V : Buffer) Put16(static_cast<uint16>(static_cast<int16>(FMath::Clamp(V, -1.0f, 1.0f) * 32767.0f)));
	return FFileHelper::SaveArrayToFile(File, *Path);
}
