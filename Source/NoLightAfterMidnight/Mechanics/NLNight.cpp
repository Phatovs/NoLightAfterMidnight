#include "NLNight.h"
#include "NLWeatherDirector.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"

// Değerler Scripts/nl_mainlevel_atmosfer.py (ATM) ile aynı
bool NLNight::Ensure(UWorld* World)
{
	if (!World) return false;

	// Sabit pozlamalı sınırsız bir PostProcess varsa level'in ışığı bilerek kurulmuştur
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (It->bEnabled && It->bUnbound && It->Settings.bOverride_AutoExposureMethod && It->Settings.AutoExposureMethod == AEM_Manual) return false;
	}
	TArray<UDirectionalLightComponent*> Suns;
	float Brightest = 0.f;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (!L || !L->IsVisible()) continue;
		Suns.Add(L);
		Brightest = FMath::Max(Brightest, L->Intensity);
	}
	if (Brightest <= 2.f) return false;

	// Tek, soluk ay kalır
	for (int32 i = 0; i < Suns.Num(); ++i)
	{
		Suns[i]->SetMobility(EComponentMobility::Movable);
		Suns[i]->SetAtmosphereSunLight(false);
		Suns[i]->SetIntensity(i == 0 ? 0.65f : 0.f);
		Suns[i]->SetLightColor(FColor(140, 160, 205));
		Suns[i]->SetUseTemperature(false);
		Suns[i]->SetVolumetricScatteringIntensity(0.25f);
	}
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* S = It->GetLightComponent())
		{
			S->SetMobility(EComponentMobility::Movable);
			S->SetIntensity(1.f);
			S->SetRealTimeCaptureEnabled(true);
		}
	}

	AExponentialHeightFog* Fog = TActorIterator<AExponentialHeightFog>(World) ? *TActorIterator<AExponentialHeightFog>(World) : nullptr;
	if (!Fog) Fog = World->SpawnActor<AExponentialHeightFog>();
	if (UExponentialHeightFogComponent* F = Fog ? Fog->GetComponent() : nullptr)
	{
		F->SetFogDensity(FMath::Max(F->FogDensity, 0.06f));
		F->SetFogInscatteringColor(FLinearColor(0.014f, 0.0172f, 0.023f));
		F->SetDirectionalInscatteringColor(FLinearColor::Black);
	}

	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	if (APostProcessVolume* V = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, P))
	{
		V->bUnbound = true;
		V->Priority = 1000.f;
		FPostProcessSettings& S = V->Settings;
		S.bOverride_AutoExposureMethod = true;                      S.AutoExposureMethod = AEM_Manual;
		S.bOverride_AutoExposureApplyPhysicalCameraExposure = true; S.AutoExposureApplyPhysicalCameraExposure = false;
		S.bOverride_AutoExposureBias = true;                        S.AutoExposureBias = 1.8f;
		S.bOverride_FilmGrainIntensity = true;                      S.FilmGrainIntensity = 0.3f;
		S.bOverride_VignetteIntensity = true;                       S.VignetteIntensity = 0.6f;
		S.bOverride_ColorSaturation = true;                         S.ColorSaturation = FVector4(0.74f, 0.74f, 0.74f, 1.f);
		S.bOverride_ColorContrast = true;                           S.ColorContrast = FVector4(1.08f, 1.08f, 1.08f, 1.f);
		S.bOverride_ColorGain = true;                               S.ColorGain = FVector4(0.94f, 0.98f, 1.05f, 1.f);
	}

	// Yağmur da her gece
	for (TActorIterator<ANLWeatherDirector> It(World); It; ++It) It->RainyDays = { 1, 2, 3, 4, 5, 6, 7 };

	UE_LOG(LogTemp, Warning, TEXT("NLNight: %s was lit as daytime (%.1f lux), switched to night"), *World->GetMapName(), Brightest);
	return true;
}
