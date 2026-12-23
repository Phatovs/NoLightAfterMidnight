#include "NLRepelLamp.h"
#include "NLDefaults.h"
#include "NLDrownedDirector.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

ANLRepelLamp::ANLRepelLamp()
{
	NL_DEFAULT_SOUND(IgniteSound, "light_flash");
	NL_DEFAULT_SOUND(BuzzLoop, "lamp_buzz_loop");
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> CylFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	// Yer tutucu projektör: duvara dik kısa silindir gövde, önünde parlayan cam
	Housing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Housing"));
	Housing->SetupAttachment(Root);
	Housing->SetStaticMesh(CylFinder.Get());
	Housing->SetRelativeLocation(FVector(9.f, 0.f, 0.f));
	Housing->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	Housing->SetRelativeScale3D(FVector(0.32f, 0.32f, 0.18f));
	Housing->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Lens = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lens"));
	Lens->SetupAttachment(Root);
	Lens->SetStaticMesh(CylFinder.Get());
	Lens->SetRelativeLocation(FVector(18.2f, 0.f, 0.f));
	Lens->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	Lens->SetRelativeScale3D(FVector(0.27f, 0.27f, 0.006f));
	Lens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lens->SetCastShadow(false);

	Light = CreateDefaultSubobject<USpotLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(22.f, 0.f, 0.f));
	Light->SetIntensityUnits(ELightUnits::Unitless);
	Light->SetIntensity(0.f);
	Light->SetVisibility(false);
	Light->SetCastShadows(true);
}

void ANLRepelLamp::BeginPlay()
{
	Super::BeginPlay();
	Light->SetAttenuationRadius(Range);
	Light->SetOuterConeAngle(ConeAngle);
	Light->SetInnerConeAngle(ConeAngle * 0.55f);
	Light->SetLightColor(LightColor);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.025f, 0.025f, 0.028f));
		Housing->SetMaterial(0, M);
	}
	if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Environment/Materials/M_NL_Glow.M_NL_Glow")))
	{
		LensMID = UMaterialInstanceDynamic::Create(Glow, this);
		LensMID->SetVectorParameterValue(TEXT("Color"), LightColor);
		Lens->SetMaterial(0, LensMID);
	}
	if (BuzzLoop)
	{
		BuzzAudio = UGameplayStatics::SpawnSoundAttached(BuzzLoop, Root, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, 1.f, 1.f, 0.f, nullptr, nullptr, false);
		if (BuzzAudio) BuzzAudio->Stop();
	}
	SetBrightness(0.f);
}

void ANLRepelLamp::Fire(float Duration)
{
	if (LitRemaining <= 0.f)
	{
		LitElapsed = 0.f;
		bRepelled = false;
		UGameplayStatics::PlaySoundAtLocation(this, IgniteSound, Light->GetComponentLocation());
		if (BuzzAudio) BuzzAudio->Play();
	}
	LitRemaining = FMath::Max(LitRemaining, Duration);
	FadeElapsed = -1.f;
	UE_LOG(LogTemp, Log, TEXT("NLRepelLamp %s: on for %.1f s"), *GetName(), Duration);
}

void ANLRepelLamp::SetBrightness(float Alpha)
{
	Light->SetVisibility(Alpha > 0.001f);
	Light->SetIntensity(PeakIntensity * Alpha);
	if (LensMID) LensMID->SetScalarParameterValue(TEXT("Intensity"), FMath::Lerp(0.05f, 40.f, Alpha));
}

void ANLRepelLamp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (LitRemaining > 0.f)
	{
		LitElapsed += DeltaSeconds;
		LitRemaining -= DeltaSeconds;
		// Yanarken hafif titreme (eski projektör)
		const float Rise = FMath::Clamp(LitElapsed / FMath::Max(RiseTime, 0.01f), 0.f, 1.f);
		SetBrightness(Rise * FMath::FRandRange(0.93f, 1.f));

		if (!bRepelled && LitElapsed >= RepelAfter)
		{
			for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It)
			{
				if (It->RepelByLight(Light->GetComponentLocation(), Light->GetForwardVector(), Range, ConeAngle * 0.9f, this)) bRepelled = true;
			}
		}
		if (LitRemaining <= 0.f)
		{
			FadeElapsed = 0.f;
			if (BuzzAudio) BuzzAudio->Stop();
			UE_LOG(LogTemp, Log, TEXT("NLRepelLamp %s: off"), *GetName());
		}
	}
	else if (FadeElapsed >= 0.f)
	{
		// Söndükten sonra flaman kısa süre kızıl kalır
		FadeElapsed += DeltaSeconds;
		const float A = 1.f - FMath::Clamp(FadeElapsed / FMath::Max(FadeTime, 0.01f), 0.f, 1.f);
		SetBrightness(A * A * 0.6f);
		if (A <= 0.f) FadeElapsed = -1.f;
	}
}
