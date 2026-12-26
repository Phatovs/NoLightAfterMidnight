#include "NLSecurityCamera.h"
#include "NLEnvKit.h"
#include "NLDefaults.h"
#include "NLDrowned.h"
#include "NLSaboteur.h"
#include "Components/PointLightComponent.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "NLPowerConsumerComponent.h"
#include "NLPowerSubsystem.h"
#include "NLRunner.h"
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
	// Kare kare çizilir, geçmiş kareleri yok: zamansal AA yerine FXAA. Dönerken iz bırakmaz, kenarlar tırtıklı olmaz.
	SceneCapture->ShowFlags.SetTemporalAA(false);
	SceneCapture->ShowFlags.SetMotionBlur(false);

	DefenseLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("DefenseLight"));
	DefenseLight->SetupAttachment(Root);
	DefenseLight->SetRelativeLocation(FVector(0.f, 0.f, -40.f)); // kameranın altı
	DefenseLight->SetIntensity(0.f);
	DefenseLight->SetAttenuationRadius(1800.f);
	DefenseLight->SetOuterConeAngle(40.f);
	DefenseLight->SetInnerConeAngle(20.f);
	DefenseLight->SetLightColor(FLinearColor(1.f, 0.96f, 0.88f));

	InfraredLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("InfraredLight"));
	InfraredLight->SetupAttachment(Root);
	InfraredLight->SetUsingAbsoluteLocation(true);
	InfraredLight->SetIntensityUnits(ELightUnits::Candelas);
	InfraredLight->SetIntensity(0.f);
	InfraredLight->SetAttenuationRadius(650.f);
	InfraredLight->SetCastShadows(false);
	// Sadece yaratıkları aydınlatır (ışık kanalı 1): zeminde parlak leke bırakmaz
	InfraredLight->SetLightingChannels(false, true, false);
	InfraredLight->SetVisibility(false);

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

bool ANLSecurityCamera::ProjectToFeed(const FVector& Point, FVector2D& Out) const
{
	const FVector Local = GetBaseViewRotation().UnrotateVector(Point - SceneCapture->GetComponentLocation());
	if (Local.X < 50.f) return false;
	const float HalfH = FMath::Tan(FMath::DegreesToRadians(SceneCapture->FOVAngle * 0.5f));
	Out = FVector2D(Local.Y / (Local.X * HalfH), Local.Z / (Local.X * HalfH * 9.f / 16.f));
	return true;
}

float ANLSecurityCamera::GetSeenShare(const TArray<FVector>& Path, bool& bStartSeen, const AActor* Ignore) const
{
	bStartSeen = false;
	int32 Seen = 0, Total = 0;
	for (int32 i = 1; i < Path.Num(); ++i)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist(Path[i - 1], Path[i]) / 80.f));
		for (int32 k = 0; k < Steps; ++k)
		{
			const bool bSeen = CanSee(FMath::Lerp(Path[i - 1], Path[i], float(k) / Steps) + FVector(0.f, 0.f, 130.f), Ignore, 3000.f);
			if (Total == 0) bStartSeen = bSeen;
			Seen += bSeen ? 1 : 0;
			++Total;
		}
	}
	return Total > 0 ? float(Seen) / Total : 0.f;
}

void ANLSecurityCamera::PlaceDrownedSpawn(const AActor* Ignore)
{
	// Kameranın eğimi de hesaba katılır: boydan boya göründüğü, önü açık, yürüyerek gelebileceği en iyi yer seçilir
	const FVector Eye = SceneCapture->GetComponentLocation();
	const FVector F = GetActorForwardVector().GetSafeNormal2D();
	FCollisionQueryParams Q(SCENE_QUERY_STAT(NLCamGround), false, this);
	Q.AddIgnoredActor(Ignore);
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());

	struct FSpot { FVector Ground; float Score; FVector2D Head, Feet; };
	TArray<FSpot> Spots;
	for (int32 Yaw = -28; Yaw <= 28; Yaw += 4)
	{
		const FVector Dir = F.RotateAngleAxis(Yaw, FVector::UpVector);
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir);
		for (float Dist = 280.f; Dist <= 800.f; Dist += 40.f)
		{
			const FVector X = Eye + Dir * Dist;
			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByChannel(Hit, X + FVector(0.f, 0.f, 20.f), X - FVector(0.f, 0.f, 1500.f), ECC_Visibility, Q)) continue;
			const FVector G = Hit.ImpactPoint;
			if (G.Z < 120.f || Hit.ImpactNormal.Z < 0.75f) continue;
			// Kutunun, jeneratörün üstü olmaz: yürünen zemin olmalı
			FNavLocation OnNav;
			if (Nav && !Nav->ProjectPointToNavigation(G, OnNav, FVector(35.f, 35.f, 60.f))) continue;

			auto Shows = [&](const FVector& P, FVector2D& Out)
			{
				FHitResult Block;
				return ProjectToFeed(P, Out) && FMath::Abs(Out.X) < 0.92f && FMath::Abs(Out.Y) < 0.92f
					&& !GetWorld()->LineTraceSingleByChannel(Block, Eye + (P - Eye).GetSafeNormal() * 40.f, P, ECC_Visibility, Q);
			};
			FSpot S{ G, 0.f };
			FVector2D V;
			const FVector Up = FVector::UpVector;
			if (!Shows(G + Up * 175.f, S.Head) || !Shows(G + Up * 135.f, V) || !Shows(G + Up * 95.f, V)) continue;
			if (Shows(G + Up * 50.f, V)) S.Score += 2.f;
			if (Shows(G + Up * 12.f, S.Feet)) S.Score += 3.f;
			// Kollarını açınca duvara girmesin, bir şeyin arkasında kalmasın
			for (const float K : { -60.f, 60.f }) if (Shows(G + Up * 130.f + Side * K, V)) S.Score += 1.f;
			FHitResult Wall;
			for (const FVector& Out : { Side * 75.f, Side * -75.f, Dir * 110.f, Dir * -75.f })
				if (GetWorld()->LineTraceSingleByChannel(Wall, G + Up * 100.f, G + Up * 100.f + Out, ECC_Visibility, Q)) S.Score -= 1.5f;
			// Ortaya yakın ve büyük; sağdaki kamera haritası üstünü örtmesin
			S.Score -= FMath::Abs(S.Head.X) * 2.5f + (S.Head.X > 0.35f ? 3.f : 0.f);
			S.Score -= FMath::Abs(FVector::Dist(Eye, G + Up * 100.f) - 430.f) / 90.f;
			// Ayaklar görüntünün en altına (yazıların arkasına) sıkışmasın
			S.Score -= FMath::Max(0.f, -0.72f - S.Feet.Y) * 14.f;
			Spots.Add(S);
		}
	}
	Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Score > B.Score; });
	for (int32 i = 0; i < Spots.Num(); ++i)
	{
		const FSpot& S = Spots[i];
		// Kopuk zemin parçasına yürüyerek gelemez
		float Reach = Nav ? 0.f : 1000.f;
		for (int32 k = 0; k < 10 && Reach < 500.f; ++k)
		{
			FNavLocation R;
			if (Nav->GetRandomReachablePointInRadius(S.Ground, 1200.f, R)) Reach = FMath::Max(Reach, float(FVector::Dist2D(R.Location, S.Ground)));
		}
		if (Reach < 500.f) continue;
		DrownedSpawnPoint->SetWorldLocationAndRotation(S.Ground + FVector(0.f, 0.f, 90.f), (Eye - S.Ground).GetSafeNormal2D().Rotation());
		UE_LOG(LogTemp, Log, TEXT("NLSecurityCamera: %s drowned spot %.0f cm away, on screen head (%.2f %.2f) feet (%.2f %.2f), score %.1f, option %d of %d"),
			*CameraName.ToString(), FVector::Dist2D(Eye, S.Ground), S.Head.X, S.Head.Y, S.Feet.X, S.Feet.Y, S.Score, i + 1, Spots.Num());
		return;
	}

	// Uygun yer yok (NavMesh yoksa ya da önü kapalıysa): eskisi gibi tam önüne
	for (const float Dist : { 450.f, 550.f, 350.f, 650.f, 800.f })
	{
		const FVector X = GetActorLocation() + F * Dist;
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, X + FVector(0.f, 0.f, 50.f), X - FVector(0.f, 0.f, 4000.f), ECC_Visibility, Q) || Hit.ImpactPoint.Z < 120.f) continue;
		DrownedSpawnPoint->SetWorldLocationAndRotation(Hit.ImpactPoint + FVector(0.f, 0.f, 90.f), (-F).Rotation());
		UE_LOG(LogTemp, Warning, TEXT("NLSecurityCamera: %s has no fully visible spot, using %.0f cm straight ahead"), *GetNameSafe(this), Dist);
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
	PP.bOverride_ColorGamma = true;
	PP.ColorGamma = FVector4(1.f, 1.f, 1.f, CCTVGamma);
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
	UpdateInfrared();
	TickFeed(DeltaSeconds);

	// Kontrol bırakıldıysa (başka kameraya geçildi / oyuncu kalktı) kendiliğinden ortaya döner
	if (!bControlled && !FMath::IsNearlyZero(PanYaw))
	{
		const float Step = ReturnSpeed * DeltaSeconds;
		PanYaw = FMath::Abs(PanYaw) <= Step ? 0.f : PanYaw - FMath::Sign(PanYaw) * Step;
		ApplyPan();
		CaptureCooldown = 0.f;   // çizimi TickFeed yapar: aynı karede iki kez çizilmesin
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

void ANLSecurityCamera::UpdateInfrared()
{
	const AActor* Best = nullptr;
	if (bControlled && InfraredIntensity > 0.f && PowerConsumer->IsPowered())
	{
		const FVector Eye = SceneCapture->GetComponentLocation();
		float BestDist = 2500.f;
		auto Try = [&](const AActor* A)
		{
			const FVector To = A->GetActorLocation() - Eye;
			const float D = To.Size();
			if (D < BestDist && FVector::DotProduct(To / FMath::Max(D, 1.f), SceneCapture->GetForwardVector()) > 0.6f) { BestDist = D; Best = A; }
		};
		for (TActorIterator<ANLDrowned> It(GetWorld()); It; ++It) if (It->IsShown()) Try(*It);
		for (TActorIterator<ANLSaboteur> It(GetWorld()); It; ++It) if (It->IsBusy()) Try(*It);
	}
	InfraredLight->SetVisibility(Best != nullptr);
	if (!Best) return;
	const FVector L = Best->GetActorLocation();
	const FVector ToCam = (SceneCapture->GetComponentLocation() - L).GetSafeNormal2D();
	InfraredLight->SetWorldLocation(L + ToCam * 230.f + FVector(0.f, 0.f, 35.f));
	InfraredLight->SetIntensity(InfraredIntensity);
}

bool ANLSecurityCamera::CanSee(const FVector& Point, const AActor* Ignore, float Range) const
{
	const FVector Eye = SceneCapture->GetComponentLocation();
	const FVector To = Point - Eye;
	if (To.Size() > Range) return false;
	const FVector Local = GetBaseViewRotation().UnrotateVector(To);
	const float HalfH = FMath::Tan(FMath::DegreesToRadians(SceneCapture->FOVAngle * 0.5f)) * 0.9f;
	if (Local.X < 100.f || FMath::Abs(Local.Y) > Local.X * HalfH || FMath::Abs(Local.Z) > Local.X * HalfH * 9.f / 16.f) return false;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(NLCamSee), false, this);
	if (Ignore) Q.AddIgnoredActor(Ignore);
	return !GetWorld()->LineTraceSingleByChannel(Hit, Eye + To.GetSafeNormal() * 40.f, Point, ECC_Visibility, Q);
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
	// Patlama kameranın olduğu yerden duyulur: kör Koşucu'yu oraya çeker
	ANLRunner::MakeNoise(this, GetActorLocation(), 2600.f, true);
	if (UNLPowerSubsystem* Power = GetWorld()->GetSubsystem<UNLPowerSubsystem>()) Power->AddLoad(FlashLoad);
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
	CaptureCooldown = 0.f;   // çizimi TickFeed yapar: dönerken aynı karede iki kez çizilmesin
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
