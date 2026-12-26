#include "NLDread.h"
#include "NLDrowned.h"
#include "NLMother.h"
#include "NLPlayerCharacter.h"
#include "NLPowerSubsystem.h"
#include "NLRunner.h"
#include "NLSaboteur.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

UNLDreadSubsystem* UNLDreadSubsystem::Get(const UObject* Context)
{
	const UWorld* W = Context ? Context->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UNLDreadSubsystem>() : nullptr;
}

void UNLDreadSubsystem::UpdateThreat()
{
	const APawn* P = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	float Best = BIG_NUMBER;
	if (P)
	{
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			const APawn* A = *It;
			if (A == P || A->IsHidden()) continue;
			if (!A->IsA<ANLRunner>() && !A->IsA<ANLDrowned>() && !A->IsA<ANLSaboteur>() && !A->IsA<ANLMother>()) continue;
			Best = FMath::Min(Best, FVector::Dist(A->GetActorLocation(), P->GetActorLocation()));
		}
	}
	Threat = FMath::GetMappedRangeValueClamped(FVector2f(NearDistance, FarDistance), FVector2f(1.f, 0.f), Best);
}

void UNLDreadSubsystem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ThreatTimer -= DeltaSeconds;
	if (ThreatTimer <= 0.f) { ThreatTimer = 0.2f; UpdateThreat(); }

	const UNLPowerSubsystem* Power = GetWorld()->GetSubsystem<UNLPowerSubsystem>();
	if (Power && (Power->GetGenerator() || Power->GetFuseBox()) && !Power->HasPower()) { LampLevel = 0.f; LampBurst = 0.f; return; }
	const float Load = Power ? Power->GetLoad() : 0.f;
	LampBurst = FMath::Max(0.f, LampBurst - DeltaSeconds);
	LampStep -= DeltaSeconds;
	if (LampStep > 0.f) return;
	if (LampBurst > 0.f || Threat > 0.5f)
	{
		LampStep = FMath::FRandRange(0.04f, 0.18f);
		LampLevel = FMath::FRand() < 0.45f ? FMath::FRandRange(0.02f, 0.3f) : FMath::FRandRange(0.6f, 1.f);
		return;
	}
	// Şebeke zorlanıyor: ışık kısılır ve hafifçe dalgalanır
	LampStep = 0.1f;
	LampLevel = Load > 0.6f ? 1.f - (Load - 0.6f) * FMath::FRandRange(0.8f, 1.4f) : 1.f;
}

void UNLDreadSubsystem::Herald(const FVector& Location, float LampSeconds, USoundBase* Sound, float Volume)
{
	UWorld* W = GetWorld();
	if (!Sound)
	{
		if (Sounds.Num() == 0)
		{
			for (const TCHAR* Name : { TEXT("dist_moan"), TEXT("dist_branch_snap"), TEXT("dist_footsteps"), TEXT("dist_whisper"), TEXT("dist_metal_clank") })
			{
				if (USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/NL/%s.%s"), Name, Name))) Sounds.Add(S);
			}
		}
		if (Sounds.Num() > 0)
		{
			int32 i = FMath::RandRange(0, Sounds.Num() - 1);
			if (i == LastSound) i = (i + 1) % Sounds.Num();
			LastSound = i;
			Sound = Sounds[i];
		}
	}
	if (!Attenuation)
	{
		Attenuation = NewObject<USoundAttenuation>(this);
		FSoundAttenuationSettings& A = Attenuation->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(500.f, 0.f, 0.f);
		A.FalloffDistance = 6000.f;
		A.DistanceAlgorithm = EAttenuationDistanceModel::Logarithmic;
	}
	if (Sound) UGameplayStatics::PlaySoundAtLocation(W, Sound, Location, FRotator::ZeroRotator, Volume, FMath::FRandRange(0.9f, 1.05f), 0.f, Attenuation);
	LampBurst = FMath::Max(LampBurst, LampSeconds);
	const APawn* P = UGameplayStatics::GetPlayerPawn(W, 0);
	UE_LOG(LogTemp, Log, TEXT("NLDread: %s from %s, %.0f m away, lamps %.1f s"), *GetNameSafe(Sound), *Location.ToCompactString(), P ? FVector::Dist(P->GetActorLocation(), Location) / 100.f : -1.f, LampSeconds);
}
