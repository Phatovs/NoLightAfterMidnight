#include "NLLurker.h"
#include "NLDefaults.h"
#include "NLGameMode.h"
#include "NLPlayerCharacter.h"
#include "NLSecurityDesk.h"
#include "NLSecurityCamera.h"
#include "NLDrownedDirector.h"
#include "NLRunner.h"
#include "NLMotherHouse.h"
#include "NLPowerSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"

ANLLurker::ANLLurker()
{
	// Varsayılan sesler (Content/Audio/NL)
	NL_DEFAULT_SOUND(StaticLoop, "lurker_static_loop");
	NL_DEFAULT_SOUND(BurnSound, "lurker_burn");
	NL_DEFAULT_SOUND(BanishSound, "drowned_leave");
	NL_DEFAULT_SOUND(AttackSound, "jumpscare");

	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> CylFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	auto Part = [this](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Root);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return C;
	};
	// Yer tutucu siluet: uzun, ince, kambur bir gölge; gözler +X'e (kameraya) bakar
	Body = Part(TEXT("Body"), CylFinder.Get(), FVector(0.f, 0.f, 78.f), FVector(0.42f, 0.36f, 1.56f));
	Head = Part(TEXT("Head"), SphereFinder.Get(), FVector(4.f, 0.f, EyeHeight - 2.f), FVector(0.34f, 0.32f, 0.4f));
	EyeLeft = Part(TEXT("EyeLeft"), SphereFinder.Get(), FVector(17.f, -6.5f, EyeHeight), FVector(0.055f));
	EyeRight = Part(TEXT("EyeRight"), SphereFinder.Get(), FVector(17.f, 6.5f, EyeHeight), FVector(0.055f));
	EyeLeft->SetCastShadow(false);
	EyeRight->SetCastShadow(false);

	SkeletalBody = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SkeletalBody"));
	SkeletalBody->SetupAttachment(Root);
	SkeletalBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	EyePoint = CreateDefaultSubobject<USceneComponent>(TEXT("EyePoint"));
	EyePoint->SetupAttachment(Root);
	EyePoint->SetRelativeLocation(FVector(18.f, 0.f, EyeHeight));

	StaticAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("StaticAudio"));
	StaticAudio->SetupAttachment(Root);
	StaticAudio->bAutoActivate = false;
	StaticAudio->bAllowSpatialization = false;   // monitörün hoparlöründen gelir gibi
}

void ANLLurker::BeginPlay()
{
	Super::BeginPlay();
	if (!Desk)
	{
		for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It) { Desk = *It; break; }
	}
	if (StaticLoop) StaticAudio->SetSound(StaticLoop);

	// İskeletli model verildiyse yer tutucu siluet gizlenir
	const bool bSkeletal = SkeletalBody->GetSkeletalMeshAsset() != nullptr;
	for (UStaticMeshComponent* C : { Body.Get(), Head.Get(), EyeLeft.Get(), EyeRight.Get() })
	{
		if (C) C->SetVisibility(!bSkeletal);
	}
	if (!bSkeletal)
	{
		// Gövde simsiyah, gözler parlak (gece görüşünde beyaz parlar)
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.008f, 0.008f, 0.01f));
			Body->SetMaterial(0, M);
			Head->SetMaterial(0, M);
		}
		if (UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Environment/Materials/M_NL_Glow.M_NL_Glow")))
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Glow, this);
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.92f, 0.8f));
			M->SetScalarParameterValue(TEXT("Intensity"), 60.f);
			EyeLeft->SetMaterial(0, M);
			EyeRight->SetMaterial(0, M);
		}
	}
	ShowBody(false);
	SetState(ENLLurkerState::Inactive);
}

FVector ANLLurker::GetEyeLocation() const
{
	return EyePoint->GetComponentLocation();
}

ANLSecurityCamera* ANLLurker::GetCamera() const
{
	return Desk && Desk->GetCameras().IsValidIndex(CameraIndex) ? Desk->GetCameras()[CameraIndex].Get() : nullptr;
}

ANLPlayerCharacter* ANLLurker::GetPlayer() const
{
	return Cast<ANLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

void ANLLurker::SetState(ENLLurkerState NewState, float Timer)
{
	State = NewState;
	// Tek gecelik oynanış: sırasını NLNightScript verir
	if (NewState != ENLLurkerState::Waiting) bScriptPending = false;
	else if (bScripted) Timer = bScriptPending ? FMath::Min(Timer, 2.f) : 1.0e9f;
	StateTimer = Timer;
	AimTimer = 0.f;
	UE_LOG(LogTemp, Log, TEXT("NLLurker: state %d (timer %.1f) cam=%d hits=%d at %.1f s"), int32(NewState), Timer, CameraIndex, Hits, GetWorld()->GetTimeSeconds());
}

void ANLLurker::ShowBody(bool bShow)
{
	SetActorHiddenInGame(!bShow);
	if (!bShow && StaticAudio->IsPlaying()) StaticAudio->Stop();
}

void ANLLurker::PlayAnim(UAnimationAsset* Anim, bool bLoop)
{
	if (Anim && SkeletalBody->GetSkeletalMeshAsset()) SkeletalBody->PlayAnimation(Anim, bLoop);
}

void ANLLurker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>();
	const bool bNight = GM && GM->IsDayActive();
	if (State == ENLLurkerState::Attacking)
	{
		// Atlayış: yüzü kameranın önünde, öne atılır ve titrer
		JumpscareTimer += DeltaSeconds;
		const float T = FMath::Clamp(JumpscareTimer / FMath::Max(JumpscareDuration, 0.1f), 0.f, 1.f);
		const FVector Fwd = JumpscareCamRot.Vector();
		const float Dist = JumpscareDistance - 30.f * FMath::Sin(FMath::Min(T * 3.f, 1.f) * HALF_PI);
		const FVector Shake(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f));
		const FVector EyeTarget = JumpscareCamLoc + Fwd * Dist + Shake * JumpscareTremble;
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			const float S = JumpscareCameraShake * FMath::Min(T * 6.f, 1.f);
			PC->SetControlRotation(JumpscareCamRot + FRotator(FMath::Sin(JumpscareTimer * 47.f) * S, FMath::Cos(JumpscareTimer * 41.f) * S, FMath::Sin(JumpscareTimer * 29.f) * S * 0.6f));
		}
		SetActorRotation(FRotator(0.f, JumpscareCamRot.Yaw + 180.f, 0.f));
		SetActorLocation(EyeTarget - (EyePoint->GetComponentLocation() - GetActorLocation()));
		return;
	}
	if (!bNight)
	{
		if (State != ENLLurkerState::Inactive) { ShowBody(false); CameraIndex = INDEX_NONE; Hits = 0; SetState(ENLLurkerState::Inactive); }
		return;
	}
	if (State == ENLLurkerState::Inactive)
	{
		bFirstAppearance = true;
		SetState(ENLLurkerState::Waiting, FMath::FRandRange(FirstAppearDelay.X, FirstAppearDelay.Y));
		return;
	}

	switch (State)
	{
	case ENLLurkerState::Waiting:
		StateTimer -= DeltaSeconds;
		if (StateTimer <= 0.f)
		{
			const ANLPlayerCharacter* Player = GetPlayer();
			if (bAppearOnlyWhenSeated && !(Player && Player->IsAtMonitor())) { StateTimer = 1.f; break; }
			if (bWaitForOtherThreats)
			{
				bool bDrowned = false;
				for (TActorIterator<ANLDrownedDirector> It(GetWorld()); It; ++It) bDrowned |= !bAllowOverlap && It->IsAtCamera();
				if (bDrowned || IsOtherThreatActive()) { StateTimer = 2.f; break; }
			}
			AppearNow();
		}
		break;

	case ENLLurkerState::Present:
		TickPresent(DeltaSeconds);
		break;

	case ENLLurkerState::Relocating:
		// Yeni yerde belirmeden önce de süre işler (oyalanmak cezalı)
		StateTimer -= DeltaSeconds;
		if (StateTimer <= 0.f && Desk && Desk->GetCameras().Num() > 0)
		{
			const int32 Num = Desk->GetCameras().Num();
			const int32 Old = CameraIndex;
			// Başka bir kamera (tek kamera varsa diğer köşe)
			int32 NewCam = Num > 1 ? (Old + FMath::RandRange(1, Num - 1)) % Num : 0;
			const bool bPlaced = PlaceAtAnyCamera(NewCam);
			if (!bPlaced) { SetState(ENLLurkerState::Relocating, 1.f); break; }
			ShowBody(true);
			PlayAnim(IdleAnimation, true);
			AttackTimer = TimePerLocation;
			SetState(ENLLurkerState::Present);
		}
		break;

	default:
		break;
	}
}

void ANLLurker::ScriptAppear(int32 InHits, float Seconds)
{
	HitsToBanish = FMath::Max(InHits, 1);
	TimePerLocation = Seconds;
	bScriptPending = true;
	SetState(ENLLurkerState::Waiting, 0.f);
}

void ANLLurker::AppearNow(int32 CamIndex)
{
	if (!Desk || Desk->GetCameras().Num() == 0) return;
	const int32 Num = Desk->GetCameras().Num();
	const int32 First = Desk->GetCameras().IsValidIndex(CamIndex) ? CamIndex : FMath::RandRange(0, Num - 1);
	const bool bPlaced = PlaceAtAnyCamera(First);
	if (!bPlaced) { SetState(ENLLurkerState::Waiting, 5.f); return; }
	Hits = 0;
	bFirstAppearance = false;
	ShowBody(true);
	PlayAnim(IdleAnimation, true);
	AttackTimer = TimePerLocation;
	SetState(ENLLurkerState::Present);
}

bool ANLLurker::PlaceAtAnyCamera(int32 First)
{
	const int32 Num = Desk->GetCameras().Num();
	for (const bool bAnyHeight : { false, true })
	{
		for (int32 Try = 0; Try < Num; ++Try)
		{
			const int32 Side = FMath::RandBool() ? 1 : -1;
			if (PlaceAtCamera((First + Try) % Num, Side, bAnyHeight) || PlaceAtCamera((First + Try) % Num, -Side, bAnyHeight)) return true;
		}
	}
	return false;
}

bool ANLLurker::PlaceAtCamera(int32 CamIndex, int32 Side, bool bAnyHeight)
{
	ANLSecurityCamera* Cam = Desk && Desk->GetCameras().IsValidIndex(CamIndex) ? Desk->GetCameras()[CamIndex].Get() : nullptr;
	if (!Cam) return false;

	const FVector ViewLoc = Cam->GetViewTransform().GetLocation();
	const FRotator Base = Cam->GetBaseViewRotation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NLLurkerPlace), false, this);
	Params.AddIgnoredActor(Cam);
	if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) Params.AddIgnoredActor(P);
	const float EyeAbove = EyePoint->GetRelativeLocation().Z;
	// Kamera dikeyde dönmez: göz kadrajın üstünde / altında kalırsa oyuncu onu göremez
	const float MaxPitch = bAnyHeight ? 90.f : FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Cam->GetViewFOV() * 0.5f)) * 9.f / 16.f)) * 0.7f;

	for (int32 Attempt = 0; Attempt < 24; ++Attempt)
	{
		// Köşe: kamera ancak o yana dönünce nişangahla gözü yakalayabilir
		const float Frac = FMath::FRandRange(CornerYawFraction.X, CornerYawFraction.Y);
		const FRotator Ray(Base.Pitch, Base.Yaw + Side * Cam->GetPanLimit() * Frac, 0.f);
		const FVector Dir = Ray.Vector();

		// Rastgele uzaklıkta yere basar (yakına ağırlıklı, uzakta çok küçük kalmasın). Kamera dikeyde dönmediği için
		// gözle görüntü merkezi arasındaki dikey fark PitchSlack olarak nişan toleransına eklenir.
		const FVector Flat = FVector(Dir.X, Dir.Y, 0.f).GetSafeNormal();
		const float BestD = FMath::Lerp(DistanceRange.X, DistanceRange.Y, FMath::Square(FMath::FRand()));
		const FVector Q = ViewLoc + Flat * BestD;
		FHitResult GroundHit;
		if (!GetWorld()->LineTraceSingleByChannel(GroundHit, Q + FVector(0, 0, 500.f), Q - FVector(0, 0, 3000.f), ECC_Visibility, Params)) continue;
		const float BestGround = GroundHit.ImpactPoint.Z;
		const FVector P = Q;
		const FVector Eye(P.X, P.Y, BestGround + EyeAbove);
		if (FMath::Abs(FRotator::NormalizeAxis((Eye - ViewLoc).Rotation().Pitch - Base.Pitch)) > MaxPitch) continue;
		// Kamera gözü görebilmeli
		FHitResult Block;
		if (GetWorld()->LineTraceSingleByChannel(Block, ViewLoc, Eye, ECC_Visibility, Params)) continue;

		SetActorLocation(FVector(P.X, P.Y, BestGround));
		SetActorRotation(FRotator(0.f, (ViewLoc - Eye).Rotation().Yaw, 0.f));
		// Eye bileşeni gövdenin önünde: yüz kameraya döndükten sonra gerçek gözle ışın arasındaki dikey fark
		const FVector RealEye = GetEyeLocation();
		const FRotator ToEye = (RealEye - ViewLoc).Rotation();
		PitchSlack = FMath::Abs(FRotator::NormalizeAxis(ToEye.Pitch - Base.Pitch));
		CameraIndex = CamIndex;
		UE_LOG(LogTemp, Log, TEXT("NLLurker: placed at cam %d side %d dist %.0f pitchSlack %.1f"), CamIndex, Side, BestD, PitchSlack);
		return true;
	}
	return false;
}

bool ANLLurker::IsOtherThreatActive() const
{
	for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) { if (It->IsVisitingHouse() || (!bAllowOverlap && It->IsChasing())) return true; }
	for (TActorIterator<ANLMotherHouse> It(GetWorld()); It; ++It)
	{
		if (It->GetState() == ENLMotherState::Crying || It->GetState() == ENLMotherState::Attacking) return true;
	}
	// Elektrik yokken kameralar kapalı: oyuncunun yapabileceği bir şey yok
	const UNLPowerSubsystem* Power = GetWorld()->GetSubsystem<UNLPowerSubsystem>();
	return Power && (Power->GetGenerator() || Power->GetFuseBox()) && !Power->HasPower();
}

void ANLLurker::TickPresent(float DeltaSeconds)
{
	const bool bHeld = bWaitForOtherThreats && IsOtherThreatActive();
	if (bHeld != bHeldLogged)
	{
		bHeldLogged = bHeld;
		UE_LOG(LogTemp, Log, TEXT("NLLurker: attack timer %s (%.1f s left)"), bHeld ? TEXT("paused, another threat is active") : TEXT("running again"), AttackTimer);
	}
	if (!bHeld)
	{
		const ANLPlayerCharacter* Pl = GetPlayer();
		const bool bAtDesk = Pl && Pl->IsAtMonitor();
		if (bAtDesk || AttackTimer > MinTimeAfterReturn) AttackTimer -= DeltaSeconds;
	}
	if (AttackTimer <= 0.f)
	{
		StartAttack();
		return;
	}

	ANLSecurityCamera* Cam = GetCamera();
	const ANLPlayerCharacter* Player = GetPlayer();
	const bool bWatching = Cam && Desk && Player && Player->IsAtMonitor() && Desk->GetActiveIndex() == CameraIndex && Cam->IsPowered();

	float Interference = 0.f;
	if (bWatching)
	{
		const FTransform View = Cam->GetViewTransform();
		const FRotator ViewRot = View.Rotator();
		const FRotator ToEye = (GetEyeLocation() - View.GetLocation()).Rotation();
		const float DYaw = FMath::Abs(FRotator::NormalizeAxis(ToEye.Yaw - ViewRot.Yaw));
		const float DPitch = FMath::Abs(FRotator::NormalizeAxis(ToEye.Pitch - ViewRot.Pitch));
		const float HalfH = Cam->GetViewFOV() * 0.5f;
		const float HalfV = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(HalfH)) * 9.f / 16.f));

		// Görüntüde mi: kamera ona döndükçe parazit artar
		if (DYaw < HalfH + 2.f && DPitch < HalfV + 4.f)
		{
			const float Center = 1.f - FMath::Clamp(DYaw / HalfH, 0.f, 1.f);
			Interference = FMath::Lerp(InterferenceAtEdge, InterferenceAtCenter, Center * Center);
			Cam->SetInterference(Interference);
		}
		// Nişangah gözde
		const bool bAimed = DYaw <= AimTolerance && DPitch <= AimTolerance + PitchSlack;
		AimTimer = bAimed ? AimTimer + DeltaSeconds : 0.f;
		if (AimTimer >= AimHoldTime)
		{
			Burn();
			return;
		}
	}

	// Cızırtı sesi parazitle birlikte
	if (Interference > 0.01f && StaticLoop)
	{
		if (!StaticAudio->IsPlaying()) StaticAudio->Play();
		StaticAudio->SetVolumeMultiplier(FMath::Clamp(Interference / FMath::Max(InterferenceAtCenter, 0.01f), 0.f, 1.f) * StaticMaxVolume);
	}
	else if (StaticAudio->IsPlaying())
	{
		StaticAudio->Stop();
	}
}

void ANLLurker::Burn()
{
	if (ANLSecurityCamera* Cam = GetCamera()) Cam->TriggerBurn();
	UGameplayStatics::PlaySound2D(this, BurnSound);
	PlayAnim(BurnAnimation, false);
	ShowBody(false);
	++Hits;
	UE_LOG(LogTemp, Log, TEXT("NLLurker: eye burned (%d / %d)"), Hits, HitsToBanish);
	if (Hits >= HitsToBanish)
	{
		UGameplayStatics::PlaySound2D(this, BanishSound);
		Hits = 0;
		CameraIndex = INDEX_NONE;
		SetState(ENLLurkerState::Waiting, FMath::FRandRange(ReturnDelay.X, ReturnDelay.Y));
		return;
	}
	SetState(ENLLurkerState::Relocating, RelocateDelay);
}

void ANLLurker::StartAttack()
{
	SetState(ENLLurkerState::Attacking);
	StaticAudio->Stop();

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (ANLPlayerCharacter* Player = GetPlayer()) Player->Die();
	if (PC && PC->PlayerCameraManager)
	{
		JumpscareCamLoc = PC->PlayerCameraManager->GetCameraLocation();
		JumpscareCamRot = PC->PlayerCameraManager->GetCameraRotation();
	}
	JumpscareTimer = 0.f;
	ShowBody(true);
	PlayAnim(AttackAnimation, false);
	UGameplayStatics::PlaySound2D(this, AttackSound);

	if (ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>())
	{
		GM->TriggerGameOver(ENLGameOverReason::Lurker, JumpscareDuration + 0.3f);
	}
}
