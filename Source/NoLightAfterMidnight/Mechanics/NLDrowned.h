// NoLightAfterMidnight - Drowned (Boğulmuş): görsel/animasyon/ses tarafı
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "NLJumpscareGrab.h"
#include "NLClipAnimInstance.h"
#include "NLDrowned.generated.h"

class UAnimMontage;
class UAnimSequenceBase;
class USoundBase;
class UAudioComponent;
class UNLBodyRigComponent;

/**
 * Drowned'ın kendisi sadece "oyuncu"dur: belirir, elini yüzüne kapatır, kaçar, saldırır.
 * Ne zaman ne yapacağına ANLDrownedDirector karar verir.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLDrowned : public ACharacter
{
	GENERATED_BODY()

public:
	ANLDrowned();
	virtual void Tick(float DeltaSeconds) override;

	// Kameranın spawn noktasında belirir (ışınlanma; yol bulunamazsa yedek)
	void AppearAt(const FTransform& SpawnTransform);

	// Kameranın önüne koşarak gelir: her kameranın sabit hattı (noktanın ApproachDistance gerisinden, kameraya doğru). Yol yoksa ışınlanır.
	void ApproachTo(const FTransform& SpawnTransform, const class ANLSecurityCamera* Camera = nullptr);
	bool HasArrived() const { return bShown && !bRunning && bArrived; }
	bool IsRunning() const { return bRunning; }
	// Geldiği hattan geri koşar, hattın sonunda (ya da süre dolunca) kaybolur
	void RunOffAndVanish();
	// Işık tutan oyuncuya döner (el feneriyle kovalanınca)
	void FaceTowards(const FVector& Location);

	// Işık yedi: ellerini yüzüne kapatır (kamera flaşında CameraFlashReactions'tan rastgele biri). Süreyi döndürür.
	// Beklerken yüzünü bu noktaya (güvenlik kamerası) çevirir
	// Bakış hareketi yapmaz, kolları sarkık durur (fragman)
	bool bStandStill = false;
	void SetLookTarget(const FVector& Point) { bHasLookTarget = true; LookTarget = Point; }
	// Test: sıradaki kamera ışığı tepkisi (rastgele yerine)
	int32 DebugNextReaction = INDEX_NONE;
	void SetWatchCamera(const class ANLSecurityCamera* Camera);
	float PlayCoverFace(bool bCameraFlash = false);

	// Kaçış animasyonu. Süreyi döndürür.
	float PlayFlee();

	// Gizlenir (başka kameraya geçerken / haritadan ayrılırken)
	void Vanish();

	// Işık tutulmadı: oyuncunun kamerasının önüne ışınlanıp saldırır
	float PerformJumpscare(APlayerController* Victim);

	bool IsShown() const { return bShown; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UAudioComponent> BreathAudio;
	// Görünen gövde: montaj yokken pozlar (yüz siperi, kaçış, saldırı) kodla verilir. GetMesh() görünmez sürücüdür.
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UNLBodyRigComponent> BodyRig;

	// Işık yiyince geriye eğilme (derece) ve kaçarken uzaklaşma mesafesi (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float FlinchLeanBack = 22.f;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float FleeDistance = 115.f;
	// Kaçarken oynayan koşu animasyonu (montaj yoksa). Arkasında duvar varsa mesafe kısalır.
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimSequenceBase> FleeRunAnimation;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float FleeRunPlayRate = 0.7f;
	// Kameraya koşarak gelme: hattın uzunluğu (cm) ve koşu hızı (cm/sn). Kaçarken de aynı hızla geri koşar.
	UPROPERTY(EditAnywhere, Category = "NL|Movement") float ApproachDistance = 1000.f;
	UPROPERTY(EditAnywhere, Category = "NL|Movement") float RunSpeed = 145.f;   // yavaş ve hantal
	// Kaçarken en fazla bu kadar koşar, sonra kaybolur (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Movement") float RunOffMaxTime = 20.f;
	// Jumpscare: yakaladıktan sonra yüzün kameraya ne kadar daha yaklaştığı (cm) ve bakışın sarsılma şiddeti (derece)
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float JumpscareLunge = 19.f;
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float JumpscareCameraShake = 2.5f;

	// Yakalanan animasyonlar (montaj atanmamışsa bunlar oynar; boşsa kodla verilen pozlar)
	UPROPERTY(EditAnywhere, Category = "NL|Animation") FNLLocomotionSet Locomotion;
	// Kameranın önünde beklerken (döngü), fener/lamba ışığı yiyince, kamera flaşı yiyince, saldırırken
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimSequence> ThreatAnimation;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimSequence> CoverFaceAnimation;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimSequence> FlashHitAnimation;
	// Saldırırken rastgele biri oynar (üst üste aynısı gelmez). Boşsa kodla verilen saldırılar.
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TArray<TObjectPtr<UAnimSequence>> AttackAnimations;
	// Kamera ışığı patlayınca bunlardan biri rastgele oynar (üst üste aynısı gelmez). Boşsa CoverFaceAnimation.
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TArray<TObjectPtr<UAnimSequence>> CameraFlashReactions;
	// Kameranın önünde beklerken sırayla, rastgele oynayan bakışlar (döngü). Boşsa ThreatAnimation.
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TArray<TObjectPtr<UAnimSequence>> CameraLooks;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float CoverFacePlayRate = 0.8f;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float FlashHitPlayRate = 0.55f;
	// Kameranın önündeki bakışların oynatma hızı (1 = çekimdeki gibi)
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float CameraLookPlayRate = 0.5f;

	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimMontage> AppearMontage;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimMontage> CoverFaceMontage;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimMontage> FleeMontage;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimMontage> JumpscareMontage;

	// Montaj atanmamışsa kullanılacak süreler
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float FallbackCoverFaceDuration = 1.2f;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float FallbackFleeDuration = 2.8f;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") float FallbackJumpscareDuration = 1.5f;

	// Jumpscare'de yüz kameranın kaç cm önünde olur
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float JumpscareDistance = 50.f;
	// Yüzü kameranın tam karşısına getirmek için kullanılan kemik (UE mankeninde "head")
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") FName HeadBoneName = TEXT("head");
	// Kafa kemiği kafatasının dibindedir; yüzün ortası ekranın ortasına gelsin diye kemik bu kadar aşağıda tutulur
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float FaceCenterOffset = 10.f;
	// Kemik bulunamazsa kapsül merkezinden kafaya olan yükseklik
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float FallbackHeadHeight = 75.f;

	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> BreathLoopSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> AppearSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> ScreechSound;   // ışık yiyince
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> JumpscareSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> StepSound;

private:
	bool bShown = false;
	float LookTimer = 0.f;
	TWeakObjectPtr<UAnimSequence> LastLook, LastReaction;
	bool bHasLookTarget = false;
	FVector LookTarget = FVector::ZeroVector;
	float LookAlpha = 0.f;
	static UAnimSequence* PickRandom(const TArray<TObjectPtr<UAnimSequence>>& From, TWeakObjectPtr<UAnimSequence>& Last);
	// Hat üzerinde koşma
	bool bRunning = false;
	bool bArrived = false;
	bool bRunOff = false;
	float RunTimer = 0.f;
	TArray<FVector> RunPath;
	int32 RunIndex = 0;
	FRotator ArriveRotation = FRotator::ZeroRotator;
	FVector RouteStart = FVector::ZeroVector;   // hattın başı (kaçarken buraya döner)
	bool FindRoute(const FVector& From, const FVector& To, TArray<FVector>& OutPoints) const;
	void StartRun(const TArray<FVector>& Points, bool bOff);
	void UpdateRun(float DeltaSeconds);

	// Kodla verilen pozlar (montaj atanmamışsa)
	enum class EPose : uint8 { None, CoverFace, FlashHit, Flee, Jumpscare };
	EPose Pose = EPose::None;
	float PoseTimer = 0.f;
	float PoseDuration = 1.f;
	TWeakObjectPtr<const class ANLSecurityCamera> WatchCamera;
	// Görüntünün dışından başlayıp Spot'a kameranın en çok gördüğü yerden gelen yol
	bool FindSeenRoute(const FVector& Spot, const FVector& Back, const ANLSecurityCamera* Camera, TArray<FVector>& Points) const;
	FVector FleeStart = FVector::ZeroVector;
	FRotator FleeStartRot = FRotator::ZeroRotator;
	// Işık yiyince savrulduğu yer ve yön: kaçış oradan başlar, eski yerine geri kaymaz
	FVector FleeDrift = FVector::ZeroVector;
	float FleeClipYaw = 0.f;
	float FleeLastMove = 0.f;
	float FleeWalkSpeed = 0.f;
	bool bFleeHandsUp = false;
	static constexpr float FleeBlend = 1.2f;
	float FleeMaxDistance = 0.f;
	bool bRunAnimPlaying = false;
	void StopRunAnimation();
	FNLJumpscareGrab Grab;
	UPROPERTY(Transient) TObjectPtr<UNLClipAnimInstance> Clips;
	bool PlayRun(float Rate);
	void PlayThreat();
	void StartPose(EPose NewPose, float Duration);
	void UpdatePose(float DeltaSeconds);
	float PlayMontageSafe(UAnimMontage* Montage, float Fallback);
};
