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
#include "NLWeatherDirector.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogNLNight, Log, All);

static const TCHAR* BeatName(ENLNightBeat B)
{
	static const TCHAR* Names[] = { TEXT("arrive"), TEXT("first sign"), TEXT("drowned"), TEXT("power out"), TEXT("runner"), TEXT("child"), TEXT("generator"), TEXT("finale"), TEXT("done") };
	return Names[int32(B)];
}

template <class T> static T* FindFirst(UWorld* W)
{
	for (TActorIterator<T> It(W); It; ++It) return *It;
	return nullptr;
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

void ANLNightScript::Begin()
{
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	UWorld* W = GetWorld();
	Desk = FindFirst<ANLSecurityDesk>(W);
	Drowned = FindFirst<ANLDrownedDirector>(W);
	Fuse = FindFirst<ANLFuseBox>(W);
	Generator = FindFirst<ANLGenerator>(W);
	Runner = FindFirst<ANLRunner>(W);
	House = FindFirst<ANLMotherHouse>(W);
	Lurker = FindFirst<ANLLurker>(W);

	if (Drowned.IsValid()) Drowned->SetScripted(S->DrownedMisses);
	if (Fuse.IsValid()) Fuse->SetScripted();
	if (Generator.IsValid()) Generator->SetScripted();
	if (Runner.IsValid()) Runner->SetChaseDuration(S->RunnerChaseTime);
	if (House.IsValid()) House->SetScripted();
	if (Lurker.IsValid()) Lurker->SetScripted();
	bBegun = true;
	UE_LOG(LogNLNight, Log, TEXT("NLNight script: begins, %.0f s (desk %d, drowned %d, fuse %d, generator %d, runner %d, child %d, lurker %d)"), S->NightLength,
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
	float Next = S->FinaleTime;
	switch (Beat)
	{
	case ENLNightBeat::Arrive:    Next = S->FirstSignTime; break;
	case ENLNightBeat::FirstSign: Next = S->DrownedTime; break;
	case ENLNightBeat::Drowned:   Next = S->PowerOutTime; break;
	case ENLNightBeat::PowerOut:
	case ENLNightBeat::Runner:    Next = S->ChildTime; break;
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
	if (!bBegun || !GM || !GM->IsDayActive() || !P || P->GetMode() == ENLPlayerMode::Dead) { Hint.Reset(); return; }
	if (Beat == ENLNightBeat::Done) return;

	Elapsed += DeltaSeconds;
	BeatTime += DeltaSeconds;
	StepTime += DeltaSeconds;
	SeatedTime = P->IsAtMonitor() ? SeatedTime + DeltaSeconds : 0.f;
	TickClock(DeltaSeconds);

	switch (Beat)
	{
	case ENLNightBeat::Arrive:    TickArrive(P); break;
	case ENLNightBeat::FirstSign: TickFirstSign(P); break;
	case ENLNightBeat::Drowned:   TickDrowned(P); break;
	case ENLNightBeat::PowerOut:  TickPowerOut(P); break;
	case ENLNightBeat::Runner:    TickRunner(P); break;
	case ENLNightBeat::Child:     TickChild(P); break;
	case ENLNightBeat::Generator: TickGenerator(P); break;
	case ENLNightBeat::Finale:    TickFinale(P); break;
	default: break;
	}
}

// ------------------------------------------------------------------ olaylar

void ANLNightScript::TickArrive(ANLPlayerCharacter* P)
{
	if (!Desk.IsValid()) { SetBeat(ENLNightBeat::PowerOut); return; }
	// Yolda bir şimşek: eve giden yol görünsün
	if (Lightnings == 0 && Elapsed > 14.f) { ++Lightnings; Lightning(); }
	const bool bNear = FVector::Dist2D(P->GetActorLocation(), Desk->GetActorLocation()) < 900.f;
	Hint = bNear ? TEXT("Sit down at the monitor.") : TEXT("Get to the house.");
	if (P->IsAtMonitor()) SetBeat(ENLNightBeat::FirstSign);
}

void ANLNightScript::TickFirstSign(ANLPlayerCharacter* P)
{
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	if (!Drowned.IsValid()) { SetBeat(ENLNightBeat::PowerOut); return; }
	if (Step == 0)
	{
		Hint = P->IsAtMonitor() ? TEXT("Click the map to change cameras. Hold the arrows to look around.") : TEXT("Sit down at the monitor.");
		// Zararsız ilk işaret: oyuncunun o an baktığı kamerada belirir, bir süre bakar, gider
		// (erken oturduysa boşuna bekletmez)
		if ((Elapsed >= S->FirstSignTime && SeatedTime > 10.f) || SeatedTime > 28.f)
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
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	if (Step == 0)
	{
		if (StepTime < (Elapsed < S->DrownedTime ? 18.f : 6.f)) return;
		// Masada değilse biraz bekler; sonra yine gelir (masada değilken kaçırmak sayılmaz)
		if (!P->IsAtMonitor() && StepTime < 30.f) { Hint = TEXT("Sit down at the monitor."); return; }
		if (Visits == 0) StartEscapes = Drowned->GetRepelCount();
		++Visits;
		Drowned->ScriptAppear(INDEX_NONE, S->DrownedReactionTime, false);
		NextStep();
		return;
	}
	Hint = !Drowned->IsAtCamera() ? TEXT("") : P->IsAtMonitor() ? TEXT("Find it on the cameras. [SPACE] flashes the light.") : TEXT("Something is outside. Check the cameras.");
	if (StepTime < 1.f || !Drowned->IsScriptIdle()) return;
	// Sıradaki olaya çok varsa bir kez daha gelir: boş bekleme olmasın
	const bool bTimeLeft = Elapsed < S->PowerOutTime - 30.f && Visits < S->DrownedVisits + 1;
	if ((Drowned->GetRepelCount() - StartEscapes >= S->DrownedVisits && !bTimeLeft) || Visits >= S->DrownedVisits + 2) { SetBeat(ENLNightBeat::PowerOut); return; }
	Step = 0;
	StepTime = 0.f;
}

void ANLNightScript::TickPowerOut(ANLPlayerCharacter* P)
{
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	if (!Fuse.IsValid()) { SetBeat(ENLNightBeat::Child); return; }
	if (Step == 0)
	{
		// Sabotajcının depoya varması ~15 sn sürer
		if (Elapsed < S->PowerOutTime - 15.f || StepTime < 5.f) return;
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
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	if (Step == 0)
	{
		// Oyuncu kutudan çıkınca
		if (P->GetMode() != ENLPlayerMode::Walking || StepTime < 1.5f) return;
		if (Runner.IsValid()) Runner->PrepareAmbush(P, S->RunnerWarning, 1000.f, 2200.f);
		NextStep();
		return;
	}
	Hint = P->GetMode() == ENLPlayerMode::HoldingDoor || !IsRunnerBusy() ? TEXT("") : TEXT("It heard you. Shut the shed door and hold it, or run.");
	if (StepTime > 1.f && !IsRunnerBusy() && P->GetMode() == ENLPlayerMode::Walking) SetBeat(ENLNightBeat::Child);
}

void ANLNightScript::TickChild(ANLPlayerCharacter* P)
{
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	if (!House.IsValid() || (Step == 0 && Elapsed > S->ChildLatestTime)) { SetBeat(ENLNightBeat::Finale); return; }
	if (Step == 0)
	{
		const bool bInside = House->IsInsideHouse(P->GetActorLocation());
		Hint = bInside ? TEXT("") : TEXT("Go back to the house.");
		if (Elapsed < S->ChildTime || StepTime < 3.f || !bInside || IsRunnerBusy()) return;
		// Çocuk oyuncunun dibinde belirmesin
		if (FVector::Dist2D(P->GetActorLocation(), House->GetChildLocation()) < 300.f) return;
		if (House->ScriptStart(S->Teddies, S->TeddyTime)) NextStep();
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
		SetBeat(Generator.IsValid() && S->GeneratorLatestTime > 0.f && Elapsed < S->GeneratorLatestTime ? ENLNightBeat::Generator : ENLNightBeat::Finale);
	}
}

void ANLNightScript::TickGenerator(ANLPlayerCharacter* P)
{
	if (Step == 0)
	{
		if (StepTime < 4.f) return;
		Generator->ScriptBreakdown();
		NextStep();
		return;
	}
	if (Step == 1)
	{
		if (Generator->IsBroken()) NextStep();
		return;
	}
	Hint = IsRunnerBusy() ? TEXT("It heard you. Run.") : P->GetMode() == ENLPlayerMode::Repairing ? TEXT("") : TEXT("The generator stopped. Repair it behind the house.");
	if (!Generator->IsBroken() && !IsRunnerBusy()) SetBeat(ENLNightBeat::Finale);
}

void ANLNightScript::TickFinale(ANLPlayerCharacter* P)
{
	const UNLNightSettings* S = GetDefault<UNLNightSettings>();
	const float Left = FinaleLength - BeatTime;
	if (Left <= 0.f) { SetBeat(ENLNightBeat::Done); return; }

	// Fırtına sıklaşır
	if (Lightnings < 4 && BeatTime > 6.f + Lightnings * 16.f) { ++Lightnings; Lightning(); }

	const bool bLurker = Lurker.IsValid() && !Lurker->IsScriptIdle();
	const bool bDrowned = Drowned.IsValid() && !Drowned->IsScriptIdle();
	if (!P->IsAtMonitor()) Hint = TEXT("Get back to the monitor. Hold out until 6 AM.");
	else if (bLurker && Lurker->GetState() == ENLLurkerState::Present) Hint = TEXT("Something is hiding at the edge of a camera. Turn the camera and aim at its eyes.");
	else if (bDrowned) Hint = TEXT("It is back. [SPACE] flashes the light.");
	else Hint = TEXT("Hold out until 6 AM.");

	// Sırayla: Lurker, Boğulmuş, Boğulmuş, Lurker... Biri çözülmeden öteki gelmez; son saniyelerde yenisi başlamaz.
	if (bLurker || bDrowned) { StepTime = 0.f; return; }
	if (StepTime < (Step == 0 ? 3.f : 4.f) || Left < 12.f) return;
	// Masada değilse biraz bekler, sonra Boğulmuş yine gelir
	if (!P->IsAtMonitor() && StepTime < 25.f) return;
	// (Lurker yalnız oyuncu masadayken; değilse sırası bir sonrakine kalır)
	if (FinaleTurn % 3 == 0 && Lurker.IsValid() && P->IsAtMonitor())
	{
		Lurker->ScriptAppear(S->LurkerHits, S->LurkerTime);
		++FinaleTurn;
	}
	else if (Drowned.IsValid())
	{
		Drowned->ScriptAppear(INDEX_NONE, FMath::Max(S->DrownedReactionTime - 3.f, 6.f), false);
		if (FinaleTurn % 3 != 0) ++FinaleTurn;
	}
	NextStep();
}
