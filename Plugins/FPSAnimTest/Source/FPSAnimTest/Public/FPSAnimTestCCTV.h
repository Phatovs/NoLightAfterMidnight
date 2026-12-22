#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPSAnimTestCCTV.generated.h"

class USceneCaptureComponent2D;
class USpotLightComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UTextureRenderTarget2D;

/**
 * Security camera for the mini demo: a SceneCapture2D into a small render target (only the camera on screen captures)
 * and a defense flood light ("savunma projektoru") that can be switched from the CCTV interface.
 * Actor transform = camera position / view direction. The light has its own aim (LightAim component).
 */
UCLASS(Blueprintable)
class FPSANIMTEST_API AFPSAnimTestCCTVCamera : public AActor
{
	GENERATED_BODY()
public:
	AFPSAnimTestCCTVCamera();
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Housing;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneCaptureComponent2D> Capture;
	/** Defense light: place / aim this component in the level (relative to the camera). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USceneComponent> LightAim;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UStaticMeshComponent> LightBody;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USpotLightComponent> DefenseLight;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<UPointLightComponent> RecLed;
	/** Dim night illuminator so the camera area stays readable on the monitor (always on, no shadows). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components") TObjectPtr<USpotLightComponent> NightIlluminator;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV") FString CameraName = TEXT("CAM 01");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV") int32 CameraIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV") float CaptureFOV = 78.f;
	/** Effective range / half angle of the defense light for the Drowned reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV") float LightRange = 2600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV") float LightHalfAngle = 24.f;

	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> RenderTarget;

	void SetViewed(bool bOn);
	UFUNCTION(BlueprintCallable, Category = "CCTV") void SetDefenseLight(bool bOn);
	bool IsDefenseLightOn() const { return bLightOn; }
	/** True when the point is inside the light cone, in range and not blocked. */
	bool IsInLight(const FVector& P) const;
	float LightOnTime() const;
	bool IsViewed() const { return bViewed; }
	/** True when the point is inside this camera's picture (FOV, range, not blocked). */
	bool CanSee(const FVector& P) const;

private:
	bool bLightOn = false;
	bool bViewed = false;
	double LightOnSince = 0.0;
};
