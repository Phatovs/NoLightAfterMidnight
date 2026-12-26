#include "NLDrownedDirector.h"
#include "NLDefaults.h"
#include "NLDrowned.h"
#include "NLSecurityDesk.h"
#include "NLSecurityCamera.h"
#include "NLGameMode.h"
#include "NLPlayerCharacter.h"
#include "NLFlashlightComponent.h"
#include "NLRunner.h"
#include "NLLurker.h"
#include "NLGenerator.h"
#include "NLFuseBox.h"
#include "NLPowerSubsystem.h"
#include "NLDread.h"
#include "NLRepelLamp.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

ANLDrownedDirector::ANLDrownedDirector()
{
	// İlk kaçırmada çalan uyarı (Content/Audio/NL)
	NL_DEFAULT_SOUND(MissWarningSound, "drowned_warning");
	NL_DEFAULT_SOUND(LeaveMapSound, "drowned_leave");
	NL_DEFAULT_SOUND(WindowKnockSound, "dist_knock");
	NL_DEFAULT_SOUND(ReturnSound, "drowned_return");

	PrimaryActorTick.bCanEverTick = true;
	DrownedClass = ANLDrowned::StaticClass();
}

void ANLDrownedDirector::BeginPlay()
{
	Super::BeginPlay();

	if (PlacedDrowned)
	{
		Drowned = PlacedDrowned;
	}
	else if (DrownedClass)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Drowned = GetWorld()->SpawnActor<ANLDrowned>(DrownedClass, GetActorTransform(), Params);
	}

	if (Desk)
	{
		Desk->EnsureCameras();   // masadan önce başlamış olabilir
		for (ANLSecurityCamera* Cam : Desk->GetCameras())
		{
			if (Cam) Cam->OnFlashed.AddDynamic(this, &ANLDrownedDirector::HandleCameraFlashed);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("NLDrownedDirector: Desk atanmamış! Details panelinden masayı seçin."));
	}

	if (ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>())
	{
		GM->OnDayStarted.AddDynamic(this, &ANLDrownedDirector::HandleDayStarted);
		GM->OnDayEnded.AddDynamic(this, &ANLDrownedDirector::HandleDayEnded);
		GM->OnGameOver.AddDynamic(this, &ANLDrownedDirector::HandleGameOver);
	}
}

void ANLDrownedDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (State == ENLDrownedState::Inactive || State == ENLDrownedState::Attacking) return;

	// Kaos varken (koşucu / arıza) Drowned gelmez; gelmişse çekilir
	if (bHoldDuringChaos && !bIgnoreChaos)
	{
		const TCHAR* Why = TEXT("");
		if (IsChaos(Why))
		{
			CalmTimer = CalmDelayAfterChaos;
			if (!bChaosLogged)
			{
				UE_LOG(LogTemp, Log, TEXT("NLDrowned: on hold (%s)"), Why);
				bChaosLogged = true;
			}
			if (State == ENLDrownedState::Arriving || State == ENLDrownedState::Watching)
			{
				UE_LOG(LogTemp, Log, TEXT("NLDrowned: withdraws from camera %d because of %s"), CurrentCameraIndex + 1, Why);
				if (Drowned) Drowned->RunOffAndVanish();
				EndSiege();
				SetState(ENLDrownedState::Waiting, RandomRelocateDelay());
				FlashlightLitTime = 0.f;
			}
			else if (bAdvancing) { EndSiege(); SetState(ENLDrownedState::Waiting, 0.f); }
		}
		else
		{
			CalmTimer = FMath::Max(0.f, CalmTimer - DeltaSeconds);
			if (bChaosLogged && CalmTimer <= 0.f)
			{
				UE_LOG(LogTemp, Log, TEXT("NLDrowned: calm again, may appear"));
				bChaosLogged = false;
			}
		}
		// Belirme zamanı geldi ama ortalık sakin değil: bekle
		if ((State == ENLDrownedState::Waiting || State == ENLDrownedState::Away) && CalmTimer > 0.f && StateTimer - DeltaSeconds <= 0.f)
		{
			StateTimer = FMath::Max(StateTimer, CalmTimer);
			return;
		}
	}

	// Kameranın önüne vardı: tepki süresi şimdi başlar
	if (State == ENLDrownedState::Arriving && Drowned && Drowned->HasArrived())
	{
		SetState(ENLDrownedState::Watching, bAtWindow ? SiegeWindowTime : GetReactionTime());
		KnockTimer = 0.f;
		UE_LOG(LogTemp, Log, TEXT("NLDrowned: arrived at %s %d"), bAtWindow ? TEXT("the window, last camera") : TEXT("camera"), CurrentCameraIndex + 1);
	}

	// Oyuncu yakınındaysa el fenerini doğrudan tutarak kovalayabilir (masadan ışık tutmakla aynı)
	if (State == ENLDrownedState::Watching || State == ENLDrownedState::Arriving)
	{
		FlashlightLitTime = IsLitByPlayerFlashlight() ? FlashlightLitTime + DeltaSeconds : 0.f;
		if (FlashlightLitTime >= FlashlightRepelTime)
		{
			FlashlightLitTime = 0.f;
			if (const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) { if (Drowned) Drowned->FaceTowards(P->GetActorLocation()); }
			UE_LOG(LogTemp, Log, TEXT("NLDrowned: repelled by the player's flashlight"));
			StartFlinch();
			return;
		}
	}

	// Pencerede: cama vurur, evin lambaları titrer
	if (bAtWindow && State == ENLDrownedState::Watching && Drowned)
	{
		KnockTimer -= DeltaSeconds;
		if (KnockTimer <= 0.f)
		{
			KnockTimer = FMath::FRandRange(2.2f, 3.6f);
			if (UNLDreadSubsystem* Dread = UNLDreadSubsystem::Get(this)) Dread->Herald(Drowned->GetActorLocation() + FVector(0.f, 0.f, 60.f), 0.8f, WindowKnockSound, 1.2f);
		}
	}

	// İzlenirken ağırlaşır: gözünü ondan ayırmayan oyuncu zaman kazanır
	const ANLSecurityCamera* SeenBy = bSiege && !bAtWindow && State == ENLDrownedState::Watching ? GetCurrentCamera() : nullptr;
	StateTimer -= DeltaSeconds * (SeenBy && SeenBy->IsWatched() && SeenBy->IsPowered() ? WatchedPace : 1.f);
	if (StateTimer > 0.f) return;

	// Lurker bir kameradayken gelmez: iki kamera tehdidi üst üste binmesin
	if (bHoldDuringChaos && !bIgnoreChaos && (State == ENLDrownedState::Waiting || State == ENLDrownedState::Away))
	{
		for (TActorIterator<ANLLurker> It(GetWorld()); It; ++It)
		{
			if (It->GetState() == ENLLurkerState::Present || It->GetState() == ENLLurkerState::Relocating) { StateTimer = 3.f; return; }
		}
	}
	// Yavaş yürür: hâlâ uzaklaşırken başka kamerada belirmesin
	if ((State == ENLDrownedState::Waiting || State == ENLDrownedState::Away) && Drowned && Drowned->IsShown())
	{
		StateTimer = 0.5f;
		return;
	}

	switch (State)
	{
	case ENLDrownedState::Waiting:   if (bSiege) AdvanceSiege(); else AppearAtRandomCamera(); break;
	case ENLDrownedState::Watching:  OnReactionTimeExpired();  break;
	case ENLDrownedState::Arriving:
		// Yol uzun sürdü: yerine ışınla
		if (bAtWindow) { SetState(ENLDrownedState::Watching, SiegeWindowTime); break; }
		if (ANLSecurityCamera* Cam = GetCurrentCamera()) { if (Drowned) Drowned->AppearAt(Cam->GetDrownedSpawnTransform()); }
		SetState(ENLDrownedState::Watching, GetReactionTime());
		break;
	case ENLDrownedState::Flinching: OnFlinchFinished();       break;
	case ENLDrownedState::Away:
		UGameplayStatics::PlaySound2D(this, ReturnSound);
		AppearAtRandomCamera();
		break;
	default: break;
	}
}

bool ANLDrownedDirector::IsChaos(const TCHAR*& OutWhy) const
{
	for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It)
	{
		if (It->IsChasing()) { OutWhy = TEXT("runner chase"); return true; }
	}
	if (const UNLPowerSubsystem* Power = GetWorld()->GetSubsystem<UNLPowerSubsystem>())
	{
		const ANLGenerator* Gen = Power->GetGenerator();
		const ANLFuseBox* Fuse = Power->GetFuseBox();
		if (Gen && Gen->IsBroken()) { OutWhy = TEXT("generator broken"); return true; }
		if (Fuse && Fuse->IsTripped()) { OutWhy = TEXT("fuse tripped"); return true; }
		if ((Gen || Fuse) && !Power->HasPower() && !Power->IsBrownout()) { OutWhy = TEXT("no power"); return true; }
	}
	return false;
}

ANLSecurityCamera* ANLDrownedDirector::GetCurrentCamera() const
{
	if (!Desk) return nullptr;
	const auto& Cams = Desk->GetCameras();
	return Cams.IsValidIndex(CurrentCameraIndex) ? Cams[CurrentCameraIndex].Get() : nullptr;
}

void ANLDrownedDirector::SetState(ENLDrownedState NewState, float Duration)
{
	// Tek gecelik oynanışta kendiliğinden dönmez: sırasını NLNightScript verir
	if (bScripted && !bAdvancing && (NewState == ENLDrownedState::Waiting || NewState == ENLDrownedState::Away))
	{
		NewState = ENLDrownedState::Waiting;
		Duration = 1.0e9f;
	}
	State = NewState;
	StateTimer = Duration;
}

void ANLDrownedDirector::SetScripted()
{
	bScripted = true;
	bIgnoreChaos = false;
	EndSiege();
	SetState(ENLDrownedState::Waiting, 0.f);
}

void ANLDrownedDirector::ScriptAppear(int32 CamIndex, float Reaction, bool bHarmless)
{
	bHarmlessVisit = bHarmless;
	ReactionTime = Reaction;
	CalmTimer = 0.f;
	DebugAppear(CamIndex);
	UE_LOG(LogTemp, Log, TEXT("NLDrowned: scripted visit at camera %d (%.0f s%s)"), CurrentCameraIndex + 1, Reaction, bHarmless ? TEXT(", harmless") : TEXT(""));
}

void ANLDrownedDirector::ScriptSiege(int32 Stages, float Reaction, float WindowTime)
{
	if (!Desk || !Drowned || Desk->GetCameras().Num() == 0) return;
	bHarmlessVisit = false;
	ReactionTime = Reaction;
	SiegeWindowTime = WindowTime;
	CalmTimer = 0.f;
	EndSiege();
	// Kameralar uzaktan yakına; yol her seferinde farklı ama hep eve doğru
	const auto& Cams = Desk->GetCameras();
	const FVector Home = Desk->GetActorLocation();
	TArray<int32> Order;
	for (int32 i = 0; i < Cams.Num(); ++i) if (Cams[i]) Order.Add(i);
	Order.Sort([&](int32 A, int32 B) { return FVector::DistSquared(Cams[A]->GetActorLocation(), Home) > FVector::DistSquared(Cams[B]->GetActorLocation(), Home); });
	Stages = FMath::Clamp(Stages, 0, Order.Num());   // 0: doğrudan pencere (test)
	int32 At = -1;
	for (int32 s = 0; s < Stages; ++s)
	{
		At = FMath::RandRange(At + 1, Order.Num() - (Stages - s));
		SiegeCams.Add(Order[At]);
	}
	FString Path;
	for (int32 c : SiegeCams) Path += FString::Printf(TEXT("%d "), c + 1);
	UE_LOG(LogTemp, Log, TEXT("NLDrowned: siege, cameras %s, %.0f s each, window %.0f s"), *Path, Reaction, WindowTime);
	bSiege = true;
	AdvanceSiege();
	// Önce uzaktan sesi gelir, evin lambası titrer; sonra kamerada görünür
	if (UNLDreadSubsystem* Dread = UNLDreadSubsystem::Get(this)) Dread->Herald(Drowned->GetActorLocation(), 1.6f);
}

void ANLDrownedDirector::AdvanceSiege()
{
	bAdvancing = false;
	FlashlightLitTime = 0.f;
	if (SiegeCams.Num() == 0) { AppearAtWindow(); return; }
	DebugAppear(SiegeCams[0]);
	SiegeCams.RemoveAt(0);
	UE_LOG(LogTemp, Log, TEXT("NLDrowned: siege reaches camera %d, %d left"), CurrentCameraIndex + 1, SiegeCams.Num());
}

ANLRepelLamp* ANLDrownedDirector::FindWindowLamp() const
{
	ANLRepelLamp* Best = nullptr;
	float BestDist = HomeDistance;
	for (TActorIterator<ANLRepelLamp> It(GetWorld()); It && Desk; ++It)
	{
		const float D = FVector::Dist(It->GetActorLocation(), Desk->GetActorLocation());
		if (D < BestDist) { BestDist = D; Best = *It; }
	}
	return Best;
}

bool ANLDrownedDirector::IsPlayerHome() const
{
	const ANLPlayerCharacter* P = Cast<ANLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!P || !Desk || (P->GetMode() != ENLPlayerMode::Seated && P->GetMode() != ENLPlayerMode::Walking)) return false;
	return FVector::Dist2D(P->GetActorLocation(), Desk->GetActorLocation()) < HomeDistance && FMath::Abs(P->GetActorLocation().Z - Desk->GetActorLocation().Z) < 300.f;
}

void ANLDrownedDirector::AppearAtWindow()
{
	const ANLRepelLamp* Lamp = FindWindowLamp();
	if (!Lamp) { StartAttack(); return; }   // dış lambası olmayan level: doğrudan içeri girer
	bAtWindow = true;
	const FVector Out = Lamp->GetActorForwardVector().GetSafeNormal2D();
	const FVector Spot = Lamp->GetActorLocation() + Out * WindowDistance + FVector(-Out.Y, Out.X, 0.f) * WindowSide;
	Drowned->SetLookTarget(Desk->GetActorLocation() + FVector(0.f, 0.f, 120.f));
	Drowned->SetWatchCamera(nullptr);
	Drowned->AppearAt(FTransform((-Out).Rotation(), Spot));
	SetState(ENLDrownedState::Watching, SiegeWindowTime);
	KnockTimer = 0.f;
	UE_LOG(LogTemp, Log, TEXT("NLDrowned: at the window %s, %.0f s left"), *Drowned->GetActorLocation().ToCompactString(), SiegeWindowTime);
}

bool ANLDrownedDirector::IsScriptIdle() const
{
	return !bAdvancing && (State == ENLDrownedState::Waiting || State == ENLDrownedState::Inactive) && !(Drowned && Drowned->IsShown());
}

void ANLDrownedDirector::AppearAtRandomCamera()
{
	if (!Desk || !Drowned || Desk->GetCameras().Num() == 0)
	{
		SetState(ENLDrownedState::Waiting, 5.f);
		return;
	}

	const int32 Num = Desk->GetCameras().Num();
	int32 NewIndex = FMath::RandRange(0, Num - 1);
	// "Drowned başka kameraya kaçar": aynı kamerada iki kez üst üste belirmesin
	if (Num > 1 && NewIndex == CurrentCameraIndex)
	{
		NewIndex = (NewIndex + FMath::RandRange(1, Num - 1)) % Num;
	}
	CurrentCameraIndex = NewIndex;

	if (ANLSecurityCamera* Cam = GetCurrentCamera())
	{
		Drowned->SetLookTarget(Cam->GetViewTransform().GetLocation());
		Drowned->ApproachTo(Cam->GetDrownedSpawnTransform(), Cam);
	}
	// Önce koşarak gelir; varınca Watching (yol yoksa ApproachTo hemen belirtir)
	SetState(ENLDrownedState::Arriving, MaxArriveTime);
	FlashlightLitTime = 0.f;
}

void ANLDrownedDirector::DebugAppear(int32 Index)
{
	if (!Desk || !Drowned || Desk->GetCameras().Num() == 0) return;
	if (Index >= 0 && Desk->GetCameras().IsValidIndex(Index))
	{
		CurrentCameraIndex = Index;
		if (ANLSecurityCamera* Cam = GetCurrentCamera())
		{
			Drowned->SetLookTarget(Cam->GetViewTransform().GetLocation());
			Drowned->ApproachTo(Cam->GetDrownedSpawnTransform(), Cam);
		}
		SetState(ENLDrownedState::Arriving, MaxArriveTime);
		FlashlightLitTime = 0.f;
	}
	else AppearAtRandomCamera();
}

void ANLDrownedDirector::DebugStand(int32 Index)
{
	if (!Desk || !Drowned || !Desk->GetCameras().IsValidIndex(Index)) return;
	CurrentCameraIndex = Index;
	EscapeCount = 0;
	ANLSecurityCamera* Cam = GetCurrentCamera();
	Drowned->SetLookTarget(Cam->GetViewTransform().GetLocation());
	Drowned->SetWatchCamera(Cam);
	Drowned->AppearAt(Cam->GetDrownedSpawnTransform());
	SetState(ENLDrownedState::Watching, 60.f);
}

bool ANLDrownedDirector::RepelByLight(const FVector& From, const FVector& Direction, float Range, float HalfAngleDeg, const AActor* IgnoreActor)
{
	if ((State != ENLDrownedState::Watching && State != ENLDrownedState::Arriving) || !Drowned || !Drowned->IsShown()) return false;
	const FVector Chest = Drowned->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	const FVector To = Chest - From;
	const float Dist = To.Size();
	// Penceredeyken o pencerenin lambası her zaman yetişir (saçak ya da pervaz ışını kesmesin)
	const bool bWindowLamp = bAtWindow && IgnoreActor && IgnoreActor == FindWindowLamp();
	if (Dist > Range) return false;
	if (!bWindowLamp && FVector::DotProduct(To / FMath::Max(Dist, 1.f), Direction.GetSafeNormal()) < FMath::Cos(FMath::DegreesToRadians(HalfAngleDeg))) return false;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(NLDrownedLamp), false, IgnoreActor);
	Q.AddIgnoredActor(Drowned);
	if (const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0)) Q.AddIgnoredActor(P);
	if (!bWindowLamp && GetWorld()->LineTraceSingleByChannel(Hit, From, Chest, ECC_Visibility, Q)) return false;
	Drowned->FaceTowards(From);
	UE_LOG(LogTemp, Log, TEXT("NLDrowned: repelled by a wall-switch lamp"));
	StartFlinch();
	return true;
}

bool ANLDrownedDirector::IsLitByPlayerFlashlight() const
{
	const ANLPlayerCharacter* Player = Cast<ANLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || !Drowned || !Drowned->IsShown() || Player->GetMode() != ENLPlayerMode::Walking) return false;
	const UNLFlashlightComponent* Light = Player->GetFlashlight();
	if (!Light || !Light->IsOn()) return false;

	const FVector From = Light->GetComponentLocation();
	const FVector Chest = Drowned->GetActorLocation() + FVector(0.f, 0.f, 40.f);
	const FVector To = Chest - From;
	const float Dist = To.Size();
	if (Dist > FMath::Min(FlashlightRepelRange, Light->AttenuationRadius)) return false;
	// Işık konisinin içinde mi (kenarlar hariç)
	const float Cos = FVector::DotProduct(To / FMath::Max(Dist, 1.f), Light->GetForwardVector());
	if (Cos < FMath::Cos(FMath::DegreesToRadians(Light->OuterConeAngle * 0.85f))) return false;
	// Arada duvar/ağaç yok
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(NLDrownedLit), false, Player);
	Q.AddIgnoredActor(Drowned);
	return !GetWorld()->LineTraceSingleByChannel(Hit, From, Chest, ECC_Visibility, Q);
}

void ANLDrownedDirector::HandleCameraFlashed(ANLSecurityCamera* Camera)
{
	if ((State != ENLDrownedState::Watching && State != ENLDrownedState::Arriving) || Camera != GetCurrentCamera()) return;
	StartFlinch(true);
}

void ANLDrownedDirector::StartFlinch(bool bCameraFlash)
{
	// Önce elini yüzüne kapatır...
	bFleePhase = false;
	const float Duration = Drowned ? Drowned->PlayCoverFace(bCameraFlash) : 1.f;
	SetState(ENLDrownedState::Flinching, Duration);
}

void ANLDrownedDirector::OnFlinchFinished()
{
	// ...sonra kaçar
	if (!bFleePhase)
	{
		bFleePhase = true;
		const float Duration = Drowned ? Drowned->PlayFlee() : 0.5f;
		SetState(ENLDrownedState::Flinching, Duration);
		return;
	}

	bFleePhase = false;
	EndSiege();
	// Geldiği hattan geri koşup kaybolur
	if (Drowned) Drowned->RunOffAndVanish();
	++EscapeCount;
	++RepelCount;
	MissCount = 0;

	if (EscapeCount >= EscapesBeforeLeaving)
	{
		// 3 kez tekrarlandı: haritadan ayrılır, 2 dk sonra döner
		EscapeCount = 0;
		CurrentCameraIndex = INDEX_NONE;
		UGameplayStatics::PlaySound2D(this, LeaveMapSound);
		SetState(ENLDrownedState::Away, AwayDuration);
	}
	else
	{
		SetState(ENLDrownedState::Waiting, RandomRelocateDelay());
	}
}

void ANLDrownedDirector::OnReactionTimeExpired()
{
	if (bSiege)
	{
		const bool bHome = IsPlayerHome();
		if (bAtWindow)
		{
			if (bHome) { EndSiege(); StartAttack(); return; }
			// İçeride kimse yok: çekilir
			EndSiege();
			if (Drowned) Drowned->Vanish();
			SetState(ENLDrownedState::Waiting, 0.f);
			return;
		}
		// Son kamerada: oyuncu eve dönene kadar ve Koşucu evi ararken bekler (pencereye gitmek ses çıkarmaktır)
		bool bVisit = false;
		for (TActorIterator<ANLRunner> It(GetWorld()); It; ++It) bVisit |= It->IsVisitingHouse();
		if (SiegeCams.Num() == 0 && (!bHome || bVisit)) { StateTimer = 3.f; return; }
		const ANLSecurityCamera* Cam = GetCurrentCamera();
		const bool bSeen = Cam && Cam->IsWatched() && Cam->IsPowered();
		// Gözden uzaktaysa hemen, izleniyorsa yürüyerek görüntüden çıkar
		if (Drowned) { if (bSeen) Drowned->RunOffAndVanish(); else Drowned->Vanish(); }
		bAdvancing = true;
		SetState(ENLDrownedState::Waiting, FMath::FRandRange(AdvanceDelay.X, AdvanceDelay.Y));
		const ANLRepelLamp* Lamp = SiegeCams.Num() == 0 ? FindWindowLamp() : nullptr;
		const FVector Next = SiegeCams.Num() > 0 ? Desk->GetCameras()[SiegeCams[0]]->GetDrownedSpawnTransform().GetLocation() : Lamp ? Lamp->GetActorLocation() : Desk->GetActorLocation();
		if (UNLDreadSubsystem* Dread = UNLDreadSubsystem::Get(this)) Dread->Herald(Next, 1.2f);
		return;
	}

	// Oyuncu masada değilse (dışarıda geziyor, tamir ediyor...) kaçırma sayılmaz: Drowned hattından geri koşup başka kameraya geçer.
	// Dışarıdayken onu sadece el feneriyle kovalayabilirsin; jumpscare yalnızca masadayken kaçırılırsa gelir.
	const ANLPlayerCharacter* Player = Cast<ANLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Player || Player->GetMode() != ENLPlayerMode::Seated)
	{
		UE_LOG(LogTemp, Log, TEXT("NLDrowned: light missed while the player is away from the desk -> not counted (%d / %d)"), MissCount, MissesBeforeAttack);
		if (Drowned) Drowned->RunOffAndVanish();
		SetState(ENLDrownedState::Waiting, RandomRelocateDelay() * 0.5f);
		return;
	}

	if (bHarmlessVisit)
	{
		if (Drowned) Drowned->RunOffAndVanish();
		SetState(ENLDrownedState::Waiting, RandomRelocateDelay());
		return;
	}

	++MissCount;
	UE_LOG(LogTemp, Log, TEXT("NLDrowned: light missed (%d / %d) at %.0f s"), MissCount, MissesBeforeAttack, GetWorld()->GetTimeSeconds());
	if (MissCount >= MissesBeforeAttack)
	{
		StartAttack();
		return;
	}

	// Henüz saldırmaz: uyarı verir ve başka kameraya geçer
	UGameplayStatics::PlaySound2D(this, MissWarningSound);
	if (Drowned) Drowned->RunOffAndVanish();
	SetState(ENLDrownedState::Waiting, RandomRelocateDelay() * 0.5f);
}

void ANLDrownedDirector::StartAttack()
{
	SetState(ENLDrownedState::Attacking, 0.f);

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (ANLPlayerCharacter* Player = PC ? Cast<ANLPlayerCharacter>(PC->GetPawn()) : nullptr)
	{
		Player->Die();
	}

	const float JumpscareTime = Drowned ? Drowned->PerformJumpscare(PC) : 1.f;

	if (ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>())
	{
		GM->TriggerGameOver(ENLGameOverReason::Drowned, JumpscareTime + ExtraDelayAfterJumpscare);
	}
}

float ANLDrownedDirector::GetReactionTime() const
{
	if (bScripted) return ReactionTime;   // süreyi gecenin planı verir
	return FMath::Max(MinReactionTime, ReactionTime - ReactionTimeReductionPerDay * (CurrentDay - 1));
}

float ANLDrownedDirector::RandomRelocateDelay() const
{
	return FMath::FRandRange(MinRelocateDelay, FMath::Max(MinRelocateDelay, MaxRelocateDelay));
}

void ANLDrownedDirector::HandleDayStarted(int32 Day)
{
	CurrentDay = Day;
	EscapeCount = 0;
	MissCount = 0;
	CurrentCameraIndex = INDEX_NONE;
	bFleePhase = false;
	EndSiege();
	if (Drowned) Drowned->Vanish();
	const float Delay = Day <= 1 ? FirstNightAppearanceDelay : FirstAppearanceDelay;
	UE_LOG(LogTemp, Log, TEXT("NLDrowned: night %d, first appearance in %.0f s"), Day, Delay);
	SetState(ENLDrownedState::Waiting, Delay);
}

void ANLDrownedDirector::HandleDayEnded(int32 Day)
{
	EndSiege();
	if (Drowned) Drowned->Vanish();
	SetState(ENLDrownedState::Inactive, 0.f);
}

void ANLDrownedDirector::HandleGameOver(ENLGameOverReason Reason)
{
	// Runner öldürdüyse Drowned ortadan kalkar; Drowned'ın kendi saldırısına dokunma
	if (State != ENLDrownedState::Attacking)
	{
		if (Drowned) Drowned->Vanish();
		SetState(ENLDrownedState::Inactive, 0.f);
	}
}
