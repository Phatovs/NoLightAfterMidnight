// NoLightAfterMidnight - Ortak "yakalama" jumpscare'i (Boğulmuş ve Runner kullanır)
#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimSequence.h"

class AActor;
class APlayerController;
class USkeletalMeshComponent;
struct FNLBodyPoseInput;
class UNLClipAnimInstance;

/**
 * Yaratık oyuncunun kamerasının önüne ışınlanır (yüzü ekranın ortasında), kollarını iki yana açıp
 * kameranın iki yanını kavrar, yüzünü öne atar; tutarken eller titrer ve oyuncunun bakışı sarsılır.
 * Pozu NLBodyRigComponent'in giriş verisine yazar (montaj gerektirmez).
 */
struct NOLIGHTAFTERMIDNIGHT_API FNLJumpscareGrab
{
	float Distance = 55.f;           // yüz kameranın kaç cm önünde
	FName HeadBone = TEXT("head");
	float FaceCenterOffset = 10.f;   // kafa kemiği kafatasının dibinde; yüz ortası bu kadar yukarıda
	float FallbackHeadHeight = 75.f;
	float Lunge = 16.f;              // yakalayınca yüzün ne kadar daha yaklaştığı
	float FovPunch = 8.f;            // yakalarken görüş bu kadar derece daralır (yüz ekranı daha çok doldurur)
	float CameraShake = 1.6f;        // bakış sarsıntısı (derece)

	// Yaratığı kameranın önüne koyar. Oyuncunun bakışını yataya yakın düzeltir ki yüz tam karşıda olsun.
	void Begin(AActor* Creature, const USkeletalMeshComponent* RefMesh, APlayerController* InVictim);

	/**
	 * Begin'den hemen sonra: saldırıyı rastgele seçer (üst üste aynısı gelmez). Attacks doluysa yakalanan animasyonlardan biri,
	 * boşsa kodla verilen 4 saldırıdan biri (iki elle kavrama, alttan fırlama, yandan dalma, pençe). Süreyi (sn) döndürür.
	 */
	float Start(UNLClipAnimInstance* Clips, const TArray<TObjectPtr<UAnimSequence>>& Attacks, float Duration);
	// Kurucuda çağrılır: Content/Animasyonlar/Oyun içindeki saldırılar
	static void AddDefaultAttacks(TArray<TObjectPtr<UAnimSequence>>& Out);
	// Test: sıradaki saldırı (rastgele yerine)
	static inline int32 DebugNextAttack = INDEX_NONE;

	// Time: başlangıçtan beri geçen sn, T: 0-1 ilerleme
	void Update(AActor* Creature, float Time, float T, FNLBodyPoseInput& In);

	bool IsActive() const { return bActive; }
	// Yüz ekranın ortasındayken kafa kemiğinin dünyadaki yeri
	const FVector& GetHeadTarget() const { return HeadTarget; }
	const FVector& GetCameraLocation() const { return CamLoc; }
	void Stop();

	float LeapDistance = 60.f;       // animasyonlu saldırı bu kadar uzaktan başlayıp oyuncunun üstüne atılır (cm)

private:
	void UpdateClip(AActor* Creature, float Time, float T, FNLBodyPoseInput& In);
	int32 Style = 0;                 // kodla verilen saldırı (Attacks boşken)
	float SideSign = 1.f;
	bool bClip = false;
	bool bLook = false;              // takılı canavar modeli var mı
	TWeakObjectPtr<UNLClipAnimInstance> ClipAnim;
	bool bActive = false;
	TWeakObjectPtr<APlayerController> Victim;
	float BaseFov = 90.f;
	FVector CamLoc = FVector::ZeroVector;
	FVector StartLoc = FVector::ZeroVector;
	FVector HeadTarget = FVector::ZeroVector;
	TWeakObjectPtr<class UNLBodyRigComponent> HeldRig;
	TWeakObjectPtr<class UPointLightComponent> FaceLight;   // karanlıkta yüz seçilsin: kameranın altından soluk ışık
	FRotator BaseRot = FRotator::ZeroRotator;
};
