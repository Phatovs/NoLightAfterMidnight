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
class UStaticMesh;

UENUM(BlueprintType)
enum class ENLMotherState : uint8
{
	Inactive,   // gece başlamadı / oyun bitti
	Waiting,    // bir sonraki olayı bekliyor
	Crying,     // çocuk ağlıyor, ayıcıklar sırayla saklanıyor, süre işliyor
	Calming,    // bütün ayıcıklar verildi: çocuk susuyor ve kayboluyor
	Attacking   // süre doldu (anne geliyor) ya da oyuncu eli boş çocuğun dibine girdi (çocuk jumpscare)
};

/** Ayıcığın saklanabileceği çekmece (ANLDrawer) ya da kapaklı dolap (ANLSwingDoor) */
USTRUCT(BlueprintType)
struct FNLTeddyContainer
{
	GENERATED_BODY()

	// ANLDrawer ya da ANLSwingDoor
	UPROPERTY(EditAnywhere, Category = "NL|Teddy") TObjectPtr<AActor> Container;
	// Ayıcığın yeri: çekmecede Body'ye, dolapta kapağın menteşesine göre (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Teddy") FVector Offset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "NL|Teddy") float Yaw = 0.f;
	// 90: sırtüstü yatar, yüzü yukarı bakar (alçak çekmeceler)
	UPROPERTY(EditAnywhere, Category = "NL|Teddy") float Pitch = 0.f;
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
 * TeddyContainers doluysa ayıcıklar yalnız bu çekmece ve dolapların içine saklanır; kapağı E ile açmadan alınamaz.
 * Yoksa saklanma yerleri HideSpots ile verilir (aktöre göre, editörde sürüklenebilir). Boşsa evin içinde NavMesh üzerinde rastgele yer seçilir.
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
	// Tek gecelik oynanış (NLNightScript): kendiliğinden başlamaz. Oyuncu masadayken de başlayabilir.
	void SetScripted() { bScripted = true; }
	bool ScriptStart(int32 Count, float Seconds);
	bool IsScriptIdle() const { return State == ENLMotherState::Waiting || State == ENLMotherState::Inactive; }
	bool IsCryAudible() const;
	void DebugSetTimeLeft(float Seconds) { TimeLeft = Seconds; }
	// Çekmece / dolap kapağı açık mı (başka bir aktörse açık sayılır)
	static bool IsContainerOpen(const AActor* Container);
	static void OpenContainer(AActor* Container);
	AActor* GetTeddyContainer() const { return ActiveTeddy ? ActiveContainer.Get() : nullptr; }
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
	// Seçilmiş kız modeli (Project Settings > NL Creature Looks > Child). Varsa bu görünür, ChildMesh görünmez sürücü olur.
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<class UNLBodyRigComponent> ChildRig;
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
	// Ayıcığın saklandığı çekmeceler ve dolaplar. Doluysa HideSpots kullanılmaz.
	UPROPERTY(EditInstanceOnly, Category = "NL|Rules") TArray<FNLTeddyContainer> TeddyContainers;
	UPROPERTY(EditAnywhere, Category = "NL|Rules") TSubclassOf<ANLTeddyBear> TeddyClass;
	// Ayıcığın modeli. Boşsa TeddyClass'ın kendi görünüşü kalır.
	UPROPERTY(EditAnywhere, Category = "NL|Rules") TObjectPtr<UStaticMesh> TeddyMesh;
	// Modelin yüzünü +X'e çeviren açı
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float TeddyMeshYaw = -90.f;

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
	// Ağlamanın sesi (olay boyunca hiç kesilmez) ve duyulduğu uzaklık (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Audio", meta = (ClampMin = "0")) float CryVolume = 0.8f;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") float CryInnerRadius = 220.f;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") float CryFalloff = 2600.f;
	// Annenin fısıltıları: ağlama sürerken oyuncunun arkasında ve yanında dolaşır, süre azaldıkça sıklaşır ve yükselir
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TArray<TObjectPtr<USoundBase>> WhisperSounds;
	UPROPERTY(EditAnywhere, Category = "NL|Audio", meta = (ClampMin = "0")) float WhisperVolume = 0.55f;
	// İki fısıltı arası (sn): olayın başında / süre biterken
	UPROPERTY(EditAnywhere, Category = "NL|Audio") FVector2D WhisperGap = FVector2D(9.f, 2.5f);
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> DreadLoop;

private:
	ENLMotherState State = ENLMotherState::Inactive;
	float StateTimer = 0.f;
	bool bScripted = false;
	float TimeLeft = 0.f;
	float Darkness = 0.f;         // hedef (süreye göre)
	float ScreenDarkness = 0.f;   // HUD'a giden (yumuşatılmış + nabız)
	float PulsePhase = 0.f;
	float SobTime = 0.f;
	float ChildFloorZ = 0.f;
	float BreathVolume = 0.f;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> WhisperAudio;
	UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> WhisperAttenuation;
	float WhisperTimer = 4.f;
	float WhisperYaw = 0.f;       // oyuncuya göre yön (derece), kayarak döner
	float WhisperTurn = 0.f;
	float WhisperDistance = 300.f;
	int32 LastWhisper = INDEX_NONE;
	void UpdateWhispers(float DeltaSeconds, float Progress);
	bool bChildShown = false;
	bool bChildLook = false;
	float Warn = 0.f;            // 0-1: oyuncu çocuğa yaklaştıkça
	int32 TeddiesGiven = 0;
	UPROPERTY(Transient) TArray<TObjectPtr<ANLTeddyBear>> Teddies;
	UPROPERTY(Transient) TObjectPtr<ANLTeddyBear> ActiveTeddy;   // saklı, yerde
	UPROPERTY(Transient) TObjectPtr<ANLTeddyBear> HeldTeddy;     // oyuncunun elinde
	TWeakObjectPtr<AActor> ActiveContainer;                      // ActiveTeddy'nin içinde olduğu çekmece / dolap
	TSet<TWeakObjectPtr<AActor>> UsedContainers;                 // bu olayda kullanılanlar
	TArray<FVector> UsedSpots;                                   // bu olayda kullanılan saklanma yerleri

	void SetState(ENLMotherState NewState, float Timer = 0.f);
	void ResetEvent();
	void ShowChild(bool bShow);
	bool CanStartNow() const;
	bool PlaceTeddy();
	bool PlaceTeddyInContainer(ANLTeddyBear* Teddy);
	ANLTeddyBear* GetFreeTeddy();
	void Fail(const TCHAR* Why);
	void ChildScare();
	void UpdateDread(float DeltaSeconds);
	ANLPlayerCharacter* GetPlayer() const;
};
