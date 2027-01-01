// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PhotonARPawn.generated.h"

class UCameraComponent;
class APhotonBlaster;
struct FPhotonLoadout;

/**
 * Handheld-AR pawn. On ARCore/ARKit devices the camera component is driven
 * by the AR session (started here). On unsupported devices / in the editor
 * a touch-drag fallback look is used so gameplay stays testable — the UI
 * states tracking status honestly instead of pretending AR works.
 */
UCLASS(BlueprintType, Blueprintable)
class APhotonARPawn : public APawn
{
	GENERATED_BODY()

public:
	APhotonARPawn();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|AR")
	TObjectPtr<UCameraComponent> CameraComponent;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|AR")
	TObjectPtr<APhotonBlaster> Blaster;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|AR")
	bool bARSessionActive = false;

	UFUNCTION(BlueprintCallable, Category = "Photon|AR")
	APhotonBlaster* GetBlaster() const { return Blaster; }

	UFUNCTION(BlueprintCallable, Category = "Photon|AR")
	void ApplyLoadout(const FPhotonLoadout& Loadout);

	/** Fallback look used only when AR tracking is unavailable (editor/desktop). */
	UFUNCTION(BlueprintCallable, Category = "Photon|AR")
	void ApplyFallbackLook(float DeltaYawDegrees, float DeltaPitchDegrees);

	/** Armory preview: move blaster to a centered inspection pose / back to hip pose. */
	UFUNCTION(BlueprintCallable, Category = "Photon|AR")
	void SetBlasterPreviewPose(bool bPreview);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void StartARSessionIfPossible();

	UFUNCTION()
	void HandleCameraPermissionGranted(const TArray<FString>& Permissions, const TArray<bool>& GrantResults);

	float FallbackYaw = 0.0f;
	float FallbackPitch = 0.0f;
};
