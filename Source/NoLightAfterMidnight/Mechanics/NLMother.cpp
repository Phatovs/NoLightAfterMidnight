#include "NLMother.h"
#include "NLDefaults.h"
#include "NLBodyRigComponent.h"
#include "NLCreatureLooks.h"
#include "NLGameMode.h"
#include "NLPlayerCharacter.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogNLMother, Log, All);

ANLMother::ANLMother()
{
	// Varsayılan sesler (Content/Audio/NL)
	NL_DEFAULT_SOUND(ScreamSound, "mother_scream");
	NL_DEFAULT_SOUND(RunLoopSound, "mother_run_loop");
	NL_DEFAULT_SOUND(KillSound, "kill");
	NL_DEFAULT_SOUND(StepSound, "monster_step");
	NL_DEFAULT_SOUND(ChildScreamSound, "child_scream");

	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinderOptional<USkeletalMesh> MeshFinder(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
	static ConstructorHelpers::FClassFinder<UAnimInstance> AnimFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> DarkFinder(TEXT("/Game/Characters/Mannequins/Materials/Manny/MI_Manny_02_New.MI_Manny_02_New"));

	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> IdleFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	Locomotion.Idle = IdleFinder.Get();
	NL_DEFAULT_ANIM(Locomotion.WalkFwd, "AS_NL_Walk_Fwd");
	NL_DEFAULT_ANIM(Locomotion.RunFwd, "AS_NL_Run_Fwd");
	Locomotion.WalkStride = 235.f;
	Locomotion.RunBlendStart = 130.f;
	Locomotion.RunBlendEnd = 560.f;
	Locomotion.FullWalkSpeed = 30.f;
	Locomotion.RunStride = 400.f;
	FNLJumpscareGrab::AddDefaultAttacks(AttackAnimations);

	// Görünmez sürücü: koşu animasyonu
	USkeletalMeshComponent* Driver = GetMesh();
	Driver->SetSkeletalMeshAsset(MeshFinder.Get());
	if (AnimFinder.Succeeded())
	{
		Driver->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		Driver->SetAnimInstanceClass(AnimFinder.Class);
	}
	Driver->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	Driver->SetHiddenInGame(true);
	Driver->SetCastShadow(false);
	Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// Görünen gövde: jumpscare pozu kodla
	BodyRig = CreateDefaultSubobject<UNLBodyRigComponent>(TEXT("BodyRig"));
	BodyRig->SetupAttachment(GetCapsuleComponent());
	BodyRig->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	BodyRig->bHideHead = false;
	BodyRig->SetCastShadow(true);
	DarkMaterial = DarkFinder.Get();

	RunAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("RunAudio"));
	RunAudio->SetupAttachment(GetCapsuleComponent());
	RunAudio->bAutoActivate = false;

	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 190.f, 0.f);
	GetCharacterMovement()->MaxAcceleration = 4000.f;

	// Oyuncuyu itmesin (yakalama mesafeyle olur)
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
}

void ANLMother::BeginPlay()
{
	Super::BeginPlay();

	if (USkeletalMesh* Body = GetMesh()->GetSkeletalMeshAsset())
	{
		BodyRig->SetSkinnedAssetAndUpdate(Body);
	}
	DefaultMaterials.Reset();
	for (UMaterialInterface* M : GetMesh()->GetMaterials()) DefaultMaterials.Add(M);
	Clips = UNLClipAnimInstance::Install(GetMesh(), Locomotion);
	BodyRig->SetDriver(GetMesh());
	SetLook(false, HeightScale);
	FNLBodyPoseInput& In = BodyRig->GetPoseInput();
	In.bHoldFlashlight = false;
	In.IdleArmHold = 0.f;   // koşarken kollar serbest
	In.bAnimatedArms = Clips != nullptr;
	In.KneeOut = SkirtKneeOut;
	if (RunLoopSound) RunAudio->SetSound(RunLoopSound);
	UNLClipAnimInstance::MakeVoicePositional(RunAudio);
	if (Clips) Clips->SetStepSound(StepSound, 0.9f, 1.12f);

	Vanish();
}

ANLMother* ANLMother::GetOrSpawn(UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<ANLMother> It(World); It; ++It) return *It;

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ANLMother* M = World->SpawnActor<ANLMother>(ANLMother::StaticClass(), FTransform(FVector(0.f, 0.f, -20000.f)), P);
	if (M && !M->GetController()) M->SpawnDefaultController();
	return M;
}

void ANLMother::SetLook(bool bChild, float Scale)
{
	bAsChild = bChild;
	// Boy: ayaklar yerinde kalır (bileşenin kökü ayak hizasında)
	GetMesh()->SetRelativeScale3D(FVector(Scale));
	// Seçilmiş bir model varsa anne / kız onunla görünür
	const UNLCreatureLooks* Looks = GetDefault<UNLCreatureLooks>();
	const bool bLook = BodyRig->ApplyCreatureLook(bChild ? Looks->Child : Looks->Mother);
	if (bLook) return;
	if (BodyRig->HasCreatureLook()) BodyRig->ClearCreatureLook(GetMesh()->GetSkeletalMeshAsset());
	BodyRig->SetRelativeScale3D(FVector(Scale));
	for (int32 i = 0; i < BodyRig->GetNumMaterials(); ++i)
	{
		UMaterialInterface* M = bChild ? (DefaultMaterials.IsValidIndex(i) ? DefaultMaterials[i].Get() : nullptr) : DarkMaterial.Get();
		if (M) BodyRig->SetMaterial(i, M);
	}
}

void ANLMother::Vanish()
{
	State = EState::Idle;
	StateTime = 0.f;
	Target.Reset();
	Grab.Stop();
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->DisableMovement();
	RunAudio->Stop();
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	// Gizlemek yetmez (gölge önbelleği): haritanın altına taşı
	SetActorLocation(FVector(GetActorLocation().X, GetActorLocation().Y, -20000.f), false, nullptr, ETeleportType::TeleportPhysics);
	FNLBodyPoseInput& In = BodyRig->GetPoseInput();
	In.ReachAlphaL = In.ReachAlphaR = In.ElbowsOut = In.ExtraLean = In.HeavyAlpha = 0.f;
}

bool ANLMother::FindOutsidePoint(const ANLPlayerCharacter* Player, const FVector& HouseCenter, const FVector& HouseExtent, FVector& Out) const
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav || !Player) return false;

	const FVector From = Player->GetActorLocation();
	const FVector Eye = From + FVector(0.f, 0.f, 60.f);
	// Evin biraz dışı (duvarların dışında kalsın)
	const FVector2D HouseHalf(HouseExtent.X + 250.f, HouseExtent.Y + 250.f);

	float BestScore = -1.f;
	for (int32 i = 0; i < 48; ++i)
	{
		FNavLocation P;
		if (!Nav->GetRandomReachablePointInRadius(From, SpawnMaxDistance, P)) continue;
		const float D = FVector::Dist2D(P.Location, From);
		if (D < SpawnMinDistance) continue;
		if (FMath::Abs(P.Location.X - HouseCenter.X) < HouseHalf.X && FMath::Abs(P.Location.Y - HouseCenter.Y) < HouseHalf.Y) continue;

		// Görmediği yer çok daha iyi; uzak ama aşırı uzak olmayan
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(NLMotherSpawn), false, Player);
		const bool bOutOfSight = GetWorld()->LineTraceSingleByChannel(Hit, Eye, P.Location + FVector(0.f, 0.f, 100.f), ECC_Visibility, Params);
		const float Score = (bOutOfSight ? 10000.f : 0.f) + D;
		if (Score > BestScore)
		{
			BestScore = Score;
			Out = P.Location;
		}
	}
	return BestScore >= 0.f;
}

void ANLMother::Attack(ANLPlayerCharacter* InTarget, const FVector& HouseCenter, const FVector& HouseExtent)
{
	if (State != EState::Idle || !InTarget) return;
	if (bAsChild) SetLook(false, HeightScale);
	Target = InTarget;
	State = EState::Screaming;
	StateTime = 0.f;

	FVector Spawn;
	bHasSpawnPoint = FindOutsidePoint(InTarget, HouseCenter, HouseExtent, Spawn);
	if (bHasSpawnPoint)
	{
		const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FVector Loc = Spawn + FVector(0.f, 0.f, Half + 2.f);
		SetActorLocationAndRotation(Loc, FRotator(0.f, (InTarget->GetActorLocation() - Loc).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		SetActorHiddenInGame(false);
		SetActorEnableCollision(true);
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		GetCharacterMovement()->MaxWalkSpeed = RunSpeed;
		RunAudio->Play();
		UE_LOG(LogNLMother, Log, TEXT("Mother: screaming outside at %s (%.0f cm from the player)"), *Spawn.ToCompactString(), FVector::Dist2D(Spawn, InTarget->GetActorLocation()));
	}
	else
	{
		UE_LOG(LogNLMother, Warning, TEXT("Mother: no outside NavMesh point, jumpscare after the scream"));
	}
	// Çığlık: mesafeden bağımsız net duyulur
	UGameplayStatics::PlaySound2D(this, ScreamSound);
}

void ANLMother::ScareAsChild(ANLPlayerCharacter* InTarget, const FVector& FloorLocation, float ChildScale)
{
	if (State != EState::Idle || !InTarget) return;
	SetLook(true, ChildScale);
	Target = InTarget;
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Loc = FloorLocation + FVector(0.f, 0.f, Half + 2.f);
	SetActorLocationAndRotation(Loc, FRotator(0.f, (InTarget->GetActorLocation() - Loc).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	UE_LOG(LogNLMother, Log, TEXT("Mother: the child jumpscares the player"));
	StartGrab();
}

void ANLMother::BeginGrab(APlayerController* Victim)
{
	Grab.Distance = JumpscareDistance;
	Grab.Lunge = JumpscareLunge;
	Grab.CameraShake = JumpscareCameraShake;
	Grab.Begin(this, GetMesh(), Victim);
	// Yakalanan saldırılar yetişkin boyuna göre: çocuk kodla verilenleri yapar
	static const TArray<TObjectPtr<UAnimSequence>> None;
	Grab.Start(Clips, bAsChild ? None : AttackAnimations, JumpscareDuration);
}

void ANLMother::DebugGrab(APlayerController* Victim, bool bChild, float ChildScale)
{
	Vanish();
	SetLook(bChild, bChild ? ChildScale : HeightScale);
	State = EState::Grabbing;
	StateTime = 0.f;
	SetActorHiddenInGame(false);
	BeginGrab(Victim);
}

void ANLMother::StartGrab()
{
	ANLPlayerCharacter* T = Target.Get();
	State = EState::Grabbing;
	StateTime = 0.f;
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->DisableMovement();
	RunAudio->Stop();
	SetActorEnableCollision(false);
	SetActorHiddenInGame(false);

	if (T) T->Die();
	UGameplayStatics::PlaySound2D(this, KillSound);
	if (bAsChild) UGameplayStatics::PlaySound2D(this, ChildScreamSound ? ChildScreamSound.Get() : ScreamSound.Get(), 1.f, ChildScreamSound ? 1.f : 1.35f);
	else UGameplayStatics::PlaySound2D(this, ScreamSound, 1.f, 1.15f);

	BeginGrab(T ? Cast<APlayerController>(T->GetController()) : nullptr);
	UE_LOG(LogNLMother, Log, TEXT("Mother: caught the player"));

	if (ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>())
	{
		GM->TriggerGameOver(bAsChild ? ENLGameOverReason::Child : ENLGameOverReason::Mother, JumpscareDuration + 0.2f);
	}
}

void ANLMother::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State == EState::Idle) return;
	StateTime += DeltaSeconds;

	if (State == EState::Grabbing)
	{
		FNLBodyPoseInput& In = BodyRig->GetPoseInput();
		In.View = GetActorTransform();
		Grab.Update(this, StateTime, FMath::Clamp(StateTime / FMath::Max(JumpscareDuration, 0.1f), 0.f, 1.f), In);
		return;
	}

	ANLPlayerCharacter* T = Target.Get();
	if (!T || T->GetMode() == ENLPlayerMode::Dead)
	{
		// Oyuncu başka bir şeyden öldü
		Vanish();
		return;
	}

	{
		// Çığlık boyunca ağzı açık; koşarken bağırıp inler
		FNLBodyPoseInput& In = BodyRig->GetPoseInput();
		In.MouthOpen = State == EState::Screaming || FMath::Fmod(StateTime, 2.6f) > 1.5f ? 1.f : 0.f;
		In.MouthTalk = 0.6f;
		if (Clips)
		{
			GetCharacterMovement()->MaxWalkSpeed = RunSpeed * Clips->GetHeavyPace();
			In.HeavyPhase = Clips->GetPhase();
			In.HeavyAlpha = FMath::FInterpTo(In.HeavyAlpha, 1.f, DeltaSeconds, 3.f);
		}
	}
	if (State == EState::Screaming)
	{
		if (StateTime < ScreamToRunDelay) return;
		if (!bHasSpawnPoint) { StartGrab(); return; }
		State = EState::Running;
		StateTime = 0.f;
		RepathTimer = 0.f;
		return;
	}

	// Koşuyor
	RepathTimer -= DeltaSeconds;
	if (RepathTimer <= 0.f)
	{
		RepathTimer = 0.2f;
		if (AAIController* AI = Cast<AAIController>(GetController())) AI->MoveToActor(T, 10.f, false);
	}
	const float Dist = FVector::Dist2D(GetActorLocation(), T->GetActorLocation());
	if (Dist < KillRadius || StateTime > MaxRunTime)
	{
		StartGrab();
	}
}
