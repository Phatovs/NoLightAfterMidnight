#include "NLDrowned.h"
#include "NLDefaults.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "AnimationRuntime.h"
#include "Engine/SkinnedAsset.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "NLBodyRigComponent.h"
#include "NLSecurityCamera.h"
#include "NLCreatureLooks.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequenceBase.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Algo/Reverse.h"

ANLDrowned::ANLDrowned()
{
	// Varsayılan sesler (Content/Audio/NL)
	NL_DEFAULT_SOUND(AppearSound, "drowned_appear");
	NL_DEFAULT_SOUND(BreathLoopSound, "drowned_breath_loop");
	NL_DEFAULT_SOUND(ScreechSound, "drowned_screech");
	NL_DEFAULT_SOUND(JumpscareSound, "drowned_attack");
	NL_DEFAULT_SOUND(StepSound, "monster_step_wet");

	static ConstructorHelpers::FObjectFinderOptional<UAnimSequenceBase> RunFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd.MF_Unarmed_Jog_Fwd"));
	FleeRunAnimation = RunFinder.Get();

	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> IdleFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	Locomotion.Idle = IdleFinder.Get();
	NL_DEFAULT_ANIM(Locomotion.WalkFwd, "AS_NL_Walk_Fwd");
	NL_DEFAULT_ANIM(Locomotion.RunFwd, "AS_NL_Run_Fwd");
	Locomotion.WalkStride = 205.f;
	Locomotion.RunBlendStart = 110.f;
	Locomotion.RunBlendEnd = 480.f;
	Locomotion.FullWalkSpeed = 30.f;
	NL_DEFAULT_ANIM(ThreatAnimation, "AS_NL_Drowned_Threat");
	NL_DEFAULT_ANIM(CoverFaceAnimation, "AS_NL_Drowned_CoverFace");
	NL_DEFAULT_ANIM(FlashHitAnimation, "AS_NL_Drowned_FlashHit");
	FNLJumpscareGrab::AddDefaultAttacks(AttackAnimations);
	TObjectPtr<UAnimSequence> A;
	CameraFlashReactions = { CoverFaceAnimation, FlashHitAnimation };
	NL_DEFAULT_ANIM(A, "AS_NL_Drowned_Flash_Shield"); CameraFlashReactions.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Drowned_Flash_Double"); CameraFlashReactions.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Drowned_Flash_Arm"); CameraFlashReactions.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Drowned_Flash_Head"); CameraFlashReactions.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Drowned_Flash_Turn"); CameraFlashReactions.Add(A);
	CameraLooks = { ThreatAnimation };
	NL_DEFAULT_ANIM(A, "AS_NL_Drowned_Look_Stare"); CameraLooks.Add(A);
	NL_DEFAULT_ANIM(A, "AS_NL_Drowned_Look_Lean"); CameraLooks.Add(A);

	// UE mankeni (Manny/Quinn) kapsülün altına ve ileri bakacak şekilde hizala
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));

	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;

	// GetMesh() görünmez sürücü (bekleme animasyonu); görünen gövde BodyRig, pozlar kodla verilir
	GetMesh()->SetHiddenInGame(true);
	GetMesh()->SetCastShadow(false);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	BodyRig = CreateDefaultSubobject<UNLBodyRigComponent>(TEXT("BodyRig"));
	BodyRig->SetupAttachment(GetCapsuleComponent());
	BodyRig->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	BodyRig->bHideHead = false;
	BodyRig->SetCastShadow(true);
	BodyRig->SetLightingChannels(true, true, false);   // kameraların kızılötesi ışığı da vurur

	BreathAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("BreathAudio"));
	BreathAudio->SetupAttachment(GetMesh());
	BreathAudio->bAutoActivate = false;
}

void ANLDrowned::BeginPlay()
{
	Super::BeginPlay();

	// Drowned yürümez, kameralar arasında "belirir". Fizik/çarpışma gerekmez.
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	if (BreathLoopSound) BreathAudio->SetSound(BreathLoopSound);

	if (USkeletalMesh* Body = GetMesh()->GetSkeletalMeshAsset())
	{
		BodyRig->SetSkinnedAssetAndUpdate(Body);
	}
	BodyRig->SetRelativeLocationAndRotation(GetMesh()->GetRelativeLocation(), GetMesh()->GetRelativeRotation());
	BodyRig->ApplyCreatureLook(GetDefault<UNLCreatureLooks>()->Drowned);
	// Montaj atanmışsa AnimBP'si gerekir; yoksa yakalanan animasyonlar doğrudan oynar
	if (!AppearMontage && !CoverFaceMontage && !FleeMontage && !JumpscareMontage) Clips = UNLClipAnimInstance::Install(GetMesh(), Locomotion);
	if (Clips) Clips->SetStepSound(StepSound, 0.9f);
	BodyRig->SetDriver(GetMesh());
	BodyRig->GetPoseInput().bAnimatedArms = Clips != nullptr;
	if (Clips) BodyRig->GetPoseInput().IdleArmHold = 0.f;
	BodyRig->GetPoseInput().bHoldFlashlight = false;

	Vanish();
}

void ANLDrowned::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FVector Before = GetActorLocation();
	if (bShown && bRunning) UpdateRun(DeltaSeconds);
	if (bShown) UpdatePose(DeltaSeconds);
	const bool bMoving = bShown && (bRunning || Pose == EPose::Flee);
	if (Clips)
	{
		// Aktörü kod taşır: ayaklar gerçekten alınan yola göre atılır
		const float Speed = Pose == EPose::Flee ? FleeWalkSpeed : bMoving && DeltaSeconds > 0.f ? FVector::Dist2D(Before, GetActorLocation()) / DeltaSeconds : 0.f;
		Clips->SetMoveSpeed(FMath::Min(Speed, RunSpeed * 1.8f));
		FNLBodyPoseInput& In = BodyRig->GetPoseInput();
		In.HeavyAlpha = Pose == EPose::Jumpscare ? 0.f : FMath::FInterpTo(In.HeavyAlpha, bMoving ? 1.f : 0.25f, DeltaSeconds, 2.5f);
		// Beklerken de ağır ağır iki yana sallanır
		if (!bMoving) In.HeavyPhase = FMath::Frac(In.HeavyPhase + DeltaSeconds * 0.16f);
		else In.HeavyPhase = Clips->GetPhase();
	}
	// Vardığı yerde kameraya ağır ağır döner
	if (bShown && bArrived && !bRunning && Pose == EPose::None) SetActorRotation(FMath::RInterpTo(GetActorRotation(), ArriveRotation, DeltaSeconds, 1.6f));

	// Kameranın önünde: bakışlar arasında ara ara değişir
	if (Clips && CameraLooks.Num() > 1 && bShown && bArrived && !bRunning && Pose == EPose::None)
	{
		LookTimer -= DeltaSeconds;
		if (LookTimer <= 0.f) PlayThreat();
	}
}

UAnimSequence* ANLDrowned::PickRandom(const TArray<TObjectPtr<UAnimSequence>>& From, TWeakObjectPtr<UAnimSequence>& Last)
{
	TArray<UAnimSequence*> Options;
	for (UAnimSequence* A : From) if (A && (From.Num() < 2 || A != Last.Get())) Options.Add(A);
	if (Options.Num() == 0) return nullptr;
	Last = Options[FMath::RandRange(0, Options.Num() - 1)];
	return Last.Get();
}

void ANLDrowned::StartPose(EPose NewPose, float Duration)
{
	Pose = NewPose;
	PoseTimer = 0.f;
	PoseDuration = FMath::Max(Duration, 0.1f);
	FleeStart = GetActorLocation();
	FleeStartRot = GetActorRotation();
}

void ANLDrowned::UpdatePose(float DeltaSeconds)
{
	FNLBodyPoseInput& In = BodyRig->GetPoseInput();
	In.bHoldFlashlight = false;
	In.View = GetActorTransform();
	In.ReachAlphaL = In.ReachAlphaR = 0.f;
	In.ExtraLean = 0.f;
	In.ElbowsOut = 0.f;
	In.FaceAlpha = 0.f;
	In.bPinHead = false;
	// Kameranın önünde beklerken yüzü hep kameraya bakar
	LookAlpha = FMath::FInterpTo(LookAlpha, bHasLookTarget && bArrived && !bRunning && Pose == EPose::None ? 0.85f : 0.f, DeltaSeconds, 4.f);
	In.FaceAlpha = LookAlpha;
	In.FaceTarget = LookTarget;
	// Beklerken bir şeyler mırıldanır, ışık yiyince ve kaçarken bağırır
	In.MouthTalk = Pose != EPose::None ? 0.f : bRunning ? 0.6f : 0.45f;
	In.MouthOpen = Pose == EPose::CoverFace || Pose == EPose::FlashHit ? 1.f : Pose == EPose::Flee ? 0.7f : 0.f;
	if (Pose == EPose::None) return;

	PoseTimer += DeltaSeconds;
	const float T = FMath::Clamp(PoseTimer / PoseDuration, 0.f, 1.f);
	const FVector Fwd = GetActorForwardVector();
	const FVector Right = GetActorRightVector();
	const FVector Up = FVector::UpVector;
	const FVector Head = BodyRig->GetSocketLocation(TEXT("head"));

	if (Pose == EPose::CoverFace)
	{
		// Işık yiyince: eller hızla yüze siper olur, gövde geriye kaçar, titrer
		const float Raise = FMath::SmoothStep(0.f, 0.18f, T);
		const float Shake = FMath::Sin(PoseTimer * 55.f) * 2.f * Raise;
		In.ReachAlphaL = In.ReachAlphaR = Raise;
		In.ReachTargetL = Head + Fwd * 14.f - Right * 5.f + Up * (3.f + Shake);
		In.ReachTargetR = Head + Fwd * 15.f + Right * 4.f + Up * (7.f - Shake);
		In.ExtraLean = -FlinchLeanBack * Raise;
		if (Clips && CoverFaceAnimation)
		{
			// Gövde animasyondan; çekimde eller yüzün yanında kaldığı için kod onları yüzün önüne toplar
			In.ExtraLean = 0.f;
			const float Hold = FMath::SmoothStep(0.f, 0.12f, T);
			In.ReachAlphaL = In.ReachAlphaR = Hold;
			// Dirsekler yanda: küçük kamera görüntüsünde de yüzünü kapattığı seçilir
			In.ElbowsOut = 0.12f * Hold;
			// Avuçlar gözlerin önünde: daha yukarıda başın üstünde yassı bir şapka gibi duruyordu
			const FVector Palm = Head + Fwd * 15.f + Up * 0.5f;
			In.ReachTargetL = Palm - Right * 6.f + Up * Shake;
			In.ReachTargetR = Palm + Right * 6.f - Up * Shake;
		}
	}
	else if (Pose == EPose::Flee)
	{
		// Dönüp kaçar: önce arkasını döner, sonra uzaklaşır; eller yüzden düşer
		const float Turn = FMath::SmoothStep(0.f, 0.62f, T);
		const float Move = FMath::Square(FMath::Clamp((T - 0.4f) / 0.6f, 0.f, 1.f));
		// Tepki animasyonu sönerken aktör aynı oranda gövdenin olduğu yere ve yöne geçer
		const float Took = Clips ? FMath::SmoothStep(0.f, FleeBlend, PoseTimer) : 0.f;
		const float Rest = FRotator::NormalizeAxis(180.f - FleeClipYaw);
		SetActorRotation(FRotator(0.f, FleeStartRot.Yaw + FleeClipYaw * Took + Rest * Turn, 0.f));
		SetActorLocation(FleeStart + FleeDrift * Took - FleeStartRot.Vector() * (FleeMaxDistance * Move));
		FleeWalkSpeed = DeltaSeconds > 0.f ? FleeMaxDistance * (Move - FleeLastMove) / DeltaSeconds : 0.f;
		if (T > 0.05f && T < 0.6f && FMath::Abs(Rest) > 40.f) FleeWalkSpeed = FMath::Max(FleeWalkSpeed, 60.f);   // dönerken ayaklarını sürür
		FleeLastMove = Move;
		const float Hands = (Clips && !bFleeHandsUp ? 0.f : 1.f) * (1.f - FMath::SmoothStep(0.f, 0.35f, T));
		In.ReachAlphaL = In.ReachAlphaR = Hands;
		In.ReachTargetL = Head + Fwd * 15.f - Right * 6.f + Up * 0.5f;
		In.ReachTargetR = Head + Fwd * 15.f + Right * 6.f + Up * 0.5f;
		In.ElbowsOut = Clips ? 0.12f * Hands : 0.f;
		In.ExtraLean = (Clips ? 0.f : -FlinchLeanBack * Hands) + 8.f * Move;  // kaçarken öne atılır
	}
	else if (Pose == EPose::Jumpscare)
	{
		// Ortak yakalama hareketi (Runner ile aynı)
		Grab.Update(this, PoseTimer, T, In);
	}
}

void ANLDrowned::AppearAt(const FTransform& SpawnTransform)
{
	// Spawn noktasından aşağı doğru zemini bul, ayaklar zemine bassın
	FVector Loc = SpawnTransform.GetLocation();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NLDrownedGround), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Loc + FVector(0.f, 0.f, 50.f), Loc - FVector(0.f, 0.f, 2000.f), ECC_Visibility, Params))
	{
		Loc = Hit.ImpactPoint;
	}
	Loc.Z += GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	ArriveRotation = SpawnTransform.GetRotation().Rotator();
	SetActorLocationAndRotation(Loc, SpawnTransform.GetRotation().Rotator(), false, nullptr, ETeleportType::TeleportPhysics);

	SetActorHiddenInGame(false);
	bShown = true;
	bRunning = false;
	bArrived = true;
	Pose = EPose::None;
	StopRunAnimation();
	RouteStart = Loc;

	UGameplayStatics::PlaySoundAtLocation(this, AppearSound, GetActorLocation());
	BreathAudio->Play();
	PlayMontageSafe(AppearMontage, 0.f);
	PlayThreat();
}

float ANLDrowned::PlayCoverFace(bool bCameraFlash)
{
	// Kamerada izlenirken duyulsun diye 2D
	UGameplayStatics::PlaySound2D(this, ScreechSound);
	const float Len = PlayMontageSafe(CoverFaceMontage, -1.f);
	if (Len > 0.f) return Len;
	if (Clips)
	{
		UAnimSequence* Reaction = bCameraFlash ? PickRandom(CameraFlashReactions, LastReaction) : nullptr;
		if (bCameraFlash && CameraFlashReactions.IsValidIndex(DebugNextReaction)) Reaction = CameraFlashReactions[DebugNextReaction];
		if (!Reaction) Reaction = CoverFaceAnimation;
		// Yere düşme uzun: hızlı oynar. Diğerleri kendi hareketini korur, ellerini yüze sadece yüz kapatma animasyonunda kod toplar.
		const bool bFlash = Reaction != CoverFaceAnimation;
		const float ClipLen = Clips->PlayAction(Reaction, Reaction == FlashHitAnimation ? FlashHitPlayRate : CoverFacePlayRate * (bFlash ? 0.85f : 1.f), 0.3f, 0.6f, false, true);
		if (bCameraFlash) UE_LOG(LogTemp, Log, TEXT("NLDrowned: camera light reaction %s (%.1f s)"), *GetNameSafe(Reaction), ClipLen);
		if (ClipLen > 0.f)
		{
			bRunning = false;
			bRunAnimPlaying = false;
			StartPose(bFlash ? EPose::FlashHit : EPose::CoverFace, ClipLen);
			return ClipLen;
		}
	}
	StartPose(EPose::CoverFace, FallbackCoverFaceDuration);
	return FallbackCoverFaceDuration;
}

float ANLDrowned::PlayFlee()
{
	const float Len = PlayMontageSafe(FleeMontage, -1.f);
	if (Len > 0.f) return Len;
	bFleeHandsUp = Pose == EPose::CoverFace;
	const bool bReacted = bFleeHandsUp || Pose == EPose::FlashHit;
	StartPose(EPose::Flee, FallbackFleeDuration);
	FleeDrift = FVector::ZeroVector;
	FleeClipYaw = FleeLastMove = FleeWalkSpeed = 0.f;
	if (Clips && bReacted)
	{
		FleeDrift = (BodyRig->GetBoneLocation(TEXT("pelvis")) - GetActorLocation()).GetClampedToMaxSize2D(200.f);
		FleeDrift.Z = 0.f;
		const FVector Side = BodyRig->GetBoneLocation(TEXT("thigh_r")) - BodyRig->GetBoneLocation(TEXT("thigh_l"));
		const FVector Facing = FVector::CrossProduct(Side, FVector::UpVector);
		if (!Facing.IsNearlyZero(1.f)) FleeClipYaw = FRotator::NormalizeAxis(Facing.Rotation().Yaw - GetActorRotation().Yaw);
		UE_LOG(LogTemp, Log, TEXT("NLDrowned: reaction moved the body %.0f cm, turned it %.0f degrees"), FleeDrift.Size(), FleeClipYaw);
	}

	// Arkasında duvar varsa ona çarpmadan dur
	FleeMaxDistance = FleeDistance;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NLDrownedFlee), false, this);
	const FVector From = GetActorLocation();
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, From - GetActorForwardVector() * (FleeDistance + 40.f), ECC_Visibility, Params))
	{
		FleeMaxDistance = FMath::Max(0.f, Hit.Distance - 40.f);
	}

	// Koşu: sürücü mesh bu süre boyunca koşu animasyonunu oynatır
	PlayRun(FleeRunPlayRate);
	return FallbackFleeDuration;
}

void ANLDrowned::Vanish()
{
	bShown = false;
	bRunning = false;
	bArrived = false;
	Pose = EPose::None;
	Grab.Stop();
	StopRunAnimation();
	if (Clips) Clips->StopActions(0.f);
	SetActorHiddenInGame(true);
	BreathAudio->Stop();
	// Gizlemek yetmez: gölge önbelleği eski gölgeyi bırakabilir. Haritanın altına taşı ki gölge kesin silinsin.
	SetActorLocation(GetActorLocation() - FVector(0.f, 0.f, 20000.f), false, nullptr, ETeleportType::TeleportPhysics);
	if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
	{
		Anim->StopAllMontages(0.f);
	}
}

float ANLDrowned::PerformJumpscare(APlayerController* Victim)
{
	SetActorHiddenInGame(false);
	bShown = true;
	bRunning = false;
	StopRunAnimation();
	BreathAudio->Stop();
	UGameplayStatics::PlaySound2D(this, JumpscareSound);

	// Kameranın önüne ışınlan (yüz ekranın ortasında)
	Grab.Distance = JumpscareDistance;
	Grab.HeadBone = HeadBoneName;
	Grab.FaceCenterOffset = FaceCenterOffset;
	Grab.FallbackHeadHeight = FallbackHeadHeight;
	Grab.Lunge = JumpscareLunge;
	Grab.CameraShake = JumpscareCameraShake;
	Grab.Begin(this, GetMesh(), Victim);

	const float Len = PlayMontageSafe(JumpscareMontage, -1.f);
	if (Len > 0.f)
	{
		Grab.Stop();
		return Len;
	}
	// Yakalanan saldırılardan rastgele biri; yoksa kodla: kollarıyla yakalar
	const float Duration = Grab.Start(Clips, AttackAnimations, FallbackJumpscareDuration);
	StartPose(EPose::Jumpscare, Duration);
	return Duration;
}

float ANLDrowned::PlayMontageSafe(UAnimMontage* Montage, float Fallback)
{
	if (Montage)
	{
		if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
		{
			const float Len = Anim->Montage_Play(Montage);
			if (Len > 0.f) return Len;
		}
	}
	return Fallback;
}

void ANLDrowned::StopRunAnimation()
{
	if (!bRunAnimPlaying) return;
	bRunAnimPlaying = false;
	if (Clips)
	{
		Clips->StopActions(0.5f);
		return;
	}
	// Normal bekleme animasyonuna (AnimBP) geri dön
	GetMesh()->SetPlayRate(1.f);
	GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
}

bool ANLDrowned::PlayRun(float Rate)
{
	if (Clips)
	{
		// Yürüyüş klipleri, gerçek hızla (Tick)
		Clips->StopActions(Pose == EPose::Flee ? FleeBlend : 0.7f);
		bRunAnimPlaying = true;
		return true;
	}
	if (!FleeRunAnimation) return false;
	UAnimSequence* Run = Cast<UAnimSequence>(FleeRunAnimation);
	if (Clips && Run)
	{
		Clips->PlayAction(Run, Rate, 0.2f, 0.2f, true);
	}
	else
	{
		GetMesh()->PlayAnimation(FleeRunAnimation, true);
		GetMesh()->SetPlayRate(Rate);
	}
	bRunAnimPlaying = true;
	return true;
}

void ANLDrowned::PlayThreat()
{
	if (bStandStill) return;
	// Kameranın önünde: kollarını kaldırıp tehdit eder (ışık yiyene ya da çekilene kadar döner)
	UAnimSequence* Look = PickRandom(CameraLooks, LastLook);
	if (!Look) Look = ThreatAnimation;
	if (Clips && Look)
	{
		const float Rate = FMath::Max(CameraLookPlayRate, 0.05f);
		Clips->PlayAction(Look, Rate, 1.4f, 0.8f, true);
		LookTimer = FMath::Clamp(Look->GetPlayLength() / Rate, 5.f, 9.f);
	}
}

// ------------------------------------------------------------------ Hat üzerinde koşma

bool ANLDrowned::FindRoute(const FVector& From, const FVector& To, TArray<FVector>& OutPoints) const
{
	OutPoints.Reset();
	UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), From, To);
	if (!Path || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 2) return false;
	OutPoints = Path->PathPoints;
	return true;
}

bool ANLDrowned::FindSeenRoute(const FVector& Spot, const FVector& Back, const ANLSecurityCamera* Camera, TArray<FVector>& Points) const
{
	Points.Reset();
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation SpotNav;
	if (Nav && Nav->ProjectPointToNavigation(Spot, SpotNav, FVector(150.f, 150.f, 400.f)))
	{
		// Her yönden dene; kameranın en çok gördüğü yol kazanır. Görüntünün dışından girsin, birden belirmesin.
		float BestScore = -100.f;
		for (int32 Angle = -165; Angle <= 180; Angle += 15)
		{
			const FVector Dir = Back.RotateAngleAxis(Angle, FVector::UpVector);
			for (const float Part : { 1.f, 0.7f, 0.45f })
			{
				FNavLocation StartNav;
				TArray<FVector> Route;
				if (!Nav->ProjectPointToNavigation(Spot + Dir * ApproachDistance * Part, StartNav, FVector(200.f, 200.f, 500.f)) || !FindRoute(StartNav.Location, SpotNav.Location, Route)) continue;
				float Length = 0.f;
				for (int32 i = 1; i < Route.Num(); ++i) Length += FVector::Dist(Route[i - 1], Route[i]);
				if (Length < 250.f || Length > ApproachDistance * 1.7f) continue;
				bool bStartSeen = false;
				const float Seen = Camera ? Camera->GetSeenShare(Route, bStartSeen, this) : 0.f;
				const float Far = FVector::Dist(Route[0], Spot);
				float Score = Camera ? FMath::Min(Seen * Length, 700.f) / 100.f : 0.f;
				if (bStartSeen) Score -= Far > 900.f ? 1.f : 3.f;
				Score -= FMath::Abs(Angle) / 90.f + FMath::Max(0.f, Length - Far) / 400.f;
				if (Score > BestScore) { BestScore = Score; Points = Route; }
			}
		}
	}
	return Points.Num() >= 2;
}

void ANLDrowned::SetWatchCamera(const ANLSecurityCamera* Camera)
{
	WatchCamera = Camera;
}

void ANLDrowned::ApproachTo(const FTransform& SpawnTransform, const ANLSecurityCamera* Camera)
{
	const FVector Spot = SpawnTransform.GetLocation();
	// Spawn noktası kameraya bakar: gerisi kameradan uzak taraf
	const FVector Back = -SpawnTransform.GetRotation().GetForwardVector().GetSafeNormal2D();
	WatchCamera = Camera;
	TArray<FVector> Points;
	FindSeenRoute(Spot, Back, Camera, Points);
	if (Points.Num() < 2)
	{
		UE_LOG(LogTemp, Log, TEXT("NLDrowned: no route to %s, appearing in place"), *Spot.ToCompactString());
		AppearAt(SpawnTransform);
		return;
	}

	ArriveRotation = SpawnTransform.GetRotation().Rotator();
	RouteStart = Points[0];
	SetActorLocationAndRotation(Points[0] + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),
		FRotator(0.f, (Points[1] - Points[0]).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorHiddenInGame(false);
	bShown = true;
	bArrived = false;
	Pose = EPose::None;
	BreathAudio->Play();
	StartRun(Points, false);
	bool bStartSeen = false;
	const float Seen = Camera ? Camera->GetSeenShare(Points, bStartSeen, this) : 0.f;
	UE_LOG(LogTemp, Log, TEXT("NLDrowned: running to the camera (%d points, %.0f cm, %.0f%% of the way on camera, starts %s)"), Points.Num(), FVector::Dist(Points[0], Points.Last()), Seen * 100.f, bStartSeen ? TEXT("in view") : TEXT("out of view"));
}

void ANLDrowned::RunOffAndVanish()
{
	if (!bShown) return;
	TArray<FVector> Points;
	FNavLocation Here;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (Nav && Nav->ProjectPointToNavigation(GetActorLocation(), Here, FVector(150.f, 150.f, 400.f)) && FVector::Dist2D(Here.Location, RouteStart) > 200.f)
	{
		FindRoute(Here.Location, RouteStart, Points);
	}
	// Yürümeden belirdiyse (ya da geldiği yol kapandıysa) görüntünün ortasında yok olmasın: dışarı çıkan bir yol bulur
	if (Points.Num() < 2 && FindSeenRoute(GetActorLocation(), -ArriveRotation.Vector(), WatchCamera.Get(), Points)) Algo::Reverse(Points);
	if (Points.Num() < 2)
	{
		Vanish();
		return;
	}
	Pose = EPose::None;
	StartRun(Points, true);
}

void ANLDrowned::FaceTowards(const FVector& Location)
{
	const FVector To = (Location - GetActorLocation()).GetSafeNormal2D();
	if (!To.IsNearlyZero()) SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
	bRunning = false;
	StopRunAnimation();
}

void ANLDrowned::StartRun(const TArray<FVector>& Points, bool bOff)
{
	RunPath = Points;
	RunIndex = 1;
	RunTimer = 0.f;
	bRunOff = bOff;
	bRunning = true;
	PlayRun(FleeRunPlayRate);
}

void ANLDrowned::UpdateRun(float DeltaSeconds)
{
	RunTimer += DeltaSeconds;
	if (bRunOff && RunTimer > RunOffMaxTime)
	{
		Vanish();
		return;
	}

	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FVector Loc = GetActorLocation() - FVector(0.f, 0.f, HalfHeight);
	float Step = RunSpeed * (Clips ? Clips->GetHeavyPace() : 1.f) * DeltaSeconds;
	// Keskin dönüşte önce ağır ağır döner, dönerken yana doğru kaymaz
	if (RunIndex < RunPath.Num())
	{
		const FVector Ahead = (RunPath[RunIndex] - Loc).GetSafeNormal2D();
		if (!Ahead.IsNearlyZero()) Step *= FMath::GetMappedRangeValueClamped(FVector2D(0.2, 0.85), FVector2D(0.2, 1.0), FVector::DotProduct(Ahead, GetActorForwardVector()));
	}
	while (Step > 0.f && RunIndex < RunPath.Num())
	{
		const FVector Target = RunPath[RunIndex];
		const float D = FVector::Dist(Loc, Target);
		if (D <= Step) { Loc = Target; Step -= D; ++RunIndex; }
		else { Loc += (Target - Loc) / D * Step; Step = 0.f; }
	}
	// Koştuğu yöne döner (yumuşak)
	const FVector Dir = RunIndex < RunPath.Num() ? (RunPath[RunIndex] - Loc).GetSafeNormal2D() : FVector::ZeroVector;
	FRotator Rot = GetActorRotation();
	if (!Dir.IsNearlyZero())
	{
		const float Off = FRotator::NormalizeAxis(Dir.Rotation().Yaw - Rot.Yaw);
		Rot = FRotator(0.f, Rot.Yaw + FMath::Clamp(Off * FMath::Min(DeltaSeconds * 2.5f, 1.f), -120.f * DeltaSeconds, 120.f * DeltaSeconds), 0.f);
	}
	SetActorLocationAndRotation(Loc + FVector(0.f, 0.f, HalfHeight), Rot, false, nullptr, ETeleportType::TeleportPhysics);

	if (RunIndex >= RunPath.Num())
	{
		bRunning = false;
		StopRunAnimation();
		if (bRunOff)
		{
			Vanish();
			return;
		}
		// Kameranın önüne vardı: kameraya döner ve bekler
		bArrived = true;
		UGameplayStatics::PlaySoundAtLocation(this, AppearSound, GetActorLocation());
		PlayMontageSafe(AppearMontage, 0.f);
		PlayThreat();
	}
}
