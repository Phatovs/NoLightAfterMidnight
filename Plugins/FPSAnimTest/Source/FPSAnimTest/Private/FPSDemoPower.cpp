#include "FPSDemoPower.h"
#include "FPSAnimTestCCTV.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"

AFPSDemoPower::AFPSDemoPower()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	StatusLamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("StatusLamp"));
	StatusLamp->SetupAttachment(Root);
	StatusLamp->SetIntensityUnits(ELightUnits::Lumens);
	StatusLamp->SetIntensity(25.f);
	StatusLamp->SetAttenuationRadius(90.f);
	StatusLamp->SetCastShadows(false);
	StatusLamp->SetLightColor(FLinearColor(0.2f, 1.f, 0.3f));
}

AFPSDemoPower* AFPSDemoPower::Get(const UObject* WorldContext)
{
	if (!WorldContext || !WorldContext->GetWorld()) return nullptr;
	for (TActorIterator<AFPSDemoPower> It(WorldContext->GetWorld()); It; ++It) return *It;
	return nullptr;
}

void AFPSDemoPower::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("Powered"))) continue;
		TArray<ULightComponent*> Comps; It->GetComponents(Comps);
		for (ULightComponent* L : Comps) Lights.Add({ L, L->IsVisible() });
	}
	NextBreak = FirstBreakdown;
	ApplyPower(true);
}

void AFPSDemoPower::Tick(float Dt)
{
	Super::Tick(Dt);
	if (HasPower())
	{
		Fuel = FMath::Max(0.f, Fuel - FuelPerMinute / 60.f * Dt);
		NextBreak -= Dt;
		if (NextBreak <= 0.f) Break();
	}
	const bool bShould = HasPower();
	if (bShould != bPowered && FlickerT <= 0.f)
	{
		if (!bShould) FlickerT = 0.9f;     // flicker, then out
		else ApplyPower(true);
	}
	if (FlickerT > 0.f)
	{
		FlickerT -= Dt;
		const bool bOnNow = FMath::Fmod(FlickerT * 13.f + FMath::FRand() * 0.6f, 1.f) > 0.45f;
		for (const FLightEntry& E : Lights) if (E.Light.IsValid() && E.bWasVisible) E.Light->SetVisibility(bOnNow);
		if (FlickerT <= 0.f) ApplyPower(false);
	}
}

void AFPSDemoPower::ApplyPower(bool bOn)
{
	bPowered = bOn;
	for (const FLightEntry& E : Lights) if (E.Light.IsValid() && E.bWasVisible) E.Light->SetVisibility(bOn);
	for (TActorIterator<AFPSAnimTestCCTVCamera> It(GetWorld()); It; ++It)
	{
		if (!bOn) It->SetDefenseLight(false);
		It->NightIlluminator->SetVisibility(bOn);
	}
	StatusLamp->SetLightColor(bOn ? FLinearColor(0.2f, 1.f, 0.3f) : FLinearColor(1.f, 0.08f, 0.05f));
}

void AFPSDemoPower::Repair()
{
	bBroken = false;
	NextBreak = FMath::RandRange(BreakdownInterval.X, BreakdownInterval.Y);
}

void AFPSDemoPower::AddFuel(float Amount)
{
	Fuel = FMath::Clamp(Fuel + Amount, 0.f, 100.f);
}

void AFPSDemoPower::Break()
{
	bBroken = true;
}

FString AFPSDemoPower::StatusText() const
{
	const TCHAR* S = bBroken ? TEXT("ARIZALI") : (Fuel <= 0.f ? TEXT("YAKIT BİTTİ") : TEXT("ÇALIŞIYOR"));
	return FString::Printf(TEXT("JENERATÖR: %s   YAKIT: %%%d"), S, FMath::RoundToInt(Fuel));
}
