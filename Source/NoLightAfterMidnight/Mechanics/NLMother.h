// NoLightAfterMidnight - Anne: çocuğu ağlatan oyuncuya evin dışından çığlıkla koşup gelen yaratık
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "NLClipAnimInstance.h"
#include "NLJumpscareGrab.h"
#include "NLMother.generated.h"

class UAudioComponent;
class USoundBase;
class UNLBodyRigComponent;
class ANLPlayerCharacter;
class UMaterialInterface;

/**
 * Anne olayı kaybedilince (süre doldu ya da oyuncu çocuğun dibine girdi) ANLMotherHouse onu çağırır:
 *  1) evin dışında, oyuncunun görmediği bir yerde belirir ve çığlık atar (her yerden duyulur)
 *  2) oyuncudan hızlı koşar (kaçılamaz), koşarken çığlığı sürer
 *  3) yetişince Boğulmuş / Koşucu ile aynı yakalama jumpscare'i: kameranın önüne atılır, iki eliyle kavrar
 * Sahneye konması gerekmez: ilk ihtiyaçta kendiliğinden oluşturulur.
 * Görünüş: uzun boylu, koyu Quinn mankeni (yer tutucu). GetMesh() görünmez sürücüdür (koşu animasyonu).
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLMother : public ACharacter
{
	GENERATED_BODY()

public:
	ANLMother();
	virtual void Tick(float DeltaSeconds) override;
	static constexpr float SkirtKneeOut = 28.f;   // dizler dışa: etek bacağı örter

	// Sahnedeki anneyi bulur, yoksa oluşturur
	static ANLMother* GetOrSpawn(UWorld* World);

	/**
	 * Saldırı: HouseCenter / HouseExtent dışındaki bir yerde belirir, çığlık atar ve Target'a koşar.
	 * Uygun yer bulunamazsa (NavMesh yok) çığlıktan kısa süre sonra doğrudan jumpscare yapar.
	 */
	void Attack(ANLPlayerCharacter* Target, const FVector& HouseCenter, const FVector& HouseExtent);
	/**
	 * Çocuğun jumpscare'i (oyuncu elinde ayıcık yokken çocuğun dibine girdi): koşma yok, çocuk boyunda ve
	 * normal renkte doğrudan kameranın önüne atılır. Oyun "Child" sebebiyle biter.
	 */
	void ScareAsChild(ANLPlayerCharacter* Target, const FVector& FloorLocation, float ChildScale);
	// Gizlenir ve haritanın altına iner
	void Vanish();
	// Test: sadece yakalama hareketi (öldürmez)
	void DebugGrab(APlayerController* Victim, bool bChild, float ChildScale);
	bool IsAttacking() const { return State != EState::Idle; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UNLBodyRigComponent> BodyRig;
	// Koşarken süren çığlık / ayak sesi (konumlu)
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UAudioComponent> RunAudio;

	// Yürüme / koşma: Content/Animasyonlar/Oyun (AnimBP yapay zekâ yürütürken koşuyu başlatmıyordu, ayakta kayıyordu)
	UPROPERTY(EditAnywhere, Category = "NL|Animation") FNLLocomotionSet Locomotion;
	UPROPERTY(Transient) TObjectPtr<UNLClipAnimInstance> Clips;
	// Yakalarken rastgele biri oynar (üst üste aynısı gelmez). Çocuk ve boş liste: kodla verilen 4 saldırı.
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TArray<TObjectPtr<UAnimSequence>> AttackAnimations;
	// Ağır ağır gelir (oyuncu yürürken 280); süre dolunca yine de yakalar
	UPROPERTY(EditAnywhere, Category = "NL|Mother") float RunSpeed = 200.f;
	// Çığlıktan sonra koşmaya başlama gecikmesi (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Mother") float ScreamToRunDelay = 0.9f;
	// Evin dışında, oyuncudan bu aralıkta (cm) belirir
	UPROPERTY(EditAnywhere, Category = "NL|Mother") float SpawnMinDistance = 700.f;
	UPROPERTY(EditAnywhere, Category = "NL|Mother") float SpawnMaxDistance = 1500.f;
	// Bu mesafede yakalar (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Mother") float KillRadius = 110.f;
	// Bu sürede yetişemezse (yol yok, sıkıştı) yine de yakalar (sn)
	UPROPERTY(EditAnywhere, Category = "NL|Mother") float MaxRunTime = 12.f;
	// Boy çarpanı (uzun, ürkütücü)
	UPROPERTY(EditAnywhere, Category = "NL|Mother") float HeightScale = 1.12f;

	// Yakalama jumpscare ayarları (Boğulmuş / Koşucu ile aynı hareket)
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float JumpscareDistance = 49.f;
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float JumpscareLunge = 20.f;
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float JumpscareCameraShake = 3.f;
	UPROPERTY(EditAnywhere, Category = "NL|Jumpscare") float JumpscareDuration = 1.6f;

	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> ScreamSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> RunLoopSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> KillSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> StepSound;
	// Çocuğun jumpscare çığlığı
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> ChildScreamSound;

private:
	enum class EState : uint8 { Idle, Screaming, Running, Grabbing };
	EState State = EState::Idle;
	float StateTime = 0.f;
	float RepathTimer = 0.f;
	bool bHasSpawnPoint = false;
	bool bAsChild = false;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> DefaultMaterials;   // çocuk görünüşü (sürücünün renkleri)
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> DarkMaterial;
	TWeakObjectPtr<ANLPlayerCharacter> Target;
	FNLJumpscareGrab Grab;

	bool FindOutsidePoint(const ANLPlayerCharacter* Player, const FVector& HouseCenter, const FVector& HouseExtent, FVector& Out) const;
	void StartGrab();
	void BeginGrab(APlayerController* Victim);
	// Anne (uzun, koyu) ya da çocuk (küçük, normal renk) görünüşü
	void SetLook(bool bChild, float Scale);
};
