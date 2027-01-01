// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "PhotonTypes.h"
#include "PhotonBackendClient.generated.h"

DECLARE_DELEGATE_TwoParams(FOnBackendResponse, bool, const FString&);

/**
 * REST client for the Rust backend (Axum/PostgreSQL/Redis).
 * Transport note: match events are submitted over REST with server-side
 * validation (membership, match window, rate limits). Live room presence
 * uses polling of the room endpoint — a WebSocket client transport can be
 * dropped in behind this same interface without touching gameplay code.
 * The game remains fully playable offline (Solo + local lobby vs bots);
 * online calls simply failsoft and the UI reports connection state honestly.
 */
UCLASS(BlueprintType)
class UPhotonBackendClient : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadWrite, Category = "Photon|Backend")
	FString BaseURL = TEXT("http://127.0.0.1:18080/api/v1");

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Backend")
	FString AuthToken;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Backend")
	FString CurrentRoomCode;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Backend")
	FString CurrentPlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Backend")
	bool bIsOnline = false;

	void GuestLogin(const FString& DeviceId, const FString& DisplayName, const FOnBackendResponse& OnDone);
	void RegisterAccount(const FString& Username, const FString& Password, const FString& DisplayName, const FOnBackendResponse& OnDone);
	void LoginAccount(const FString& Username, const FString& Password, const FOnBackendResponse& OnDone);

	void CreateRoom(EPhotonMatchMode Mode, int32 MaxPlayers, const FOnBackendResponse& OnDone);
	void JoinRoom(const FString& RoomCode, const FOnBackendResponse& OnDone);
	void SetPlayerReady(bool bReady, const FOnBackendResponse& OnDone);
	void SetPlayerTeam(int32 TeamIndex, const FOnBackendResponse& OnDone);
	void HostStartMatch(const FOnBackendResponse& OnDone);
	void PollRoomState(const FOnBackendResponse& OnDone);
	void LeaveRoom();

	/** Server validates membership/window/rate and recomputes score; client scores only for local feedback. */
	void SubmitShotEvent(const FString& TargetId, bool bHitConfirmed, const FOnBackendResponse& OnDone);
	void SubmitMatchResult(int32 Score, int32 Kills, int32 Deaths, bool bWon, const FOnBackendResponse& OnDone);

	void FetchLeaderboard(const FOnBackendResponse& OnDone);
	void FetchDailyChallenges(const FOnBackendResponse& OnDone);
	void ClaimChallenge(const FString& ChallengeId, const FOnBackendResponse& OnDone);
	void SaveLoadoutToBackend(const FString& LoadoutJson, const FOnBackendResponse& OnDone);
	void FetchFriendsList(const FOnBackendResponse& OnDone);
	void SendFriendRequest(const FString& UsernameOrCode, const FOnBackendResponse& OnDone);

private:
	void SendRequest(const FString& Verb, const FString& Path, const FString& BodyJson, const FOnBackendResponse& OnDone);
	void CaptureAuthFromResponse(const FString& ResponseJson);
};
