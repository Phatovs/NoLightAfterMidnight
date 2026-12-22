#include "NLDrawer.h"
#include "NLDefaults.h"
#include "NLMotherHouse.h"
#include "NLPlayerCharacter.h"
#include "NLSecurityDesk.h"
#include "NLSwingDoor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

ANLDrawer::ANLDrawer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;   // yalnız kayarken çalışır

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->SetMobility(EComponentMobility::Movable);
	// Artı ve görüş izlerini keser; açılırken oyuncuyu itmez ya da sıkıştırmaz
	Body->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetCanEverAffectNavigation(false);

	NL_DEFAULT_SOUND(OpenSound, "door_open");
	NL_DEFAULT_SOUND(CloseSound, "door_close");
}

void ANLDrawer::BeginPlay()
{
	Super::BeginPlay();
	SetOpen(bStartOpen, true);
}

void ANLDrawer::ApplySlide()
{
	// Yavaş başlayıp yavaş biten kayma
	Body->SetRelativeLocation(SlideOffset * FMath::SmoothStep(0.f, 1.f, Alpha));
}

void ANLDrawer::SetOpen(bool bNewOpen, bool bInstant)
{
	if (bNewOpen != bOpen && !bInstant)
	{
		UGameplayStatics::PlaySoundAtLocation(this, bNewOpen ? OpenSound : CloseSound, Body->Bounds.Origin, SoundVolume, SoundPitch);
	}
	bOpen = bNewOpen;
	if (bInstant)
	{
		Alpha = bOpen ? 1.f : 0.f;
		ApplySlide();
	}
	SetActorTickEnabled(!bInstant);
}

FVector ANLDrawer::GetFrontPoint() const
{
	const FBoxSphereBounds B = Body->Bounds;
	const FVector Dir = GetActorRotation().RotateVector(SlideOffset).GetSafeNormal2D();
	return B.Origin + Dir * (FMath::Abs(FVector::DotProduct(B.BoxExtent, Dir.GetAbs())) + 2.f);
}

bool ANLDrawer::GetMarkerPoint(FVector& OutPoint) const
{
	OutPoint = GetFrontPoint();
	return true;
}

void ANLDrawer::Interact(ANLPlayerCharacter* Player)
{
	SetOpen(!bOpen);
}

FText ANLDrawer::GetInteractPrompt(const ANLPlayerCharacter* Player) const
{
	return FText::FromString(bOpen ? TEXT("[E] Close drawer") : TEXT("[E] Open drawer"));
}

void ANLDrawer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Target = bOpen ? 1.f : 0.f;
	Alpha = FMath::FInterpConstantTo(Alpha, Target, DeltaSeconds, 1.f / FMath::Max(SlideTime, 0.05f));
	ApplySlide();
	if (FMath::IsNearlyEqual(Alpha, Target)) SetActorTickEnabled(false);
}

// ------------------------------------------------------------------ Test komutu (oyuncu karakterinin Exec fonksiyonu)

void ANLPlayerCharacter::NLDebugHouse()
{
	const ANLMotherHouse* House = nullptr;
	for (TActorIterator<ANLMotherHouse> It(GetWorld()); It; ++It) { House = *It; break; }
	if (!House) { UE_LOG(LogTemp, Warning, TEXT("NLDebugHouse: no NLMotherHouse in this level")); return; }

	struct FStop { AActor* Actor; FVector Stand; FVector Aim; };
	TArray<FStop> Stops;
	TArray<ANLSwingDoor*> Doors;
	const float FloorZ = House->GetChildLocation().Z;
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	for (TActorIterator<ANLDrawer> It(GetWorld()); It; ++It)
	{
		const FVector C = It->GetBody()->Bounds.Origin;
		const FVector Dir = It->GetActorRotation().RotateVector(It->SlideOffset).GetSafeNormal2D();
		// Çekmecenin ön yüzünün ortası (kulbun olduğu yer)
		const float Half2D = FMath::Abs(FVector::DotProduct(It->GetBody()->Bounds.BoxExtent, Dir.GetAbs()));
		Stops.Add({ *It, C + Dir * 135.f, C + Dir * Half2D });
	}
	for (TActorIterator<ANLSwingDoor> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), House->GetActorLocation()) > 900.f) continue;
		const FVector C = It->GetComponentsBoundingBox().GetCenter();
		Stops.Add({ *It, C + It->GetActorRightVector() * (It->bCabinetDoor ? 150.f : 210.f), C });
		if (!It->bCabinetDoor) Doors.Add(*It);
	}

	auto At = [this](float Time, TFunction<void()> Fn)
	{
		FTimerHandle H;
		GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [Fn]() { Fn(); }), Time, false);
	};
	auto Shot = [this](const FString& Name)
	{
		UE_LOG(LogTemp, Log, TEXT("NLDebugShots: %s"), *Name);
		if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->ConsoleCommand(TEXT("shot showui"));
	};
	auto Go = [this, FloorZ, Half](const FVector& P, const FVector& Aim)
	{
		SetActorLocation(FVector(P.X, P.Y, FloorZ + Half + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
		if (Controller) Controller->SetControlRotation((Aim - (GetActorLocation() + FVector(0.f, 0.f, StandEyeHeight))).Rotation());
	};
	auto Say = [this](const TCHAR* When, const AActor* Want)
	{
		UE_LOG(LogTemp, Log, TEXT("NLDebugHouse: %s %s: at %s look %s focus=%s prompt='%s' open=%d %s"), *GetNameSafe(Want), When, *GetActorLocation().ToCompactString(), *GetControlRotation().ToCompactString(), *GetNameSafe(GetFocusedActor()),
			*GetCurrentInteractPrompt().ToString(), ANLMotherHouse::IsContainerOpen(Want) ? 1 : 0, GetFocusedActor() == Want ? TEXT("OK") : TEXT("WRONG FOCUS"));
	};

	float T = 1.f;
	for (const FStop& S : Stops)
	{
		At(T, [Go, S]() { Go(S.Stand, S.Aim); });
		At(T + 0.2f, [this, S]() { if (Controller) Controller->SetControlRotation((S.Aim - FirstPersonCamera->GetComponentLocation()).Rotation()); });   // kamera kapsülün önünde
		At(T + 0.7f, [this, Say, S]() { Say(TEXT("before"), S.Actor); if (GetFocusedActor() == S.Actor) OnInteract(); });
		// Açılan çekmece öne geldi: oyuncu gibi yeni yerine bak
		At(T + 1.5f, [this, S]()
		{
			const ANLDrawer* D = Cast<ANLDrawer>(S.Actor);
			if (D && Controller) Controller->SetControlRotation((D->GetBody()->Bounds.Origin - FirstPersonCamera->GetComponentLocation()).Rotation());
		});
		At(T + 2.f, [this, Say, Shot, S]() { Say(TEXT("opened"), S.Actor); Shot(S.Actor->GetName()); });
		At(T + 2.2f, [this, S]() { if (GetFocusedActor() == S.Actor) OnInteract(); });
		At(T + 2.9f, [this, S]() { if (Controller) Controller->SetControlRotation((S.Aim - FirstPersonCamera->GetComponentLocation()).Rotation()); });
		At(T + 3.4f, [Say, S]() { Say(TEXT("closed"), S.Actor); });
		T += 3.6f;   // aralar geniş: düşük FPS'te de odak yenilensin
	}
	for (TActorIterator<ANLSecurityDesk> It(GetWorld()); It; ++It)
	{
		ANLSecurityDesk* Desk = *It;
		At(T, [Go, Desk]() { Go(Desk->GetSeatTransform().GetLocation(), Desk->GetMonitorLocation()); });
		At(T + 0.4f, [this, Say, Desk]() { Say(TEXT("desk"), Desk); OnInteract(); });
		At(T + 1.8f, [this, Shot]() { UE_LOG(LogTemp, Log, TEXT("NLDebugHouse: seated=%d"), Mode == ENLPlayerMode::Seated ? 1 : 0); Shot(TEXT("seated")); });
		At(T + 3.2f, [this]() { OnInteract(); });
		At(T + 6.2f, [this]() { UE_LOG(LogTemp, Log, TEXT("NLDebugHouse: stood up=%d at %s"), Mode == ENLPlayerMode::Walking ? 1 : 0, *GetActorLocation().ToCompactString()); });
		T += 6.4f;
		break;
	}
	// İki ev kapısı açık: birinin dışından öbürünün dışına yürü
	if (Doors.Num() >= 2)
	{
		auto Outside = [](const ANLSwingDoor* D) { const FVector C = D->GetComponentsBoundingBox().GetCenter(); return C - D->GetActorRightVector() * 170.f; };
		const FVector A = Outside(Doors[0]), B = Outside(Doors[1]);
		At(T, [Go, Doors, A, B]() { for (ANLSwingDoor* D : Doors) D->SetOpen(true, true); Go(A, FVector(B.X, B.Y, A.Z)); });
		At(T + 0.5f, [this]() { bDebugWalk = true; });
		for (int32 i = 1; i <= 8; ++i)
		{
			At(T + 0.5f + i * 0.5f, [this, B]() { UE_LOG(LogTemp, Log, TEXT("NLDebugHouse: walking, at %s, %.0f cm to go"), *GetActorLocation().ToCompactString(), FVector::Dist2D(GetActorLocation(), B)); });
		}
		At(T + 4.8f, [this]() { bDebugWalk = false; });
		T += 5.2f;
	}
	At(T, [this]() { if (APlayerController* PC = Cast<APlayerController>(GetController())) PC->ConsoleCommand(TEXT("quit")); });
}
