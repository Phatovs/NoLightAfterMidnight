#include "NLNightScript.h"
#include "NLDrownedDirector.h"
#include "NLFuseBox.h"
#include "NLGameMode.h"
#include "NLGenerator.h"
#include "NLLurker.h"
#include "NLMotherHouse.h"
#include "NLPlayerCharacter.h"
#include "NLRunner.h"
#include "NLSecurityDesk.h"
#include "NLSecurityCamera.h"
#include "NLPowerSubsystem.h"
#include "NLGameSubsystem.h"
#include "NLWeatherDirector.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogNLNight, Log, All);

static const TCHAR* BeatName(ENLNightBeat B)
{
	static const TCHAR* Names[] = { TEXT("arrive"), TEXT("first sign"), TEXT("drowned"), TEXT("power out"), TEXT("runner"), TEXT("lurker"), TEXT("child"), TEXT("generator"), TEXT("finale"), TEXT("done") };
	return Names[int32(B)];
}

template <class T> static T* FindFirst(UWorld* W)
{
	for (TActorIterator<T> It(W); It; ++It) return *It;
	return nullptr;
}

UNLNightSettings::UNLNightSettings()
{
	// 1. gece: alışma. Boğulmuş, Sabotajcı, Koşucu, Lurker, jeneratör
	FNLNightPlan N1;
	N1.bFirstSign = true;
	N1.bLurkerEvent = true;

	// 2. gece: çocuk ve anne eklenir, tepki süreleri kısalır
	FNLNightPlan N2;
	N2.bChild = true;
	N2.DrownedTime = 45.f;
	N2.PowerOutTime = 150.f;
	N2.MiddleTime = 245.f;
	N2.GeneratorLatestTime = 345.f;
	N2.FinaleTime = 390.f;
	N2.DrownedReactionTime = 11.5f;
	N2.DrownedWindowTime = 13.f;
	N2.DrownedVisits = 3;
	N2.RunnerWarning = 6.f;
	N2.RunnerChaseTime = 90.f;
	N2.RunnerSpeed = 1.12f;
	N2.LurkerHits = 3;
	N2.LurkerTime = 30.f;
	N2.RunnerHearing = 1.15f;
	N2.RunnerSearchTime = 18.f;
	N2.HouseStayLimit = 115.f;
	N2.PowerLoad = 1.2f;
	N2.BrownoutTime = 9.f;
	N2.OverlapFrom = 0.3f;

	// 3. gece: hepsi birden, az zaman, kapıda hata affı yok
	FNLNightPlan N3 = N2;
	N3.bLurkerEvent = true;
	N3.DrownedTime = 30.f;
	N3.PowerOutTime = 125.f;
	N3.MiddleTime = 205.f;
	N3.GeneratorLatestTime = 380.f;
	N3.FinaleTime = 400.f;
	N3.DrownedReactionTime = 10.f;
	N3.RunnerWarning = 4.5f;
	N3.RunnerChaseTime = 110.f;
	N3.RunnerSpeed = 1.25f;
	N3.DoorMisses = 0;
	N3.Teddies = 3;
	N3.TeddyTime = 45.f;
	N3.LurkerTime = 25.f;
	N3.DrownedStages = 2;
	N3.DrownedWindowTime = 11.f;
	N3.RunnerHearing = 1.3f;
	N3.RunnerSearchTime = 22.f;
	N3.HouseStayLimit = 85.f;
	N3.PowerLoad = 1.45f;
	N3.BrownoutTime = 11.f;
	N3.OverlapFrom = 0.f;
	N3.bStalkInDark = true;

	Nights = { N1, N2, N3 };
}

const FNLNightPlan& UNLNightSettings::GetPlan(int32 Day) const
{
	static const FNLNightPlan Default;
	return Nights.Num() > 0 ? Nights[FMath::Clamp(Day - 1, 0, Nights.Num() - 1)] : Default;
}

ANLNightScript::ANLNightScript()
{
	PrimaryActorTick.bCanEverTick = true;
}

ANLNightScript* ANLNightScript::Get(const UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<ANLNightScript> It(const_cast<UWorld*>(World)); It; ++It) return *It;
	return nullptr;
}

void ANLNightScript::Begin(int32 Day)
{
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	Night = Day;
	Plan = S->GetPlan(Day);
	// Önceki geceden bir şey kalmasın
	Beat = ENLNightBeat::Arrive;
	BeatTime = Elapsed = Clock = StepTime = SeatedTime = WiringSeen = FinaleStartClock = HouseTime = OutsideTime = 0.f;
	Step = Visits = StartEscapes = Lightnings = FinaleTurn = 0;
	ForceEnd = -1.f;
	Hint.Reset();
	ShownHint.Reset();
	UWorld* W = GetWorld();
	if (UNLPowerSubsystem* Power = W->GetSubsystem<UNLPowerSubsystem>()) Power->ResetLoad(Plan.PowerLoad, Plan.BrownoutTime);
	Desk = FindFirst<ANLSecurityDesk>(W);
	Drowned = FindFirst<ANLDrownedDirector>(W);
	Fuse = FindFirst<ANLFuseBox>(W);
	Generator = FindFirst<ANLGenerator>(W);
	Runner = FindFirst<ANLRunner>(W);
	House = FindFirst<ANLMotherHouse>(W);
	Lurker = FindFirst<ANLLurker>(W);

	if (Drowned.IsValid()) Drowned->SetScripted();
	if (Fuse.IsValid()) Fuse->SetScripted();
	if (Generator.IsValid()) Generator->SetScripted();
	if (Runner.IsValid()) { Runner->StopChase(); Runner->SetChaseDuration(Plan.RunnerChaseTime); Runner->SetSpeedScale(Plan.RunnerSpeed); Runner->SetHearing(Plan.RunnerHearing, Plan.RunnerSearchTime); }
	if (House.IsValid()) House->SetScripted();
	if (Lurker.IsValid()) Lurker->SetScripted();
	bBegun = true;
	UE_LOG(LogNLNight, Log, TEXT("NLNight script: night %d begins, %.0f s (desk %d, drowned %d, fuse %d, generator %d, runner %d, child %d, lurker %d)"), Night, S->NightLength,
		Desk.IsValid(), Drowned.IsValid(), Fuse.IsValid(), Generator.IsValid(), Runner.IsValid(), House.IsValid(), Lurker.IsValid());
}

void ANLNightScript::SetBeat(ENLNightBeat NewBeat)
{
	UE_LOG(LogNLNight, Log, TEXT("NLNight script: %s ended after %.1f s -> %s at %.1f s (clock %.2f)"), BeatName(Beat), BeatTime, BeatName(NewBeat), Elapsed, Clock);
	Beat = NewBeat;
	BeatTime = 0.f;
	Step = 0;
	StepTime = 0.f;
	Hint.Reset();
	if (Beat == ENLNightBeat::Finale)
	{
		const UNLNightSettings* S = GetDefault<UNLNightSettings>();
		FinaleLength = FMath::Max(S->FinaleMinLength, S->NightLength - Elapsed);
		FinaleStartClock = Clock;
		Lightnings = 0;
	}
}

void ANLNightScript::DebugJump(ENLNightBeat NewBeat, float InElapsed)
{
	Elapsed = InElapsed;
	Clock = InElapsed / GetDefault<UNLNightSettings>()->NightLength;
	SetBeat(NewBeat);
}

bool ANLNightScript::IsRunnerBusy() const
{
	return Runner.IsValid() && Runner->IsChasing();
}

void ANLNightScript::Lightning()
{
	if (ANLWeatherDirector* Weather = FindFirst<ANLWeatherDirector>(GetWorld())) Weather->TriggerLightning();
}

void ANLNightScript::TickClock(float DeltaSeconds)
{
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	if (Beat == ENLNightBeat::Finale)
	{
		// Finalde saat sabaha eşit hızla gider
		Clock = FMath::Lerp(FinaleStartClock, 1.f, FMath::Clamp(BeatTime / FMath::Max(FinaleLength, 1.f), 0.f, 1.f));
		return;
	}
	// Sıradaki olayın planlanan saatini geçmez: oyuncu geciktikçe saat ağırlaşır, hiç durmaz
	float Next = Plan.FinaleTime;
	switch (Beat)
	{
	case ENLNightBeat::Arrive:    Next = Plan.bFirstSign ? Plan.FirstSignTime : Plan.DrownedTime; break;
	case ENLNightBeat::FirstSign: Next = Plan.DrownedTime; break;
	case ENLNightBeat::Drowned:   Next = Plan.PowerOutTime; break;
	case ENLNightBeat::PowerOut:
	case ENLNightBeat::Runner:    Next = Plan.MiddleTime; break;
	default: break;
	}
	const float Cap = Next / S->NightLength + 0.03f;
	Clock += DeltaSeconds * FMath::Min(1.f / S->NightLength, FMath::Max(Cap - Clock, 0.f) / 40.f);
}

void ANLNightScript::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ANLGameMode* GM = GetWorld()->GetAuthGameMode<ANLGameMode>();
	ANLPlayerCharacter* P = Cast<ANLPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!bBegun || !GM || !GM->IsDayActive() || !P || P->GetMode() == ENLPlayerMode::Dead) { Hint.Reset(); ShownHint.Reset(); return; }
	if (Beat == ENLNightBeat::Done) return;

	Elapsed += DeltaSeconds;
	BeatTime += DeltaSeconds;
	StepTime += DeltaSeconds;
	SeatedTime = P->IsAtMonitor() ? SeatedTime + DeltaSeconds : 0.f;
	TickClock(DeltaSeconds);
	if (ForceEnd >= 0.f && (ForceEnd -= DeltaSeconds) <= 0.f) { SetBeat(ENLNightBeat::Done); return; }

	// Gecenin sonunda tehditler birbirini beklemez
	const bool bOverlap = CanOverlap();
	if (Drowned.IsValid()) Drowned->SetIgnoreChaos(bOverlap);
	if (Lurker.IsValid()) Lurker->SetAllowOverlap(bOverlap);
	TickPower(P, DeltaSeconds);
	TickHouseStay(P, DeltaSeconds);

	switch (Beat)
	{
	case ENLNightBeat::Arrive:    TickArrive(P); break;
	case ENLNightBeat::FirstSign: TickFirstSign(P); break;
	case ENLNightBeat::Drowned:   TickDrowned(P); break;
	case ENLNightBeat::PowerOut:  TickPowerOut(P); break;
	case ENLNightBeat::Runner:    TickRunner(P); break;
	case ENLNightBeat::Lurker:    TickLurker(P); break;
	case ENLNightBeat::Child:     TickChild(P); break;
	case ENLNightBeat::Generator: TickGenerator(P); break;
	case ENLNightBeat::Finale:    TickFinale(P); break;
	default: break;
	}
	TickHint(DeltaSeconds);
}

bool ANLNightScript::CanOverlap() const
{
	if (Beat == ENLNightBeat::Generator) return Plan.bStalkInDark;
	return Beat == ENLNightBeat::Finale && Plan.OverlapFrom < 1.f && BeatTime >= FinaleLength * Plan.OverlapFrom;
}

void ANLNightScript::TickHint(float DeltaSeconds)
{
	// Koşucu evdeyken başka ipucu gösterilmez
	if (Runner.IsValid() && Runner->IsVisitingHouse()) Hint = TEXT("Something is in the house. It is blind. Be still, be quiet.");
	ShownHint.Reset();
	if (Hint.IsEmpty()) return;
	UNLGameSubsystem* Game = UNLGameSubsystem::Get(this);
	if (!Game) { ShownHint = Hint; return; }
	float& Seen = Game->HintsShown.FindOrAdd(Hint);
	// Aynı olayda 80 sn'den uzun takılan oyuncuya yol yeniden gösterilir (finalde değil)
	const bool bStuck = Beat != ENLNightBeat::Finale && StepTime > 80.f && FMath::Fmod(StepTime, 45.f) < 8.f;
	if (Seen > 9.f && !bStuck) return;
	Seen += DeltaSeconds;
	ShownHint = Hint;
}

void ANLNightScript::TickPower(const ANLPlayerCharacter* P, float DeltaSeconds)
{
	UNLPowerSubsystem* Power = GetWorld()->GetSubsystem<UNLPowerSubsystem>();
	if (!Power) return;
	Power->TickLoad(DeltaSeconds, P->IsAtMonitor());
	// Hat zorlanınca görüntü bozulur: çökmeden önceki uyarı
	const float Load = Power->GetLoad();
	if (Load > 0.65f && Desk.IsValid())
	{
		if (ANLSecurityCamera* Cam = Desk->GetActiveCamera()) Cam->SetInterference((Load - 0.65f) * 0.9f);
	}
}

void ANLNightScript::TickHouseStay(ANLPlayerCharacter* P, float DeltaSeconds)
{
	if (!Runner.IsValid() || !House.IsValid() || !Desk.IsValid() || Plan.HouseStayLimit <= 0.f) return;
	const bool bInside = House->IsInsideHouse(P->GetActorLocation());
	OutsideTime = bInside ? 0.f : OutsideTime + DeltaSeconds;
	if (OutsideTime > 4.f) HouseTime = 0.f;
	if (!bInside) return;
	HouseTime += DeltaSeconds;
	if (HouseTime < Plan.HouseStayLimit || Runner->IsChasing()) return;
	if (Beat == ENLNightBeat::Arrive || Beat == ENLNightBeat::FirstSign || Beat == ENLNightBeat::Runner || Beat == ENLNightBeat::Generator) return;
	// Elektrik arızası ya da ağlayan çocuk oyuncuya yeter
	if (Beat == ENLNightBeat::PowerOut && Step > 0) return;
	if (!House->IsScriptIdle()) return;
	const bool bBusy = (Drowned.IsValid() && !Drowned->IsScriptIdle()) || (Lurker.IsValid() && !Lurker->IsScriptIdle());
	if (bBusy && !CanOverlap()) return;
	if (Drowned.IsValid() && Drowned->IsAtWindow()) return;
	// Son saniyelerde yeni tehdit başlamaz
	if (Beat == ENLNightBeat::Finale && FinaleLength - BeatTime < 30.f) return;
	HouseTime = 0.f;
	Runner->PrepareHouseVisit(P, Desk->GetActorLocation());
}

void ANLNightScript::StartSiege(int32 Stages, float Reaction)
{
	Drowned->ScriptSiege(Stages, Reaction, Plan.DrownedWindowTime);
}

// ------------------------------------------------------------------ olaylar

void ANLNightScript::TickArrive(ANLPlayerCharacter* P)
{
	if (!Desk.IsValid()) { SetBeat(ENLNightBeat::PowerOut); return; }
	// Yolda bir şimşek: eve giden yol görünsün
	if (Lightnings == 0 && Elapsed > 14.f) { ++Lightnings; Lightning(); }
	const bool bNear = FVector::Dist2D(P->GetActorLocation(), Desk->GetActorLocation()) < 900.f;
	Hint = bNear ? TEXT("Sit down at the monitor.") : TEXT("Get to the house.");
	if (P->IsAtMonitor()) SetBeat(Plan.bFirstSign ? ENLNightBeat::FirstSign : ENLNightBeat::Drowned);
}

void ANLNightScript::TickFirstSign(ANLPlayerCharacter* P)
{
	if (!Drowned.IsValid()) { SetBeat(ENLNightBeat::PowerOut); return; }
	if (Step == 0)
	{
		Hint = P->IsAtMonitor() ? TEXT("Click the map to change cameras. Hold the arrows to look around.") : TEXT("Sit down at the monitor.");
		// Zararsız ilk işaret: oyuncunun o an baktığı kamerada belirir, bir süre bakar, gider
		// (erken oturduysa boşuna bekletmez)
		if ((Elapsed >= Plan.FirstSignTime && SeatedTime > 10.f) || SeatedTime > 28.f)
		{
			Drowned->ScriptAppear(Desk->GetActiveIndex(), 6.f, true);
			NextStep();
		}
		return;
	}
	Hint = Drowned->IsAtCamera() ? TEXT("Someone is out there.") : TEXT("");
	if (StepTime > 1.f && Drowned->IsScriptIdle()) SetBeat(ENLNightBeat::Drowned);
}

void ANLNightScript::TickDrowned(ANLPlayerCharacter* P)
{
	if (!Drowned.IsValid()) { SetBeat(ENLNightBeat::PowerOut); return; }
	if (Step == 0)
	{
		if (StepTime < (Elapsed < Plan.DrownedTime ? 18.f : 6.f)) return;
		// Masada değilse biraz bekler; sonra yine gelir (masada değilken kaçırmak sayılmaz)
		if (!P->IsAtMonitor() && StepTime < 30.f) { Hint = TEXT("Sit down at the monitor."); return; }
		if (IsRunnerBusy()) return;
		if (Visits == 0) StartEscapes = Drowned->GetRepelCount();
		++Visits;
		StartSiege(Plan.DrownedStages, Plan.DrownedReactionTime);
		NextStep();
		return;
	}
	Hint = Drowned->IsAtWindow() ? TEXT("It is at the window. The outside light switch is by the curtain.") : !Drowned->IsAtCamera() ? TEXT("") : P->IsAtMonitor() ? TEXT("Find it on the cameras. [SPACE] flashes the light.") : TEXT("Something is outside. Check the cameras.");
	if (StepTime < 1.f || !Drowned->IsScriptIdle()) return;
	// Sıradaki olaya çok varsa bir kez daha gelir: boş bekleme olmasın
	const bool bTimeLeft = Elapsed < Plan.PowerOutTime - 30.f && Visits < Plan.DrownedVisits + 1;
	if ((Drowned->GetRepelCount() - StartEscapes >= Plan.DrownedVisits && !bTimeLeft) || Visits >= Plan.DrownedVisits + 2) { SetBeat(ENLNightBeat::PowerOut); return; }
	Step = 0;
	StepTime = 0.f;
}

void ANLNightScript::TickPowerOut(ANLPlayerCharacter* P)
{
	if (!Fuse.IsValid()) { SetBeat(AfterRunner()); return; }
	if (Step == 0)
	{
		// Sabotajcının depoya varması ~15 sn sürer
		if (Elapsed < Plan.PowerOutTime - 15.f || StepTime < 5.f || IsRunnerBusy()) return;
		Fuse->ScriptSabotage();
		NextStep();
		return;
	}
	if (Step == 1)
	{
		if (Fuse->IsPowerOk()) return;   // Sabotajcı yolda (rıhtım kamerasında görülebilir)
		NextStep();
		WiringSeen = 0.f;
	}
	if (P->IsAtMonitor()) WiringSeen += GetWorld()->GetDeltaSeconds();
	if (P->GetMode() == ENLPlayerMode::UsingFuseBox) Hint.Reset();
	else if (WiringSeen < 5.f && FVector::Dist2D(P->GetActorLocation(), Desk.IsValid() ? Desk->GetActorLocation() : FVector::ZeroVector) < 1200.f) Hint = TEXT("The power is out. Read the fuse order on the monitor.");
	else Hint = TEXT("Fix the fuses in the shed by the dock. [F] flashlight");
	if (Fuse->IsPowerOk()) SetBeat(ENLNightBeat::Runner);
}

void ANLNightScript::TickRunner(ANLPlayerCharacter* P)
{
	if (Step == 0)
	{
		// Oyuncu kutudan çıkınca
		if (P->GetMode() != ENLPlayerMode::Walking || StepTime < 1.5f) return;
		if (Runner.IsValid()) Runner->PrepareAmbush(P, Plan.RunnerWarning, 1000.f, 2200.f);
		NextStep();
		return;
	}
	Hint = P->GetMode() == ENLPlayerMode::HoldingDoor || !IsRunnerBusy() ? TEXT("") : TEXT("It is blind, but it hears you run. Shut the shed door and hold it, or stand still.");
	if (StepTime > 1.f && !IsRunnerBusy() && P->GetMode() == ENLPlayerMode::Walking) SetBeat(AfterRunner());
}

ENLNightBeat ANLNightScript::AfterRunner() const
{
	return Plan.bLurkerEvent && Lurker.IsValid() && Desk.IsValid() ? ENLNightBeat::Lurker : AfterLurker();
}

ENLNightBeat ANLNightScript::AfterLurker() const
{
	return Plan.bChild && House.IsValid() ? ENLNightBeat::Child : AfterMiddle();
}

ENLNightBeat ANLNightScript::AfterMiddle() const
{
	return Generator.IsValid() && Plan.GeneratorLatestTime > 0.f && Elapsed < Plan.GeneratorLatestTime ? ENLNightBeat::Generator : ENLNightBeat::Finale;
}

// Kameralara saldıran Lurker tek başına: oyuncu onu finalden önce tanır
void ANLNightScript::TickLurker(ANLPlayerCharacter* P)
{
	if (Step == 0)
	{
		if (Elapsed > Plan.MiddleLatestTime) { SetBeat(ENLNightBeat::Finale); return; }
		if (!P->IsAtMonitor()) { Hint = TEXT("Get back to the monitor."); return; }
		Hint.Reset();
		// Çocuk da gelecekse öne alınır
		const float From = Plan.bChild ? Plan.MiddleTime - 45.f : Plan.MiddleTime;
		if ((Elapsed < From && SeatedTime < 20.f) || SeatedTime < 6.f || IsRunnerBusy()) return;
		Lurker->ScriptAppear(Plan.LurkerHits, Plan.LurkerTime);
		NextStep();
		return;
	}
	const bool bHere = Lurker->GetState() == ENLLurkerState::Present;
	Hint = !bHere ? TEXT("") : P->IsAtMonitor() ? TEXT("Something is hiding at the edge of a camera. Turn the camera and aim at its eyes.") : TEXT("Something is in the cameras. Get back to the monitor.");
	if (StepTime > 1.f && Lurker->IsScriptIdle()) SetBeat(AfterLurker());
}

void ANLNightScript::TickChild(ANLPlayerCharacter* P)
{
	if (!House.IsValid() || (Step == 0 && Elapsed > Plan.MiddleLatestTime)) { SetBeat(ENLNightBeat::Finale); return; }
	if (Step == 0)
	{
		const bool bInside = House->IsInsideHouse(P->GetActorLocation());
		Hint = bInside ? TEXT("") : TEXT("Go back to the house.");
		if (Elapsed < Plan.MiddleTime || StepTime < 3.f || !bInside || IsRunnerBusy()) return;
		// Çocuk oyuncunun dibinde belirmesin
		if (FVector::Dist2D(P->GetActorLocation(), House->GetChildLocation()) < 300.f) return;
		if (House->ScriptStart(Plan.Teddies, Plan.TeddyTime)) NextStep();
		return;
	}
	if (House->GetState() == ENLMotherState::Crying)
	{
		Hint = House->IsHoldingTeddy() ? TEXT("Give the teddy bear to the child.")
			: P->IsAtMonitor() ? TEXT("A child is crying in the house. [E] Stand up")
			: TEXT("Find her teddy bear in the drawers and wardrobes. Keep away from her until you have it.");
	}
	else Hint.Reset();
	if (StepTime > 1.f && House->IsScriptIdle())
	{
		SetBeat(AfterMiddle());
	}
}

void ANLNightScript::TickGenerator(ANLPlayerCharacter* P)
{
	if (Step == 0)
	{
		if (StepTime < 4.f || IsRunnerBusy()) return;
		Generator->ScriptBreakdown();
		// Karanlıkta eve doğru ilerler; oyuncu dönünce onu bekliyor olur
		if (Plan.bStalkInDark && Drowned.IsValid()) StartSiege(4, Plan.DrownedReactionTime * 1.5f);
		NextStep();
		return;
	}
	if (Step == 1)
	{
		if (Generator->IsBroken()) NextStep();
		return;
	}
	Hint = IsRunnerBusy() ? TEXT("It heard you.") : P->GetMode() == ENLPlayerMode::Repairing ? TEXT("") : TEXT("The generator stopped. Repair it behind the house.");
	if (!Generator->IsBroken() && !IsRunnerBusy()) SetBeat(ENLNightBeat::Finale);
}

void ANLNightScript::TickFinale(ANLPlayerCharacter* P)
{
	const float Left = FinaleLength - BeatTime;
	if (Left <= 0.f) { SetBeat(ENLNightBeat::Done); return; }

	// Fırtına sıklaşır
	if (Lightnings < 4 && BeatTime > 6.f + Lightnings * 16.f) { ++Lightnings; Lightning(); }

	const bool bLurker = Lurker.IsValid() && !Lurker->IsScriptIdle();
	const bool bDrowned = Drowned.IsValid() && !Drowned->IsScriptIdle();
	if (!P->IsAtMonitor()) Hint = TEXT("Get back to the monitor. Hold out until 6 AM.");
	else if (bLurker && Lurker->GetState() == ENLLurkerState::Present) Hint = TEXT("Something is hiding at the edge of a camera. Turn the camera and aim at its eyes.");
	else if (bDrowned && Drowned->IsAtWindow()) Hint = TEXT("It is at the window. The outside light switch is by the curtain.");
	else if (bDrowned) Hint = TEXT("It is back. [SPACE] flashes the light.");
	else Hint = TEXT("Hold out until 6 AM.");

	// Sırayla: Lurker, Boğulmuş, Boğulmuş, Lurker... Başta biri çözülmeden öteki gelmez; OverlapFrom'dan sonra ikisi birden gelebilir.
	const bool bOverlap = CanOverlap();
	if (bLurker && bDrowned) { StepTime = 0.f; return; }
	if ((bLurker || bDrowned || IsRunnerBusy()) && !bOverlap) { StepTime = 0.f; return; }
	// Son saniyelerde yenisi başlamaz
	if (StepTime < (Step == 0 ? 3.f : bLurker || bDrowned ? 9.f : 4.f) || Left < 12.f) return;
	if (bLurker || bDrowned)
	{
		// İkinci tehdit: hangisi yoksa o
		if (bDrowned && Lurker.IsValid() && P->IsAtMonitor()) Lurker->ScriptAppear(Plan.LurkerHits, Plan.LurkerTime + 8.f);
		else if (bLurker && Drowned.IsValid()) StartSiege(2, Plan.DrownedReactionTime);
		else return;
		UE_LOG(LogNLNight, Log, TEXT("NLNight script: two threats at once (%.0f s left)"), Left);
		NextStep();
		return;
	}
	// Masada değilse biraz bekler, sonra Boğulmuş yine gelir
	if (!P->IsAtMonitor() && StepTime < 25.f) return;
	// (Lurker yalnız oyuncu masadayken; değilse sırası bir sonrakine kalır)
	if (FinaleTurn % 3 == 0 && Lurker.IsValid() && P->IsAtMonitor())
	{
		Lurker->ScriptAppear(Plan.LurkerHits, Plan.LurkerTime);
		++FinaleTurn;
	}
	else if (Drowned.IsValid())
	{
		StartSiege(2, FMath::Max(Plan.DrownedReactionTime - 3.f, 8.f));
		if (FinaleTurn % 3 != 0) ++FinaleTurn;
	}
	NextStep();
}
