// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhotonRenderDirector.generated.h"

class UDirectionalLightComponent;
class UStaticMeshComponent;
class UPostProcessComponent;
class UMaterialInterface;

/**
 * AR look-dev director (rendering requirements 5, 8, 9-floor).
 *
 * - Drives a movable directional "virtual sun" from ARCore light estimation
 *   (ambient colour / intensity / colour temperature via UARBasicLightEstimate).
 *   The cross-platform AR light estimate exposes no directional vector, so the
 *   sun DIRECTION uses the documented fixed fallback (14 degree elevation) and
 *   only colour/intensity/temperature track the real estimate. Values are
 *   smoothed to avoid flicker when confidence drops.
 * - Configures exactly ONE shadow cascade with a capped shadow distance so
 *   drones cast soft shadows onto the AR floor while the blaster view model is
 *   excluded from shadow casting.
 * - Places a virtual arena floor on the first detected AR plane (screen-lower
 *   ray), with a non-AR fallback point for editor/desktop.
 *
 * Post-processing (bloom threshold, motion blur, ACES) is configured in
 * DefaultEngine.ini + the map PostProcessVolume; see RENDER_NOTES.md.
 */
UCLASS(BlueprintType, Blueprintable)
class APhotonRenderDirector : public AActor
{
	GENERATED_BODY()

public:
	APhotonRenderDirector();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Render")
	TObjectPtr<UDirectionalLightComponent> SunLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Arena")
	TObjectPtr<UStaticMeshComponent> ArenaFloor;

	/** Global (unbound) post settings: motion blur off, thresholded half-res bloom. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Render")
	TObjectPtr<UPostProcessComponent> PostProcess;

	/** Shadow distance cap (cm). Arena play radius ~3-4 m; 7 m covers it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Render")
	float ShadowDistanceCm = 700.0f;

	/** Fallback sun elevation above the horizon (degrees) when no directional estimate exists. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Render")
	float FallbackSunElevationDeg = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Arena")
	float ArenaFloorSizeCm = 420.0f;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void ConfigureSun();
	void UpdateLightEstimate(float DeltaSeconds);
	void TryPlaceFloor(float DeltaSeconds);

	bool bFloorPlaced = false;
	float FloorTraceTimer = 0.0f;

	// Smoothed light state.
	float SmoothIntensity = 3.0f;
	FLinearColor SmoothColor = FLinearColor(1.0f, 0.96f, 0.90f, 1.0f);
};
