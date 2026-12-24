#include "NLMotherHouse.h"
#include "NLBodyRigComponent.h"
#include "NLCreatureLooks.h"
#include "NLDefaults.h"
#include "NLDrawer.h"
#include "NLGameMode.h"
#include "NLMother.h"
#include "NLPlayerCharacter.h"
#include "NLRunner.h"
#include "NLSwingDoor.h"
#include "NLTeddyBear.h"
#include "Animation/AnimationAsset.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "AudioDevice.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogNLMotherHouse, Log, All);

ANLMotherHouse::ANLMotherHouse()
{
	// Varsayılan sesler (Content/Audio/NL)
	NL_DEFAULT_SOUND(CryLoop, "child_cry_loop");
	NL_DEFAULT_SOUND(CalmSound, "child_calm");
	static const TCHAR* WhisperPaths[] = {
		TEXT("/Game/Audio/NL/mother_whisper_1.mother_whisper_1"), TEXT("/Game/Audio/NL/mother_whisper_2.mother_whisper_2"),
		TEXT("/Game/Audio/NL/mother_whisper_3.mother_whisper_3"), TEXT("/Game/Audio/NL/mother_whisper_4.mother_whisper_4"),
		TEXT("/Game/Audio/NL/mother_whisper_5.mother_whisper_5") };
	for (const TCHAR* Path : WhisperPaths)
	{
		ConstructorHelpers::FObjectFinderOptional<USoundBase> Finder(Path);
		if (Finder.Get()) WhisperSounds.Add(Finder.Get());
	}
	NL_DEFAULT_SOUND(DreadLoop, "breath_exhausted_loop");

	PrimaryActorTick.bCanEverTick = true;
	TeddyClass = ANLTeddyBear::StaticClass();
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> TeddyFinder(TEXT("/Game/Levels/MainLevel_Data/Mesh/SM_Ayicik.SM_Ayicik"));
	TeddyMesh = TeddyFinder.Get();

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	HouseArea = CreateDefaultSubobject<UBoxComponent>(TEXT("HouseArea"));
	HouseArea->SetupAttachment(Root);
	HouseArea->SetBoxExtent(FVector(420.f, 320.f, 160.f));
	HouseArea->SetRelativeLocation(FVector(0.f, 0.f, 140.f));
	HouseArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HouseArea->ShapeColor = FColor(255, 120, 160);

	static ConstructorHelpers::FObjectFinderOptional<USkeletalMesh> MeshFinder(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
	static ConstructorHelpers::FClassFinder<UAnimInstance> AnimFinder(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed"));

	// Çocuk: küçültülmüş manken, aktörün önüne (+X) bakar; ayakları aktörün altındaki zemine oturtulur (BeginPlay)
	ChildMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ChildMesh"));
	ChildMesh->SetupAttachment(Root);
	ChildMesh->SetSkeletalMeshAsset(MeshFinder.Get());
	if (AnimFinder.Succeeded())
	{
		ChildMesh->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		ChildMesh->SetAnimInstanceClass(AnimFinder.Class);
	}
	ChildMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	ChildMesh->SetRelativeScale3D(FVector(ChildScale));
	// Görünürken sadece artı izine değer (E ile ayıcık verme); itmez. Gizliyken kapalı (ShowChild).
	ChildMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChildMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	ChildMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	ChildMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// Ölçeği ChildMesh'ten bağımsız (kendi boyuna göre), yeri ve sarsıntısı onunla aynı
	ChildRig = CreateDefaultSubobject<UNLBodyRigComponent>(TEXT("ChildRig"));
	ChildRig->SetupAttachment(ChildMesh);
	ChildRig->SetUsingAbsoluteScale(true);
	ChildRig->bHideHead = false;
	ChildRig->SetCastShadow(true);
	ChildRig->SetHiddenInGame(true);

	CryAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("CryAudio"));
	CryAudio->SetupAttachment(ChildMesh);
	CryAudio->SetRelativeLocation(FVector(0.f, 0.f, 150.f));   // ölçek 0.58: ~90 cm, ağız hizası
	CryAudio->bAutoActivate = false;

	DreadAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("DreadAudio"));
	DreadAudio->SetupAttachment(Root);
	DreadAudio->bAutoActivate = false;
	DreadAudio->bAllowSpatialization = false;   // oyuncunun kendi nefesi
}

bool ANLMotherHouse::IsCryAudible() const
{
	return CryAudio && CryAudio->IsPlaying();
}

void ANLMotherHouse::BeginPlay()
{
	Super::BeginPlay();

	ChildMesh->SetRelativeScale3D(FVector(ChildScale));
	bChildLook = ChildRig->ApplyCreatureLook(GetDefault<UNLCreatureLooks>()->Child);
	if (bChildLook)
	{
		ChildRig->SetDriver(ChildMesh);
		FNLBodyPoseInput& In = ChildRig->GetPoseInput();
		In.bHoldFlashlight = false;
		In.bAnimatedArms = true;
		In.IdleArmHold = 0.f;
	}
	if (CryLoop) CryAudio->SetSound(CryLoop);
	// Konumlu: oyuncu sesten çocuğun yerini bulur, uzaklaştıkça kısılır ve boğuklaşır
	{
		CryAudio->bOverrideAttenuation = true;
		FSoundAttenuationSettings& A = CryAudio->AttenuationOverrides;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(CryInnerRadius, 0.f, 0.f);
		A.FalloffDistance = CryFalloff;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A.dBAttenuationAtMax = -40.f;
		A.bAttenuateWithLPF = true;
		A.LPFRadiusMin = 500.f;
		A.LPFRadiusMax = CryFalloff;
		A.LPFFrequencyAtMin = 20000.f;
		A.LPFFrequencyAtMax = 2500.f;
	}
	WhisperAttenuation = NewObject<USoundAttenuation>(this);
	{
		FSoundAttenuationSettings& A = WhisperAttenuation->Attenuation;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.AttenuationShapeExtents = FVector(150.f, 0.f, 0.f);
		A.FalloffDistance = 1500.f;
	}
	if (DreadLoop) DreadAudio->SetSound(DreadLoop);

	// Çocuğun ayakları aktörün altındaki zemine
	ChildFloorZ = GetActorLocation().Z;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NLMotherFloor), false, this);
	if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) Params.AddIgnoredActor(P);
	const FVector From = GetActorLocation() + FVector(0.f, 0.f, 60.f);
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, From - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params))
	{
		ChildFloorZ = Hit.ImpactPoint.Z;
	}
	ChildMesh->SetWorldLocation(FVector(GetActorLocation().X, GetActorLocation().Y, ChildFloorZ));

	ResetEvent();
	SetState(ENLMotherState::Inactive);

	// Anneyi baştan oluştur: modeli ve dokuları saldırı anında değil şimdi yüklensin
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]() { ANLMother::GetOrSpawn(GetWorld()); }));
}

ANLPlayerCharacter* ANLMotherHouse::GetPlayer() const
{
	return Cast<ANLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
}

FVector ANLMotherHouse::GetChildLocation() const
{
	return FVector(GetActorLocation().X, GetActorLocation().Y, ChildFloorZ);
}

bool ANLMotherHouse::IsInsideHouse(const FVector& WorldLocation) const
{
	const FVector Local = HouseArea->GetComponentTransform().InverseTransformPosition(WorldLocation);
	const FVector E = HouseArea->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= E.X && FMath::Abs(Local.Y) <= E.Y && FMath::Abs(Local.Z) <= E.Z + 100.f;
}

float ANLMotherHouse::GetWorldDarkness(const UWorld* World)
{
	float Dark = 0.f;
	if (!World) return Dark;
	for (TActorIterator<ANLMotherHouse> It(const_cast<UWorld*>(World)); It; ++It)
	{
		Dark = FMath::Max(Dark, It->GetScreenDarkness());
	}
	return Dark;
}

void ANLMotherHouse::SetState(ENLMotherState NewState, float Timer)
{
	State = NewState;
	if (bScripted && NewState == ENLMotherState::Waiting) Timer = 1.0e9f;
	StateTimer = Timer;
	UE_LOG(LogNLMotherHouse, Log, TEXT("NLMotherHouse: state %d (timer %.1f) at %.1f s"), int32(NewState), Timer, GetWorld()->GetTimeSeconds());
}

void ANLMotherHouse::ShowChild(bool bShow)
{
	bChildShown = bShow;
	ChildMesh->SetHiddenInGame(!bShow || bChildLook);
	ChildMesh->SetCastShadow(!bChildLook);
	ChildRig->SetHiddenInGame(!bShow || !bChildLook);
	ChildMesh->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (bShow && CryAnimation) ChildMesh->PlayAnimation(CryAnimation, true);
}

void ANLMotherHouse::ResetEvent()
{
	ShowChild(false);
	CryAudio->Stop();
	for (ANLTeddyBear* T : Teddies) { if (T) T->Hide(); }
	ActiveTeddy = nullptr;
	HeldTeddy = nullptr;
	TeddiesGiven = 0;
	UsedSpots.Reset();
	UsedContainers.Reset();
	ActiveContainer = nullptr;
	TimeLeft = 0.f;
	Warn = 0.f;
}

bool ANLMotherHouse::CanStartNow() const
{
	const ANLPlayerCharacter* P = GetPlayer();
	if (!P || P->GetMode() != ENLPlayerMode::Walking || P->IsInCinematic()) return false;
	if (bRequirePlayerInside && !IsInsideHouse(P->GetActorLocation())) return false;
	// Aynı anda iki kovalayan tehdit olmasın
	for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) { if (It->IsChasing()) return false; }
	for (TActorIterator<ANLMother> It(GetWorld()); It; ++It) { if (It->IsAttacking()) return false; }
	return true;
}

bool ANLMotherHouse::ScriptStart(int32 Count, float Seconds)
{
	TeddyCount = FMath::Clamp(Count, 1, 8);
	TimeLimit = FMath::Max(Seconds, 5.f);
	StartEventNow();
	return State == ENLMotherState::Crying;
}

void ANLMotherHouse::StartEventNow()
{
	if (State == ENLMotherState::Crying || State == ENLMotherState::Attacking) return;
	ResetEvent();
	if (!PlaceTeddy())
	{
		UE_LOG(LogNLMotherHouse, Warning, TEXT("NLMotherHouse: no hiding spot for the teddy bear (HideSpots empty and no NavMesh inside the house?)"));
		SetState(ENLMotherState::Waiting, 10.f);
		return;
	}
	ShowChild(true);
	TimeLeft = TimeLimit;
	SobTime = 0.f;
	CryAudio->SetPitchMultiplier(1.f);
	CryAudio->SetVolumeMultiplier(0.75f * CryVolume);
	CryAudio->Play();
	WhisperTimer = 4.f;
	SetState(ENLMotherState::Crying);
}

ANLTeddyBear* ANLMotherHouse::GetFreeTeddy()
{
	for (ANLTeddyBear* T : Teddies)
	{
		if (T && !T->IsPlaced() && !T->IsHeld() && !T->IsGiven()) return T;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UClass* Cls = TeddyClass ? TeddyClass.Get() : ANLTeddyBear::StaticClass();
	ANLTeddyBear* T = GetWorld()->SpawnActor<ANLTeddyBear>(Cls, FTransform(FVector(0.f, 0.f, -20000.f)), SP);
	if (T)
	{
		T->SetHouse(this);
		T->SetModel(TeddyMesh, TeddyMeshYaw);
		Teddies.Add(T);
	}
	return T;
}

bool ANLMotherHouse::IsContainerOpen(const AActor* Container)
{
	if (const ANLDrawer* D = Cast<ANLDrawer>(Container)) return D->IsOpen();
	if (const ANLSwingDoor* S = Cast<ANLSwingDoor>(Container)) return S->IsOpen();
	return true;
}

void ANLMotherHouse::OpenContainer(AActor* Container)
{
	if (ANLDrawer* D = Cast<ANLDrawer>(Container)) D->SetOpen(true);
	else if (ANLSwingDoor* S = Cast<ANLSwingDoor>(Container)) S->SetOpen(true);
}

bool ANLMotherHouse::PlaceTeddyInContainer(ANLTeddyBear* Teddy)
{
	// Önce kapalı ve bu olayda kullanılmamış olanlar; yoksa kullanılmamış, o da yoksa herhangi biri
	TArray<const FNLTeddyContainer*> Best;
	int32 BestScore = -1;
	for (const FNLTeddyContainer& C : TeddyContainers)
	{
		if (!C.Container) continue;
		const int32 Score = (UsedContainers.Contains(C.Container.Get()) ? 0 : 2) + (IsContainerOpen(C.Container) ? 0 : 1);
		if (Score > BestScore) { BestScore = Score; Best.Reset(); }
		if (Score == BestScore) Best.Add(&C);
	}
	if (Best.Num() == 0) return false;

	const FNLTeddyContainer& Pick = *Best[FMath::RandRange(0, Best.Num() - 1)];
	const ANLDrawer* Drawer = Cast<ANLDrawer>(Pick.Container);
	Teddy->PlaceInside(Pick.Container, Drawer ? static_cast<USceneComponent*>(Drawer->GetBody()) : Pick.Container->GetRootComponent(), Pick.Offset, FRotator(Pick.Pitch, Pick.Yaw, 0.f));
	ActiveTeddy = Teddy;
	ActiveContainer = Pick.Container.Get();
	UsedContainers.Add(Pick.Container.Get());
	UE_LOG(LogNLMotherHouse, Log, TEXT("NLMotherHouse: teddy %d/%d hidden inside %s"), TeddiesGiven + 1, TeddyCount, *Pick.Container->GetName());
	return true;
}

bool ANLMotherHouse::PlaceTeddy()
{
	ANLTeddyBear* Teddy = GetFreeTeddy();
	if (!Teddy) return false;
	ActiveContainer = nullptr;
	if (PlaceTeddyInContainer(Teddy)) return true;

	const FVector Child = GetChildLocation();
	// Önceki ayıcıkların yerine (1,5 m yakınına) saklanmasın; başka yer kalmadıysa olur
	auto IsUsed = [this](const FVector& W) { for (const FVector& U : UsedSpots) { if (FVector::Dist2D(U, W) < 150.f) return true; } return false; };
	TArray<FVector> Candidates;
	TArray<FVector> UsedCandidates;
	for (const FVector& S : HideSpots)
	{
		const FVector W = GetActorTransform().TransformPosition(S);
		if (FVector::Dist2D(W, Child) < MinTeddyDistance) continue;
		(IsUsed(W) ? UsedCandidates : Candidates).Add(W);
	}
	if (Candidates.Num() == 0)
	{
		// Saklanma yeri verilmemiş: evin içinde NavMesh üzerinde rastgele, çocuktan uzak noktalar
		if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			const FVector E = HouseArea->GetScaledBoxExtent();
			for (int32 i = 0; i < 60 && Candidates.Num() < 12; ++i)
			{
				FNavLocation P;
				if (!Nav->GetRandomReachablePointInRadius(Child, FMath::Max(E.X, E.Y), P)) continue;
				if (!IsInsideHouse(P.Location + FVector(0.f, 0.f, 50.f))) continue;
				if (FVector::Dist2D(P.Location, Child) < MinTeddyDistance) continue;
				(IsUsed(P.Location) ? UsedCandidates : Candidates).Add(P.Location);
			}
		}
	}
	if (Candidates.Num() == 0) Candidates = UsedCandidates;
	if (Candidates.Num() == 0) return false;

	// Oyuncunun şu an görmediği bir yer tercih edilir
	const ANLPlayerCharacter* Player = GetPlayer();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NLTeddySpot), false, this);
	for (ANLTeddyBear* T : Teddies) Params.AddIgnoredActor(T);
	if (Player) Params.AddIgnoredActor(Player);
	const int32 Start = FMath::RandRange(0, Candidates.Num() - 1);
	FVector Pick = Candidates[Start];
	for (int32 k = 0; k < Candidates.Num(); ++k)
	{
		const FVector C = Candidates[(Start + k) % Candidates.Num()];
		if (!Player) { Pick = C; break; }
		FHitResult Block;
		const FVector Eye = Player->GetActorLocation() + FVector(0.f, 0.f, 64.f);
		if (GetWorld()->LineTraceSingleByChannel(Block, Eye, C + FVector(0.f, 0.f, 20.f), ECC_Visibility, Params)) { Pick = C; break; }
	}

	// Zemine oturt
	FHitResult Floor;
	FVector Loc = Pick;
	const FVector From = Pick + FVector(0.f, 0.f, 40.f);
	if (GetWorld()->LineTraceSingleByChannel(Floor, From, From - FVector(0.f, 0.f, 500.f), ECC_Visibility, Params)) Loc = Floor.ImpactPoint;
	Teddy->PlaceAt(Loc, FMath::FRandRange(0.f, 360.f));
	ActiveTeddy = Teddy;
	UsedSpots.Add(Pick);
	UE_LOG(LogNLMotherHouse, Log, TEXT("NLMotherHouse: teddy %d/%d hidden at %s (%.0f cm from the child, %d candidates)"),
		TeddiesGiven + 1, TeddyCount, *Loc.ToCompactString(), FVector::Dist2D(Loc, Child), Candidates.Num());
	return true;
}

bool ANLMotherHouse::CanPickUpTeddy(const ANLPlayerCharacter* Player) const
{
	// Tek seferde bir ayıcık; benzin bidonu taşırken eli dolu
	return State == ENLMotherState::Crying && !HeldTeddy && !(Player && Player->HasFuelCan());
}

void ANLMotherHouse::OnTeddyPickedUp(ANLPlayerCharacter* Player, ANLTeddyBear* Bear)
{
	if (!Player || !Bear || !CanPickUpTeddy(Player)) return;
	Bear->AttachToHolder(Player->FindComponentByClass<UCameraComponent>());
	HeldTeddy = Bear;
	if (ActiveTeddy == Bear) ActiveTeddy = nullptr;
	UE_LOG(LogNLMotherHouse, Log, TEXT("NLMotherHouse: teddy %d/%d picked up with %.1f s left"), TeddiesGiven + 1, TeddyCount, TimeLeft);
}

bool ANLMotherHouse::CanInteract(const ANLPlayerCharacter* Player) const
{
	return State == ENLMotherState::Crying && bChildShown && HeldTeddy != nullptr;
}

FText ANLMotherHouse::GetInteractPrompt(const ANLPlayerCharacter* Player) const
{
	if (!CanInteract(Player)) return FText::GetEmpty();
	return FText::FromString(TEXT("[E] Give the teddy bear"));
}

void ANLMotherHouse::Interact(ANLPlayerCharacter* Player)
{
	if (!CanInteract(Player)) return;

	// Verilen ayıcık çocuğun önüne, yan yana oturtulur (yüzü oyuncuya bakar)
	const FVector Fwd = GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd);
	const float Side = (TeddiesGiven - (TeddyCount - 1) * 0.5f) * 20.f;
	FVector Spot = GetChildLocation() + Fwd * 30.f + Right * Side;
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(NLTeddyGive), false, this);
	Params.AddIgnoredActor(Player);
	for (ANLTeddyBear* T : Teddies) Params.AddIgnoredActor(T);
	if (GetWorld()->LineTraceSingleByChannel(Floor, Spot + FVector(0.f, 0.f, 60.f), Spot - FVector(0.f, 0.f, 120.f), ECC_Visibility, Params)) Spot = Floor.ImpactPoint;
	HeldTeddy->GiveTo(Spot, GetActorRotation().Yaw + FMath::FRandRange(-20.f, 20.f));
	HeldTeddy = nullptr;
	++TeddiesGiven;
	UE_LOG(LogNLMotherHouse, Log, TEXT("NLMotherHouse: teddy %d/%d given with %.1f s left"), TeddiesGiven, TeddyCount, TimeLeft);

	if (TeddiesGiven >= TeddyCount)
	{
		CryAudio->FadeOut(0.6f, 0.f);
		UGameplayStatics::PlaySoundAtLocation(this, CalmSound, GetChildLocation() + FVector(0.f, 0.f, 80.f));
		TimeLeft = 0.f;
		SetState(ENLMotherState::Calming, 2.4f);
		return;
	}
	// Sıradaki ayıcık başka bir yere
	if (!PlaceTeddy())
	{
		UE_LOG(LogNLMotherHouse, Warning, TEXT("NLMotherHouse: no hiding spot for the next teddy, the child calms down"));
		CryAudio->FadeOut(0.6f, 0.f);
		TimeLeft = 0.f;
		SetState(ENLMotherState::Calming, 2.4f);
		return;
	}
	if (bResetTimerPerTeddy) TimeLeft = TimeLimit;
}

void ANLMotherHouse::ChildScare()
{
	UE_LOG(LogNLMotherHouse, Log, TEXT("NLMotherHouse: too close to the child with empty hands, the child jumpscares"));
	SetState(ENLMotherState::Attacking);
	CryAudio->Stop();
	ShowChild(false);
	for (ANLTeddyBear* T : Teddies) { if (T && T->IsGiven()) T->Hide(); }

	ANLPlayerCharacter* P = GetPlayer();
	ANLMother* M = ANLMother::GetOrSpawn(GetWorld());
	if (M && P) M->ScareAsChild(P, GetChildLocation(), ChildScale);
}

void ANLMotherHouse::Fail(const TCHAR* Why)
{
	UE_LOG(LogNLMotherHouse, Log, TEXT("NLMotherHouse: failed (%s), the mother is coming"), Why);
	SetState(ENLMotherState::Attacking);
	CryAudio->SetPitchMultiplier(1.2f);
	CryAudio->SetVolumeMultiplier(1.4f * CryVolume);

	ANLPlayerCharacter* P = GetPlayer();
	ANLMother* M = ANLMother::GetOrSpawn(GetWorld());
	if (M && P)
	{
		M->Attack(P, HouseArea->Bounds.Origin, HouseArea->Bounds.BoxExtent);
	}
}

void ANLMotherHouse::UpdateDread(float DeltaSeconds)
{
	const float Progress = TimeLimit > 0.f ? FMath::Clamp(1.f - TimeLeft / TimeLimit, 0.f, 1.f) : 1.f;

	float Target = 0.f;
	float BreathTarget = 0.f;
	if (State == ENLMotherState::Crying)
	{
		Target = FMath::Pow(FMath::Clamp((Progress - DarkenStart) / FMath::Max(1.f - DarkenStart, 0.05f), 0.f, 1.f), 1.2f);
		BreathTarget = FMath::SmoothStep(BreathStart, 1.f, Progress) * BreathMaxVolume;
	}
	else if (State == ENLMotherState::Attacking)
	{
		Target = 1.f;
	}
	// Artarken süreyi takip eder, bulununca yavaşça açılır
	Darkness = FMath::FInterpTo(Darkness, Target, DeltaSeconds, Target > Darkness ? 3.f : 1.2f);

	// Nefesle birlikte atar (stamina vinyetiyle aynı çift vuruş)
	PulsePhase = FMath::Fmod(PulsePhase + DeltaSeconds / FMath::Max(PulsePeriod, 0.2f), 1.f);
	auto Beat = [](float T, float At) { const float X = (T - At) / 0.08f; return FMath::Exp(-X * X); };
	const float Pulse = Beat(PulsePhase, 0.1f) + 0.6f * Beat(PulsePhase, 0.32f);
	ScreenDarkness = FMath::Clamp(Darkness * MaxDarkness * (0.86f + 0.14f * Pulse * Darkness), 0.f, 0.95f);

	// Hırıltılı nefes (stamina bitince gelen ses)
	BreathVolume = FMath::FInterpTo(BreathVolume, BreathTarget, DeltaSeconds, BreathTarget > BreathVolume ? 2.f : 1.f);
	if (DreadLoop && BreathVolume > 0.01f)
	{
		if (!DreadAudio->IsPlaying()) DreadAudio->Play();
		DreadAudio->SetVolumeMultiplier(BreathVolume);
	}
	else if (DreadAudio->IsPlaying())
	{
		DreadAudio->Stop();
	}
}

void ANLMotherHouse::UpdateWhispers(float DeltaSeconds, float Progress)
{
	const ANLPlayerCharacter* P = GetPlayer();
	const bool bActive = State == ENLMotherState::Crying && P && P->GetMode() != ENLPlayerMode::Dead;
	if (IsValid(WhisperAudio) && WhisperAudio->IsPlaying())
	{
		if (!bActive)
		{
			WhisperAudio->FadeOut(0.4f, 0.f);
			WhisperAudio = nullptr;
			return;
		}
		WhisperYaw += WhisperTurn * DeltaSeconds;
		WhisperAudio->SetWorldLocation(P->GetPawnViewLocation() + FRotator(0.f, WhisperYaw, 0.f).Vector() * WhisperDistance);
		return;
	}
	if (!bActive || WhisperSounds.Num() == 0) return;
	WhisperTimer -= DeltaSeconds;
	if (WhisperTimer > 0.f) return;
	WhisperTimer = FMath::Lerp(WhisperGap.X, WhisperGap.Y, Progress) * FMath::FRandRange(0.6f, 1.4f);

	int32 Index = FMath::RandRange(0, WhisperSounds.Num() - 1);
	if (WhisperSounds.Num() > 1 && Index == LastWhisper) Index = (Index + 1) % WhisperSounds.Num();
	LastWhisper = Index;
	// Arkadan ya da yandan başlar, oyuncunun çevresinde yavaşça kayar; süre azaldıkça yaklaşır
	WhisperYaw = P->GetControlRotation().Yaw + 180.f + FMath::FRandRange(-100.f, 100.f);
	WhisperTurn = FMath::FRandRange(15.f, 40.f) * (FMath::RandBool() ? 1.f : -1.f);
	WhisperDistance = FMath::Lerp(420.f, 170.f, Progress) * FMath::FRandRange(0.8f, 1.2f);
	const float Vol = WhisperVolume * FMath::Lerp(0.5f, 1.f, Progress) * FMath::FRandRange(0.8f, 1.f);
	WhisperAudio = UGameplayStatics::SpawnSoundAtLocation(this, WhisperSounds[Index],
		P->GetPawnViewLocation() + FRotator(0.f, WhisperYaw, 0.f).Vector() * WhisperDistance, FRotator::ZeroRotator, Vol, FMath::FRandRange(0.9f, 1.05f), 0.f, WhisperAttenuation);
	UE_LOG(LogNLMotherHouse, Log, TEXT("NLMotherHouse: whisper '%s' %.0f cm away, vol %.2f, next in %.1f s, cry playing=%d vol %.2f"),
		*GetNameSafe(WhisperSounds[Index]), WhisperDistance, Vol, WhisperTimer, CryAudio->IsPlaying() ? 1 : 0, CryAudio->VolumeMultiplier);
}

void ANLMotherHouse::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateDread(DeltaSeconds);
	if (bChildLook)
	{
		// Kız ağlarken ağzı hıçkırır gibi açılıp kapanır
		FNLBodyPoseInput& Cry = ChildRig->GetPoseInput();
		const bool bCrying = bChildShown && State == ENLMotherState::Crying;
		Cry.MouthTalk = bCrying ? 0.6f : 0.f;
		Cry.MouthOpen = bCrying ? 0.3f + 0.26f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.6f) : 0.f;
	}
	UpdateWhispers(DeltaSeconds, TimeLimit > 0.f ? FMath::Clamp(1.f - TimeLeft / TimeLimit, 0.f, 1.f) : 1.f);

	const ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>();
	const bool bNight = GM && GM->IsDayActive();

	if (State == ENLMotherState::Attacking)
	{
		// Anne işini bitirdi (ya da oyuncu başka bir şeyden öldü): oyun sürüyorsa olay sıfırlanır
		bool bMotherBusy = false;
		for (TActorIterator<ANLMother> It(GetWorld()); It; ++It) { if (It->IsAttacking()) bMotherBusy = true; }
		if (!bMotherBusy && bNight)
		{
			ResetEvent();
			SetState(ENLMotherState::Waiting, FMath::FRandRange(RepeatDelay.X, RepeatDelay.Y));
		}
		return;
	}
	if (!bNight)
	{
		if (State != ENLMotherState::Inactive) { ResetEvent(); SetState(ENLMotherState::Inactive); }
		return;
	}

	switch (State)
	{
	case ENLMotherState::Inactive:
		SetState(ENLMotherState::Waiting, FMath::FRandRange(FirstEventDelay.X, FirstEventDelay.Y));
		break;

	case ENLMotherState::Waiting:
		StateTimer -= DeltaSeconds;
		if (StateTimer <= 0.f)
		{
			if (CanStartNow()) StartEventNow();
			else StateTimer = 1.f;
		}
		break;

	case ENLMotherState::Crying:
	{
		TimeLeft -= DeltaSeconds;
		SobTime += DeltaSeconds;

		// Hıçkırık: omuzlar sarsılır gibi küçük, düzensiz sarsıntı
		const float Sob = FMath::Max(0.f, FMath::Sin(SobTime * 2.f * PI * 1.7f)) * (0.6f + 0.4f * FMath::Sin(SobTime * 0.9f));
		ChildMesh->SetWorldLocationAndRotation(GetChildLocation() + FVector(0.f, 0.f, 1.2f * Sob),
			FRotator(-3.f * Sob, GetActorRotation().Yaw - 90.f, 0.f));

		// Eli boş oyuncu çocuğa yaklaştıkça ağlama tizleşir (uyarı)
		const ANLPlayerCharacter* P = GetPlayer();
		float Near = 0.f;
		if (P && P->GetMode() != ENLPlayerMode::Dead)
		{
			const FVector PL = P->GetActorLocation();
			const float D = FVector::Dist2D(PL, GetChildLocation());
			const bool bSameFloor = FMath::Abs(PL.Z - ChildFloorZ) < 250.f;
			// Elinde ayıcık varsa yaklaşmak serbest (vermek için); yoksa dibine girince çocuk jumpscare atar
			if (bSameFloor && !HeldTeddy)
			{
				if (D < DangerRadius) { ChildScare(); break; }
				Near = FMath::Clamp((WarnRadius - D) / FMath::Max(WarnRadius - DangerRadius, 1.f), 0.f, 1.f);
			}
		}
		Warn = FMath::FInterpTo(Warn, Near, DeltaSeconds, 5.f);
		const float Progress = FMath::Clamp(1.f - TimeLeft / FMath::Max(TimeLimit, 1.f), 0.f, 1.f);
		CryAudio->SetPitchMultiplier(1.f + 0.06f * Progress + 0.14f * Warn);
		CryAudio->SetVolumeMultiplier((0.75f + 0.35f * Progress + 0.3f * Warn) * CryVolume);
		// Ses motoru döngüyü bırakırsa (çok ses, uzaklık) yeniden başlat: ayıcık aranırken ağlama hiç kesilmez
		if (CryLoop && !CryAudio->IsPlaying()) CryAudio->Play();

		if (TimeLeft <= 0.f) Fail(TEXT("time is up"));
		break;
	}

	case ENLMotherState::Calming:
		StateTimer -= DeltaSeconds;
		// Hıçkırarak susar, sonra kaybolur
		if (StateTimer < 1.0f && bChildShown)
		{
			ShowChild(false);
			for (ANLTeddyBear* T : Teddies) { if (T) T->Hide(); }
		}
		if (StateTimer <= 0.f)
		{
			ResetEvent();
			SetState(ENLMotherState::Waiting, FMath::FRandRange(RepeatDelay.X, RepeatDelay.Y));
		}
		break;

	default:
		break;
	}
}

// ------------------------------------------------------------------ Test komutu (oyuncu karakterinin Exec fonksiyonu)

void ANLPlayerCharacter::NLDebugMother(int32 TestMode)
{
	ANLMotherHouse* House = nullptr;
	for (TActorIterator<ANLMotherHouse> It(GetWorld()); It; ++It) { House = *It; break; }
	if (!House)
	{
		UE_LOG(LogTemp, Warning, TEXT("NLTest mother: no NLMotherHouse in this level"));
		return;
	}

	// Oyuncuyu NavMesh üzerinde bir noktaya koyup Target'a baktırır
	auto PutAndLook = [this](const FVector& Around, float Radius, const FVector& Target)
	{
		FVector Loc = Around;
		if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			for (int32 i = 0; i < 12; ++i)
			{
				const float A = 2.f * PI * i / 12.f;
				FNavLocation P;
				if (Nav->ProjectPointToNavigation(Around + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * Radius, P, FVector(60.f, 60.f, 300.f)))
				{
					Loc = P.Location;
					break;
				}
			}
		}
		const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		SetActorLocation(FVector(Loc.X, Loc.Y, Loc.Z + Half + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (Controller) Controller->SetControlRotation((Target - (GetActorLocation() + FVector(0.f, 0.f, StandEyeHeight))).Rotation());
	};
	auto Shot = [this, House](const TCHAR* Name)
	{
		UE_LOG(LogTemp, Log, TEXT("NLTest mother %s: state=%d timeLeft=%.1f dark=%.2f cry=%d"), Name, int32(House->GetState()), House->GetTimeLeft(), House->GetScreenDarkness(), House->IsCryAudible() ? 1 : 0);
		if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->ConsoleCommand(TEXT("shot showui"));
	};
	auto At = [this](float Time, TFunction<void()> Fn)
	{
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [Fn]() { Fn(); }), Time, false);
	};

	// Sesli ama hoparlörden duyulmadan denemek için: -NLQuiet
	if (FParse::Param(FCommandLine::Get(), TEXT("NLQuiet")))
	{
		if (FAudioDeviceHandle Dev = GetWorld()->GetAudioDevice()) Dev->SetTransientPrimaryVolume(0.002f);
	}
	// Olay boyunca ağlama kesiliyor mu: 0,1 sn'de bir bak
	{
		TSharedRef<int32> Seen = MakeShared<int32>(0);
		TSharedRef<int32> Silent = MakeShared<int32>(0);
		FTimerHandle HCry;
		GetWorldTimerManager().SetTimer(HCry, FTimerDelegate::CreateWeakLambda(this, [House, Seen, Silent]()
		{
			if (House->GetState() != ENLMotherState::Crying) return;
			++*Seen;
			if (!House->IsCryAudible()) ++*Silent;
			if (*Seen % 20 == 0) UE_LOG(LogTemp, Log, TEXT("NLTest mother: cry checked %d times, silent %d"), *Seen, *Silent);
		}), 0.1f, true);
	}
	// Evin içine, çocuğa 2,6 m uzağa koy ve olayı başlat
	const FVector Child = House->GetChildLocation();
	PutAndLook(Child, 260.f, Child + FVector(0.f, 0.f, 60.f));
	House->StartEventNow();
	UE_LOG(LogTemp, Log, TEXT("NLTest mother: mode %d (0 start, 1 time runs out, 2 too close with empty hands, 3 find and give all teddies, 4 close while holding a teddy)"), TestMode);
	At(0.5f, [Shot]() { Shot(TEXT("1 child crying")); });
	At(TestMode == 3 ? 16.f : TestMode == 1 ? 24.f : 7.f, [this]() { if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->ConsoleCommand(TEXT("quit")); });

	if (TestMode == 1)
	{
		// Süre hızla biter: kararma + nefes, sonra anne
		House->DebugSetTimeLeft(6.f);
		At(3.5f, [Shot]() { Shot(TEXT("2 screen darkening")); });
		At(6.6f, [Shot]() { Shot(TEXT("3 scream")); });
		// Koşarak gelişi: oyuncu ona bakar
		for (int32 i = 0; i < 480; ++i) At(6.1f + 0.033f * i, [this]()
		{
			for (TActorIterator<ANLMother> It(GetWorld()); It; ++It)
				if (GetMode() != ENLPlayerMode::Dead && It->IsAttacking() && Controller) Controller->SetControlRotation((It->GetActorLocation() - FirstPersonCamera->GetComponentLocation()).Rotation());
		});
		for (int32 i = 0; i < 32; ++i) At(7.f + 0.5f * i, [Shot]() { Shot(TEXT("4 mother runs / grabs")); });
	}
	else if (TestMode == 2)
	{
		// Eli boş çocuğun dibine: çocuk jumpscare
		At(2.f, [this, PutAndLook, Child]() { PutAndLook(Child, 90.f, Child + FVector(0.f, 0.f, 50.f)); });
		At(2.3f, [Shot]() { Shot(TEXT("2 child jumpscare")); });
		At(2.9f, [Shot]() { Shot(TEXT("3 child jumpscare grab")); });
	}
	else if (TestMode == 3 || TestMode == 4)
	{
		// Kız yakından (elde ayıcıkla yaklaşınca güvenli)
		// Her ayıcık: yanına git, al (elde), çocuğa git, ver. Mod 4: sadece ilkini alıp çocuğun dibinde bekler.
		const int32 Rounds = TestMode == 4 ? 1 : 3;
		for (int32 r = 0; r < Rounds; ++r)
		{
			const float T0 = 2.f + r * 4.f;
			At(T0, [this, House, PutAndLook]()
			{
				// Çekmece / dolap: önüne geç, aç. Yoksa ayıcığın yanına.
				ANLTeddyBear* T = House->GetTeddy();
				AActor* C = House->GetTeddyContainer();
				if (!T) return;
				if (!C) { PutAndLook(T->GetActorLocation(), 110.f, T->GetActorLocation() + FVector(0.f, 0.f, 15.f)); return; }
				const ANLDrawer* D = Cast<ANLDrawer>(C);
				const FVector Front = D ? C->GetActorRotation().RotateVector(D->SlideOffset).GetSafeNormal2D() : C->GetActorRightVector();
				ANLMotherHouse::OpenContainer(C);
				PutAndLook(T->GetActorLocation() + Front * (D ? 130.f : 105.f), 0.f, T->GetActorLocation());
			});
			At(T0 + 0.8f, [this, House]()
			{
				if (const ANLTeddyBear* T = House->GetTeddy()) if (Controller) Controller->SetControlRotation((T->GetComponentsBoundingBox().GetCenter() - FirstPersonCamera->GetComponentLocation()).Rotation());
			});
			At(T0 + 1.0f, [Shot, r]() { Shot(*FString::Printf(TEXT("%d.1 teddy found"), r + 2)); });
			At(T0 + 1.2f, [this, House]()
			{
				// Gerçek yol: artı ayıcığın üstünde, E
				ANLTeddyBear* T = House->GetTeddy();
				if (!T) return;
				UE_LOG(LogTemp, Log, TEXT("NLTest mother: focus on teddy=%d prompt='%s'"), GetFocusedActor() == T ? 1 : 0, *GetCurrentInteractPrompt().ToString());
				if (GetFocusedActor() == T) OnInteract(); else T->Interact(this);
			});
			At(T0 + 1.6f, [Shot, r]() { Shot(*FString::Printf(TEXT("%d.2 teddy in hand"), r + 2)); });
			At(T0 + 2.2f, [this, PutAndLook, Child]() { PutAndLook(Child, 100.f, Child + FVector(0.f, 0.f, 40.f)); });
			At(T0 + 2.8f, [Shot, r]() { Shot(*FString::Printf(TEXT("%d.3 next to the child, holding the teddy"), r + 2)); });
			if (TestMode == 3)
			{
				// Ver ve aynı anda geri çekil (eli boş dipte kalırsa çocuk jumpscare atar)
				At(T0 + 3.2f, [this, House, PutAndLook, Child]() { House->Interact(this); PutAndLook(Child, 240.f, Child + FVector(0.f, 0.f, 30.f)); });
				At(T0 + 3.7f, [Shot, r]() { Shot(*FString::Printf(TEXT("%d.4 teddy given"), r + 2)); });
			}
		}
		if (TestMode == 3) At(2.f + Rounds * 4.f + 0.5f, [Shot]() { Shot(TEXT("5 child calming")); });
	}
}
