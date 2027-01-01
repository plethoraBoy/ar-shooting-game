// Copyright Project Photon contributors. Original code.
#include "PhotonBackendClient.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString SerializeJson(TSharedPtr<FJsonObject> Obj)
	{
		FString Out;
		if (Obj.IsValid())
		{
			TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
			FJsonSerializer::Serialize(Obj.ToSharedRef(), Writer);
		}
		return Out;
	}
}

void UPhotonBackendClient::SendRequest(const FString& Verb, const FString& Path, const FString& BodyJson, const FOnBackendResponse& OnDone)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(BaseURL + Path);
	Request->SetVerb(Verb);
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	if (!AuthToken.IsEmpty())
	{
		Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + AuthToken);
	}
	if (!BodyJson.IsEmpty())
	{
		Request->SetContentAsString(BodyJson);
	}
	Request->OnProcessRequestComplete().BindLambda(
		[this, OnDone](FHttpRequestPtr Req, FHttpResponsePtr Resp, bool bConnected)
	{
		const int32 Code = Resp.IsValid() ? Resp->GetResponseCode() : 0;
		const bool bSuccess = bConnected && Code >= 200 && Code < 300;
		const FString Body = Resp.IsValid() ? Resp->GetContentAsString() : FString();
		// Any HTTP response means the host is reachable (even 4xx); only a
		// connection failure marks the backend offline.
		bIsOnline = bConnected;
		if (bSuccess)
		{
			CaptureAuthFromResponse(Body);
		}
		OnDone.ExecuteIfBound(bSuccess, Body);
	});
	Request->ProcessRequest();
}

void UPhotonBackendClient::CaptureAuthFromResponse(const FString& ResponseJson)
{
	TSharedPtr<FJsonObject> Obj;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ResponseJson);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
	{
		return;
	}

	// AuthResponse: { user: { id, ... }, access_token, refresh_token, ... }
	FString Token;
	if (Obj->TryGetStringField(TEXT("access_token"), Token) && !Token.IsEmpty())
	{
		AuthToken = Token;
	}
	const TSharedPtr<FJsonObject>* UserObj = nullptr;
	if (Obj->TryGetObjectField(TEXT("user"), UserObj) && UserObj && UserObj->IsValid())
	{
		FString Uid;
		if ((*UserObj)->TryGetStringField(TEXT("id"), Uid) && !Uid.IsEmpty())
		{
			CurrentPlayerId = Uid;
		}
	}
	FString Pid;
	if (CurrentPlayerId.IsEmpty() && Obj->TryGetStringField(TEXT("player_id"), Pid))
	{
		CurrentPlayerId = Pid;
	}

	// Room payloads expose "code" (room_base) and sometimes "room_code".
	FString Code;
	if (Obj->TryGetStringField(TEXT("code"), Code) && Code.Len() == 4)
	{
		CurrentRoomCode = Code.ToUpper();
	}
	else if (Obj->TryGetStringField(TEXT("room_code"), Code) && !Code.IsEmpty())
	{
		CurrentRoomCode = Code.ToUpper();
	}
}

void UPhotonBackendClient::GuestLogin(const FString& DeviceId, const FString& DisplayName, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("device_id"), DeviceId);
	Body->SetStringField(TEXT("display_name"), DisplayName);
	SendRequest(TEXT("POST"), TEXT("/auth/guest"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::RegisterAccount(const FString& Username, const FString& Password, const FString& DisplayName, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("username"), Username);
	Body->SetStringField(TEXT("password"), Password);
	Body->SetStringField(TEXT("display_name"), DisplayName);
	SendRequest(TEXT("POST"), TEXT("/auth/register"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::LoginAccount(const FString& Username, const FString& Password, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("username"), Username);
	Body->SetStringField(TEXT("password"), Password);
	SendRequest(TEXT("POST"), TEXT("/auth/login"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::CreateRoom(EPhotonMatchMode Mode, int32 MaxPlayers, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("mode"), Mode == EPhotonMatchMode::Teams ? TEXT("Teams") : TEXT("FreeForAll"));
	Body->SetNumberField(TEXT("max_players"), MaxPlayers); // accepted/ignored by current backend schema
	SendRequest(TEXT("POST"), TEXT("/rooms"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::JoinRoom(const FString& RoomCode, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("code"), RoomCode.ToUpper());
	SendRequest(TEXT("POST"), TEXT("/rooms/join"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::SetPlayerReady(bool bReady, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("ready"), bReady);
	SendRequest(TEXT("POST"), FString::Printf(TEXT("/rooms/%s/ready"), *CurrentRoomCode), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::SetPlayerTeam(int32 TeamIndex, const FOnBackendResponse& OnDone)
{
	// The tested backend assigns/balances teams authoritatively at join time
	// (no team-switch route in v1). Team switching is therefore local-only in
	// this client; this method intentionally performs no HTTP request.
	(void)TeamIndex;
	OnDone.ExecuteIfBound(true, TEXT("{\"local_only\":true}"));
}

void UPhotonBackendClient::HostStartMatch(const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("POST"), FString::Printf(TEXT("/rooms/%s/start"), *CurrentRoomCode), FString(), OnDone);
}

void UPhotonBackendClient::PollRoomState(const FOnBackendResponse& OnDone)
{
	if (CurrentRoomCode.IsEmpty())
	{
		OnDone.ExecuteIfBound(false, TEXT("{\"error\":\"no_room\"}"));
		return;
	}
	SendRequest(TEXT("GET"), FString::Printf(TEXT("/rooms/%s"), *CurrentRoomCode), FString(), OnDone);
}

void UPhotonBackendClient::LeaveRoom()
{
	CurrentRoomCode.Empty();
}

void UPhotonBackendClient::SubmitShotEvent(const FString& TargetId, bool bHitConfirmed, const FOnBackendResponse& OnDone)
{
	// Backend ShotRequest: { target_id: UUID, weapon?: string }.
	// TargetId must be a match-player UUID. Drone names are only used in Solo
	// (which has no room and never reaches this call).
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("target_id"), TargetId);
	Body->SetStringField(TEXT("weapon"), TEXT("photon_blaster"));
	(void)bHitConfirmed;
	SendRequest(TEXT("POST"), FString::Printf(TEXT("/rooms/%s/shots"), *CurrentRoomCode), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::SubmitMatchResult(int32 Score, int32 Kills, int32 Deaths, bool bWon, const FOnBackendResponse& OnDone)
{
	// The backend finalizes matches itself (lazy maybe_finish on room poll /
	// shot) and computes rewards from validated events. There is intentionally
	// no client-trusted /matches/result route, so we do not send one.
	(void)Score; (void)Kills; (void)Deaths; (void)bWon;
	OnDone.ExecuteIfBound(true, TEXT("{\"server_authoritative\":true}"));
}

void UPhotonBackendClient::FetchLeaderboard(const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("GET"), TEXT("/leaderboard?metric=xp&limit=50"), FString(), OnDone);
}

void UPhotonBackendClient::FetchDailyChallenges(const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("GET"), TEXT("/challenges/today"), FString(), OnDone);
}

void UPhotonBackendClient::ClaimChallenge(const FString& ChallengeId, const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("POST"), FString::Printf(TEXT("/challenges/%s/claim"), *ChallengeId), FString(), OnDone);
}

void UPhotonBackendClient::SaveLoadoutToBackend(const FString& LoadoutJson, const FOnBackendResponse& OnDone)
{
	// Backend LoadoutRequest schema (slot 1..3, primary_item required and
	// ownership-checked). Map the equipped blaster to the backend catalog key;
	// the full cosmetic loadout remains authoritative in the local save.
	FString Primary = TEXT("blaster_basic");
	FString ColorHex = TEXT("#22d3ee");

	TSharedPtr<FJsonObject> Parsed;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(LoadoutJson);
	if (FJsonSerializer::Deserialize(Reader, Parsed) && Parsed.IsValid())
	{
		FString Blaster;
		if (Parsed->TryGetStringField(TEXT("blaster_id"), Blaster))
		{
			if (Blaster == TEXT("BlasterCompact")) { Primary = TEXT("blaster_compact"); }
			else if (Blaster == TEXT("BlasterLong")) { Primary = TEXT("blaster_long"); }
			else { Primary = TEXT("blaster_basic"); }
		}
		const TSharedPtr<FJsonObject>* Accent = nullptr;
		// Accent is stored as FLinearColor in save, but the JSON built by the UI
		// only sends IDs; keep the default cyan unless an explicit hex exists.
		FString Hex;
		if (Parsed->TryGetStringField(TEXT("color_hex"), Hex) && Hex.Len() > 0)
		{
			ColorHex = Hex;
		}
	}

	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("slot"), 1);
	Body->SetStringField(TEXT("primary_item"), Primary);
	Body->SetStringField(TEXT("secondary_item"), TEXT("blaster_sidearm"));
	Body->SetStringField(TEXT("color_hex"), ColorHex);
	Body->SetStringField(TEXT("name"), TEXT("Photon Loadout"));
	SendRequest(TEXT("PUT"), TEXT("/me/loadout"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::FetchFriendsList(const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("GET"), TEXT("/friends"), FString(), OnDone);
}

void UPhotonBackendClient::SendFriendRequest(const FString& UsernameOrCode, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("username"), UsernameOrCode);
	SendRequest(TEXT("POST"), TEXT("/friends"), SerializeJson(Body), OnDone);
}
