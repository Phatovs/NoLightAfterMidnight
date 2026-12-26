// NoLightAfterMidnight - Drowned'ın beynini yöneten aktör (sahneye 1 tane koyun)
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLTypes.h"
#include "NLDrownedDirector.generated.h"

class ANLDrowned;
class ANLSecurityDesk;
class ANLSecurityCamera;
class USoundBase;

/**
 * Döngü (şemadaki üst satır):
 *  Waiting -> bir kamerada belirir (Watching)
 *  Watching: oyuncu o kameraya bakıp SPACE ile ışık yakarsa -> Flinching (elini yüzüne kapatır, kaçar)
 *            süre dolarsa -> saldırır -> GAME OVER
 *  Flinching bitince: kaçış sayacı +1. 3 olursa haritadan ayrılır (Away, 2 dk), değilse başka kameraya geçer.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLDrownedDirector : public AActor
{
	GENERATED_BODY()

public:
	ANLDrownedDirector();
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "NL|Drowned") ENLDrownedState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "NL|Drowned") int32 GetEscapeCount() const { return EscapeCount; }
	UFUNCTION(BlueprintPure, Category = "NL|Drowned") ANLSecurityCamera* GetCurrentCamera() const;

protected:
	virtual void BeginPlay() override;

	// Sahneye yerleştirdiğiniz Drowned (mesh/anim Details panelinden atanır). Boşsa DrownedClass spawn edilir.
	UPROPERTY(EditInstanceOnly, Category = "NL|Setup") TObjectPtr<ANLDrowned> PlacedDrowned;
	UPROPERTY(EditAnywhere, Category = "NL|Setup") TSubclassOf<ANLDrowned> DrownedClass;
	UPROPERTY(EditInstanceOnly, Category = "NL|Setup") TObjectPtr<ANLSecurityDesk> Desk;

	// Gün başında ilk belirme
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float FirstAppearanceDelay = 40.f;
	// İlk gece daha uzun: oyuncu rıhtımdan fenere yürüyüp etrafa baksın
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float FirstNightAppearanceDelay = 120.f;
	// Kaçtıktan sonra başka kamerada belirme aralığı
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float MinRelocateDelay = 6.f;
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float MaxRelocateDelay = 15.f;
	// Belirdikten sonra oyuncunun ışık tutmak için süresi
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float ReactionTime = 10.f;
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float ReactionTimeReductionPerDay = 1.f;
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float MinReactionTime = 4.f;
	// 3 kaçıştan sonra haritadan ayrılma süresi (2 dk)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float AwayDuration = 120.f;

	UPROPERTY(EditAnywhere, Category = "NL|Rules") int32 EscapesBeforeLeaving = 3;
	// Üst üste kaç kez ışık tutulmazsa saldırır. 2 = ilk kaçırmada uyarı sesi + başka kameraya geçer, ikincide saldırır. Başarılı ışık sayacı sıfırlar.
	UPROPERTY(EditAnywhere, Category = "NL|Rules", meta = (ClampMin = "1")) int32 MissesBeforeAttack = 2;
	// Saldırı animasyonundan sonra game over ekranına geçiş
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float ExtraDelayAfterJumpscare = 0.3f;
	// Oyuncu dışarıdayken el fenerini Drowned'a tutarsa kovalar: menzil (cm) ve ne kadar süre tutulması gerektiği (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float FlashlightRepelRange = 1800.f;
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float FlashlightRepelTime = 0.35f;
	// Koşarak gelme bu süreyi aşarsa yerine ışınlanır (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float MaxArriveTime = 30.f;
	// Kaos kuralı: koşucu kovalarken / bağırıp gelirken ya da elektrik arızalıyken (jeneratör bozuk, şalter atmış, yakıt bitti)
	// Drowned gelmez; kameradaysa geri koşup çekilir. Her şey düzelince bu kadar sn sakin kalınca tekrar gelebilir.
	UPROPERTY(EditAnywhere, Category = "NL|Rules") bool bHoldDuringChaos = true;
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float CalmDelayAfterChaos = 12.f;

	// Kuşatma: izlendiği kamerada süresi bu hızla akar (0 = hiç ilerlemez, 1 = fark etmez)
	UPROPERTY(EditAnywhere, Category = "NL|Siege", meta = (ClampMin = "0", ClampMax = "1")) float WatchedPace = 0.35f;
	// Bir kameradan öbürüne geçerken görünmediği süre (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Siege") FVector2D AdvanceDelay = FVector2D(3.f, 6.f);
	// Büyük pencerenin dış lambasından bu kadar önde durur (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Siege") float WindowDistance = 210.f;
	// Lambanın sağına kayma (cm): monitörün arkasında kalmasın, camın boş yarısında dursun
	UPROPERTY(EditAnywhere, Category = "NL|Siege") float WindowSide = 75.f;
	// Oyuncu masaya bu kadar yakınsa evde sayılır (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Siege") float HomeDistance = 1300.f;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> WindowKnockSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> LeaveMapSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> ReturnSound;
	// Işık tutulmayınca atak gelmeden önce uyarı (kaçırma sayısı < limit iken)
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> MissWarningSound;

	UFUNCTION() void HandleDayStarted(int32 Day);
	UFUNCTION() void HandleDayEnded(int32 Day);
	UFUNCTION() void HandleGameOver(ENLGameOverReason Reason);
	UFUNCTION() void HandleCameraFlashed(ANLSecurityCamera* Camera);

private:
	UPROPERTY(Transient) TObjectPtr<ANLDrowned> Drowned;

	ENLDrownedState State = ENLDrownedState::Inactive;
	float StateTimer = 0.f;
	int32 CurrentCameraIndex = INDEX_NONE;
	int32 EscapeCount = 0;
	int32 MissCount = 0;
	int32 CurrentDay = 1;
	bool bFleePhase = false;
	bool bScripted = false;
	bool bHarmlessVisit = false;
	// Kuşatma: sıradaki kameralar (uzaktan yakına), pencere süresi
	TArray<int32> SiegeCams;
	bool bSiege = false;
	bool bAdvancing = false;     // bir sonraki durağa geçiyor (yürürken görünmez)
	bool bAtWindow = false;
	bool bIgnoreChaos = false;
	float SiegeWindowTime = 12.f;
	float KnockTimer = 0.f;
	class ANLRepelLamp* FindWindowLamp() const;
	bool IsPlayerHome() const;
	void AdvanceSiege();
	void AppearAtWindow();
	void EndSiege() { bSiege = bAdvancing = bAtWindow = false; SiegeCams.Reset(); }
	int32 RepelCount = 0;
	float FlashlightLitTime = 0.f;
	float CalmTimer = 0.f;
	bool bChaosLogged = false;
	// Koşucu kovalıyor mu ya da elektrik arızası var mı (OutWhy: log için sebep)
	bool IsChaos(const TCHAR*& OutWhy) const;
	void StartFlinch(bool bCameraFlash = false);
	bool IsLitByPlayerFlashlight() const;

public:
	ANLDrowned* GetDrowned() const { return Drowned; }
	// Bir kameraya geliyor ya da önünde duruyor (Lurker aynı anda belirmesin)
	bool IsAtCamera() const { return State == ENLDrownedState::Arriving || State == ENLDrownedState::Watching || State == ENLDrownedState::Flinching; }
	// --- Tek gecelik oynanış (NLNightScript): kendi zamanlayıcısı durur, yalnız çağrılınca gelir ---
	void SetScripted();
	// Zararsız ziyaret: bir kameraya bakar ve gider
	void ScriptAppear(int32 CamIndex, float Reaction, bool bHarmless);
	// Kuşatma: uzak kameradan eve doğru Stages kamera ilerler, sonra büyük pencereye dayanır, en son içeri girer.
	// Oyuncu kamerada onu izlerken yavaşlar; ışık tutulursa kaçar. Oyuncu evde değilse son kamerada bekler.
	void ScriptSiege(int32 Stages, float Reaction, float WindowTime);
	// Koşucu kovalarken / elektrik yokken de ilerlesin (gecenin sonunda tehditler üst üste biner)
	void SetIgnoreChaos(bool bIgnore) { bIgnoreChaos = bIgnore; }
	bool IsAtWindow() const { return bAtWindow && State != ENLDrownedState::Waiting; }
	// Kuşatmada kaç kamera kaldı (0 = pencerede / kuşatma yok)
	int32 GetStagesLeft() const { return SiegeCams.Num(); }
	bool IsScriptIdle() const;
	int32 GetRepelCount() const { return RepelCount; }
	// Test: hemen bir kamerada belir (Index < 0: rastgele)
	void DebugAppear(int32 Index);
	// Test: yürümeden doğrudan kameranın önünde durur
	void DebugStand(int32 Index);
	void DebugAttack() { StartAttack(); }
	// Sabit bir ışık (ör. duvardaki anahtarın yaktığı dış lamba) Drowned'a vurursa kaçırır. Kaçırdıysa true.
	bool RepelByLight(const FVector& From, const FVector& Direction, float Range, float HalfAngleDeg, const AActor* IgnoreActor);
private:

	void SetState(ENLDrownedState NewState, float Duration);
	void AppearAtRandomCamera();
	void OnReactionTimeExpired();
	void OnFlinchFinished();
	void StartAttack();
	float GetReactionTime() const;
	float RandomRelocateDelay() const;
};
