// NoLightAfterMidnight - Anne olayı: evin ortasında ağlayan çocuk, sırayla saklanan oyuncak ayılar, dışarıdan gelen anne
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLInteractable.h"
#include "NLMotherHouse.generated.h"

class UBoxComponent;
class USkeletalMeshComponent;
class UAudioComponent;
class USoundBase;
class UAnimationAsset;
class ANLTeddyBear;
class ANLPlayerCharacter;

UENUM(BlueprintType)
enum class ENLMotherState : uint8
{
	Inactive,   // gece başlamadı / oyun bitti
	Waiting,    // bir sonraki olayı bekliyor
	Crying,     // çocuk ağlıyor, ayıcıklar sırayla saklanıyor, süre işliyor
	Calming,    // bütün ayıcıklar verildi: çocuk susuyor ve kayboluyor
	Attacking   // süre doldu (anne geliyor) ya da oyuncu eli boş çocuğun dibine girdi (çocuk jumpscare)
};

/**
 * Evin ortasına koyun (aktörün yeri = çocuğun belirdiği yer). HouseArea kutusu evin içini kaplamalı.
 *  - Gece boyunca ara ara (oyuncu evin içindeyken) çocuk belirir ve ağlamaya başlar; evin bir köşesine oyuncak ayı saklanır.
 *  - Ayıcıklar sırayla çıkar (TeddyCount, varsayılan 3): oyuncu ayıcığı bulup E'ye basınca eline alır,
 *    elindeyken çocuğa E basınca verir; verilen ayıcık çocuğun önünde kalır ve sıradaki ayıcık başka bir yere saklanır.
 *  - Hepsi verilince çocuk susar ve kaybolur.
 *  - Oyuncu elinde ayıcık yokken çocuğun dibine girerse (DangerRadius) çocuk jumpscare atar.
 *  - Süre (TimeLimit, her ayıcık için yeniden başlar) dolarsa anne evin dışından çığlıkla koşup gelir: jumpscare.
 *  - Süre azaldıkça ekran kenarları kararır (stamina vinyeti, ekran hiçbir zaman tamamen kararmaz) ve hırıltılı nefes duyulur.
 * Saklanma yerleri HideSpots ile verilir (aktöre göre, editörde sürüklenebilir). Boşsa evin içinde NavMesh üzerinde rastgele yer seçilir.
 * Çocuk görünüşü: küçültülmüş Quinn mankeni (yer tutucu). ChildMesh'e başka bir model / CryAnimation verilebilir.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLMotherHouse : public AActor, public INLInteractable
{
	GENERATED_BODY()

public:
	ANLMotherHouse();
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "NL|Mother") ENLMotherState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "NL|Mother") float GetTimeLeft() const { return State == ENLMotherState::Crying ? TimeLeft : 0.f; }
	// 0-1: ekran kararmasının şiddeti (HUD kullanır)
	float GetScreenDarkness() const { return ScreenDarkness; }
	// Sahnedeki bütün evlerin en yüksek ekran kararması (HUD)
	static float GetWorldDarkness(const UWorld* World);

	// Çocuğa ayıcık verme (E): sadece elde ayıcık varken
	virtual void Interact(ANLPlayerCharacter* Player) override;
	virtual FText GetInteractPrompt(const ANLPlayerCharacter* Player) const override;
	virtual bool CanInteract(const ANLPlayerCharacter* Player) const override;

	bool CanPickUpTeddy(const ANLPlayerCharacter* Player) const;
	void OnTeddyPickedUp(ANLPlayerCharacter* Player, ANLTeddyBear* Bear);
	bool IsHoldingTeddy() const { return HeldTeddy != nullptr; }
	int32 GetTeddiesGiven() const { return TeddiesGiven; }

	// Olayı hemen başlat (test / vitrin)
	void StartEventNow();
	void DebugSetTimeLeft(float Seconds) { TimeLeft = Seconds; }
	// Şu an saklı (yerde duran) ayıcık
	ANLTeddyBear* GetTeddy() const { return ActiveTeddy; }
	FVector GetChildLocation() const;
	bool IsInsideHouse(const FVector& WorldLocation) const;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	// Evin içi: oyuncu bunun içindeyken olay başlar; ayıcık bunun içine saklanır; anne bunun dışından gelir
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UBoxComponent> HouseArea;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USkeletalMeshComponent> ChildMesh;
	// Çocuğun ağlaması (konumlu: oyuncu sesten yerini bulur)
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UAudioComponent> CryAudio;
	// Süre azaldıkça: stamina bitince gelen hırıltılı nefes
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UAudioComponent> DreadAudio;

	// --- Zamanlama ---
	// Gece başladıktan sonra ilk olay (sn, rastgele aralık)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") FVector2D FirstEventDelay = FVector2D(60.f, 120.f);
	// Bir olay bittikten sonra sonraki (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") FVector2D RepeatDelay = FVector2D(140.f, 220.f);
	// Ayıcığı bulup çocuğa verme süresi (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing", meta = (ClampMin = "5")) float TimeLimit = 45.f;
	// Açık: süre her ayıcık verilince yeniden başlar. Kapalı: bütün ayıcıklar için tek süre.
	UPROPERTY(EditAnywhere, Category = "NL|Timing") bool bResetTimerPerTeddy = true;
	// Olay sadece oyuncu evin içindeyken başlar (masadan uzaktayken sürpriz ölüm olmasın)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") bool bRequirePlayerInside = true;

	// --- Kurallar ---
	// Kaç ayıcık (sırayla çıkar, aynı anda değil)
	UPROPERTY(EditAnywhere, Category = "NL|Rules", meta = (ClampMin = "1", ClampMax = "8")) int32 TeddyCount = 3;
	// Oyuncu elinde ayıcık yokken çocuğa bu kadar yaklaşırsa (cm) çocuk jumpscare atar
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float DangerRadius = 150.f;
	// Bu mesafeden itibaren çocuk daha tiz ve yüksek ağlar (uyarı)
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float WarnRadius = 330.f;
	// Ayıcık çocuğa en az bu kadar uzakta saklanır (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float MinTeddyDistance = 320.f;
	// Saklanma yerleri (aktöre göre). Boşsa evin içinde rastgele.
	UPROPERTY(EditAnywhere, Category = "NL|Rules", meta = (MakeEditWidget = true)) TArray<FVector> HideSpots;
	UPROPERTY(EditAnywhere, Category = "NL|Rules") TSubclassOf<ANLTeddyBear> TeddyClass;

	// --- Ekran kararması ---
	// Sürenin bu oranı geçince kararma başlar
	UPROPERTY(EditAnywhere, Category = "NL|Dread", meta = (ClampMin = "0", ClampMax = "0.95")) float DarkenStart = 0.15f;
	// En koyu hali (vinyetin opaklığı; ortası her zaman açık kalır)
	UPROPERTY(EditAnywhere, Category = "NL|Dread", meta = (ClampMin = "0", ClampMax = "0.95")) float MaxDarkness = 0.82f;
	// Sürenin bu oranı geçince nefes sesi başlar
	UPROPERTY(EditAnywhere, Category = "NL|Dread", meta = (ClampMin = "0", ClampMax = "0.95")) float BreathStart = 0.45f;
	UPROPERTY(EditAnywhere, Category = "NL|Dread") float BreathMaxVolume = 0.9f;
	// Nefesle birlikte kararmanın atma periyodu (sn; breath_exhausted_loop: 1.1)
	UPROPERTY(EditAnywhere, Category = "NL|Dread") float PulsePeriod = 1.1f;

	// --- Çocuk ---
	UPROPERTY(EditAnywhere, Category = "NL|Child") float ChildScale = 0.58f;
	// Verilirse çocuk bunu döngüde oynatır (yoksa ayakta durma animasyonu + hıçkırma sarsıntısı)
	UPROPERTY(EditAnywhere, Category = "NL|Child") TObjectPtr<UAnimationAsset> CryAnimation;

	// --- Sesler ---
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> CryLoop;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> CalmSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> DreadLoop;

private:
	ENLMotherState State = ENLMotherState::Inactive;
	float StateTimer = 0.f;
	float TimeLeft = 0.f;
	float Darkness = 0.f;         // hedef (süreye göre)
	float ScreenDarkness = 0.f;   // HUD'a giden (yumuşatılmış + nabız)
	float PulsePhase = 0.f;
	float SobTime = 0.f;
	float ChildFloorZ = 0.f;
	float BreathVolume = 0.f;
	bool bChildShown = false;
	float Warn = 0.f;            // 0-1: oyuncu çocuğa yaklaştıkça
	int32 TeddiesGiven = 0;
	UPROPERTY(Transient) TArray<TObjectPtr<ANLTeddyBear>> Teddies;
	UPROPERTY(Transient) TObjectPtr<ANLTeddyBear> ActiveTeddy;   // saklı, yerde
	UPROPERTY(Transient) TObjectPtr<ANLTeddyBear> HeldTeddy;     // oyuncunun elinde
	TArray<FVector> UsedSpots;                                   // bu olayda kullanılan saklanma yerleri

	void SetState(ENLMotherState NewState, float Timer = 0.f);
	void ResetEvent();
	void ShowChild(bool bShow);
	bool CanStartNow() const;
	bool PlaceTeddy();
	ANLTeddyBear* GetFreeTeddy();
	void Fail(const TCHAR* Why);
	void ChildScare();
	void UpdateDread(float DeltaSeconds);
	ANLPlayerCharacter* GetPlayer() const;
};
