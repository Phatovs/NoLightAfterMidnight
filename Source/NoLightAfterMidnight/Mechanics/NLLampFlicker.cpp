#include "NLLampFlicker.h"
#include "Components/LightComponent.h"
#include "EngineUtils.h"

ANLLampFlicker::ANLLampFlicker()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ANLLampFlicker::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(LampTag)) continue;
		TInlineComponentArray<ULightComponent*> Lights(*It);
		for (ULightComponent* L : Lights)
		{
			FLamp& Lamp = Lamps.AddDefaulted_GetRef();
			Lamp.Light = L;
			Lamp.Base = L->Intensity;
			Lamp.Stutter.Interval = Interval;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NLLampFlicker: %d lamps"), Lamps.Num());
}

void ANLLampFlicker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	for (FLamp& Lamp : Lamps)
	{
		ULightComponent* L = Lamp.Light.Get();
		if (!L) continue;
		const float Level = FMath::Max(Lamp.Stutter.Update(Now), MinLevel);
		if (Level == Lamp.Last) continue;
		Lamp.Last = Level;
		L->SetIntensity(Lamp.Base * Level);
	}
}
