// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PhotonTypes.h"
#include "PhotonGameMode.generated.h"

class APhotonDrone;
class APhotonARPawn;
class UPhotonGameInstance;

/**
 * Match director for all modes.
 * Solo: wave-based drone survival (boss every 5th wave).
 * FFA (max 4) / Teams (max 6, 3v3): lobby -> ready -> countdown -> timed
 * match. Remote players come from the Rust backend room state when online;
 * otherwise clearly-labelled local bot opponents fill the lobby so the
 * mode is fully playable offline (practice). The local player's shots are
 * validated here (fire-rate + energy) and submitted to the server, which
 * recomputes authoritative score.
 */
UCLASS(BlueprintType, Blueprintable)
class APhotonGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APhotonGameMode();

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Match")
	EPhotonMatchState State = EPhotonMatchState::Menu;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Match")
	EPhotonMatchMode Mode = EPhotonMatchMode::Solo;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Match")
	TArray<FPhotonLobbyPlayer> LobbyPlayers;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Match")
	FString RoomCodeDisplay;

	UPROPERTY(BlueprintReadWrite, Category = "Photon|Match")
	FString TrackingStatusText = TEXT("AR not started");

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Player")
	float PlayerHealth = 100.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Player")
	float PlayerShield = 50.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Player")
	float PlayerEnergy = 100.0f; // 0..100, one shot = 2 energy.

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Player")
	int32 PlayerScore = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Player")
	int32 PlayerKills = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Player")
	int32 PlayerDeaths = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Match")
	float MatchTimeRemaining = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Match")
	float CountdownRemaining = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Solo")
	int32 WaveNumber = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Solo")
	int32 DronesAlive = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Solo")
	int32 DronesRemainingToSpawn = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|FX")
	float HitmarkerFlashTimer = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|FX")
	float DamageFlashTimer = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Results")
	bool bLocalPlayerWon = false;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Results")
	int32 LastAwardedXP = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Results")
	int32 LastAwardedCurrency = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Results")
	int32 LastLevelsGained = 0;

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void StartSoloMatch();

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void CreateMultiplayerMatch(EPhotonMatchMode InMode);

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void JoinMultiplayerByCode(const FString& Code);

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void ToggleLocalReady();

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void SetLocalTeam(int32 TeamIndex);

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void HostStartMatch();

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void PauseMatch();

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void ResumeMatch();

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void QuitToMenu();

	/** Ends an active Solo run now (awards partial progress, shows results). No-op outside Solo. */
	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	void EndSoloRun();

	/** Returns true if a shot was fired (energy/rate validated). Does the trace + FX. */
	UFUNCTION(BlueprintCallable, Category = "Photon|Combat")
	bool TryFireShot();

	UFUNCTION(BlueprintCallable, Category = "Photon|Combat")
	void DamagePlayer(float Damage);

	UFUNCTION(BlueprintCallable, Category = "Photon|Combat")
	void HandleDroneKilled(APhotonDrone* Drone, int32 ScoreValue);

	UFUNCTION(BlueprintCallable, Category = "Photon|Combat")
	void HandleDroneAttack(APhotonDrone* Drone, float Damage);

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	FString GetLobbySummaryText() const;

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	FString GetResultsSummaryText() const;

	UFUNCTION(BlueprintCallable, Category = "Photon|Match")
	UPhotonGameInstance* GetPhotonInstance() const;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void ResetPlayerVitals();
	void EnterCountdown();
	void EnterPlaying();
	void EndMatch(bool bWon);
	void StartNextWave();
	void TickSoloSpawning(float DeltaSeconds);
	void TickMultiplayerBots(float DeltaSeconds);
	void TickShieldRegen(float DeltaSeconds);
	void PollBackendRoom();
	void ApplyBackendRoomJson(const FString& Json);
	void RebuildLocalLobby(int32 TargetPlayers, bool bFillBots);
	int32 TargetPlayerCount() const;
	FVector GetArenaSpawnPoint(int32 SeedOffset) const;
	void SpawnDrone(EPhotonDroneType Type, const FVector& AnchorPoint);
	float DifficultyScaleForWave(int32 Wave) const;

	float LastShotTime = -10.0f;
	float TimeSinceDamage = 10.0f;
	float RespawnTimer = 0.0f;
	float SpawnTimer = 0.0f;
	float WaveIntermissionTimer = 0.0f;
	float BotScoreTimer = 0.0f;
	float BackendPollTimer = 0.0f;
	bool bWaveInProgress = false;
	bool bBossWave = false;
	TArray<EPhotonDroneType> WaveQueue;
	int32 WaveQueueIndex = 0;
};
