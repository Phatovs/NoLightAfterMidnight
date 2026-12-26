#include "NLSecurityDesk.h"
#include "NLRunner.h"
#include "NLDefaults.h"
#include "NLSecurityCamera.h"
#include "NLPowerConsumerComponent.h"
#include "NLPlayerCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Components/ArrowComponent.h"
#include "Components/AudioComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/GameplayStatics.h"

ANLSecurityDesk::ANLSecurityDesk()
{
	// Varsayılan sesler (Content/Audio/NL)
	NL_DEFAULT_SOUND(CameraSwitchSound, "camera_switch");
	NL_DEFAULT_SOUND(ComputerOnSound, "computer_on");
	NL_DEFAULT_SOUND(ComputerOffSound, "computer_off");
	NL_DEFAULT_SOUND(MonitorHumLoop, "monitor_hum_loop");
	NL_DEFAULT_SOUND(SitDownSound, "chair_sit");

	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	DeskMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DeskMesh"));
	DeskMesh->SetupAttachment(Root);

	MonitorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MonitorMesh"));
	MonitorMesh->SetupAttachment(Root);

	ViewCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ViewCamera"));
	ViewCamera->SetupAttachment(Root);
	ViewCamera->SetRelativeLocation(FVector(-80.f, 0.f, 120.f));

	SeatPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("SeatPoint"));
	SeatPoint->SetupAttachment(Root);
	SeatPoint->SetRelativeLocation(FVector(-90.f, 0.f, 90.f));

	// Basit sandalye (oyuncu içinden geçebilir; oturunca kalça oturağa iner)
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ChairSeat = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ChairSeat"));
	ChairSeat->SetupAttachment(Root);
	ChairSeat->SetStaticMesh(CubeFinder.Get());
	ChairSeat->SetRelativeLocation(FVector(-76.f, 0.f, SeatHeight - 4.f));
	ChairSeat->SetRelativeScale3D(FVector(0.46f, 0.46f, 0.08f));
	ChairSeat->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	// Ahşap sandalye modeli varsa (Scripts/nl_env_kit.py): oturak bileşeni bütün sandalye olur, ayrı sırt gizlenir
	static ConstructorHelpers::FObjectFinderOptional<UStaticMesh> ChairFinder(TEXT("/Game/Environment/Kit/SM_NL_Chair.SM_NL_Chair"));
	const bool bChairModel = ChairFinder.Get() != nullptr;
	if (bChairModel)
	{
		ChairSeat->SetStaticMesh(ChairFinder.Get());
		ChairSeat->SetRelativeScale3D(FVector::OneVector);
	}

	ChairBack = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ChairBack"));
	ChairBack->SetupAttachment(Root);
	ChairBack->SetStaticMesh(CubeFinder.Get());
	ChairBack->SetRelativeLocation(FVector(-101.f, 0.f, SeatHeight + 28.f));
	ChairBack->SetRelativeScale3D(FVector(0.06f, 0.46f, 0.5f));
	ChairBack->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	if (bChairModel) ChairBack->SetStaticMesh(nullptr);

	MonitorAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("MonitorAudio"));
	MonitorAudio->SetupAttachment(MonitorMesh);
	MonitorAudio->bAutoActivate = false;

	PowerConsumer = CreateDefaultSubobject<UNLPowerConsumerComponent>(TEXT("PowerConsumer"));
}

void ANLSecurityDesk::BeginPlay()
{
	Super::BeginPlay();
	PowerConsumer->OnPowerStateChanged.AddDynamic(this, &ANLSecurityDesk::HandlePowerChanged);

	// Atanan hedef ekranla aynı oranda değilse (RT_CameraFeed 256x256 kareydi) görüntü yanlara esner, canavarlar basık ve bulanık çıkar: doğru oranda yenisi kullanılır
	const UTextureRenderTarget2D* Given = FeedRenderTarget;
	const float WantAspect = float(AutoFeedResolution.X) / FMath::Max(AutoFeedResolution.Y, 1);
	if (!Given || Given->SizeY < AutoFeedResolution.Y || FMath::Abs(float(Given->SizeX) / FMath::Max(Given->SizeY, 1) - WantAspect) > 0.05f)
	{
		FeedRenderTarget = NewObject<UTextureRenderTarget2D>(this, TEXT("RT_CameraFeed_Auto"));
		FeedRenderTarget->RenderTargetFormat = Given ? Given->RenderTargetFormat.GetValue() : ETextureRenderTargetFormat::RTF_RGBA8;
		if (Given) FeedRenderTarget->TargetGamma = Given->TargetGamma;
		FeedRenderTarget->ClearColor = FLinearColor::Black;
		FeedRenderTarget->InitAutoFormat(AutoFeedResolution.X, AutoFeedResolution.Y);
		FeedRenderTarget->UpdateResourceImmediate(true);
	}

	MonitorMID = MonitorMesh->GetStaticMesh() ? MonitorMesh->CreateDynamicMaterialInstance(MonitorMaterialIndex) : nullptr;
	if (MonitorMID && FeedRenderTarget)
	{
		MonitorMID->SetTextureParameterValue(FeedTextureParam, FeedRenderTarget);
	}
	if (MonitorHumLoop)
	{
		MonitorAudio->SetSound(MonitorHumLoop);
	}

	EnsureCameras();
	ActiveIndex = 0;

	// Başlangıç durumunu sessizce uygula
	if (MonitorMID) MonitorMID->SetScalarParameterValue(PowerParam, IsPowered() ? 1.f : 0.f);
	if (IsPowered()) MonitorAudio->Play();
	RefreshFeed();
}

ANLSecurityCamera* ANLSecurityDesk::AdoptCameraModel(AActor* Model, UStaticMeshComponent* ModelMesh, bool bLensAlongY)
{
	// Mercek: SM_Kamera +Y'ye bakar (mercek modelin 22 cm önünde, 26 cm üstünde), SM_NL_SecurityCam +X'e
	const FTransform T = ModelMesh->GetComponentTransform();
	const FVector Lens = T.TransformPosition(bLensAlongY ? FVector(0.f, 22.f, 26.f) : FVector::ZeroVector);
	const FVector Look = T.GetUnitAxis(bLensAlongY ? EAxis::Y : EAxis::X);
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.bDeferConstruction = true;
	ANLSecurityCamera* Cam = GetWorld()->SpawnActor<ANLSecurityCamera>(ANLSecurityCamera::StaticClass(), FTransform(Look.Rotation(), Lens), P);
	if (!Cam) return nullptr;
	Cam->SetupFromModel(ModelMesh, T);
	Cam->SetNightVisionBoost(AutoCameraNightBoost);
	Cam->FinishSpawning(FTransform(Look.Rotation(), Lens));
	Cam->PlaceDrownedSpawn(Model);
	// Yerine çalışan kamera geçti
	Model->SetActorHiddenInGame(true);
	Model->SetActorEnableCollision(false);
	return Cam;
}

void ANLSecurityDesk::EnsureCameras()
{
	if (bCamerasReady) return;
	bCamerasReady = true;
	Cameras.RemoveAll([](const TObjectPtr<ANLSecurityCamera>& Cam) { return Cam == nullptr; });
	if (Cameras.Num() > 0 || !bAutoFindCameras) return;

	struct FFound { AActor* Actor; UStaticMeshComponent* Mesh; bool bY; FString Name; };
	TArray<FFound> Found;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->IsA<ANLSecurityCamera>()) { Found.Add({ *It, nullptr, false, FString() }); continue; }
		const AStaticMeshActor* S = Cast<AStaticMeshActor>(*It);
		UStaticMeshComponent* C = S ? S->GetStaticMeshComponent() : nullptr;
		if (!C || !C->GetStaticMesh() || S->IsHidden()) continue;
		const FString MeshName = C->GetStaticMesh()->GetName();
		if (MeshName == TEXT("SM_Kamera")) Found.Add({ *It, C, true, FString() });
		else if (MeshName == TEXT("SM_NL_SecurityCam")) Found.Add({ *It, C, false, FString() });
	}
	for (FFound& F : Found)
	{
#if WITH_EDITOR
		F.Name = F.Actor->GetActorLabel();
#else
		F.Name = F.Actor->GetName();
#endif
		// Etiket (Tags: "KAM_01_ARKA_KAPI") varsa o geçerli: paketlenmiş oyunda da aynı sıra ve ad
		for (const FName& Tag : F.Actor->Tags)
		{
			if (Tag.ToString().StartsWith(TEXT("KAM_"))) F.Name = Tag.ToString();
		}
	}
	Found.Sort([](const FFound& A, const FFound& B) { return A.Name < B.Name; });
	for (const FFound& F : Found)
	{
		if (Cameras.Num() >= MapCameraCount)
		{
			UE_LOG(LogTemp, Warning, TEXT("NLSecurityDesk: more than %d cameras in the level, '%s' is not connected"), MapCameraCount, *F.Name);
			continue;
		}
		const int32 Number = Cameras.Num() + 1;
		ANLSecurityCamera* Cam = F.Mesh ? AdoptCameraModel(F.Actor, F.Mesh, F.bY) : Cast<ANLSecurityCamera>(F.Actor);
		if (!Cam) continue;
		if (F.Mesh || Cam->GetLocationLabel().IsEmpty())
		{
			FString Label = F.Name.StartsWith(TEXT("KAM_")) ? F.Name.Mid(4) : FString::Printf(TEXT("CAMERA %d"), Number);
			// Başındaki sıra numarası (KAM_01_...) haritadaki kutuyu belirler, ekranda yazmaz
			int32 Cut = 0;
			while (Cut < Label.Len() && FChar::IsDigit(Label[Cut])) ++Cut;
			if (Cut > 0 && Label.Mid(Cut).StartsWith(TEXT("_"))) Label = Label.Mid(Cut + 1);
			Label = Label.Replace(TEXT("_"), TEXT(" ")).ToUpper();
			Cam->SetNames(FString::Printf(TEXT("Cam%02d"), Number), Label);
		}
		Cameras.Add(Cam);
		UE_LOG(LogTemp, Log, TEXT("NLSecurityDesk: camera %d connected: %s at %s"), Number, *F.Name, *Cam->GetActorLocation().ToCompactString());
	}
	if (Cameras.Num() == 0) UE_LOG(LogTemp, Warning, TEXT("NLSecurityDesk: no cameras in the level (place SM_Kamera models)"));
}

void ANLSecurityDesk::GetSitTargets(TArray<FBox>& Out) const
{
	for (const UStaticMeshComponent* C : { ChairSeat.Get(), ChairBack.Get(), MonitorMesh.Get() })
	{
		if (C && C->GetStaticMesh()) Out.Add(C->Bounds.GetBox());
	}
}

bool ANLSecurityDesk::IsMonitor(const UPrimitiveComponent* Comp) const
{
	return Comp && Comp == MonitorMesh;
}

bool ANLSecurityDesk::IsChair(const UPrimitiveComponent* Comp) const
{
	return Comp && (Comp == ChairSeat || Comp == ChairBack);
}

bool ANLSecurityDesk::GetMarkerPoint(FVector& OutPoint) const
{
	const FBox Chair = ChairSeat->Bounds.GetBox();
	OutPoint = FVector(Chair.GetCenter().X, Chair.GetCenter().Y, Chair.Max.Z + 8.f);
	return true;
}

void ANLSecurityDesk::Interact(ANLPlayerCharacter* Player)
{
	if (Player && !bPlayerSeated)
	{
		Player->SitAtDesk(this);
	}
}

FText ANLSecurityDesk::GetInteractPrompt(const ANLPlayerCharacter* Player) const
{
	return bPlayerSeated ? FText::GetEmpty() : FText::FromString(TEXT("[E] Sit at desk"));
}

void ANLSecurityDesk::SwitchToCamera(int32 Index)
{
	if (!IsPowered() || !Cameras.IsValidIndex(Index) || Index == ActiveIndex) return;

	ActiveIndex = Index;
	UGameplayStatics::PlaySound2D(this, CameraSwitchSound);
	// Koşucu odadaysa klavye sesini duyar
	if (bPlayerSeated) ANLRunner::MakeNoise(this, SeatPoint->GetComponentLocation(), 330.f);
	RefreshFeed();
	OnActiveCameraChanged.Broadcast(ActiveIndex);
}

void ANLSecurityDesk::NextCamera()
{
	if (Cameras.Num() > 0) SwitchToCamera((ActiveIndex + 1) % Cameras.Num());
}

void ANLSecurityDesk::PreviousCamera()
{
	if (Cameras.Num() > 0) SwitchToCamera((ActiveIndex - 1 + Cameras.Num()) % Cameras.Num());
}

bool ANLSecurityDesk::FlashActiveCamera()
{
	ANLSecurityCamera* Cam = GetActiveCamera();
	return Cam && Cam->Flash();
}

ANLSecurityCamera* ANLSecurityDesk::GetActiveCamera() const
{
	return Cameras.IsValidIndex(ActiveIndex) ? Cameras[ActiveIndex].Get() : nullptr;
}

bool ANLSecurityDesk::IsPowered() const
{
	return PowerConsumer && PowerConsumer->IsPowered();
}

FTransform ANLSecurityDesk::GetSeatTransform() const
{
	return SeatPoint->GetComponentTransform();
}

void ANLSecurityDesk::OnPlayerSeated()
{
	bPlayerSeated = true;
	RefreshFeed();
	UGameplayStatics::PlaySoundAtLocation(this, SitDownSound, SeatPoint->GetComponentLocation());
}

void ANLSecurityDesk::OnPlayerLeft()
{
	bPlayerSeated = false;
	RefreshFeed();
}

void ANLSecurityDesk::HandlePowerChanged(bool bHasPower)
{
	if (MonitorMID)
	{
		MonitorMID->SetScalarParameterValue(PowerParam, bHasPower ? 1.f : 0.f);
	}

	// Oyunun ilk anlarında (sistemler kayıt olurken) açılış/kapanış sesi çalma
	const bool bPlaySounds = GetWorld()->GetTimeSeconds() > 1.f;

	if (bHasPower)
	{
		if (bPlaySounds) UGameplayStatics::PlaySoundAtLocation(this, ComputerOnSound, MonitorMesh->GetComponentLocation());
		MonitorAudio->Play();
	}
	else
	{
		if (bPlaySounds) UGameplayStatics::PlaySoundAtLocation(this, ComputerOffSound, MonitorMesh->GetComponentLocation());
		MonitorAudio->Stop();
	}

	RefreshFeed();
}

void ANLSecurityDesk::RefreshFeed()
{
	for (int32 i = 0; i < Cameras.Num(); ++i)
	{
		if (Cameras[i])
		{
			Cameras[i]->SetFeedActive(i == ActiveIndex && IsPowered(), FeedRenderTarget, MonitorMesh);
			// Sadece oyuncunun masada izlediği kamera döndürülebilir; diğerleri ortaya döner
			Cameras[i]->SetControlled(i == ActiveIndex && bPlayerSeated);
		}
	}
}

FVector ANLSecurityDesk::GetSitPelvisLocation() const
{
	FVector P = ChairSeat->GetComponentLocation();
	P.Z = GetFloorZ() + SeatHeight + 10.f;
	return P;
}

FVector ANLSecurityDesk::GetMonitorLocation() const
{
	return MonitorMesh->Bounds.Origin;
}

void ANLSecurityDesk::PanActiveCamera(float Direction, float DeltaSeconds)
{
	if (!IsPowered()) return;
	if (ANLSecurityCamera* Cam = GetActiveCamera()) Cam->Pan(Direction, DeltaSeconds);
}
