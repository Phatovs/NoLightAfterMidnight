// NoLightAfterMidnight - Sabotajcı: şalteri indiren / jeneratörü bozan görünür karakter
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "NLClipAnimInstance.h"
#include "NLSaboteur.generated.h"

class UNLBodyRigComponent;

/**
 * Şalter atma / jeneratör arıza zamanı gelince bu karakter görünür:
 *  1) oyuncunun görmediği bir yerde belirir, çömelerek sinsice hedefe yürür
 *  2) hedefi elleriyle kurcalar (alçak hedefte eğilir); arıza bu sırada olur
 *  3) doğrulup koşarak görüş dışına kaçar ve kaybolur
 * Sahneye konması gerekmez: ilk ihtiyaçta kendiliğinden oluşturulur.
 * Pozlar NLBodyRigComponent ile kodla verilir; GetMesh() görünmez sürücüdür (yürüme/koşu animasyonu).
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLSaboteur : public ACharacter
{
	GENERATED_BODY()

public:
	ANLSaboteur();
	virtual void Tick(float DeltaSeconds) override;

	// Gizli bekleyen sabotajcı (yoksa oluşturur)
	static ANLSaboteur* Preload(UWorld* World);
	/**
	 * Boştaki bir sabotajcıyı hedefe gönderir (yoksa oluşturur). Apply, kurcalama sırasında çağrılır.
	 * Sabotajcı gönderilemezse false döner; çağıran arızayı hemen uygulamalıdır.
	 */
	static bool RequestSabotage(UWorld* World, AActor* Target, TFunction<void()> Apply);

	bool IsBusy() const { return State != EState::Idle; }
	// Test için durum: 0 boşta, 1 sinsice yürüyor, 2 kurcalıyor, 3 kaçıyor
	int32 GetDebugState() const { return int32(State); }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UNLBodyRigComponent> BodyRig;

	// Sinsice yürüme ve kaçış hızları (oyuncu 280)
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float SneakSpeed = 95.f;
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float FleeSpeed = 210.f;
	// Hedefi kurcalama süresi; arıza bu sürenin sonuna doğru olur
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float TamperDuration = 5.5f;
	// Kurcalarken hedefe ne kadar yakın durur (gövde merkezinden elin değdiği noktaya, cm)
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float TamperReach = 42.f;
	// Hedeften bu aralıkta (cm), oyuncunun görmediği bir yerde belirir
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float SpawnMinDistance = 900.f;
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float SpawnMaxDistance = 1900.f;
	// Sinsice yürürken ne kadar çömelir (cm)
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float SneakCrouchDepth = 34.f;

	// Yakalanan animasyonlar: eğilerek yürüme (WalkFwd), koşarak kaçma (RunFwd), jeneratörü kurcalama.
	// Boş bırakılırsa eski, kodla verilen pozlar kullanılır.
	UPROPERTY(EditAnywhere, Category = "NL|Animation") FNLLocomotionSet Locomotion;
	UPROPERTY(EditAnywhere, Category = "NL|Animation") TObjectPtr<UAnimSequence> TamperAnimation;
	// Hedefe bu sürede ulaşamazsa arızayı yine de uygular ve kaybolur (oyun akışı bozulmasın)
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float GiveUpTime = 45.f;
	// Hedefe yürüyeceği yol (cm, dolambaçlar dahil) bundan uzun olmasın: yavaş yürüdüğü için varması çok sürerdi
	UPROPERTY(EditAnywhere, Category = "NL|Saboteur") float MaxSneakPath = 2600.f;

private:
	enum class EState : uint8 { Idle, Sneaking, Tampering, Fleeing };
	EState State = EState::Idle;
	float StateTime = 0.f;
	float BaseSpeed = 0.f;
	TWeakObjectPtr<AActor> Target;
	TFunction<void()> ApplyFn;
	bool bApplied = false;
	FVector ApproachPoint = FVector::ZeroVector;
	FVector HandPoint = FVector::ZeroVector;
	FVector FleePoint = FVector::ZeroVector;
	float Crouch = 0.f;
	float Hands = 0.f;
	UPROPERTY(Transient) TObjectPtr<UNLClipAnimInstance> Clips;
	bool bTamperClip = false;
	// Durma noktasından hedefe kalan son adımları yürürken geçen süre
	float StepInTime = 0.f;
	// Yolda takılınca kurtulma: son ilerlediği yer, ne zamandır yerinde saydığı, kaçıncı deneme
	FVector LastProgress = FVector::ZeroVector;
	float NoProgressTime = 0.f;
	int32 UnstickTries = 0;
	float SneakLimit = 45.f;
	// Kaçarken önce kulübeden, girdiği yerden geri çıkıyor
	bool bSteppingOut = false;
	void StartFleeRun();

	void Begin(AActor* InTarget, TFunction<void()> Apply);
	void EnterState(EState NewState);
	void Apply();
	void Vanish();
	void MoveTo(const FVector& Point, float Speed);
	bool FindHiddenNavPoint(const FVector& Around, float MinDist, float MaxDist, FVector& Out, int32 Tries = 40) const;
	bool FindApproachPoint(const AActor* InTarget, FVector& Out) const;
	// Dar yerler (depo kulübesi): hedefin görünen parçalarının çevresinde birkaç uzaklık dener
	bool FindApproachPointTight(const AActor* InTarget, FVector& Out) const;
};
