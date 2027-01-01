// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "PhotonTypes.generated.h"

UENUM(BlueprintType)
enum class EPhotonMatchMode : uint8
{
	Solo UMETA(DisplayName = "Solo"),
	FreeForAll UMETA(DisplayName = "Free For All"),
	Teams UMETA(DisplayName = "Teams")
};

UENUM(BlueprintType)
enum class EPhotonMatchState : uint8
{
	Menu,
	Lobby,
	Countdown,
	Playing,
	Paused,
	Results
};

UENUM(BlueprintType)
enum class EPhotonDroneType : uint8
{
	Scout,
	Striker,
	Bulwark,
	BossWarden
};

/** Player's equipped blaster build. Persisted in save game + synced to backend inventory. */
USTRUCT(BlueprintType)
struct FPhotonLoadout
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Loadout")
	FName BlasterId = FName(TEXT("BlasterMain"));

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Loadout")
	FName OpticId = FName(TEXT("OpticStandard"));

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Loadout")
	FName EmitterId = FName(TEXT("EmitterStandard"));

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Loadout")
	FName GripId = FName(TEXT("GripStandard"));

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Loadout")
	FName CellId = FName(TEXT("CellStandard"));

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Loadout")
	FName SkinId = FName(TEXT("SkinGunmetal"));

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Loadout")
	FName CharmId = FName(TEXT("None"));

	/** Team / cosmetic accent tint applied to AccentEmissive parts. */
	UPROPERTY(BlueprintReadWrite, Category = "Photon|Loadout")
	FLinearColor AccentColor = FLinearColor(0.0f, 0.85f, 1.0f, 1.0f);
};

/** One participant as shown in lobby + scoreboard. Mirrored from backend room state when online. */
USTRUCT(BlueprintType)
struct FPhotonLobbyPlayer
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Lobby")
	FString PlayerId;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Lobby")
	FString DisplayName;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Lobby")
	int32 TeamIndex = 0; // Teams mode: 0 = Alpha, 1 = Bravo. FFA: unused.

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Lobby")
	bool bReady = false;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Lobby")
	bool bIsLocal = false;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Lobby")
	int32 Score = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Lobby")
	int32 Kills = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Lobby")
	int32 Deaths = 0;
};
