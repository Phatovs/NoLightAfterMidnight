// NoLightAfterMidnight - Anne olayı: çocuğun kaybolan oyuncak ayıları (E ile ele alınır, çocuğa verilir)
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NLInteractable.h"
#include "NLTeddyBear.generated.h"

class UStaticMeshComponent;
class USceneComponent;
class USoundBase;
class ANLMotherHouse;
class UStaticMesh;

/**
 * Anne olayında evin bir köşesine saklanır (ANLMotherHouse yerleştirir, ayıcıklar sırayla çıkar).
 * Oyuncu E'ye basınca ayıcık eline alınır (kaybolmaz, ekranın sol altında tutulur).
 * Elindeyken çocuğa E basınca çocuğa verilir ve çocuğun önüne oturtulur.
 * Görünüş: yer tutucu (küreler). Model gelince Mesh'e verilirse yer tutucu gizlenir.
 */
UCLASS()
class NOLIGHTAFTERMIDNIGHT_API ANLTeddyBear : public AActor, public INLInteractable
{
	GENERATED_BODY()

public:
	ANLTeddyBear();

	virtual void Interact(ANLPlayerCharacter* Player) override;
	virtual FText GetInteractPrompt(const ANLPlayerCharacter* Player) const override;
	virtual bool CanInteract(const ANLPlayerCharacter* Player) const override;

	// Ev, ayıcığı yerleştirir / gizler
	void PlaceAt(const FVector& FloorLocation, float Yaw);
	// Çekmece / dolap içine sakla: Parent'a bağlanır, onunla birlikte kayar. Container açılana kadar alınamaz.
	void PlaceInside(AActor* InContainer, USceneComponent* Parent, const FVector& LocalOffset, const FRotator& LocalRotation);
	void Hide();
	// Yer tutucu yerine bu model görünür (Yaw: modelin yüzünü +X'e çeviren açı)
	void SetModel(UStaticMesh* Model, float Yaw);
	// Oyuncunun eline al: kameraya bağlanır (HeldOffset / HeldRotation / HeldScale)
	void AttachToHolder(USceneComponent* Camera);
	// Çocuğa verildi: çocuğun önüne, yere oturtulur
	void GiveTo(const FVector& FloorLocation, float Yaw);
	bool IsPlaced() const { return Phase == EPhase::Placed; }
	bool IsHeld() const { return Phase == EPhase::Held; }
	bool IsGiven() const { return Phase == EPhase::Given; }
	void SetHouse(ANLMotherHouse* InHouse) { House = InHouse; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<USceneComponent> Root;
	// Gerçek model gelince buraya (verilirse yer tutucu küreler gizlenir)
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> EarLeft;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> EarRight;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> Muzzle;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> ArmLeft;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> ArmRight;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> LegLeft;
	UPROPERTY(VisibleAnywhere, Category = "NL|Components") TObjectPtr<UStaticMeshComponent> LegRight;

	UPROPERTY(EditAnywhere, Category = "NL|Teddy") FLinearColor FurColor = FLinearColor(0.16f, 0.085f, 0.04f);
	// Eldeyken kameraya göre yeri (ileri, sağ, yukarı), açısı ve boyutu
	UPROPERTY(EditAnywhere, Category = "NL|Teddy") FVector HeldOffset = FVector(42.f, -19.f, -24.f);
	UPROPERTY(EditAnywhere, Category = "NL|Teddy") FRotator HeldRotation = FRotator(8.f, 155.f, 0.f);
	UPROPERTY(EditAnywhere, Category = "NL|Teddy") float HeldScale = 0.75f;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> PickupSound;
	UPROPERTY(EditAnywhere, Category = "NL|Audio") TObjectPtr<USoundBase> GiveSound;

private:
	enum class EPhase : uint8 { Hidden, Placed, Held, Given };
	EPhase Phase = EPhase::Hidden;
	void ApplyLook();
	void SetPartsCollision(bool bOn);
	void Detach();
	TWeakObjectPtr<ANLMotherHouse> House;
	TWeakObjectPtr<AActor> Container;
	TArray<UStaticMeshComponent*> PlaceholderParts() const;
};
