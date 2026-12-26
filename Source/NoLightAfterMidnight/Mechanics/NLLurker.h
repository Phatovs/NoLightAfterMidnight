// NoLightAfterMidnight - Lurker: güvenlik kameralarının görüş köşelerinde beliren yaratık
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLLurker.generated.h"

class ANLSecurityDesk;
class ANLSecurityCamera;
class UStaticMeshComponent;
class USkeletalMeshComponent;
class UAnimationAsset;
class UAudioComponent;
class USoundBase;

UENUM(BlueprintType)
enum class ENLLurkerState : uint8
{
	Inactive,    // gece başlamadı / oyun bitti
	Waiting,     // bir sonraki belirmeyi bekliyor
	Present,     // bir kameranın görüş köşesinde duruyor
	Relocating,  // gözü yandı, yer değiştiriyor
	Attacking
};

/**
 * Bir kameranın görebildiği alanın köşesinde (ortadan PanLimit kadar yanda) belirir.
 * Oyuncu o kamerayı izlerken kamerayı ona çevirirse görüntü parazitlenir ve cızırtı duyulur.
 * Kamera ekranının ortasındaki nişangah gözüne denk gelince göz "yanar" (ekranda yanma efekti) ve yer değiştirir.
 * HitsToBanish kez yakılırsa kaçar; bir yerde TimePerLocation saniye kalırsa gelip saldırır.
 * Görünüş: yer tutucu siluet (StaticMesh). SkeletalBody'ye model verilirse siluet gizlenir; göz hedefi EyePoint.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLLurker : public AActor
{
	GENERATED_BODY()

public:
	ANLLurker();
	virtual void Tick(float DeltaSeconds) override;
	void DebugAttack() { StartAttack(); }

	UFUNCTION(BlueprintPure, Category = "NL|Lurker") ENLLurkerState GetState() const { return State; }
	UFUNCTION(BlueprintPure, Category = "NL|Lurker") int32 GetHits() const { return Hits; }
	// Şu an bulunduğu kameranın masadaki sırası (-1: yok)
	UFUNCTION(BlueprintPure, Category = "NL|Lurker") int32 GetCameraIndex() const { return CameraIndex; }
	UFUNCTION(BlueprintPure, Category = "NL|Lurker") float GetTimeLeft() const { return State == ENLLurkerState::Present ? AttackTimer : 0.f; }
	FVector GetEyeLocation() const;

	// Hemen belirir (test için). CamIndex < 0: rastgele kamera
	void AppearNow(int32 CamIndex = -1);
	// Tek gecelik oynanış (NLNightScript): kendiliğinden belirmez
	void SetScripted() { bScripted = true; bAllowOverlap = false; }
	// Gecenin sonunda: Boğulmuş kameradayken / Koşucu gelirken de belirir ve süresi işler
	void SetAllowOverlap(bool bAllow) { bAllowOverlap = bAllow; }
	void ScriptAppear(int32 InHits, float Seconds);
	bool IsScriptIdle() const { return State == ENLLurkerState::Inactive || (State == ENLLurkerState::Waiting && !bScriptPending); }
	// Test: bulunduğu yerde saldırıya kalan süre
	void DebugSetTimeLeft(float Seconds) { AttackTimer = Seconds; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> EyeLeft;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> EyeRight;
	// Gerçek model gelince: iskeletli gövde (verilirse yer tutucu siluet gizlenir)
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USkeletalMeshComponent> SkeletalBody;
	// Nişan alınacak nokta (iki gözün ortası)
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> EyePoint;
	// Kamera izlenirken cızırtı (2D, monitörden gelir gibi)
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UAudioComponent> StaticAudio;

	// Boşsa sahnedeki masa bulunur
	UPROPERTY(EditInstanceOnly, Category = "NL|Setup") TObjectPtr<ANLSecurityDesk> Desk;

	// --- Zamanlama ---
	// Gece başladıktan sonra ilk belirme (sn, rastgele aralık)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") FVector2D FirstAppearDelay = FVector2D(70.f, 110.f);
	// Kovulduktan sonra geri gelme (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") FVector2D ReturnDelay = FVector2D(100.f, 160.f);
	// Bir yerde bu kadar kalırsa saldırır (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float TimePerLocation = 25.f;
	// Gözü yandıktan sonra yeni yerde belirmesi (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float RelocateDelay = 1.2f;
	// Sadece oyuncu masadayken ilk kez belirir (masadan uzaktayken sürpriz ölüm olmasın)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") bool bAppearOnlyWhenSeated = true;
	// Aynı anda iki tehdit olmasın: Koşucu kovalarken, elektrik yokken, çocuk ağlarken / anne gelirken belirmez ve süresi durur;
	// Boğulmuş kameradayken yeni belirmez
	UPROPERTY(EditAnywhere, Category = "NL|Timing") bool bWaitForOtherThreats = true;
	// Oyuncu masada değilken süre bu değerin altına inmez: masaya dönünce en az bu kadar vakti olur (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Timing") float MinTimeAfterReturn = 12.f;

	// --- Kurallar ---
	UPROPERTY(EditAnywhere, Category = "NL|Rules", meta = (ClampMin = "1")) int32 HitsToBanish = 3;
	// Nişangah gözün bu kadar derece yakınındaysa nişan alınmış sayılır
	UPROPERTY(EditAnywhere, Category = "NL|Rules", meta = (ClampMin = "0.5")) float AimTolerance = 2.5f;
	// Nişangah gözde bu kadar kalınca göz yanar (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float AimHoldTime = 0.3f;
	// Köşe: kameranın orta yönünden PanLimit'in bu oranı kadar yanda belirir (1 = kamera ancak sonuna kadar dönünce ortalanır)
	UPROPERTY(EditAnywhere, Category = "NL|Rules") FVector2D CornerYawFraction = FVector2D(0.7f, 1.f);
	// Kameraya uzaklık sınırları (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Rules") FVector2D DistanceRange = FVector2D(500.f, 1100.f);
	// Görüntü parazitinin şiddeti: görüş kenarında / nişangahta (görüntü hiçbir zaman tamamen gitmez)
	UPROPERTY(EditAnywhere, Category = "NL|Rules", meta = (ClampMin = "0", ClampMax = "1")) float InterferenceAtEdge = 0.2f;
	UPROPERTY(EditAnywhere, Category = "NL|Rules", meta = (ClampMin = "0", ClampMax = "1")) float InterferenceAtCenter = 0.55f;
	// Göz yüksekliği (yer tutucu siluet için, cm)
	UPROPERTY(EditAnywhere, Category = "NL|Rules") float EyeHeight = 175.f;

	// --- Saldırı ---
	UPROPERTY(EditAnywhere, Category = "NL|Attack") float JumpscareDistance = 62.f;
	// Bakış sarsıntısı (derece) ve yüzün titremesi (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Attack") float JumpscareCameraShake = 2.5f;
	UPROPERTY(EditAnywhere, Category = "NL|Attack") float JumpscareTremble = 2.5f;
	UPROPERTY(EditAnywhere, Category = "NL|Attack") float JumpscareDuration = 1.4f;

	// --- Animasyon (iskeletli model gelince) ---
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimationAsset> IdleAnimation;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimationAsset> BurnAnimation;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimationAsset> AttackAnimation;

	// --- Sesler ---
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> StaticLoop;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> BurnSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> BanishSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> AttackSound;
	// Cızırtının en yüksek sesi (parazit 1 iken)
	UPROPERTY(EditAnywhere, Category = "NL|Audio") float StaticMaxVolume = 1.2f;

private:
	ENLLurkerState State = ENLLurkerState::Inactive;
	float StateTimer = 0.f;
	float AttackTimer = 0.f;
	float AimTimer = 0.f;
	float PitchSlack = 0.f;   // kamera dikeyde dönmediği için göz tam hizada değilse bu kadar tolerans eklenir
	int32 Hits = 0;
	bool bScripted = false;
	bool bScriptPending = false;
	bool bAllowOverlap = false;
	int32 CameraIndex = INDEX_NONE;
	bool bFirstAppearance = true;
	float JumpscareTimer = 0.f;
	FVector JumpscareCamLoc = FVector::ZeroVector;
	FRotator JumpscareCamRot = FRotator::ZeroRotator;

	void SetState(ENLLurkerState NewState, float Timer = 0.f);
	// Bütün kameraları dener (First'ten başlayarak); önce gözün kadraja sığdığı yerler, hiç yoksa kısmen görünenler
	bool PlaceAtAnyCamera(int32 First);
	bool IsOtherThreatActive() const;
	bool bHeldLogged = false;
	void ShowBody(bool bShow);
	bool PlaceAtCamera(int32 CamIndex, int32 Side, bool bAnyHeight = false);
	void TickPresent(float DeltaSeconds);
	void Burn();
	void StartAttack();
	ANLSecurityCamera* GetCamera() const;
	class ANLPlayerCharacter* GetPlayer() const;
	void PlayAnim(UAnimationAsset* Anim, bool bLoop);
};
