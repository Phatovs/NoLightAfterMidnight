#include "NLRunner.h"
#include "NLDefaults.h"
#include "NLPlayerCharacter.h"
#include "NLGameMode.h"
#include "AIController.h"
#include "Components/SphereComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NLBodyRigComponent.h"
#include "NLCreatureLooks.h"
#include "Engine/SkeletalMesh.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "NLHideDoor.h"
#include "NLDread.h"
#include "EngineUtils.h"
#include "Components/PointLightComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogNLRunner, Log, All);

ANLRunner::ANLRunner()
{
	// Varsayılan sesler (Content/Audio/NL)
	NL_DEFAULT_SOUND(ChaseStartScream, "runner_scream");
	NL_DEFAULT_SOUND(ChaseLoopSound, "runner_chase_loop");
	NL_DEFAULT_SOUND(KillSound, "kill");
	NL_DEFAULT_SOUND(StepSound, "monster_step");
	NL_DEFAULT_SOUND(RetreatSound, "runner_retreat");

	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> IdleFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	Locomotion.Idle = IdleFinder.Get();
	NL_DEFAULT_ANIM(Locomotion.WalkFwd, "AS_NL_Walk_Fwd");
	NL_DEFAULT_ANIM(Locomotion.RunFwd, "AS_NL_Run_Fwd");
	Locomotion.WalkStride = 215.f;
	Locomotion.RunBlendStart = 120.f;
	Locomotion.RunBlendEnd = 520.f;
	Locomotion.FullWalkSpeed = 30.f;
	Locomotion.RunStride = 300.f;
	FNLJumpscareGrab::AddDefaultAttacks(AttackAnimations);

	// UE mankeni (Manny/Quinn) kapsülün altına ve ileri bakacak şekilde hizala
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));

	// GetMesh() görünmez sürücü (koşu animasyonu); görünen gövde BodyRig
	GetMesh()->SetHiddenInGame(true);
	GetMesh()->SetCastShadow(false);
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	BodyRig = CreateDefaultSubobject<UNLBodyRigComponent>(TEXT("BodyRig"));
	BodyRig->SetupAttachment(GetCapsuleComponent());
	BodyRig->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	BodyRig->bHideHead = false;
	BodyRig->SetCastShadow(true);

	PrimaryActorTick.bCanEverTick = true;

	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 170.f, 0.f);

	KillSphere = CreateDefaultSubobject<USphereComponent>(TEXT("KillSphere"));
	KillSphere->SetupAttachment(GetCapsuleComponent());
	KillSphere->SetSphereRadius(80.f);
	KillSphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));

	ChaseAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("ChaseAudio"));
	ChaseAudio->SetupAttachment(GetCapsuleComponent());
	ChaseAudio->bAutoActivate = false;

	FaceLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FaceLight"));
	FaceLight->SetupAttachment(GetCapsuleComponent());
	FaceLight->SetRelativeLocation(FVector(38.f, 0.f, 20.f));   // yüzün önü-altı
	FaceLight->SetIntensityUnits(ELightUnits::Candelas);
	FaceLight->SetIntensity(6.f);
	FaceLight->SetAttenuationRadius(140.f);
	FaceLight->SetLightColor(FLinearColor(0.75f, 0.82f, 1.f));
	FaceLight->SetCastShadows(false);
	FaceLight->SetVisibility(false);
}

void ANLRunner::BeginPlay()
{
	Super::BeginPlay();

	HomeTransform = GetActorTransform();
	KillSphere->SetSphereRadius(KillRadius);
	KillSphere->OnComponentBeginOverlap.AddDynamic(this, &ANLRunner::OnKillSphereOverlap);
	if (ChaseLoopSound) ChaseAudio->SetSound(ChaseLoopSound);
	UNLClipAnimInstance::MakeVoicePositional(ChaseAudio);

	if (USkeletalMesh* Body = GetMesh()->GetSkeletalMeshAsset())
	{
		BodyRig->SetSkinnedAssetAndUpdate(Body);
	}
	BodyRig->SetRelativeLocationAndRotation(GetMesh()->GetRelativeLocation(), GetMesh()->GetRelativeRotation());
	BodyRig->ApplyCreatureLook(GetDefault<UNLCreatureLooks>()->Runner);
	if (!SpawnMontage && !KillMontage) Clips = UNLClipAnimInstance::Install(GetMesh(), Locomotion);
	if (Clips) Clips->SetStepSound(StepSound, 1.f);
	BodyRig->SetDriver(GetMesh());
	FNLBodyPoseInput& In = BodyRig->GetPoseInput();
	In.bHoldFlashlight = false;
	In.IdleArmHold = 0.f;   // koşarken kollar serbestçe sallansın
	In.bAnimatedArms = Clips != nullptr;

	SetDormant(true);
}

void ANLRunner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Yakalama jumpscare (Boğulmuş ile aynı hareket)
	if (Grab.IsActive())
	{
		GrabTimer += DeltaSeconds;
		FNLBodyPoseInput& In = BodyRig->GetPoseInput();
		In.View = GetActorTransform();
		Grab.Update(this, GrabTimer, FMath::Clamp(GrabTimer / FMath::Max(GrabDuration, 0.1f), 0.f, 1.f), In);
		return;
	}

	// Kapının dışında zorluyor (kapı aktörü yönetir)
	if (bDoorAssault) return;

	// Bekliyor: oyuncu tamirden (ya da başka bir işten) çıkınca koşmaya başla
	if (bPendingChase)
	{
		ANLPlayerCharacter* Waiting = ChaseTarget.Get();
		if (!Waiting || Waiting->GetMode() == ENLPlayerMode::Dead)
		{
			bPendingChase = false;
			ChaseTarget.Reset();
		}
		else if (PendingDelay > 0.f)
		{
			PendingDelay -= DeltaSeconds;   // pusu: çığlıktan sonra bekler
		}
		else if (Waiting->GetMode() != ENLPlayerMode::Repairing)
		{
			StartChase(Waiting, PendingSpawn);
		}
		return;
	}

	if (bLeaving) { TickLeave(DeltaSeconds); return; }
	if (!bChasing) return;

	// Koşarken hırlar, ara ara (ve koşmaya başlarken) bağırır
	{
		FNLBodyPoseInput& In = BodyRig->GetPoseInput();
		In.MouthTalk = 0.65f;
		GetCharacterMovement()->MaxWalkSpeed = ChaseSpeed * (Clips ? Clips->GetHeavyPace() : 1.f);
		if (Clips)
		{
			In.HeavyPhase = Clips->GetPhase();
			In.HeavyAlpha = FMath::FInterpTo(In.HeavyAlpha, 1.f, DeltaSeconds, 3.f);
		}
		In.MouthOpen = FMath::Fmod(FMath::Max(ChaseDuration - ChaseTimer, 0.f), 3.4f) < 1.2f ? 1.f : 0.f;
	}

	ANLPlayerCharacter* Target = ChaseTarget.Get();
	if (!Target || Target->GetMode() == ENLPlayerMode::Dead)
	{
		StopChase();
		return;
	}

	TickHunt(Target, DeltaSeconds);
	if (!bChasing) return;

	// Mesafe kontrolü (overlap kaçarsa yedek). Oturan oyuncunun dibine kadar yürüyemez: biraz daha uzaktan yakalar.
	const float Reach = Target->GetMode() == ENLPlayerMode::Seated ? SniffDistance + 60.f : KillRadius;
	if (CanCatch() && FVector::DistSquared(GetActorLocation(), Target->GetActorLocation()) < FMath::Square(Reach))
	{
		KillTarget();
		return;
	}

	ChaseTimer -= DeltaSeconds;
	if (ChaseDuration > 0.f && ChaseTimer <= 0.f) BeginLeave();
}

// ------------------------------------------------------------------ Kör av

void ANLRunner::MakeNoise(const UObject* Context, const FVector& Location, float Radius, bool bLure)
{
	UWorld* W = Context ? Context->GetWorld() : nullptr;
	if (!W) return;
	for (TActorIterator<ANLRunner> It(W); It; ++It)
	{
		if (!It->bChasing || FVector::Dist(It->GetActorLocation(), Location) > Radius * It->HearingScale) continue;
		// Oyuncuyu duyarken uzaktaki patlamaya dönmez
		if (bLure && It->ChargeLeft > 0.f) continue;
		UE_LOG(LogNLRunner, Log, TEXT("Runner heard a noise %.0f cm away%s"), FVector::Dist(It->GetActorLocation(), Location), bLure ? TEXT(" (lure)") : TEXT(""));
		It->Hear(Location, false);
		if (bLure) It->HeardAge = 10.f;   // oyuncunun yeri değil: yakalama sayılmaz
	}
}

void ANLRunner::Hear(const FVector& Location, bool bCharge)
{
	HeardAt = Location;
	HeardAge = 0.f;
	LostTime = 0.f;
	Hunt = EHunt::Go;
	if (!bCharge) return;
	if (ChargeLeft <= 0.f && ScreamCooldown <= 0.f)
	{
		ScreamCooldown = 14.f;
		UGameplayStatics::PlaySoundAtLocation(this, ChaseStartScream, GetActorLocation());
		UE_LOG(LogNLRunner, Log, TEXT("Runner heard the player running, charging"));
	}
	ChargeLeft = 2.2f;
}

bool ANLRunner::CanCatch() const
{
	// Dibinde duran, ses çıkarmayan oyuncuyu bulamaz
	return HeardAge < 0.5f || (ChargeLeft > 0.f && HeardAge < 2.2f);
}

void ANLRunner::MoveTo(const FVector& Location, float Acceptance)
{
	// Sesin geldiği yer yürünür olmayabilir (sandalye, kapı kanadı): en yakın yürünür noktaya gider
	FVector Goal = Location;
	FNavLocation Near;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (Nav && Nav->ProjectPointToNavigation(Location, Near, FVector(250.f, 250.f, 300.f))) Goal = Near.Location;
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->MoveToLocation(Goal, Acceptance, false, true, true, true);
}

bool ANLRunner::PickSearchPoint(const ANLPlayerCharacter* Target)
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav) return false;
	const FVector Center = bHouseVisit ? FMath::Lerp(HouseLocation, HeardAt, 0.5f) : HeardAt;
	for (int32 i = 0; i < 16; ++i)
	{
		FNavLocation P;
		if (!Nav->GetRandomReachablePointInRadius(Center, SearchRadius, P)) continue;
		if (FVector::Dist2D(P.Location, GetActorLocation()) < 200.f) continue;
		// Duran oyuncunun içinden geçmez, yanından geçer
		if (FMath::PointDistToSegment(Target->GetActorLocation(), GetActorLocation(), P.Location + FVector(0.f, 0.f, 90.f)) < 110.f) continue;
		SearchPoint = P.Location;
		return true;
	}
	return false;
}

void ANLRunner::TickHunt(ANLPlayerCharacter* Target, float DeltaSeconds)
{
	const FVector Here = GetActorLocation(), There = Target->GetActorLocation();
	const float Dist = FVector::Dist(Here, There);
	HeardAge += DeltaSeconds;
	LostTime += DeltaSeconds;
	ChargeLeft = FMath::Max(0.f, ChargeLeft - DeltaSeconds);
	ScreamCooldown -= DeltaSeconds;

	// Oyuncunun çıkardığı ses
	const bool bMoving = Target->GetMode() == ENLPlayerMode::Walking && Target->GetVelocity().SizeSquared2D() > FMath::Square(40.f);
	const bool bSprint = bMoving && Target->IsSprinting();
	const float Loud = (bSprint ? HearSprint : bMoving ? HearWalk : Target->IsStaminaDepleted() ? HearPanting : 0.f) * HearingScale;
	const bool bHears = Dist < Loud;
	if (bHears) Hear(There, bSprint);

	GetCharacterMovement()->MaxWalkSpeed *= ChargeLeft > 0.f ? ChargeSpeedScale : 1.f;
	ChaseAudio->SetVolumeMultiplier(ChargeLeft > 0.f ? 1.f : bHears ? 0.7f : 0.4f);
	// Duymadığı oyuncuya takılıp kalmasın
	GetCapsuleComponent()->IgnoreActorWhenMoving(Target, !CanCatch());

	RepathTimer -= DeltaSeconds;
	switch (Hunt)
	{
	case EHunt::Go:
	{
		// Oyuncu sustuysa tam üstüne basmaz: biraz ötesinde durup dinler
		const float Stop = bHears ? 10.f : FVector::Dist2D(HeardAt, There) < 120.f ? SniffDistance : 60.f;
		if (!bHears && (FVector::Dist2D(Here, HeardAt) < Stop + 35.f || LostTime > SearchTime + 20.f))
		{
			Hunt = EHunt::Listen;
			ListenLeft = ListenTime;
			if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
			UE_LOG(LogNLRunner, Log, TEXT("Runner lost the sound, listening (player %.0f cm away)"), Dist);
			LostTime = 0.f;
			break;
		}
		if (RepathTimer > 0.f) break;
		RepathTimer = RepathInterval;
		// Yakındaysa ve arada engel yoksa dosdoğru üstüne koşar: kapı eşiğindeki NavMesh boşluğunda ileri geri takılmasın
		bool bStraight = bHears && FVector::Dist2D(Here, There) < 350.f && FMath::Abs(Here.Z - There.Z) < 80.f;
		if (bStraight)
		{
			FHitResult Block;
			FCollisionQueryParams Query(SCENE_QUERY_STAT(NLRunnerStraight), false, this);
			Query.AddIgnoredActor(Target);
			const UCapsuleComponent* Cap = GetCapsuleComponent();
			bStraight = !GetWorld()->SweepSingleByChannel(Block, Here, FVector(There.X, There.Y, Here.Z), FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius() * 0.8f, Cap->GetScaledCapsuleHalfHeight() * 0.7f), Query);
		}
		if (bHears)
		{
			if (AAIController* AI = Cast<AAIController>(GetController())) AI->MoveToActor(Target, 10.f, false, !bStraight);
		}
		else MoveTo(HeardAt, Stop);
		if (FMath::FloorToInt(LostTime) % 5 == 0 && FMath::Frac(LostTime) < RepathInterval) UE_LOG(LogNLRunner, Log, TEXT("Runner walks to the sound: %.0f cm left, speed %.0f, player %.0f cm away"), FVector::Dist2D(Here, HeardAt), GetVelocity().Size2D(), Dist);
		break;
	}
	case EHunt::Listen:
		ListenLeft -= DeltaSeconds;
		if (ListenLeft > 0.f) break;
		if (LostTime > SearchTime || !PickSearchPoint(Target)) { BeginLeave(); break; }
		Hunt = EHunt::Search;
		LegTime = 0.f;
		MoveTo(SearchPoint, 40.f);
		break;
	case EHunt::Search:
		LegTime += DeltaSeconds;
		if (FVector::Dist2D(Here, SearchPoint) < 90.f || LegTime > 7.f)
		{
			Hunt = EHunt::Listen;
			ListenLeft = ListenTime * FMath::FRandRange(0.5f, 1.f);
			if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
		}
		break;
	}
}

void ANLRunner::BeginLeave()
{
	if (!bChasing) return;
	UE_LOG(LogNLRunner, Log, TEXT("Runner gives up and walks away"));
	UGameplayStatics::PlaySoundAtLocation(this, RetreatSound, GetActorLocation());
	const ANLPlayerCharacter* Target = ChaseTarget.Get();
	bChasing = false;
	bLeaving = true;
	LeaveTimer = 0.f;
	ChaseAudio->SetVolumeMultiplier(0.3f);
	GetCharacterMovement()->MaxWalkSpeed = ChaseSpeed;
	MoveTo(FindSpawnPoint(Target, 1200.f, 2600.f).GetLocation(), 60.f);
}

void ANLRunner::TickLeave(float DeltaSeconds)
{
	LeaveTimer += DeltaSeconds;
	if (Clips)
	{
		FNLBodyPoseInput& In = BodyRig->GetPoseInput();
		In.HeavyPhase = Clips->GetPhase();
		In.MouthOpen = 0.f;
	}
	const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0);
	bool bSeen = false;
	if (P)
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(NLRunnerLeave), false, this);
		Q.AddIgnoredActor(P);
		const FVector Eye = P->GetPawnViewLocation();
		bSeen = FVector::DotProduct((GetActorLocation() - Eye).GetSafeNormal(), P->GetControlRotation().Vector()) > 0.4f
			&& !GetWorld()->LineTraceSingleByChannel(Hit, Eye, GetActorLocation() + FVector(0.f, 0.f, 50.f), ECC_Visibility, Q);
	}
	const bool bFar = !P || FVector::Dist2D(P->GetActorLocation(), GetActorLocation()) > 700.f;
	if ((LeaveTimer > 3.f && !bSeen && bFar) || LeaveTimer > 25.f) StopChase();
}

void ANLRunner::PrepareHouseVisit(ANLPlayerCharacter* Target, const FVector& House)
{
	if (IsChasing() || !Target) return;
	if (bLeaving) StopChase();
	const FTransform From = FindSpawnPoint(Target, 1400.f, 3000.f);
	UE_LOG(LogNLRunner, Log, TEXT("Runner comes to the house from %s"), *From.GetLocation().ToCompactString());
	StartChase(Target, From);
	bHouseVisit = true;
	// Masanın kendisi yürünemez: yanındaki en yakın yürünür nokta
	HouseLocation = House;
	FNavLocation Near;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (Nav && Nav->ProjectPointToNavigation(House, Near, FVector(300.f, 300.f, 250.f))) HouseLocation = Near.Location;
	HeardAt = HouseLocation;
	ChaseTimer = FMath::Max(ChaseDuration, 60.f);
	if (UNLDreadSubsystem* Dread = UNLDreadSubsystem::Get(this)) Dread->Herald(From.GetLocation(), 2.5f, LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/NL/dist_footsteps.dist_footsteps")), 1.3f);
}

void ANLRunner::PrepareChase(ANLPlayerCharacter* Target)
{
	if (bChasing || bPendingChase || !Target) return;
	if (bLeaving) StopChase();

	ChaseTarget = Target;
	bPendingChase = true;
	PendingDelay = 0.f;
	PendingSpawn = FindSpawnPoint(Target);
	// Uzaktan gelen çığlık: geliyor. Henüz koşmaz, oyuncu tamirden çıkınca başlar.
	UGameplayStatics::PlaySoundAtLocation(this, ChaseStartScream, PendingSpawn.GetLocation());
	UE_LOG(LogNLRunner, Log, TEXT("Runner spawned far away at %s (%.0f cm), waiting for the player to leave the repair"),
		*PendingSpawn.GetLocation().ToCompactString(), FVector::Dist(PendingSpawn.GetLocation(), Target->GetActorLocation()));
}

void ANLRunner::PrepareAmbush(ANLPlayerCharacter* Target, float Delay, float MinDistance, float MaxDistance)
{
	if (bChasing || bPendingChase || bDoorAssault || !Target) return;
	if (bLeaving) StopChase();

	ChaseTarget = Target;
	bPendingChase = true;
	PendingDelay = FMath::Max(Delay, 0.f);
	PendingSpawn = FindSpawnPoint(Target, MinDistance, MaxDistance);
	// Uyarı: uzaktan gelen çığlık, mesafeden bağımsız net duyulur (oyuncuya saklanma fırsatı)
	UGameplayStatics::PlaySound2D(this, ChaseStartScream, 1.f);
	UE_LOG(LogNLRunner, Log, TEXT("Runner ambush: scream, will chase in %.1f s from %s (%.0f cm)"), PendingDelay,
		*PendingSpawn.GetLocation().ToCompactString(), FVector::Dist(PendingSpawn.GetLocation(), Target->GetActorLocation()));
}

FTransform ANLRunner::FindSpawnPoint(const ANLPlayerCharacter* Target) const
{
	return FindSpawnPoint(Target, SpawnMinDistance, SpawnMaxDistance);
}

FTransform ANLRunner::FindSpawnPoint(const ANLPlayerCharacter* Target, float MinDistance, float MaxDistance) const
{
	// Oyuncunun ulaşılabilir NavMesh noktalarından: yeterince uzak ve tercihen görüş dışı olanı seç
	FTransform Best = HomeTransform;
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav || !Target) return Best;

	// Oturan oyuncu yürünür yerde değildir: en yakın yürünür nokta
	FVector From = Target->GetActorLocation();
	FNavLocation Start;
	if (Nav->ProjectPointToNavigation(From, Start, FVector(300.f, 300.f, 250.f))) From = Start.Location;
	const FVector Eye = From + FVector(0.f, 0.f, 60.f);
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	float BestScore = -1.f;
	for (int32 i = 0; i < 32; ++i)
	{
		FNavLocation P;
		if (!Nav->GetRandomReachablePointInRadius(From, MaxDistance, P)) continue;
		const float D = FVector::Dist2D(P.Location, From);
		if (D < MinDistance) continue;

		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(NLRunnerSpawn), false, Target);
		const bool bOutOfSight = GetWorld()->LineTraceSingleByChannel(Hit, Eye, P.Location + FVector(0.f, 0.f, 100.f), ECC_Visibility, Params);
		const float Score = (bOutOfSight ? 10000.f : 0.f) + D;
		if (Score > BestScore)
		{
			BestScore = Score;
			const FVector Loc = P.Location + FVector(0.f, 0.f, HalfHeight + 2.f);
			Best = FTransform(FRotator(0.f, (From - Loc).Rotation().Yaw, 0.f), Loc);
		}
	}
	return Best;
}

void ANLRunner::StartChase(ANLPlayerCharacter* Target, const FTransform& From)
{
	if (bChasing || !Target) return;
	bPendingChase = false;

	ChaseTarget = Target;
	bChasing = true;
	ChaseTimer = ChaseDuration;
	RepathTimer = 0.f;
	// Oyuncunun yerini bir kez bilir (çığlığı attıran ses); sonrası kulağına kalmış
	bLeaving = bHouseVisit = false;
	Hunt = EHunt::Go;
	HeardAt = Target->GetActorLocation();
	HeardAge = 10.f;
	ChargeLeft = LostTime = ScreamCooldown = 0.f;

	SetActorTransform(From, false, nullptr, ETeleportType::TeleportPhysics);
	SetDormant(false);
	ChaseAudio->Play();

	// Teşhis: NavMesh var mı, oyuncuya yol bulunuyor mu?
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* NavData = Nav ? Nav->GetDefaultNavDataInstance() : nullptr;
	const UNavigationPath* Path = UNavigationSystemV1::FindPathToActorSynchronously(this, GetActorLocation(), Target);
	UE_LOG(LogNLRunner, Log, TEXT("Chase started: controller=%s navdata=%s path=%s points=%d"),
		*GetNameSafe(GetController()), *GetNameSafe(NavData),
		Path && Path->IsValid() ? (Path->IsPartial() ? TEXT("partial") : TEXT("ok")) : TEXT("NONE"),
		Path ? Path->PathPoints.Num() : 0);
	if (!NavData)
	{
		UE_LOG(LogNLRunner, Warning, TEXT("Runner: no NavMesh in the level! Add a NavMeshBoundsVolume covering the area."));
	}

	if (SpawnMontage)
	{
		if (UAnimInstance* Anim = GetMesh()->GetAnimInstance()) Anim->Montage_Play(SpawnMontage);
	}
}

void ANLRunner::StopChase()
{
	if (bChasing) UE_LOG(LogNLRunner, Log, TEXT("Runner chase ended"));
	bChasing = false;
	bPendingChase = bLeaving = bHouseVisit = bDoorAssault = false;
	ChaseTarget.Reset();
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}
	SetDormant(true);
}

void ANLRunner::SetDormant(bool bDormant)
{
	SetActorHiddenInGame(bDormant);
	SetActorEnableCollision(!bDormant);
	if (bDormant)
	{
		// Gizlemek yetmez: gölge önbelleği eski gölgeyi bırakabilir. Haritanın altına taşı (StartChase evine geri koyar).
		Grab.Stop();
		FaceLight->SetVisibility(false);
		FNLBodyPoseInput& In = BodyRig->GetPoseInput();
		In.ReachAlphaL = In.ReachAlphaR = In.ElbowsOut = In.ExtraLean = In.HeavyAlpha = 0.f;
		SetActorLocation(GetActorLocation() - FVector(0.f, 0.f, 20000.f), false, nullptr, ETeleportType::TeleportPhysics);
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = ChaseSpeed;
	if (bDormant)
	{
		Move->DisableMovement();     // gizliyken düşmesin
		ChaseAudio->Stop();
	}
	else
	{
		Move->SetMovementMode(MOVE_Walking);
	}
}

void ANLRunner::OnKillSphereOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bChasing && OtherActor && OtherActor == ChaseTarget.Get() && CanCatch())
	{
		KillTarget();
	}
}

void ANLRunner::KillTarget()
{
	UE_LOG(LogNLRunner, Log, TEXT("Runner caught the player"));
	ANLPlayerCharacter* Target = ChaseTarget.Get();
	bChasing = false;

	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->DisableMovement();
	ChaseAudio->Stop();

	if (Target) Target->Die();
	UGameplayStatics::PlaySound2D(this, KillSound);

	float KillTime = FallbackKillDuration;
	bool bMontage = false;
	if (KillMontage)
	{
		if (UAnimInstance* Anim = GetMesh()->GetAnimInstance())
		{
			const float Len = Anim->Montage_Play(KillMontage);
			if (Len > 0.f) { KillTime = Len; bMontage = true; }
		}
	}

	if (bMontage)
	{
		// Montaj varsa eski davranış: oyuncuya dön, oyuncu ona baksın
		if (Target)
		{
			const FVector ToPlayer = Target->GetActorLocation() - GetActorLocation();
			SetActorRotation(FRotator(0.f, ToPlayer.Rotation().Yaw, 0.f));
			Target->LookAtKiller(this);
		}
	}
	else
	{
		// Boğulmuş ile aynı jumpscare: kameranın önüne atılır, kollarıyla yakalar
		BeginGrab(Target ? Cast<APlayerController>(Target->GetController()) : nullptr);
	}

	if (ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>())
	{
		GM->TriggerGameOver(ENLGameOverReason::Runner, KillTime);
	}
}

void ANLRunner::BeginGrab(APlayerController* Victim)
{
	SetActorHiddenInGame(false);
	SetActorEnableCollision(false);
	Grab.Distance = JumpscareDistance;
	Grab.Lunge = JumpscareLunge;
	Grab.CameraShake = JumpscareCameraShake;
	Grab.Begin(this, GetMesh(), Victim);
	GrabTimer = 0.f;
	GrabDuration = Grab.Start(Clips, AttackAnimations, FallbackKillDuration);
}

void ANLRunner::BeginDoorAssault(ANLHideDoor* Door)
{
	if (!Door) return;
	UE_LOG(LogNLRunner, Log, TEXT("Runner reached the door, forcing it"));
	bChasing = false;
	bPendingChase = false;
	bDoorAssault = true;
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();

	// Kapının dışında, kapıya dönük dur (kapı kapalı: görünmez ama kapı aralandıkça seçilebilir)
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Loc = Door->GetOutsideLocation() + FVector(0.f, 0.f, HalfHeight + 2.f);
	const FRotator Face(0.f, Door->GetActorRotation().Yaw, 0.f);
	SetActorLocationAndRotation(Loc, Face, false, nullptr, ETeleportType::TeleportPhysics);
	SetDormant(false);
	GetCharacterMovement()->DisableMovement();
	ChaseAudio->Stop();
}

void ANLRunner::LeaveDoor()
{
	UE_LOG(LogNLRunner, Log, TEXT("Runner gave up on the door and left"));
	bDoorAssault = false;
	StopChase();
}

void ANLRunner::DoorKill(ANLPlayerCharacter* Target)
{
	bDoorAssault = false;
	ChaseTarget = Target;
	SetDormant(false);
	FaceLight->SetVisibility(!BodyRig->HasCreatureLook());   // takılı modelde yakalama kendi ışığını açar
	KillTarget();
}
