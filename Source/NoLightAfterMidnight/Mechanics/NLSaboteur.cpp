#include "NLSaboteur.h"
#include "NLBodyRigComponent.h"
#include "NLCreatureLooks.h"
#include "NLSecurityCamera.h"
#include "NLPowerSubsystem.h"
#include "NLHideDoor.h"
#include "NLGenerator.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogNLSaboteur, Log, All);

ANLSaboteur::ANLSaboteur()
{
	PrimaryActorTick.bCanEverTick = true;

	static ConstructorHelpers::FObjectFinderOptional<USkeletalMesh> MeshFinder(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	static ConstructorHelpers::FClassFinder<UAnimInstance> AnimFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> DarkFinder(TEXT("/Game/Characters/Mannequins/Materials/Manny/MI_Manny_02_New.MI_Manny_02_New"));

	// Görünmez sürücü: yürüme/koşu animasyonu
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

	// Görünen gövde: pozlar (çömelme, kurcalama) kodla
	BodyRig = CreateDefaultSubobject<UNLBodyRigComponent>(TEXT("BodyRig"));
	BodyRig->SetupAttachment(GetCapsuleComponent());
	BodyRig->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	BodyRig->bHideHead = false;
	BodyRig->SetCastShadow(true);
	BodyRig->SetLightingChannels(true, true, false);   // kameraların kızılötesi ışığı da vurur
	if (UMaterialInterface* Dark = DarkFinder.Get())
	{
		BodyRig->SetMaterial(0, Dark);
		BodyRig->SetMaterial(1, Dark);
	}

	static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> IdleFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	Locomotion.Idle = IdleFinder.Get();
	NL_DEFAULT_ANIM(Locomotion.WalkFwd, "AS_NL_Saboteur_Sneak");
	NL_DEFAULT_ANIM(Locomotion.RunFwd, "AS_NL_Run_Fwd");
	Locomotion.WalkStride = 212.f;
	Locomotion.RunStride = 260.f;
	Locomotion.RunBlendStart = 180.f;
	Locomotion.RunBlendEnd = 560.f;
	Locomotion.FullWalkSpeed = 30.f;
	NL_DEFAULT_ANIM(TamperAnimation, "AS_NL_Saboteur_Tamper");

	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 170.f, 0.f);

	// Oyuncuyu itmesin / oyuncu ona takılmasın
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
}

void ANLSaboteur::BeginPlay()
{
	Super::BeginPlay();

	if (USkeletalMesh* Body = GetMesh()->GetSkeletalMeshAsset())
	{
		BodyRig->SetSkinnedAssetAndUpdate(Body);
	}
	BodyRig->ApplyCreatureLook(GetDefault<UNLCreatureLooks>()->Saboteur);
	Clips = UNLClipAnimInstance::Install(GetMesh(), Locomotion);
	BodyRig->SetDriver(GetMesh());
	FNLBodyPoseInput& In = BodyRig->GetPoseInput();
	In.bHoldFlashlight = false;
	In.IdleArmHold = 0.f;
	In.bAnimatedArms = Clips != nullptr;

	Vanish();
}

ANLSaboteur* ANLSaboteur::Preload(UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<ANLSaboteur> It(World); It; ++It) return *It;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ANLSaboteur* S = World->SpawnActor<ANLSaboteur>(ANLSaboteur::StaticClass(), FTransform(FVector(0.f, 0.f, -20000.f)), P);
	if (S && !S->GetController()) S->SpawnDefaultController();
	return S;
}

bool ANLSaboteur::RequestSabotage(UWorld* World, AActor* InTarget, TFunction<void()> InApply)
{
	if (!World || !InTarget) return false;

	ANLSaboteur* Free = nullptr;
	for (TActorIterator<ANLSaboteur> It(World); It; ++It)
	{
		if (!It->IsBusy()) { Free = *It; break; }
		return false;  // biri zaten iş başında: ikinci arıza aynı anda olmaz
	}
	if (!Free)
	{
		Free = Preload(World);
	}
	if (!Free) return false;

	Free->Begin(InTarget, MoveTemp(InApply));
	return Free->IsBusy();
}

void ANLSaboteur::Begin(AActor* InTarget, TFunction<void()> InApply)
{
	Target = InTarget;
	ApplyFn = MoveTemp(InApply);
	bApplied = false;

	FVector Spawn, Approach;
	if (!FindApproachPoint(InTarget, Approach) || (!FindHiddenNavPoint(Approach, SpawnMinDistance, SpawnMaxDistance, Spawn) && !FindHiddenNavPoint(Approach, 350.f, SpawnMaxDistance, Spawn)))
	{
		UE_LOG(LogNLSaboteur, Warning, TEXT("Saboteur: no spawn/approach point for %s, applying directly"), *GetNameSafe(InTarget));
		Apply();
		ApplyFn = nullptr;
		Target.Reset();
		return;
	}
	ApproachPoint = Approach;

	// Belirdiği yer yürünecek yola göre seçilir: kuş uçuşu yakın ama yolu dolambaçlı olan noktadan zamanında varamazdı
	auto PathLength = [this, &Approach](const FVector& From)
	{
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), From, Approach);
		return Path && Path->IsValid() && !Path->IsPartial() ? float(Path->GetPathLength()) : 1.e6f;
	};
	float Walk = PathLength(Spawn);
	// Hedefi gören kamera: oyuncu onu gelirken de görebilsin
	const ANLSecurityCamera* Watcher = nullptr;
	for (TActorIterator<ANLSecurityCamera> It(GetWorld()); It; ++It)
	{
		if (It->CanSee(Approach + FVector(0.f, 0.f, 110.f), this) && (!Watcher || FVector::Dist(It->GetActorLocation(), Approach) < FVector::Dist(Watcher->GetActorLocation(), Approach))) Watcher = *It;
	}
	for (int32 i = 0; i < 8 && Walk > MaxSneakPath; ++i)
	{
		FVector Other;
		if (!FindHiddenNavPoint(Approach, i < 4 ? SpawnMinDistance : 350.f, FMath::Lerp(SpawnMaxDistance, SpawnMinDistance, i / 8.f), Other)) continue;
		const float L = PathLength(Other);
		if (L < Walk) { Walk = L; Spawn = Other; }
	}
	// Hedef kapalı yerdeyse (kulübedeki sigorta kutusu) en yakın kameranın önünden geçerek gider
	if (!Watcher)
	{
		float Near = 1800.f;
		for (TActorIterator<ANLSecurityCamera> C(GetWorld()); C; ++C)
		{
			const float D = FVector::Dist(C->GetActorLocation(), Approach);
			if (D < Near) { Near = D; Watcher = *C; }
		}
	}
	float BestSeen = -1.f;
	for (int32 i = 0; Watcher && i < 14; ++i)
	{
		FVector Other = Spawn;   // ilk aday: şu anki yer
		if (i > 0 && !FindHiddenNavPoint(Approach, 600.f, SpawnMaxDistance, Other, 6)) continue;
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Other, Approach);
		if (!Path || !Path->IsValid() || Path->IsPartial() || Path->GetPathLength() > MaxSneakPath) continue;
		bool bStartSeen = false;
		const float Seen = Watcher->GetSeenShare(Path->PathPoints, bStartSeen, this) * Path->GetPathLength();
		if (bStartSeen || Seen <= BestSeen) continue;   // görüntünün içinde birden belirmesin
		BestSeen = Seen;
		Spawn = Other;
		Walk = Path->GetPathLength();
	}
	SneakLimit = Walk < 1.e5f ? FMath::Max(GiveUpTime, Walk / FMath::Max(SneakSpeed, 1.f) * 1.4f + 5.f) : GiveUpTime;

	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	SetActorLocationAndRotation(Spawn + FVector(0.f, 0.f, Half + 2.f), FRotator(0.f, (Approach - Spawn).Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Crouch = 0.6f;

	EnterState(EState::Sneaking);
	LastProgress = GetActorLocation();
	NoProgressTime = 0.f;
	UnstickTries = 0;
	MoveTo(ApproachPoint, SneakSpeed);
	UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: sneaking to %s from %.0f cm away (walks %.0f cm, %.0f cm of it on camera, gives up after %.0f s)"), *GetNameSafe(InTarget), FVector::Dist(Spawn, Approach), Walk, BestSeen, SneakLimit);
}

void ANLSaboteur::EnterState(EState NewState)
{
	State = NewState;
	StateTime = 0.f;
}

void ANLSaboteur::Apply()
{
	if (bApplied) return;
	bApplied = true;
	if (ApplyFn) ApplyFn();
	UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: sabotaged %s"), *GetNameSafe(Target.Get()));
}

void ANLSaboteur::Vanish()
{
	EnterState(EState::Idle);
	Target.Reset();
	ApplyFn = nullptr;
	bTamperClip = false;
	if (Clips) Clips->StopActions(0.f);
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->DisableMovement();
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	// Gizlemek yetmez (gölge önbelleği): haritanın altına taşı
	SetActorLocation(FVector(GetActorLocation().X, GetActorLocation().Y, -20000.f), false, nullptr, ETeleportType::TeleportPhysics);
	FNLBodyPoseInput& In = BodyRig->GetPoseInput();
	In.CrouchAlpha = In.ReachAlphaL = In.ReachAlphaR = In.ExtraLean = 0.f;
}

void ANLSaboteur::MoveTo(const FVector& Point, float Speed)
{
	BaseSpeed = Speed;
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		const EPathFollowingRequestResult::Type R = AI->MoveToLocation(Point, 15.f, false, true, false);
		UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: move to %s -> %d"), *Point.ToCompactString(), int32(R));
	}
}

void ANLSaboteur::StartFleeRun()
{
	const FVector Loc = GetActorLocation();
	// Kulübeden çıktıysa yolu, geldiği (bağlantılı) noktadan ara
	if (!FindHiddenNavPoint(StepInTime > 0.f ? ApproachPoint : Loc, 1000.f, 2600.f, FleePoint)) FleePoint = Loc - GetActorForwardVector() * 1000.f;
	StateTime = 0.f;
	MoveTo(FleePoint, FleeSpeed);
}

bool ANLSaboteur::FindHiddenNavPoint(const FVector& Around, float MinDist, float MaxDist, FVector& Out, int32 Tries) const
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav) return false;

	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const FVector Eye = Player ? Player->GetActorLocation() + FVector(0.f, 0.f, 60.f) : FVector::ZeroVector;

	float BestScore = -1.f;
	for (int32 i = 0; i < Tries; ++i)
	{
		FNavLocation P;
		if (!Nav->GetRandomReachablePointInRadius(Around, MaxDist, P)) continue;
		const float D = FVector::Dist2D(P.Location, Around);
		if (D < MinDist) continue;

		// Oyuncu görmüyorsa çok daha iyi; oyuncudan da uzak olsun
		bool bOutOfSight = true;
		float FromPlayer = 2000.f;
		if (Player)
		{
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(NLSaboteurSpot), false, Player);
			bOutOfSight = GetWorld()->LineTraceSingleByChannel(Hit, Eye, P.Location + FVector(0.f, 0.f, 90.f), ECC_Visibility, Params);
			FromPlayer = FVector::Dist2D(P.Location, Player->GetActorLocation());
		}
		// İzlenen kamerada birden bitmesin / kaybolmasın: görüntünün dışından girer
		for (TActorIterator<ANLSecurityCamera> It(GetWorld()); It; ++It) if (It->IsWatched() && It->CanSee(P.Location + FVector(0.f, 0.f, 90.f), this, 4000.f)) { bOutOfSight = false; break; }
		const float Score = (bOutOfSight ? 100000.f : 0.f) + FMath::Min(FromPlayer, 1500.f) * 2.f + D * 0.2f;
		if (Score > BestScore)
		{
			BestScore = Score;
			Out = P.Location;
		}
	}
	return BestScore >= 0.f;
}

bool ANLSaboteur::FindApproachPoint(const AActor* InTarget, FVector& Out) const
{
	// Hedefin çevresindeki 8 yönde, NavMesh üzerinde olan ve hedefe arada duvar olmadan bakan noktayı seç
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav || !InTarget) return false;

	const FBox Box = InTarget->GetComponentsBoundingBox();
	const FVector C = Box.GetCenter();
	const float Radius = FMath::Max(Box.GetExtent().X, Box.GetExtent().Y) + 55.f;
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);

	bool bFound = false;
	float BestScore = -1.f;
	int32 OffNav = 0, Blocked = 0, Isolated = 0;
	// Yakın halkada yer yoksa (duvara asılı kutu, dar iskele) biraz daha uzağı dene
	for (int32 i = 0; i < 128 && !(bFound && i % 16 == 0); ++i)
	{
		// Dar yerde (depo kulübesi) hedefin dibindeki boşluk, dışarıdaki uzak halkadan iyidir
		if (i == 16 && FindApproachPointTight(InTarget, Out)) return true;
		const float A = 2.f * PI * (i % 16) / 16.f;
		const FVector Probe = C + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * (Radius + 35.f * (i / 16));
		FNavLocation P;
		if (!Nav->ProjectPointToNavigation(Probe, P, FVector(40.f, 40.f, 400.f))) { ++OffNav; continue; }

		// Arada duvar var mı? (göğüs hizasından hedefin merkezine)
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(NLSaboteurApproach), false, this);
		if (Player) Params.AddIgnoredActor(Player);
		const FVector Chest = P.Location + FVector(0.f, 0.f, 110.f);
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Chest, C, ECC_Visibility, Params);
		if (bHit && Hit.GetActor() != InTarget && FVector::Dist(Hit.ImpactPoint, C) > 45.f) { ++Blocked; continue; }   // kutunun arkasındaki duvar engel sayılmaz

		// Kopuk NavMesh parçası (kutunun üstü, dar çıkıntı) olmaz: oraya yürünemez
		float Reach = 0.f;
		for (int32 k = 0; k < 12 && Reach < 350.f; ++k)
		{
			FNavLocation Q;
			if (Nav->GetRandomReachablePointInRadius(P.Location, SpawnMaxDistance, Q)) Reach = FMath::Max(Reach, float(FVector::Dist2D(Q.Location, P.Location)));
		}
		if (Reach < 350.f) { ++Isolated; continue; }

		// Hedefe yakın olanı tercih et; bir güvenlik kamerası görüyorsa kesinlikle orası (oyuncu onu iş başında yakalayabilsin)
		float Score = 1000.f - FVector::Dist2D(P.Location, C);
		for (TActorIterator<ANLSecurityCamera> It(GetWorld()); It; ++It) if (It->CanSee(Chest, this)) { Score += 10000.f; break; }
		if (Score > BestScore)
		{
			BestScore = Score;
			Out = P.Location;
			bFound = true;
		}
	}
	if (!bFound) UE_LOG(LogNLSaboteur, Warning, TEXT("Saboteur: no approach point at %s (radius %.0f, off navmesh %d, blocked %d, isolated %d)"), *C.ToCompactString(), Radius, OffNav, Blocked, Isolated);
	if (bFound) UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: target %s, stands at %s (%.0f cm away)"), *C.ToCompactString(), *Out.ToCompactString(), FVector::Dist2D(Out, C));
	return bFound;
}

bool ANLSaboteur::FindApproachPointTight(const AActor* InTarget, FVector& Out) const
{
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FVector C = InTarget->GetComponentsBoundingBox().GetCenter();
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	float BestScore = TNumericLimits<float>::Max();
	for (const float Radius : { 60.f, 85.f, 110.f, 140.f, 170.f })
	{
		for (int32 i = 0; i < 16; ++i)
		{
			const float A = 2.f * PI * i / 16.f;
			FNavLocation P;
			if (!Nav->ProjectPointToNavigation(C + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * Radius, P, FVector(25.f, 25.f, 220.f))) continue;
			// Aynı katta olmalı (çatı ya da iskelenin altı değil)
			if (P.Location.Z > C.Z + 20.f || P.Location.Z < C.Z - 210.f) continue;
			// Hedefe bakan ışını yalnız hedefin kendisi ya da onun dibindeki parça (pano, montaj levhası) kesebilir
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(NLSaboteurApproachTight), false, this);
			if (Player) Params.AddIgnoredActor(Player);
			const FVector Chest = P.Location + FVector(0.f, 0.f, 110.f);
			const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Chest, C, ECC_Visibility, Params);
			if (bHit && Hit.GetActor() != InTarget && FVector::Dist(Hit.ImpactPoint, C) > 45.f) continue;
			const float Score = FMath::Abs(FVector::Dist2D(P.Location, C) - 80.f);
			if (Score < BestScore) { BestScore = Score; Out = P.Location; }
		}
	}
	if (BestScore == TNumericLimits<float>::Max()) return false;
	// Kopuk NavMesh parçasıysa (kapısı bağlanmamış kulübe) oraya yürünemez
	float Reach = 0.f;
	for (int32 k = 0; k < 12 && Reach < 350.f; ++k)
	{
		FNavLocation Q;
		if (Nav->GetRandomReachablePointInRadius(Out, SpawnMaxDistance, Q)) Reach = FMath::Max(Reach, float(FVector::Dist2D(Q.Location, Out)));
	}
	if (Reach < 350.f) return false;
	UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: tight approach point %s for %s"), *Out.ToCompactString(), *GetNameSafe(InTarget));
	return true;
}

void ANLSaboteur::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (State == EState::Idle) return;

	StateTime += DeltaSeconds;

	// İş başındayken diğer arıza başlamaz (ve bittikten sonra arıza aralığı sayılır)
	if (UNLPowerSubsystem* Power = GetWorld()->GetSubsystem<UNLPowerSubsystem>()) Power->MarkFailureActive();

	AActor* T = Target.Get();
	const FVector Loc = GetActorLocation();
	float WantCrouch = 0.f, WantHands = 0.f, Lean = 0.f;

	if (State == EState::Sneaking)
	{
		// Çömelerek, öne eğilerek sinsice yürür
		WantCrouch = 1.f;
		Lean = 16.f;
		const bool bArrived = FVector::Dist2D(Loc, ApproachPoint) < 45.f;
		if (FMath::FloorToInt(StateTime / 2.f) != FMath::FloorToInt((StateTime - DeltaSeconds) / 2.f))
		{
			UE_LOG(LogNLSaboteur, Verbose, TEXT("Saboteur sneaking: at %s, %.0f cm to go, speed %.0f"), *Loc.ToCompactString(), FVector::Dist2D(Loc, ApproachPoint), GetVelocity().Size2D());
		}
		const bool bStuck = StateTime > SneakLimit;
		// 2,5 saniyedir yerinde sayıyorsa yolu yeniden ara; o da yetmezse yol üstünde bir adım öne al
		if (FVector::Dist2D(Loc, LastProgress) > 40.f) { LastProgress = Loc; NoProgressTime = 0.f; }
		else NoProgressTime += DeltaSeconds;
		if (!bArrived && !bStuck && NoProgressTime > 2.5f)
		{
			NoProgressTime = 0.f;
			++UnstickTries;
			UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: not moving at %s (%.0f cm left), try %d"), *Loc.ToCompactString(), FVector::Dist2D(Loc, ApproachPoint), UnstickTries);
			if (UnstickTries > 1)
			{
				const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Loc, ApproachPoint);
				if (Path && Path->IsValid() && Path->PathPoints.Num() > 1)
				{
					float Left = 90.f;
					FVector To = Path->PathPoints[0];
					for (int32 i = 1; i < Path->PathPoints.Num() && Left > 0.f; ++i)
					{
						const FVector Seg = Path->PathPoints[i] - To;
						const float Step = FMath::Min(Left, float(Seg.Size()));
						To += Seg.GetSafeNormal() * Step;
						Left -= Step;
					}
					SetActorLocation(To + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
			MoveTo(ApproachPoint, SneakSpeed);
		}
		// Yolundaki kapalı kapıyı (depo kulübesi) aralar
		if (FMath::FloorToInt(StateTime * 4.f) != FMath::FloorToInt((StateTime - DeltaSeconds) * 4.f))
		{
			for (TActorIterator<ANLHideDoor> It(GetWorld()); It; ++It)
			{
				if (!It->IsOpen() && FVector::DistSquared(Loc, It->GetActorLocation()) < FMath::Square(260.f)) It->OpenByAI();
			}
		}
		if (bStuck && !bArrived && T && FVector::Dist2D(Loc, ApproachPoint) > 250.f)
		{
			// Yolda takıldı: uzaktan boşluğu kurcalamasın, arıza olur ve kaçar
			UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: could not reach the target (%.0f cm left)"), FVector::Dist2D(Loc, ApproachPoint));
			Apply();
			StepInTime = 0.f;
			bSteppingOut = false;
			EnterState(EState::Fleeing);
			StartFleeRun();
			return;
		}
		if (bArrived || bStuck || !T)
		{
			UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: %s at %s after %.1f s"), bArrived ? TEXT("arrived") : TEXT("gave up walking"), *Loc.ToCompactString(), StateTime);
			if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
			if (T)
			{
				// Kurcalanacak nokta: hedefin göğse en yakın yüzü
				const FBox Box = T->GetComponentsBoundingBox();
				const FVector Chest = Loc + FVector(0.f, 0.f, 35.f);
				HandPoint = Box.GetClosestPointTo(Chest);
				HandPoint += (Chest - HandPoint).GetSafeNormal() * 4.f;
			}
			StepInTime = 0.f;
			EnterState(EState::Tampering);
			// Jeneratörü yakalanan animasyonla eğilip kurcalar; duvardaki sigorta kutusunda elleri kod yönlendirir
			bTamperClip = Clips && TamperAnimation && T && T->IsA<ANLGenerator>();
			if (bTamperClip)
			{
				// Eğilince eller aşağıda çalışır: göğüs yerine kalça hizasındaki yüze uzan
				const FVector Low = Loc - FVector(0.f, 0.f, 8.f);
				HandPoint = T->GetComponentsBoundingBox().GetClosestPointTo(Low);
				HandPoint += (Low - HandPoint).GetSafeNormal() * 4.f;
			}
			if (bTamperClip) Clips->PlayAction(TamperAnimation, TamperAnimation->GetPlayLength() / FMath::Max(TamperDuration + 0.3f, 0.5f), 0.35f, 0.35f);
		}
	}
	else if (State == EState::Tampering)
	{
		bool bSteppingIn = false;
		// Hedefe dön, elleriyle kurcala; alçak hedefte eğilir
		if (T)
		{
			const FRotator Face(0.f, (HandPoint - Loc).Rotation().Yaw, 0.f);
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), Face, DeltaSeconds, 8.f));

			// Hedefe uzanabileceği kadar yaklaş (bir adım): eller havada kalmasın
			FVector ToHand = HandPoint - Loc;
			ToHand.Z = 0.f;
			const float Gap = ToHand.Size() - TamperReach;
			if (Gap > 30.f && StepInTime < 7.f && (StepInTime < 0.6f || GetVelocity().Size2D() > 25.f))
			{
				// Kutu kulübenin içinde: son adımları yürüyerek atar, varmadan kurcalamaya başlamaz
				StepInTime += DeltaSeconds;
				StateTime = 0.f;
				bSteppingIn = true;
				AddMovementInput(ToHand.GetSafeNormal());
			}
			else if (Gap > 2.f)
			{
				const FVector Step = ToHand.GetSafeNormal() * FMath::Min(Gap, 120.f * DeltaSeconds);
				SetActorLocation(Loc + Step, true);
			}
		}
		const float FloorZ = Loc.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const bool bLowTarget = HandPoint.Z < FloorZ + 105.f;
		WantCrouch = bLowTarget ? 1.f : 0.2f;
		WantHands = 1.f;
		Lean = bLowTarget ? 22.f : 6.f;

		if (bTamperClip)
		{
			// Eğilme ve el hareketi animasyondan; eller hedefe değsin diye kısmen hedefe çekilir
			WantCrouch = 0.f;
			WantHands = 0.55f;
			Lean = 0.f;
		}

		if (bSteppingIn)
		{
			WantCrouch = 1.f;
			WantHands = 0.f;
			Lean = 16.f;
		}

		if (StateTime >= TamperDuration * 0.75f)
		{
			if (!bApplied) UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: hands on the target from %.0f cm after %.1f s of stepping in"), FVector::Dist2D(HandPoint, GetActorLocation()), StepInTime);
			Apply();
		}
		if (StateTime >= TamperDuration)
		{
			// Doğrul ve koşarak görüş dışına kaç
			EnterState(EState::Fleeing);
			// Kulübenin içinde NavMesh yok: önce girdiği yere koşar, yolu oradan bulur
			bSteppingOut = StepInTime > 0.f && FVector::Dist2D(Loc, ApproachPoint) > 20.f;
			if (bSteppingOut) GetCharacterMovement()->MaxWalkSpeed = BaseSpeed = FleeSpeed;
			else StartFleeRun();
		}
	}
	else if (State == EState::Fleeing)
	{
		WantCrouch = 0.f;
		Lean = 10.f;
		if (bSteppingOut)
		{
			AddMovementInput((ApproachPoint - Loc).GetSafeNormal2D());
			if (FVector::Dist2D(Loc, ApproachPoint) < 20.f || StateTime > 6.f)
			{
				bSteppingOut = false;
				StartFleeRun();
			}
		}
		else if (FVector::Dist2D(Loc, FleePoint) < 80.f || StateTime > 12.f)
		{
			UE_LOG(LogNLSaboteur, Log, TEXT("Saboteur: escaped and vanished"));
			Vanish();
			return;
		}
	}

	Crouch = FMath::FInterpTo(Crouch, WantCrouch, DeltaSeconds, 5.f);
	Hands = FMath::FInterpTo(Hands, WantHands, DeltaSeconds, 7.f);

	FNLBodyPoseInput& In = BodyRig->GetPoseInput();
	In.View = GetActorTransform();
	In.bHoldFlashlight = false;
	// İş başında kendi kendine mırıldanır, kaçarken bağırır
	In.MouthTalk = 0.45f;
	In.MouthOpen = State == EState::Fleeing && StateTime < 1.6f ? 0.9f : 0.f;
	if (Clips && BaseSpeed > 0.f)
	{
		// Ağır ve sürüyen adımlar
		GetCharacterMovement()->MaxWalkSpeed = BaseSpeed * Clips->GetHeavyPace();
		In.HeavyPhase = Clips->GetPhase();
		In.HeavyAlpha = FMath::FInterpTo(In.HeavyAlpha, State == EState::Fleeing ? 0.9f : State == EState::Sneaking ? 0.45f : 0.f, DeltaSeconds, 3.f);
	}
	In.CrouchAlpha = Crouch;
	In.CrouchDepth = SneakCrouchDepth;
	// Yakalanan yürüyüş gövdeyi zaten öne eğiyor: kodla ikinci kez eğme
	const bool bClipLean = Clips && State != EState::Tampering;
	In.CrouchLean = Clips ? 0.f : 28.f;
	In.ExtraLean = bClipLean ? 0.f : Lean * FMath::Max(Crouch, 0.4f);
	if (Clips && State == EState::Tampering && !bTamperClip) In.ExtraLean += 28.f * Crouch;
	// Sinsice yürürken kollar gövdeye yakın, kurcalarken eller hedefte titrer
	In.IdleArmHold = !Clips && State == EState::Sneaking ? 0.6f : 0.f;
	const FVector Right = GetActorRightVector();
	const FVector Fiddle = FVector(0.f, 0.f, FMath::Sin(StateTime * 17.f) * 3.f) + Right * FMath::Cos(StateTime * 13.f) * 2.f;
	In.ReachAlphaL = In.ReachAlphaR = Hands;
	In.ReachTargetL = HandPoint - Right * 11.f + Fiddle;
	In.ReachTargetR = HandPoint + Right * 11.f - Fiddle;
}
