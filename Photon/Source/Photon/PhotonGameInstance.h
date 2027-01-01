// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "PhotonTypes.h"
#include "PhotonGameInstance.generated.h"

class UPhotonSaveGame;
class UPhotonBackendClient;

/**
 * Owns the persistent profile (save game) and the backend client.
 * Progression math lives here so GameMode/UI share one XP curve.
 */
UCLASS(BlueprintType)
class UPhotonGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category = "Photon|Profile")
	TObjectPtr<UPhotonSaveGame> Save;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Backend")
	TObjectPtr<UPhotonBackendClient> Backend;

	virtual void Init() override;

	static int32 XPRequiredForLevel(int32 Level);
	static bool XPForLevel(int32 TotalXP, int32& OutLevel, int32& OutCurrentLevelXP, int32& OutXPToNext);

	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	void SaveNow();

	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	void ResetSave();

	/** Awards XP/currency, handles level-ups, returns levels gained. */
	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	int32 AwardProgress(int32 XPAmount, int32 CurrencyAmount);

	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	void EnsureDailyCountersFresh();

	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	FString GetDailySummaryText() const;

	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	bool IsDailyChallenge1Complete() const;

	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	bool IsDailyChallenge2Complete() const;

	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	bool IsDailyChallenge3Complete() const;

	UFUNCTION(BlueprintCallable, Category = "Photon|Profile")
	void ClaimDailyChallenge(int32 ChallengeIndex); // 1=matches 2=tags 3=wave; grants currency once per day per challenge (tracked in save via counters reset)

private:
	void LoadOrCreateSave();
	FString TodayString() const;
};
