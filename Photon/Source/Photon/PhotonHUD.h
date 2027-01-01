// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "PhotonHUD.generated.h"

/**
 * HUD is intentionally thin: the root widget (created by the
 * PlayerController) owns all screens including the in-match HUD,
 * so menu/HUD transitions never need separate widget classes.
 */
UCLASS(BlueprintType)
class APhotonHUD : public AHUD
{
	GENERATED_BODY()
};
