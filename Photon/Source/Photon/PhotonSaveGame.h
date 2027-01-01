// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "PhotonTypes.h"
#include "PhotonSaveGame.generated.h"

/**
 * Local persistent profile. This is the offline source of truth; when the
 * backend is reachable the same fields are mirrored server-side (inventory
 * and progression are NEVER stored only in Redis / only locally in online play).
 */
UCLASS()
class UPhotonSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, Category = "Photon|Profile")
	FString DisplayName = TEXT("Player");

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Profile")
	FString DeviceId;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Profile")
	FString AccountToken;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Profile")
	int32 Level = 1;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Profile")
	int32 XP = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Profile")
	int32 Currency = 250; // "L-Bucks"-style soft currency, earned only by playing.

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Profile")
	FPhotonLoadout Loadout;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Inventory")
	TArray<FName> OwnedBlasters;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Inventory")
	TArray<FName> OwnedParts;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Stats")
	int32 MatchesPlayed = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Stats")
	int32 MatchesWon = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Stats")
	int32 TotalKills = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Stats")
	int32 BestSoloWave = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Stats")
	int32 BestSoloScore = 0;

	// Daily challenges (local mirror; backend validates claims when online).
	UPROPERTY(BlueprintReadWrite, Category = "Photon|Challenges")
	int32 DailyMatches = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Challenges")
	int32 DailyTags = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Challenges")
	int32 DailyBestWave = 0;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Challenges")
	FString DailyChallengeDate; // ISO date string (yyyy-mm-dd) the counters belong to.

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Settings")
	bool bHapticsEnabled = true;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Settings")
	bool bReduceFlashing = false; // Photosensitivity setting: dims muzzle flash / hit flashes.

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Settings")
	bool bOnboardingDone = false;
};
