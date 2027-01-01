// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PhotonPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
class UPhotonRootWidget;

/**
 * Enhanced Input setup created in code (no .uasset input assets needed):
 * Fire (LMB/Space/Gamepad RT + on-screen FIRE button), Pause (Esc/P),
 * Fallback look (mouse delta while RMB held, desktop/editor only —
 * on device the AR camera pose drives aim).
 */
UCLASS(BlueprintType, Blueprintable)
class APhotonPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category = "Photon|Input")
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Input")
	TObjectPtr<UInputAction> PauseAction;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|UI")
	TObjectPtr<UPhotonRootWidget> RootWidget;

	UFUNCTION(BlueprintCallable, Category = "Photon|Combat")
	void RequestFire();

	UFUNCTION(BlueprintCallable, Category = "Photon|Input")
	void TogglePause();

	virtual void SetupInputComponent() override;

protected:
	virtual void BeginPlay() override;

private:
	void OnFireStarted(const struct FInputActionValue& Value);
	void OnPauseStarted(const struct FInputActionValue& Value);
	void OnLook(const struct FInputActionValue& Value);

	UPROPERTY()
	TObjectPtr<UInputMappingContext> MappingContext;
};
