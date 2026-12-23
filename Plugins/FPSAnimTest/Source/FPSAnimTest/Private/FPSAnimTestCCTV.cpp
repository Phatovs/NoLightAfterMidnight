#include "FPSAnimTestCCTV.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

AFPSAnimTestCCTVCamera::AFPSAnimTestCCTVCamera()
{
	PrimaryActorTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cyl(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	auto Shape = [this](const TCHAR* N, UStaticMesh* M, USceneComponent* P, const FVector& L, const FRotator& R, const FVector& S)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(N);
		C->SetupAttachment(P); C->SetStaticMesh(M); C->SetRelativeLocation(L); C->SetRelativeRotation(R); C->SetRelativeScale3D(S);
		C->SetCollisionProfileName(TEXT("NoCollision")); C->SetCastShadow(false);
		return C;
	};
	Housing = Shape(TEXT("Housing"), Cube.Object, Root, FVector(-14.f, 0, 0), FRotator::ZeroRotator, FVector(0.30f, 0.14f, 0.13f));
	Lens = Shape(TEXT("Lens"), Cyl.Object, Root, FVector(2.f, 0, 0), FRotator(-90.f, 0, 0), FVector(0.08f, 0.08f, 0.04f));

	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(Root);
	Capture->SetRelativeLocation(FVector(6.f, 0, 0));
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	// cheap security-camera look: desaturated, a little grain, vignette, no motion blur
	FPostProcessSettings& PP = Capture->PostProcessSettings;
	PP.bOverride_ColorSaturation = true; PP.ColorSaturation = FVector4(0.25f, 0.25f, 0.25f, 1.f);
	PP.bOverride_ColorContrast = true; PP.ColorContrast = FVector4(1.15f, 1.15f, 1.15f, 1.f);
	PP.bOverride_ColorGain = true; PP.ColorGain = FVector4(0.9f, 1.05f, 0.95f, 1.f);
	PP.bOverride_VignetteIntensity = true; PP.VignetteIntensity = 0.7f;
	PP.bOverride_MotionBlurAmount = true; PP.MotionBlurAmount = 0.f;
	PP.bOverride_AutoExposureMethod = true; PP.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	PP.bOverride_AutoExposureBias = true; PP.AutoExposureBias = 10.5f;   // night camera gain (image intensifier feel)
	PP.bOverride_BloomIntensity = true; PP.BloomIntensity = 0.6f;

	LightAim = CreateDefaultSubobject<USceneComponent>(TEXT("LightAim"));
	LightAim->SetupAttachment(Root);
	LightAim->SetRelativeLocation(FVector(-10.f, 0.f, 30.f));
	LightBody = Shape(TEXT("LightBody"), Cube.Object, LightAim, FVector(-8.f, 0, 0), FRotator::ZeroRotator, FVector(0.18f, 0.32f, 0.22f));
	DefenseLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("DefenseLight"));
	DefenseLight->SetupAttachment(LightAim);
	DefenseLight->SetRelativeLocation(FVector(4.f, 0, 0));
	DefenseLight->SetIntensityUnits(ELightUnits::Lumens);
	DefenseLight->SetIntensity(7000.f);
	DefenseLight->SetInnerConeAngle(14.f);
	DefenseLight->SetOuterConeAngle(26.f);
	DefenseLight->SetAttenuationRadius(3200.f);
	DefenseLight->SetLightColor(FLinearColor(0.92f, 0.96f, 1.f));
	DefenseLight->SetCastShadows(true);
	DefenseLight->SetVisibility(false);
	NightIlluminator = CreateDefaultSubobject<USpotLightComponent>(TEXT("NightIlluminator"));
	NightIlluminator->SetupAttachment(Root);
	NightIlluminator->SetRelativeLocation(FVector(8.f, 0, -8.f));
	NightIlluminator->SetIntensityUnits(ELightUnits::Lumens);
	NightIlluminator->SetIntensity(1800.f);
	NightIlluminator->SetInnerConeAngle(20.f);
	NightIlluminator->SetOuterConeAngle(42.f);
	NightIlluminator->SetAttenuationRadius(2400.f);
	NightIlluminator->SetLightColor(FLinearColor(0.75f, 0.85f, 1.f));
	NightIlluminator->SetCastShadows(false);
	RecLed = CreateDefaultSubobject<UPointLightComponent>(TEXT("RecLed"));
	RecLed->SetupAttachment(Root);
	RecLed->SetRelativeLocation(FVector(3.f, 6.f, 5.f));
	RecLed->SetIntensityUnits(ELightUnits::Lumens);
	RecLed->SetIntensity(2.f);
	RecLed->SetAttenuationRadius(30.f);
	RecLed->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));
	RecLed->SetCastShadows(false);
}

void AFPSAnimTestCCTVCamera::BeginPlay()
{
	Super::BeginPlay();
	RenderTarget = NewObject<UTextureRenderTarget2D>(this);
	RenderTarget->RenderTargetFormat = RTF_RGBA8;
	RenderTarget->ClearColor = FLinearColor::Black;
	RenderTarget->InitAutoFormat(768, 432);
	RenderTarget->UpdateResourceImmediate(true);
	Capture->TextureTarget = RenderTarget;
	Capture->FOVAngle = CaptureFOV;
	Capture->CaptureScene();      // one frame so the picture is never empty
}

void AFPSAnimTestCCTVCamera::SetViewed(bool bOn)
{
	bViewed = bOn;
	Capture->bCaptureEveryFrame = bOn;   // only the camera on screen renders every frame
	if (bOn) Capture->CaptureScene();
}

void AFPSAnimTestCCTVCamera::SetDefenseLight(bool bOn)
{
	if (bOn && !bLightOn) LightOnSince = GetWorld()->GetTimeSeconds();
	bLightOn = bOn;
	DefenseLight->SetVisibility(bOn);
}

float AFPSAnimTestCCTVCamera::LightOnTime() const
{
	return bLightOn ? (float)(GetWorld()->GetTimeSeconds() - LightOnSince) : 0.f;
}

bool AFPSAnimTestCCTVCamera::CanSee(const FVector& P) const
{
	const FVector O = Capture->GetComponentLocation();
	const FVector D = P - O;
	const float Dist = D.Size();
	if (Dist > 4000.f || Dist < 1.f) return false;
	// horizontal half FOV with a margin, vertical half FOV of the 16:9 picture
	const FVector L = Capture->GetComponentTransform().InverseTransformVectorNoScale(D / Dist);
	if (L.X <= 0.f) return false;
	const float HalfH = FMath::DegreesToRadians(CaptureFOV * 0.5f) * 0.92f;
	const float HalfV = FMath::Atan(FMath::Tan(FMath::DegreesToRadians(CaptureFOV * 0.5f)) * 9.f / 16.f) * 0.92f;
	if (FMath::Abs(FMath::Atan2(L.Y, L.X)) > HalfH || FMath::Abs(FMath::Atan2(L.Z, L.X)) > HalfV) return false;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CCTVSee), false, this);
	return !GetWorld()->LineTraceSingleByChannel(Hit, O + D / Dist * 30.f, P, ECC_Visibility, Q);
}

bool AFPSAnimTestCCTVCamera::IsInLight(const FVector& P) const
{
	if (!bLightOn) return false;
	const FVector O = DefenseLight->GetComponentLocation();
	const FVector D = P - O;
	const float Dist = D.Size();
	if (Dist > LightRange || Dist < 1.f) return false;
	if (FVector::DotProduct(DefenseLight->GetForwardVector(), D / Dist) < FMath::Cos(FMath::DegreesToRadians(LightHalfAngle))) return false;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CCTVLight), false, this);
	return !GetWorld()->LineTraceSingleByChannel(Hit, O + D / Dist * 20.f, P, ECC_Visibility, Q);
}
