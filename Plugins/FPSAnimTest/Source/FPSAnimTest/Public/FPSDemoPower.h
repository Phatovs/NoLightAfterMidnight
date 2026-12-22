#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPSDemoPower.generated.h"

class ULightComponent;
class UPointLightComponent;

/**
 * Mini demo generator power: fuel slowly burns, the generator breaks down now and then. Without power every light
 * on an actor tagged "Powered" goes out (with a short flicker), the CCTV shows no signal and the defense light /
 * flashlight charger do not work. Repair_Success repairs, Fuel_Pour_End adds fuel. Deliberately tiny.
 */
UCLASS(Blueprintable)
class FPSANIMTEST_API AFPSDemoPower : public AActor
{
	GENERATED_BODY()
public:
	AFPSDemoPower();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneComponent> Root;
	/** Small status lamp on the generator panel: green running, red off (not powered by the generator itself). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UPointLightComponent> StatusLamp;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power") float Fuel = 70.f;            // percent
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power") float FuelPerMinute = 6.f;    // ~11 min from 70 %
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power") float FuelPerPour = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power") float FirstBreakdown = 150.f; // seconds
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power") FVector2D BreakdownInterval = FVector2D(150.f, 260.f);

	static AFPSDemoPower* Get(const UObject* WorldContext);
	bool HasPower() const { return !bBroken && Fuel > 0.f; }
	bool IsBroken() const { return bBroken; }
	UFUNCTION(BlueprintCallable, Category = "Power") void Repair();
	UFUNCTION(BlueprintCallable, Category = "Power") void AddFuel(float Amount);
	UFUNCTION(BlueprintCallable, Category = "Power") void Break();
	FString StatusText() const;

private:
	void ApplyPower(bool bOn);
	struct FLightEntry { TWeakObjectPtr<ULightComponent> Light; bool bWasVisible; };
	TArray<FLightEntry> Lights;
	bool bBroken = false;
	bool bPowered = true;
	float NextBreak = 0.f;
	float FlickerT = 0.f;      // > 0 while the lights flicker before going out
};
