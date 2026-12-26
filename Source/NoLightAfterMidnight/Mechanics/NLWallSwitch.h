// NoLightAfterMidnight - Duvar lamba anahtarı: basınca tuş aşağıda kalır, dış lamba kısa süre yanar, sonra tuş geri döner
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLInteractable.h"
#include "NLWallSwitch.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class UNLPowerConsumerComponent;
class UMaterialInstanceDynamic;
class USoundBase;
class ANLRepelLamp;

UENUM(BlueprintType)
enum class ENLWallSwitchPhase : uint8
{
	Idle,      // tuş yukarıda, basılabilir
	Pressed,   // tuş aşağıda, ışık yanmadan önceki kısa bekleme
	Lit,       // tuş aşağıda, dış lamba yanıyor
	Releasing  // lamba söndü, tuş yukarı dönüyor
};

/**
 * İç duvar yüzeyine yerleştirin: aktörün ileri yönü (+X) ODAYA bakar, orijin = duvar yüzeyi (anahtarın ortası).
 * E: tuşa basar -> tuş aşağıda kilitli kalır (tık sesi) -> PressDelay sonra Lamps listesindeki dış lambalar
 * LightDuration (2 sn) yanar -> lamba sönünce tuş kendiliğinden yukarı döner (ikinci tık sesi).
 * Elektrik yoksa tuş basılıp hemen geri döner, ışık yanmaz.
 * Model: SM_NL_WallSwitchPlate (çerçeve) + SM_NL_WallSwitchRocker (tuş, Y ekseninde eğilir). Üstteki LED çizgisi yanarken parlar.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLWallSwitch : public AActor, public INLInteractable
{
	GENERATED_BODY()

public:
	ANLWallSwitch();
	virtual void Tick(float DeltaSeconds) override;

	// INLInteractable
	virtual void Interact(ANLPlayerCharacter* Player) override;
	virtual FText GetInteractPrompt(const ANLPlayerCharacter* Player) const override;
	virtual bool CanInteract(const ANLPlayerCharacter* Player) const override;

	// Tuşa bas (oyuncu el hareketi olmadan; test/Blueprint için)
	UFUNCTION(BlueprintCallable, Category = "NL|WallSwitch") void Press();
	UFUNCTION(BlueprintPure, Category = "NL|WallSwitch") ENLWallSwitchPhase GetPhase() const { return Phase; }
	const TArray<TObjectPtr<ANLRepelLamp>>& GetLamps() const { return Lamps; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Plate;
	// Tuşun eğilme ekseni (ortası); Rocker bunun çocuğu
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> RockerPivot;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Rocker;
	// Artının anahtara kolayca denk gelmesi için görünmez tıklama kutusu
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UBoxComponent> HitBox;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UNLPowerConsumerComponent> PowerConsumer;
	// Dalgalı duvarlarda (kütük vb.) anahtarın arkasındaki ahşap montaj tahtası; MountDepth = 0 ise gizli
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> MountBoard;
	// Montaj tahtasının duvara doğru kalınlığı (cm). Yerleştirme scripti duvarın çıkıntısına göre ayarlar.
	UPROPERTY(EditAnywhere, Category = "NL|WallSwitch", meta = (ClampMin = "0")) float MountDepth = 0.f;
	virtual void OnConstruction(const FTransform& Transform) override;
	void ApplyMount();

	// Yakılacak dış lambalar (duvarın arkasında). Boşsa duvarın arkasındaki en yakın lamba otomatik bulunur.
	UPROPERTY(EditInstanceOnly, Category = "NL|WallSwitch") TArray<TObjectPtr<ANLRepelLamp>> Lamps;
	// Otomatik bulma yarıçapı (cm)
	UPROPERTY(EditAnywhere, Category = "NL|WallSwitch") float AutoFindRadius = 800.f;

	// Tuş basıldıktan sonra ışığın yanmasına kadar (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float PressDelay = 0.35f;
	// Işığın yanık kalma süresi (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float LightDuration = 2.f;
	// Işık sönünce tuşun geri dönmesine kadar (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float ReleaseDelay = 0.15f;

	// Dış lambanın ortak hatta bindirdiği yük (0-1). Yalnız sıralı gecelerde.
	UPROPERTY(EditAnywhere, Category = "NL|WallSwitch") float LampLoad = 0.2f;

	// Tuşun basılı açısı (derece) ve hareket süreleri
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float PressedAngle = 9.f;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float PressTime = 0.06f;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float ReturnTime = 0.12f;
	// Oyuncunun eli anahtara uzanır (sn); 0 = el hareketi yok
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float HandActionDuration = 0.55f;

	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> ClickOnSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> ClickOffSound;

private:
	ENLWallSwitchPhase Phase = ENLWallSwitchPhase::Idle;
	float PhaseTimer = 0.f;
	float Angle = 0.f;        // şu anki eğim
	float TargetAngle = 0.f;
	bool bHandPending = false;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LedMID;

	void SetPhase(ENLWallSwitchPhase NewPhase, float Timer);
	void SetLed(float Intensity);
};
