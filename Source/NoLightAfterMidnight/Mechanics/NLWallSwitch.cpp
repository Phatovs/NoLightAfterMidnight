#include "NLWallSwitch.h"
#include "NLDefaults.h"
#include "NLRepelLamp.h"
#include "NLPlayerCharacter.h"
#include "NLPowerConsumerComponent.h"
#include "NLPowerSubsystem.h"
#include "NLRunner.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

ANLWallSwitch::ANLWallSwitch()
{
	NL_DEFAULT_SOUND(ClickOnSound, "wall_switch_on");
	NL_DEFAULT_SOUND(ClickOffSound, "wall_switch_off");
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> PlateFinder(TEXT("/Game/Environment/Kit/SM_NL_WallSwitchPlate.SM_NL_WallSwitchPlate"));
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> RockerFinder(TEXT("/Game/Environment/Kit/SM_NL_WallSwitchRocker.SM_NL_WallSwitchRocker"));

	Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
	Plate->SetupAttachment(Root);
	Plate->SetStaticMesh(PlateFinder.Get());
	Plate->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Tuş çerçevenin yuvasında; eksen tuşun arka yüzünün ortası
	RockerPivot = CreateDefaultSubobject<USceneComponent>(TEXT("RockerPivot"));
	RockerPivot->SetupAttachment(Root);
	RockerPivot->SetRelativeLocation(FVector(0.62f, 0.f, 0.f));

	Rocker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rocker"));
	Rocker->SetupAttachment(RockerPivot);
	Rocker->SetStaticMesh(RockerFinder.Get());
	Rocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
	HitBox->SetupAttachment(Root);
	HitBox->SetRelativeLocation(FVector(1.f, 0.f, 0.f));
	HitBox->SetBoxExtent(FVector(1.2f, 4.6f, 4.6f));
	HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	PowerConsumer = CreateDefaultSubobject<UNLPowerConsumerComponent>(TEXT("PowerConsumer"));

	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> WoodFinder(TEXT("/Game/Environment/Materials/MI_NL_Wood.MI_NL_Wood"));
	MountBoard = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MountBoard"));
	MountBoard->SetupAttachment(Root);
	MountBoard->SetStaticMesh(CubeFinder.Get());
	MountBoard->SetMaterial(0, WoodFinder.Get());
	MountBoard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MountBoard->SetVisibility(false);
}

void ANLWallSwitch::BeginPlay()
{
	Super::BeginPlay();
	ApplyMount();
	if (Rocker->GetMaterial(1))
	{
		LedMID = Rocker->CreateAndSetMaterialInstanceDynamic(1);
	}
	SetLed(0.f);

	// Lamba atanmadıysa: duvarın arkasındaki (anahtarın gerisinde) en yakın kovucu lamba
	Lamps.RemoveAll([](const TObjectPtr<ANLRepelLamp>& L) { return L == nullptr; });
	if (Lamps.Num() == 0)
	{
		ANLRepelLamp* Best = nullptr;
		float BestDist = AutoFindRadius;
		for (TActorIterator<ANLRepelLamp> It(GetWorld()); It; ++It)
		{
			const FVector To = It->GetActorLocation() - GetActorLocation();
			if (FVector::DotProduct(To, GetActorForwardVector()) > 0.f) continue;   // odanın içindeki lambalar değil
			const float D = To.Size();
			if (D < BestDist) { BestDist = D; Best = *It; }
		}
		if (Best) Lamps.Add(Best);
	}
	UE_LOG(LogTemp, Log, TEXT("NLWallSwitch %s: %d lamp(s)"), *GetName(), Lamps.Num());
}

void ANLWallSwitch::SetLed(float Intensity)
{
	if (LedMID) LedMID->SetScalarParameterValue(TEXT("Intensity"), Intensity);
}

void ANLWallSwitch::SetPhase(ENLWallSwitchPhase NewPhase, float Timer)
{
	Phase = NewPhase;
	PhaseTimer = Timer;
}

bool ANLWallSwitch::CanInteract(const ANLPlayerCharacter* Player) const
{
	return Phase == ENLWallSwitchPhase::Idle && !bHandPending;
}

FText ANLWallSwitch::GetInteractPrompt(const ANLPlayerCharacter* Player) const
{
	return FText::FromString(PowerConsumer->IsPowered() ? TEXT("Outside light [E]") : TEXT("Outside light [E] - NO POWER"));
}

void ANLWallSwitch::Interact(ANLPlayerCharacter* Player)
{
	if (!CanInteract(Player)) return;
	if (!Player || HandActionDuration <= 0.f)
	{
		Press();
		return;
	}
	// El anahtara uzanır, en uçta tuşa basar
	bHandPending = true;
	TWeakObjectPtr<ANLWallSwitch> WeakThis(this);
	const FVector Target = Rocker->GetComponentLocation() + GetActorForwardVector() * 1.f - GetActorUpVector() * 1.5f;
	const FRotator Facing = (-GetActorForwardVector()).Rotation();
	Player->PlayHandAction(ENLHandAction::Switch, Target, Facing, HandActionDuration, 0.5f, [WeakThis]()
	{
		if (!WeakThis.IsValid()) return;
		WeakThis->bHandPending = false;
		WeakThis->Press();
	}, -1.f);
}

void ANLWallSwitch::Press()
{
	if (Phase != ENLWallSwitchPhase::Idle) return;
	UGameplayStatics::PlaySoundAtLocation(this, ClickOnSound, Rocker->GetComponentLocation());
	ANLRunner::MakeNoise(this, GetActorLocation(), 300.f);
	TargetAngle = PressedAngle;
	if (PowerConsumer->IsPowered() && Lamps.Num() > 0)
	{
		SetLed(6.f);
		SetPhase(ENLWallSwitchPhase::Pressed, PressDelay);
	}
	else
	{
		// Elektrik yok: tuş inip hemen geri döner
		SetPhase(ENLWallSwitchPhase::Releasing, 0.25f);
	}
	UE_LOG(LogTemp, Log, TEXT("NLWallSwitch %s: pressed (powered=%d)"), *GetName(), PowerConsumer->IsPowered() ? 1 : 0);
}

void ANLWallSwitch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Tuş hareketi: basarken hızlı, dönerken biraz daha yavaş
	if (!FMath::IsNearlyEqual(Angle, TargetAngle))
	{
		const float Speed = PressedAngle / FMath::Max(TargetAngle > Angle ? PressTime : ReturnTime, 0.01f);
		Angle = FMath::FInterpConstantTo(Angle, TargetAngle, DeltaSeconds, Speed);
		// Negatif pitch: tuşun altı duvara girer, üstü öne çıkar (resimdeki gibi alttan basılır)
		RockerPivot->SetRelativeRotation(FRotator(-Angle, 0.f, 0.f));
	}

	if (Phase == ENLWallSwitchPhase::Idle) return;
	PhaseTimer -= DeltaSeconds;
	if (PhaseTimer > 0.f) return;

	switch (Phase)
	{
	case ENLWallSwitchPhase::Pressed:
		if (!PowerConsumer->IsPowered())
		{
			SetLed(0.f);
			SetPhase(ENLWallSwitchPhase::Releasing, ReleaseDelay);
			break;
		}
		for (ANLRepelLamp* L : Lamps) { if (L) L->Fire(LightDuration); }
		if (UNLPowerSubsystem* Power = GetWorld()->GetSubsystem<UNLPowerSubsystem>()) Power->AddLoad(LampLoad);
		SetPhase(ENLWallSwitchPhase::Lit, LightDuration);
		break;
	case ENLWallSwitchPhase::Lit:
		SetLed(0.f);
		SetPhase(ENLWallSwitchPhase::Releasing, ReleaseDelay);
		break;
	case ENLWallSwitchPhase::Releasing:
		TargetAngle = 0.f;
		UGameplayStatics::PlaySoundAtLocation(this, ClickOffSound, Rocker->GetComponentLocation());
		SetPhase(ENLWallSwitchPhase::Idle, 0.f);
		UE_LOG(LogTemp, Log, TEXT("NLWallSwitch %s: released"), *GetName());
		break;
	default:
		break;
	}
}

void ANLWallSwitch::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyMount();
}

void ANLWallSwitch::ApplyMount()
{
	// Tahta: anahtarın arkasında, çerçeveden 2.5 cm taşar; duvara MountDepth kadar uzanır
	MountBoard->SetVisibility(MountDepth > 0.f);
	MountBoard->SetRelativeLocation(FVector(-MountDepth * 0.5f, 0.f, 0.f));
	MountBoard->SetRelativeScale3D(FVector(FMath::Max(MountDepth, 0.1f) / 100.f, 0.136f, 0.136f));
}
