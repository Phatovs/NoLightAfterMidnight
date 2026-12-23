#include "NLSecurityCamera.h"
#include "NLEnvKit.h"
#include "NLDefaults.h"
#include "NLPowerConsumerComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ArrowComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Camera/PlayerCameraManager.h"

ANLSecurityCamera::ANLSecurityCamera()
{
	// Varsayılan sesler (Content/Audio/NL)
	NL_DEFAULT_SOUND(FlashSound, "light_flash");
	NL_DEFAULT_SOUND(FlashFailSound, "flash_fail");

	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	CameraMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CameraMesh"));
	CameraMesh->SetupAttachment(Root);
	CameraMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Meshy güvenlik kamerası modeli (mercek +X, orijin merceğin önü); yoksa level'deki mesh kalır
	NL_KIT_MESH(CameraMesh, "SM_NL_SecurityCam");

	SceneCapture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("SceneCapture"));
	SceneCapture->SetupAttachment(Root);
	SceneCapture->bCaptureEveryFrame = false;
	SceneCapture->bCaptureOnMovement = false;
	SceneCapture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	SceneCapture->FOVAngle = 80.f;
	// Gece görüşü görüntüsünde Lumen/DFAO farkı görünmez, kamerayı ucuzlatır
	SceneCapture->ShowFlags.SetDistanceFieldAO(false);
	SceneCapture->ShowFlags.SetVolumetricFog(false);

	DefenseLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("DefenseLight"));
	DefenseLight->SetupAttachment(Root);
	DefenseLight->SetRelativeLocation(FVector(0.f, 0.f, -40.f)); // kameranın altı
	DefenseLight->SetIntensity(0.f);
	DefenseLight->SetAttenuationRadius(1800.f);
	DefenseLight->SetOuterConeAngle(40.f);
	DefenseLight->SetInnerConeAngle(20.f);
	DefenseLight->SetLightColor(FLinearColor(1.f, 0.96f, 0.88f));

	DrownedSpawnPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("DrownedSpawnPoint"));
	DrownedSpawnPoint->SetupAttachment(Root);
	DrownedSpawnPoint->SetRelativeLocation(FVector(500.f, 0.f, -250.f));
	DrownedSpawnPoint->SetRelativeRotation(FRotator(0.f, 180.f, 0.f)); // kameraya bakar
	DrownedSpawnPoint->ArrowColor = FColor::Red;

	PanAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("PanAudio"));
	PanAudio->SetupAttachment(Root);
	PanAudio->bAutoActivate = false;

	PowerConsumer = CreateDefaultSubobject<UNLPowerConsumerComponent>(TEXT("PowerConsumer"));
}

void ANLSecurityCamera::BeginPlay()
{
	PowerConsumer->OnPowerStateChanged.AddDynamic(this, &ANLSecurityCamera::HandlePowerChanged);
	Super::BeginPlay();
	ApplyCCTVLook();
	HandlePowerChanged(PowerConsumer->IsPowered());

	// Dönen parçalar: gövde, görüntü ve ışık birlikte döner (boğulmuşun çıkış noktası sabit kalır)
	PanBase.Reset();
	for (USceneComponent* C : { static_cast<USceneComponent*>(CameraMesh), static_cast<USceneComponent*>(SceneCapture), static_cast<USceneComponent*>(DefenseLight) })
	{
		if (C) PanBase.Emplace(C, C->GetRelativeTransform());
	}
	if (PanMotorLoop) PanAudio->SetSound(PanMotorLoop);
}

void ANLSecurityCamera::SetupFromModel(const UStaticMeshComponent* Model, const FTransform& ModelWorld)
{
	CameraMesh->SetMobility(EComponentMobility::Movable);
	CameraMesh->SetStaticMesh(Model->GetStaticMesh());
	for (int32 i = 0; i < Model->GetNumMaterials(); ++i) CameraMesh->SetMaterial(i, Model->GetMaterial(i));
	CameraMesh->SetRelativeTransform(ModelWorld.GetRelativeTransform(GetActorTransform()));
}

void ANLSecurityCamera::PlaceDrownedSpawn(const AActor* Ignore)
{
	const FVector P = GetActorLocation();
	const FVector F = GetActorForwardVector().GetSafeNormal2D();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(NLCamGround), false, this);
	Q.AddIgnoredActor(Ignore);
	// Önü boşluğa / denize bakıyorsa daha yakın bir yer dene
	for (const float Dist : { 650.f, 500.f, 350.f, 800.f })
	{
		const FVector X = P + F * Dist;
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, X + FVector(0.f, 0.f, 50.f), X - FVector(0.f, 0.f, 4000.f), ECC_Visibility, Q) || Hit.ImpactPoint.Z < 120.f) continue;
		DrownedSpawnPoint->SetWorldLocationAndRotation(Hit.ImpactPoint + FVector(0.f, 0.f, 90.f), (-F).Rotation());
		return;
	}
	UE_LOG(LogTemp, Warning, TEXT("NLSecurityCamera: %s has no ground in front of it"), *GetNameSafe(this));
}

void ANLSecurityCamera::ApplyCCTVLook()
{
	if (!bApplyCCTVLook) return;

	FPostProcessSettings& PP = SceneCapture->PostProcessSettings;
	SceneCapture->PostProcessBlendWeight = 1.f;

	// Gece görüşünde Lumen GI/yansıma farkı görünmüyor (karşılaştırıldı), kamera görüntüsü ucuz olsun
	PP.bOverride_DynamicGlobalIlluminationMethod = true;
	PP.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::None;
	PP.bOverride_ReflectionMethod = true;
	PP.ReflectionMethod = EReflectionMethod::None;
	PP.bOverride_ColorSaturation = true;
	PP.ColorSaturation = FVector4(1.f, 1.f, 1.f, CCTVSaturation);
	PP.bOverride_ColorContrast = true;
	PP.ColorContrast = FVector4(1.f, 1.f, 1.f, CCTVContrast);
	PP.bOverride_ColorGain = true;
	PP.ColorGain = FVector4(CCTVTint.R, CCTVTint.G, CCTVTint.B, 1.f);
	// Gece görüşü kendi pozlamasını yapar: dünyadaki karanlık/sabit pozlama ayarı kamera görüntüsünü karartmasın
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
	PP.bOverride_AutoExposureMinBrightness = true;
	PP.AutoExposureMinBrightness = -10.f;
	PP.bOverride_AutoExposureMaxBrightness = true;
	PP.AutoExposureMaxBrightness = 20.f;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = CCTVExposureBias;
	PP.bOverride_FilmGrainIntensity = true;
	PP.FilmGrainIntensity = CCTVFilmGrain;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = CCTVVignette;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = CCTVBloom;
	PP.bOverride_SceneFringeIntensity = true;
	PP.SceneFringeIntensity = CCTVChromaticAberration;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.f;
}

void ANLSecurityCamera::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickFeed(DeltaSeconds);

	// Kontrol bırakıldıysa (başka kameraya geçildi / oyuncu kalktı) kendiliğinden ortaya döner
	if (!bControlled && !FMath::IsNearlyZero(PanYaw))
	{
		const float Step = ReturnSpeed * DeltaSeconds;
		PanYaw = FMath::Abs(PanYaw) <= Step ? 0.f : PanYaw - FMath::Sign(PanYaw) * Step;
		ApplyPan();
		if (bFeedActive && PowerConsumer->IsPowered()) SceneCapture->CaptureScene();
	}

	// Parazit: yazan yoksa hızla söner; yanma efekti süresi
	Interference = FMath::FInterpTo(Interference, InterferenceTarget, DeltaSeconds, InterferenceTarget > Interference ? 6.f : 4.f);
	InterferenceTarget = 0.f;
	if (BurnElapsed >= 0.f)
	{
		BurnElapsed += DeltaSeconds;
		if (BurnElapsed > BurnDuration) BurnElapsed = -1.f;
	}

	// Ok bırakılınca motor sesi durur
	if (PanActiveTimer > 0.f)
	{
		PanActiveTimer -= DeltaSeconds;
		if (PanActiveTimer <= 0.f && PanAudio->IsPlaying()) PanAudio->Stop();
	}

	if (CooldownRemaining > 0.f)
	{
		CooldownRemaining = FMath::Max(0.f, CooldownRemaining - DeltaSeconds);
	}

	// Güçlü parlama + yavaş sönme
	if (FlashElapsed >= 0.f)
	{
		FlashElapsed += DeltaSeconds;
		float Alpha = 0.f;

		if (FlashElapsed < FlashRiseTime)
		{
			Alpha = FlashElapsed / FMath::Max(FlashRiseTime, KINDA_SMALL_NUMBER);
		}
		else
		{
			const float T = (FlashElapsed - FlashRiseTime) / FMath::Max(FlashFadeTime, KINDA_SMALL_NUMBER);
			Alpha = FMath::Square(FMath::Clamp(1.f - T, 0.f, 1.f));
			if (T >= 1.f)
			{
				FlashElapsed = -1.f;
			}
		}

		DefenseLight->SetIntensity(FlashPeakIntensity * Alpha);
	}
}

void ANLSecurityCamera::SetFeedActive(bool bActive, UTextureRenderTarget2D* Target, UPrimitiveComponent* Screen)
{
	bFeedActive = bActive;
	FeedScreen = Screen;
	SceneCapture->TextureTarget = bActive ? Target : nullptr;
	// Her karede değil: TickFeed sadece görüntü görünürken çizer
	SceneCapture->bCaptureEveryFrame = false;
	CaptureCooldown = 0.f;
	if (bActive && PowerConsumer->IsPowered())
	{
		SceneCapture->CaptureScene();
	}
}

void ANLSecurityCamera::TickFeed(float DeltaSeconds)
{
	if (NightVisionBoost > 0.f && bApplyCCTVLook)
	{
		const float Lit = FMath::Sqrt(FMath::Clamp(DefenseLight->Intensity / FMath::Max(FlashPeakIntensity, 1.f), 0.f, 1.f));
		// Sabit pozlama: otomatik olan kamera değişince saniyelerce alışırdı
		SceneCapture->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		SceneCapture->PostProcessSettings.AutoExposureBias = FMath::Lerp(NightVisionBoost, FMath::Min(NightVisionBoost, 2.f), Lit);
	}
	if (!bFeedActive || !SceneCapture->TextureTarget || !PowerConsumer->IsPowered()) return;
	float Dist = 0.f;
	bool bSeen = true;
	if (UPrimitiveComponent* Screen = FeedScreen.Get())
	{
		bSeen = Screen->WasRecentlyRendered(0.3f);
		if (const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			Dist = FVector::Dist(PCM->GetCameraLocation(), Screen->GetComponentLocation());
		}
	}
	// Masada oturan oyuncu (ekran tam ekran görüntüyü de gösterir): her kare
	if (Dist < 450.f)
	{
		SceneCapture->CaptureScene();
		return;
	}
	// Odadan bakıyor: tüplü monitör gibi saniyede ~12 kare; görünmüyorsa hiç
	if (!bSeen) return;
	CaptureCooldown -= DeltaSeconds;
	if (CaptureCooldown <= 0.f)
	{
		CaptureCooldown = 1.f / 12.f;
		SceneCapture->CaptureScene();
	}
}

bool ANLSecurityCamera::Flash()
{
	if (!PowerConsumer->IsPowered() || CooldownRemaining > 0.f)
	{
		UGameplayStatics::PlaySound2D(this, FlashFailSound);
		return false;
	}

	FlashElapsed = 0.f;
	CooldownRemaining = FlashCooldown;
	// Oyuncu masada, kamera uzakta: ses monitör hoparlöründen gelir gibi 2D çalınır
	UGameplayStatics::PlaySound2D(this, FlashSound);
	OnFlashed.Broadcast(this);
	return true;
}

FTransform ANLSecurityCamera::GetDrownedSpawnTransform() const
{
	return DrownedSpawnPoint->GetComponentTransform();
}

void ANLSecurityCamera::HandlePowerChanged(bool bHasPower)
{
	if (!bHasPower)
	{
		FlashElapsed = -1.f;
		DefenseLight->SetIntensity(0.f);
	}
	if (bFeedActive && bHasPower) SceneCapture->CaptureScene();
}

void ANLSecurityCamera::Pan(float Direction, float DeltaSeconds)
{
	if (FMath::IsNearlyZero(Direction) || !PowerConsumer->IsPowered()) return;
	const float NewYaw = FMath::Clamp(PanYaw + FMath::Sign(Direction) * PanSpeed * DeltaSeconds, -PanLimit, PanLimit);
	if (FMath::IsNearlyEqual(NewYaw, PanYaw)) return;   // sınıra dayandı
	PanYaw = NewYaw;
	ApplyPan();
	PanActiveTimer = 0.1f;
	if (PanMotorLoop && !PanAudio->IsPlaying()) PanAudio->Play();
	if (bFeedActive) SceneCapture->CaptureScene();
}

void ANLSecurityCamera::ApplyPan()
{
	const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(PanYaw));
	for (const TPair<TWeakObjectPtr<USceneComponent>, FTransform>& P : PanBase)
	{
		if (USceneComponent* C = P.Key.Get())
		{
			C->SetRelativeLocationAndRotation(Yaw.RotateVector(P.Value.GetLocation()), Yaw * P.Value.GetRotation());
		}
	}
}

FTransform ANLSecurityCamera::GetViewTransform() const
{
	return SceneCapture->GetComponentTransform();
}

float ANLSecurityCamera::GetViewFOV() const
{
	return SceneCapture->FOVAngle;
}

FRotator ANLSecurityCamera::GetBaseViewRotation() const
{
	for (const TPair<TWeakObjectPtr<USceneComponent>, FTransform>& P : PanBase)
	{
		if (P.Key.Get() == SceneCapture) return (FQuat(GetActorQuat()) * P.Value.GetRotation()).Rotator();
	}
	return SceneCapture->GetComponentRotation();
}

bool ANLSecurityCamera::IsPowered() const
{
	return PowerConsumer && PowerConsumer->IsPowered();
}

void ANLSecurityCamera::SetNightVisionBoost(float EV)
{
	NightVisionBoost = EV;
	// Pozlama ayarının görüntüye işlemesi için çekim durumu saklanmalı (kare kare çekimde varsayılan: saklanmaz)
	SceneCapture->bAlwaysPersistRenderingState = EV > 0.f;
}
