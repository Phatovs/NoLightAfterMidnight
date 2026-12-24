// NoLightAfterMidnight - Tek gecelik oynanış (yaklaşık 8 dakika)
// 1. gecenin olaylarını sıraya koyar. Yeni mekanik eklemez: Boğulmuş, Sabotajcı, Koşucu, ağlayan çocuk, jeneratör ve Lurker'ı sırayla çağırır.
// Bir olay çözülmeden sonraki başlamaz; oyuncu yavaşsa sonrakiler kayar, saat de ona göre ağırlaşır.
// Ayarlar: Project Settings > Game > NL Single Night. 7 gecelik oyuna dönmek: Single Night kutusunu kapat.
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

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "NL Single Night"))
class NOLIGHTAFTERMIDNIGHT_API UNLNightSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	// Açık: NEW GAME yalnız bu geceyi oynatır, sonra bitiş yazısı ve ana menü. Kapalı: 7 gecelik oyun.
	UPROPERTY(Config, EditAnywhere, Category = "Night") bool bSingleNight = true;
	// Gecenin süresi (sn), oyuncu rıhtımda kontrolü alınca başlar
	UPROPERTY(Config, EditAnywhere, Category = "Night", meta = (ClampMin = "240")) float NightLength = 480.f;
	// Sol üstteki kısa ipuçları
	UPROPERTY(Config, EditAnywhere, Category = "Night") bool bHints = true;

	// Olayların en erken başlama zamanı (sn). Önceki olay bitmediyse bekler.
	UPROPERTY(Config, EditAnywhere, Category = "Times") float FirstSignTime = 70.f;
	UPROPERTY(Config, EditAnywhere, Category = "Times") float DrownedTime = 95.f;
	UPROPERTY(Config, EditAnywhere, Category = "Times") float PowerOutTime = 175.f;
	UPROPERTY(Config, EditAnywhere, Category = "Times") float ChildTime = 285.f;
	UPROPERTY(Config, EditAnywhere, Category = "Times") float FinaleTime = 400.f;
	// Final en az bu kadar sürer (oyuncu geç kaldıysa gece bu kadar uzar)
	UPROPERTY(Config, EditAnywhere, Category = "Times") float FinaleMinLength = 60.f;
	// Çocuk olayı bu saniyeden önce biterse araya jeneratör arızası girer (0 = hiç girmez)
	UPROPERTY(Config, EditAnywhere, Category = "Times") float GeneratorLatestTime = 340.f;
	// Çocuk olayı bu saniyeden sonra artık başlamaz, doğrudan finale geçilir
	UPROPERTY(Config, EditAnywhere, Category = "Times") float ChildLatestTime = 470.f;

	// Boğulmuş: ışık tutmak için süre ve üst üste kaç kaçırmada saldıracağı
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty") float DrownedReactionTime = 14.f;
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty", meta = (ClampMin = "1")) int32 DrownedMisses = 3;
	// İlk Boğulmuş olayında kaç kez kovulmalı
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty", meta = (ClampMin = "1")) int32 DrownedVisits = 2;
	// Koşucu çığlıktan bu kadar sonra koşar ve en çok bu kadar kovalar (sn)
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty") float RunnerWarning = 8.f;
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty") float RunnerChaseTime = 75.f;
	// Kapıyı tutarken kaç kaçırma affedilir (0 = ilk kaçırmada içeri girer)
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty", meta = (ClampMin = "0")) int32 DoorMisses = 1;
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty", meta = (ClampMin = "1")) int32 Teddies = 2;
	// Her ayıcık için süre (sn)
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty") float TeddyTime = 60.f;
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty", meta = (ClampMin = "1")) int32 LurkerHits = 2;
	UPROPERTY(Config, EditAnywhere, Category = "Difficulty") float LurkerTime = 35.f;
};

enum class ENLNightBeat : uint8 { Arrive, FirstSign, Drowned, PowerOut, Runner, Child, Generator, Finale, Done };

UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLNightScript : public AActor
{
	GENERATED_BODY()

public:
	ANLNightScript();
	virtual void Tick(float DeltaSeconds) override;

	static ANLNightScript* Get(const UWorld* World);
	// 1. gece başlamadan hemen önce: rastgele zamanlayıcıları susturur
	void Begin();

	ENLNightBeat GetBeat() const { return Beat; }
	// Test: sırada ileri atla
	void DebugJump(ENLNightBeat NewBeat, float InElapsed);
	float GetBeatTime() const { return BeatTime; }
	float GetElapsed() const { return Elapsed; }
	// 0 = gece yarısı, 1 = sabah 6
	float GetClock() const { return Clock; }
	bool IsFinished() const { return Beat == ENLNightBeat::Done; }
	const FString& GetHint() const { return Hint; }

private:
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
	void TickChild(ANLPlayerCharacter* P);
	void TickGenerator(ANLPlayerCharacter* P);
	void TickFinale(ANLPlayerCharacter* P);
	bool IsRunnerBusy() const;
};
