#include "NLLampFlicker.h"
#include "NLDread.h"
#include "NLMotherHouse.h"
#include "Components/LocalLightComponent.h"
#include "Engine/Light.h"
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
			AddLamp(L, true);
		}
	}
	// Evin içindeki öbür lambalar da şebekeye bağlı; kendi kendilerine teklemezler
	for (TActorIterator<ANLMotherHouse> House(GetWorld()); House; ++House)
	{
		for (TActorIterator<ALight> It(GetWorld()); It; ++It)
		{
			ULightComponent* L = It->GetLightComponent();
			if (!L || !L->IsA<ULocalLightComponent>() || L->Mobility != EComponentMobility::Movable || !House->IsInsideHouse(It->GetActorLocation())) continue;
			if (!Lamps.ContainsByPredicate([L](const FLamp& X) { return X.Light == L; })) AddLamp(L, false);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NLLampFlicker: %d lamps"), Lamps.Num());
}

void ANLLampFlicker::AddLamp(ULightComponent* L, bool bStutter)
{
	FLamp& Lamp = Lamps.AddDefaulted_GetRef();
	Lamp.Light = L;
	Lamp.Base = L->Intensity;
	Lamp.Stutter.Interval = Interval;
	Lamp.bStutter = bStutter;
}

void ANLLampFlicker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Now = GetWorld()->GetTimeSeconds();
	const UNLDreadSubsystem* Dread = UNLDreadSubsystem::Get(this);
	const float Grid = Dread ? Dread->GetLampLevel() : 1.f;
	for (FLamp& Lamp : Lamps)
	{
		ULightComponent* L = Lamp.Light.Get();
		if (!L) continue;
		const float Level = (Lamp.bStutter ? FMath::Max(Lamp.Stutter.Update(Now), MinLevel) : 1.f) * Grid;
		if (Level == Lamp.Last) continue;
		Lamp.Last = Level;
		L->SetIntensity(Lamp.Base * Level);
	}
}
