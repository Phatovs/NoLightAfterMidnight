// NoLightAfterMidnight - Sıralı geceler (3 gece, her biri yaklaşık 8 dakika, her gece daha zor)
// Her gecenin olaylarını sıraya koyar. Yeni mekanik eklemez: Boğulmuş, Sabotajcı, Koşucu, Lurker, ağlayan çocuk ve jeneratörü sırayla çağırır.
// Bir olay çözülmeden sonraki başlamaz; oyuncu yavaşsa sonrakiler kayar, saat de ona göre ağırlaşır.
// Ayarlar: Project Settings > Game > NL Nights. Rastgele olaylı 7 gecelik oyuna dönmek: Scripted Nights kutusunu kapat.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/DeveloperSettings.h"
#include "NLNightScript.generated.h"

class ANLDrownedDirector;
class ANLFuseBox;
class ANLGameMode;
class ANLGenerator;
class ANLLurker;
class ANLMotherHouse;
class ANLPlayerCharacter;
class ANLRunner;
class ANLSecurityDesk;

// Bir gecenin olayları ve zorluğu
USTRUCT()
struct FNLNightPlan
{
	GENERATED_BODY()

	// --- Hangi olaylar var ---
	// Zararsız ilk görüntü: oyuncu kamerayı öğrenir
	UPROPERTY(EditAnywhere, Category = "Events") bool bFirstSign = false;
	// Gecenin ortasında kameralara saldıran Lurker tek başına gelir (finalde her gece gelir)
	UPROPERTY(EditAnywhere, Category = "Events") bool bLurkerEvent = false;
	// Ağlayan çocuk ve anne
	UPROPERTY(EditAnywhere, Category = "Events") bool bChild = false;

	// --- En erken başlama zamanları (sn). Önceki olay bitmediyse bekler. ---
	UPROPERTY(EditAnywhere, Category = "Times") float FirstSignTime = 70.f;
	UPROPERTY(EditAnywhere, Category = "Times") float DrownedTime = 95.f;
	UPROPERTY(EditAnywhere, Category = "Times") float PowerOutTime = 175.f;
	// Lurker ya da çocuk (ikisi de varsa sırayla)
	UPROPERTY(EditAnywhere, Category = "Times") float MiddleTime = 285.f;
	// Bu saniyeden sonra Lurker / çocuk olayı artık başlamaz, finale geçilir
	UPROPERTY(EditAnywhere, Category = "Times") float MiddleLatestTime = 470.f;
	// Orta olaylar bundan önce biterse araya jeneratör arızası girer (0 = hiç girmez)
	UPROPERTY(EditAnywhere, Category = "Times") float GeneratorLatestTime = 340.f;
	// Saatin yürüyüşünü ayarlar; final önceki olaydan hemen sonra başlar
	UPROPERTY(EditAnywhere, Category = "Times") float FinaleTime = 400.f;

	// --- Zorluk ---
	// Boğulmuş: her kamerada kalma süresi (izlenirken uzar), kaç kamera ilerleyip pencereye dayanır, ilk olayda kaç kez kovulmalı
	UPROPERTY(EditAnywhere, Category = "Difficulty") float DrownedReactionTime = 14.f;
	UPROPERTY(EditAnywhere, Category = "Difficulty", meta = (ClampMin = "1", ClampMax = "5")) int32 DrownedStages = 3;
	// Pencereye dayanınca dış lambayı yakmak için süre
	UPROPERTY(EditAnywhere, Category = "Difficulty") float DrownedWindowTime = 16.f;
	UPROPERTY(EditAnywhere, Category = "Difficulty", meta = (ClampMin = "1")) int32 DrownedVisits = 2;
	// Koşucu çığlıktan bu kadar sonra koşar, en çok bu kadar kovalar (sn); hız çarpanı
	UPROPERTY(EditAnywhere, Category = "Difficulty") float RunnerWarning = 8.f;
	UPROPERTY(EditAnywhere, Category = "Difficulty") float RunnerChaseTime = 75.f;
	UPROPERTY(EditAnywhere, Category = "Difficulty", meta = (ClampMin = "0.5", ClampMax = "1.5")) float RunnerSpeed = 1.f;
	// Koşucunun kulağı (duyma mesafesi çarpanı) ve sesi kaybedince kaç sn aradığı
	UPROPERTY(EditAnywhere, Category = "Difficulty", meta = (ClampMin = "0.3", ClampMax = "2")) float RunnerHearing = 1.f;
	UPROPERTY(EditAnywhere, Category = "Difficulty") float RunnerSearchTime = 14.f;
	// Oyuncu evden hiç çıkmadan bu kadar kalırsa Koşucu eve gelir (sn, 0 = gelmez). Evden çıkmak sayacı sıfırlar.
	UPROPERTY(EditAnywhere, Category = "Difficulty") float HouseStayLimit = 150.f;
	// Ortak hat: yük çarpanı (0 = kapalı) ve çökünce kaç sn karanlık
	UPROPERTY(EditAnywhere, Category = "Difficulty") float PowerLoad = 1.f;
	UPROPERTY(EditAnywhere, Category = "Difficulty") float BrownoutTime = 7.f;
	// Finalin bu oranından sonra iki tehdit aynı anda gelebilir (0 = finalin başından, 1 = hiç)
	UPROPERTY(EditAnywhere, Category = "Difficulty", meta = (ClampMin = "0", ClampMax = "1")) float OverlapFrom = 0.55f;
	// Jeneratör bozukken Boğulmuş karanlıkta eve doğru ilerler
	UPROPERTY(EditAnywhere, Category = "Difficulty") bool bStalkInDark = false;
	// Kapıyı tutarken kaç kaçırma affedilir (0 = ilk kaçırmada içeri girer)
	UPROPERTY(EditAnywhere, Category = "Difficulty", meta = (ClampMin = "0")) int32 DoorMisses = 1;
	UPROPERTY(EditAnywhere, Category = "Difficulty", meta = (ClampMin = "1")) int32 Teddies = 2;
	// Her ayıcık için süre (sn)
	UPROPERTY(EditAnywhere, Category = "Difficulty") float TeddyTime = 60.f;
	UPROPERTY(EditAnywhere, Category = "Difficulty", meta = (ClampMin = "1")) int32 LurkerHits = 2;
	UPROPERTY(EditAnywhere, Category = "Difficulty") float LurkerTime = 35.f;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "NL Nights"))
class NOLIGHTAFTERMIDNIGHT_API UNLNightSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UNLNightSettings();
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// Açık: oyun Nights listesindeki geceler kadar sürer, olaylar sırayla gelir. Kapalı: eski, rastgele olaylı 7 gecelik oyun.
	UPROPERTY(Config, EditAnywhere, Category = "Night") bool bScriptedNights = true;
	// Bir gecenin süresi (sn), oyuncu kontrolü alınca başlar
	UPROPERTY(Config, EditAnywhere, Category = "Night", meta = (ClampMin = "240")) float NightLength = 480.f;
	// Final en az bu kadar sürer (oyuncu geç kaldıysa gece bu kadar uzar)
	UPROPERTY(Config, EditAnywhere, Category = "Night") float FinaleMinLength = 60.f;
	// Sol üstteki kısa ipuçları
	UPROPERTY(Config, EditAnywhere, Category = "Night") bool bHints = true;
	// Geceler sırayla. Yeni gece eklemek: listeye bir satır ekle.
	UPROPERTY(Config, EditAnywhere, Category = "Night") TArray<FNLNightPlan> Nights;

	const FNLNightPlan& GetPlan(int32 Day) const;
};

enum class ENLNightBeat : uint8 { Arrive, FirstSign, Drowned, PowerOut, Runner, Lurker, Child, Generator, Finale, Done };

UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLNightScript : public AActor
{
	GENERATED_BODY()

public:
	ANLNightScript();
	virtual void Tick(float DeltaSeconds) override;

	static ANLNightScript* Get(const UWorld* World);
	// Her gece başlamadan hemen önce: sırayı başa alır, rastgele zamanlayıcıları susturur
	void Begin(int32 Day);
	const FNLNightPlan& GetPlan() const { return Plan; }
	// Test (F9 / NLDebugEndDayIn): bu gece bu kadar saniye sonra biter, sonraki gece normal başlar
	void DebugEndIn(float Seconds) { ForceEnd = FMath::Max(Seconds, 0.f); }

	ENLNightBeat GetBeat() const { return Beat; }
	// Test: sırada ileri atla
	void DebugJump(ENLNightBeat NewBeat, float InElapsed);
	float GetBeatTime() const { return BeatTime; }
	float GetElapsed() const { return Elapsed; }
	// 0 = gece yarısı, 1 = sabah 6
	float GetClock() const { return Clock; }
	bool IsFinished() const { return Beat == ENLNightBeat::Done; }
	// Ekranda görünen ipucu: her yazı yalnız ilk seferinde (oyuncu uzun süre takılırsa bir daha)
	const FString& GetHint() const { return ShownHint; }

private:
	FNLNightPlan Plan;
	int32 Night = 1;
	float ForceEnd = -1.f;
	ENLNightBeat Beat = ENLNightBeat::Arrive;
	float BeatTime = 0.f;
	float Elapsed = 0.f;
	float Clock = 0.f;
	float FinaleLength = 60.f;
	float FinaleStartClock = 0.f;
	// Olay içi durum
	int32 Step = 0;
	float StepTime = 0.f;
	int32 Visits = 0;
	int32 StartEscapes = 0;
	float SeatedTime = 0.f;
	float WiringSeen = 0.f;
	int32 Lightnings = 0;
	int32 FinaleTurn = 0;
	bool bBegun = false;
	FString Hint;
	FString ShownHint;
	float HouseTime = 0.f;
	float OutsideTime = 0.f;
	void TickHint(float DeltaSeconds);
	void TickPower(const ANLPlayerCharacter* P, float DeltaSeconds);
	void TickHouseStay(ANLPlayerCharacter* P, float DeltaSeconds);
	// Şu an iki tehdit birden gelebilir mi
	bool CanOverlap() const;
	void StartSiege(int32 Stages, float Reaction);

	TWeakObjectPtr<ANLSecurityDesk> Desk;
	TWeakObjectPtr<ANLDrownedDirector> Drowned;
	TWeakObjectPtr<ANLFuseBox> Fuse;
	TWeakObjectPtr<ANLGenerator> Generator;
	TWeakObjectPtr<ANLRunner> Runner;
	TWeakObjectPtr<ANLMotherHouse> House;
	TWeakObjectPtr<ANLLurker> Lurker;

	void SetBeat(ENLNightBeat NewBeat);
	void NextStep() { ++Step; StepTime = 0.f; }
	void TickClock(float DeltaSeconds);
	void Lightning();
	void TickArrive(ANLPlayerCharacter* P);
	void TickFirstSign(ANLPlayerCharacter* P);
	void TickDrowned(ANLPlayerCharacter* P);
	void TickPowerOut(ANLPlayerCharacter* P);
	void TickRunner(ANLPlayerCharacter* P);
	void TickLurker(ANLPlayerCharacter* P);
	void TickChild(ANLPlayerCharacter* P);
	void TickGenerator(ANLPlayerCharacter* P);
	void TickFinale(ANLPlayerCharacter* P);
	bool IsRunnerBusy() const;
	// Gecenin ortası: Lurker, çocuk, jeneratör; hangileri varsa sırayla
	ENLNightBeat AfterRunner() const;
	ENLNightBeat AfterLurker() const;
	ENLNightBeat AfterMiddle() const;
};
