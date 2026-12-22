#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPSAnimTestProps.generated.h"

class UStaticMeshComponent;
class USpotLightComponent;
class UTextRenderComponent;
class UArrowComponent;

/** Placeholder flashlight. Origin = grip centre, +X = beam direction. */
UCLASS(Blueprintable)
class FPSANIMTEST_API AFPSAnimTestFlashlight : public AActor
{
	GENERATED_BODY()
public:
	AFPSAnimTestFlashlight();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Head;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USpotLightComponent> Beam;
	UFUNCTION(BlueprintCallable, Category = "Flashlight") void SetLightOn(bool bOn);
};

/** Placeholder jerry can. Origin = bottom centre, +X = forward (spout end), handle on top at Z=41. */
UCLASS(Blueprintable)
class FPSANIMTEST_API AFPSAnimTestFuelCan : public AActor
{
	GENERATED_BODY()
public:
	AFPSAnimTestFuelCan();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Handle;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Spout;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UTextRenderComponent> Label;
	void SetCarried(bool bInCarried);
	bool bCarried = false;
};

UENUM(BlueprintType)
enum class EFPSStationType : uint8
{
	Chair,
	Flashlight,
	Generator,
	FuelFill,
	Door,
	Charger
};

/**
 * Interaction point. The actor transform is the stand point: where the character's feet/root go,
 * facing +X. Props of the station are separate actors placed around it.
 */
UCLASS(Blueprintable)
class FPSANIMTEST_API AFPSAnimTestStation : public AActor
{
	GENERATED_BODY()
public:
	AFPSAnimTestStation();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station") EFPSStationType Type = EFPSStationType::Chair;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station") float InteractRadius = 140.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UArrowComponent> Arrow;
};
