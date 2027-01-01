// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhotonTypes.h"
#include "PhotonBlaster.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class USceneComponent;
class UMaterialInstanceDynamic;

/**
 * First-person AR blaster prop attached to the camera.
 * Meshes: imported production GLBs from /Game/Assets when available,
 * engine basic shapes as guaranteed-visible fallback. Attachment slots
 * toggle by loadout. Effects are pooled (beam, muzzle flash, impact)
 * to avoid per-shot allocations on mobile.
 */
UCLASS(BlueprintType, Blueprintable)
class APhotonBlaster : public AActor
{
	GENERATED_BODY()

public:
	APhotonBlaster();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster")
	TObjectPtr<UStaticMeshComponent> OpticMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster")
	TObjectPtr<UStaticMeshComponent> EmitterMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster")
	TObjectPtr<UStaticMeshComponent> GripMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster")
	TObjectPtr<UStaticMeshComponent> CellMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster")
	TObjectPtr<UStaticMeshComponent> CharmMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster|FX")
	TObjectPtr<UStaticMeshComponent> BeamMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster|FX")
	TObjectPtr<UStaticMeshComponent> MuzzleFlashMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster|FX")
	TObjectPtr<UStaticMeshComponent> ImpactMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster|FX")
	TObjectPtr<UPointLightComponent> MuzzleLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Blaster")
	TObjectPtr<USceneComponent> MuzzleSocket;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Blaster")
	FPhotonLoadout Loadout;

	UFUNCTION(BlueprintCallable, Category = "Photon|Blaster")
	void ApplyLoadout(const FPhotonLoadout& NewLoadout);

	UFUNCTION(BlueprintCallable, Category = "Photon|Blaster")
	void SetAccentColor(FLinearColor Color);

	UFUNCTION(BlueprintCallable, Category = "Photon|Blaster")
	FVector GetMuzzleWorldLocation() const;

	UFUNCTION(BlueprintCallable, Category = "Photon|Blaster|FX")
	void PlayFireEffects(const FVector& HitWorldLocation, bool bHit, bool bReduceFlashing);

	UFUNCTION(BlueprintCallable, Category = "Photon|Blaster|FX")
	void PlayHitMarkerEffects(const FVector& HitWorldLocation);

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void LoadSlotMesh(UStaticMeshComponent* Slot, const FString& AssetPath, const FString& FallbackShape);

	float RecoilAmount = 0.0f;
	float BeamTimeRemaining = 0.0f;
	float ImpactTimeRemaining = 0.0f;
	float FlashTimeRemaining = 0.0f;
	FVector BaseRelativeLocation;
	FLinearColor AccentColor = FLinearColor(0.0f, 0.85f, 1.0f, 1.0f);

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BeamMaterial;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FlashMaterial;
};
