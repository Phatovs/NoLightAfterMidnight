// NoLightAfterMidnight - Yakalanan (mocap) animasyonları doğrudan oynatan AnimInstance; AnimBP gerektirmez
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "UObject/ConstructorHelpers.h"
#include "NLClipAnimInstance.generated.h"

/** Kurucu fonksiyonda varsayılan animasyon: Content/Animasyonlar/Oyun (Scripts/nl_build_anims.py üretir). Yoksa alan boş kalır. */
#define NL_DEFAULT_ANIM(Prop, AssetName) \
	{ \
		static ConstructorHelpers::FObjectFinderOptional<UAnimSequence> NLAnimFinder(TEXT("/Game/Animasyonlar/Oyun/" AssetName "." AssetName)); \
		Prop = NLAnimFinder.Get(); \
	}

/**
 * Dört yönlü yürüme / koşma. Her klip TEK adımlık döngüdür ve sol ayak en öndeyken başlar;
 * böylece yön ya da hız değişirken klipler aynı fazda karışır.
 */
USTRUCT(BlueprintType)
struct FNLLocomotionSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> Idle;
	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> WalkFwd;
	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> WalkBwd;
	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> WalkLeft;
	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> WalkRight;
	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> RunFwd;
	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> RunBwd;
	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> RunLeft;
	UPROPERTY(EditAnywhere, Category = "Anim") TObjectPtr<UAnimSequence> RunRight;

	// Bir döngüde alınan yol (cm): ayaklar kaymasın diye oynatma hızı buna göre ayarlanır
	UPROPERTY(EditAnywhere, Category = "Anim") float WalkStride = 225.f;
	UPROPERTY(EditAnywhere, Category = "Anim") float RunStride = 354.f;
	// Bu hızdan sonra koşmaya karışır, ikincisinde tamamen koşar (cm/sn)
	UPROPERTY(EditAnywhere, Category = "Anim") float RunBlendStart = 310.f;
	UPROPERTY(EditAnywhere, Category = "Anim") float RunBlendEnd = 430.f;

	// Bu hızda durma pozu tamamen kaybolur (cm/sn). Yavaş canavarlarda düşük: yoksa adımlar kısalır, ayaklar kayar.
	UPROPERTY(EditAnywhere, Category = "Anim") float FullWalkSpeed = 90.f;

	bool IsValid() const { return Idle && WalkFwd; }
};

/** Üst üste binen tek seferlik ya da döngülü hareketler (ışık tepkisi, saldırı, kurcalama, yerden alma) */
USTRUCT()
struct FNLClipAction
{
	GENERATED_BODY()

	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Sequence;
	float Time = 0.f;
	float Rate = 1.f;
	float BlendIn = 0.2f;
	float BlendOut = 0.25f;
	float Weight = 0.f;
	bool bLoop = false;
	bool bHoldEnd = false;
	bool bStopping = false;
};

UCLASS(Transient, NotBlueprintable)
class NOLIGHTAFTERMIDNIGHT_API UNLClipAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Mesh'e bu AnimInstance'ı takar. Animasyonlar eksikse ya da iskelet uymuyorsa dokunmaz, nullptr döner (eski AnimBP kalır). */
	static UNLClipAnimInstance* Install(USkeletalMeshComponent* Mesh, const FNLLocomotionSet& Set);

	void SetLocomotion(const FNLLocomotionSet& Set) { Loco = Set; }

	/** Hareketi başlatır; öncekiler yumuşakça söner. bHoldEnd: bitince son pozda kalır (StopActions'a kadar). Oynama süresini (sn) döndürür, animasyon yoksa 0. */
	float PlayAction(UAnimSequence* Sequence, float Rate = 1.f, float BlendIn = 0.2f, float BlendOut = 0.25f, bool bLoop = false, bool bHoldEnd = false);
	void StopActions(float BlendOut = 0.25f);
	bool IsPlaying(const UAnimSequence* Sequence) const;
	// Adımın neresinde (0-1; 0 = sol ayak basar, 0.5 = sağ ayak basar)
	float GetPhase() const { return Phase; }
	// Hantal yürüyüş: ayak basınca öne yüklenir, sonra ağırlaşır. Hız bununla çarpılır (ortalaması yaklaşık 1).
	float GetHeavyPace() const;
	// Aktörü kod taşıyorsa (fizik yok) yürüme hızı buradan verilir (cm/sn). < 0: karakterin kendi hızı.
	void SetMoveSpeed(float Speed) { MoveSpeedOverride = Speed; }
	// Her ayak basışında çalan ağır adım sesi (konumlu)
	void SetStepSound(class USoundBase* Sound, float Volume = 1.f, float Pitch = 1.f);
	// Canavarın sesi kendi olduğu yerden gelsin: yönü duyulur, yaklaştıkça büyür
	static void MakeVoicePositional(class UAudioComponent* Audio);
	// Hareketlerin toplam etkisi (0 = sadece yürüme/bekleme)
	float GetActionWeight() const;

	struct FSample
	{
		const UAnimSequence* Sequence = nullptr;
		float Time = 0.f;
		float Weight = 0.f;
		bool bLoop = false;
	};
	const TArray<FSample>& GetSamples() const { return Samples; }

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

private:
	UPROPERTY(Transient) FNLLocomotionSet Loco;
	UPROPERTY(Transient) TArray<FNLClipAction> Actions;

	TArray<FSample> Samples;
	float Phase = 0.f;
	float IdleTime = 0.f;
	float MoveSpeedOverride = -1.f;
	float StepVolume = 1.f, StepPitch = 1.f;
	UPROPERTY(Transient) TObjectPtr<class USoundBase> StepSound;
	UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> StepAttenuation;
	float MoveAlpha = 0.f;
	float RunAlpha = 0.f;
	FVector2D MoveDir = FVector2D(1.f, 0.f);

	void AddSample(const UAnimSequence* Sequence, float Time, float Weight, bool bLoop);
};
