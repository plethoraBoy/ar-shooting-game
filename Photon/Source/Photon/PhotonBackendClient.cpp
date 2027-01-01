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

	TSharedPtr<FJsonObject> ParseJson(const FString& Json)
	{
		TSharedPtr<FJsonObject> Obj;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		if (FJsonSerializer::Deserialize(Reader, Obj))
		{
			return Obj;
		}
		return nullptr;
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
		const bool bSuccess = bConnected && Resp.IsValid() && Resp->GetResponseCode() >= 200 && Resp->GetResponseCode() < 300;
		const FString Body = Resp.IsValid() ? Resp->GetContentAsString() : FString();
		bIsOnline = bSuccess || (Resp.IsValid() && Resp->GetResponseCode() < 500);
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
	TSharedPtr<FJsonObject> Obj = ParseJson(ResponseJson);
	if (!Obj.IsValid())
	{
		return;
	}
	FString Token;
	if (Obj->TryGetStringField(TEXT("access_token"), Token) && !Token.IsEmpty())
	{
		AuthToken = Token;
	}
	FString Pid;
	if (Obj->TryGetStringField(TEXT("player_id"), Pid) && !Pid.IsEmpty())
	{
		CurrentPlayerId = Pid;
	}
	// Nested {data:{...}} envelope used by some endpoints.
	TSharedPtr<FJsonObject> Data;
	if (Obj->HasField(TEXT("data")))
	{
		Data = Obj->GetObjectField(TEXT("data"));
	}
	if (Data.IsValid())
	{
		if (Data->TryGetStringField(TEXT("access_token"), Token) && !Token.IsEmpty())
		{
			AuthToken = Token;
		}
		if (Data->TryGetStringField(TEXT("player_id"), Pid) && !Pid.IsEmpty())
		{
			CurrentPlayerId = Pid;
		}
		if (Data->TryGetStringField(TEXT("room_code"), CurrentRoomCode) && CurrentRoomCode.IsEmpty())
		{
			// no-op guard; room code captured below
		}
		FString Code;
		if (Data->TryGetStringField(TEXT("room_code"), Code) && !Code.IsEmpty())
		{
			CurrentRoomCode = Code;
		}
	}
	FString TopCode;
	if (Obj->TryGetStringField(TEXT("room_code"), TopCode) && !TopCode.IsEmpty())
	{
		CurrentRoomCode = TopCode;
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
	Body->SetStringField(TEXT("mode"), Mode == EPhotonMatchMode::Teams ? TEXT("teams") : TEXT("ffa"));
	Body->SetNumberField(TEXT("max_players"), MaxPlayers);
	SendRequest(TEXT("POST"), TEXT("/rooms"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::JoinRoom(const FString& RoomCode, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("room_code"), RoomCode.ToUpper());
	SendRequest(TEXT("POST"), TEXT("/rooms/join"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::SetPlayerReady(bool bReady, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetBoolField(TEXT("ready"), bReady);
	SendRequest(TEXT("POST"), TEXT("/rooms/me/ready"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::SetPlayerTeam(int32 TeamIndex, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("team_index"), TeamIndex);
	SendRequest(TEXT("POST"), TEXT("/rooms/me/team"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::HostStartMatch(const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("POST"), TEXT("/rooms/start"), FString(), OnDone);
}

void UPhotonBackendClient::PollRoomState(const FOnBackendResponse& OnDone)
{
	if (CurrentRoomCode.IsEmpty())
	{
		OnDone.ExecuteIfBound(false, TEXT("{\"error\":\"no_room\"}"));
		return;
	}
	SendRequest(TEXT("GET"), TEXT("/rooms/") + CurrentRoomCode, FString(), OnDone);
}

void UPhotonBackendClient::LeaveRoom()
{
	CurrentRoomCode.Empty();
}

void UPhotonBackendClient::SubmitShotEvent(const FString& TargetId, bool bHitConfirmed, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("target_id"), TargetId);
	Body->SetBoolField(TEXT("hit_confirmed"), bHitConfirmed);
	Body->SetNumberField(TEXT("client_time_unix"), FDateTime::UtcNow().ToUnixTimestamp());
	SendRequest(TEXT("POST"), TEXT("/matches/shots"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::SubmitMatchResult(int32 Score, int32 Kills, int32 Deaths, bool bWon, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetNumberField(TEXT("score"), Score);
	Body->SetNumberField(TEXT("kills"), Kills);
	Body->SetNumberField(TEXT("deaths"), Deaths);
	Body->SetBoolField(TEXT("won"), bWon);
	SendRequest(TEXT("POST"), TEXT("/matches/result"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::FetchLeaderboard(const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("GET"), TEXT("/leaderboards"), FString(), OnDone);
}

void UPhotonBackendClient::FetchDailyChallenges(const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("GET"), TEXT("/challenges/daily"), FString(), OnDone);
}

void UPhotonBackendClient::ClaimChallenge(const FString& ChallengeId, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("challenge_id"), ChallengeId);
	SendRequest(TEXT("POST"), TEXT("/challenges/claim"), SerializeJson(Body), OnDone);
}

void UPhotonBackendClient::SaveLoadoutToBackend(const FString& LoadoutJson, const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("PUT"), TEXT("/players/me/loadout"), LoadoutJson, OnDone);
}

void UPhotonBackendClient::FetchFriendsList(const FOnBackendResponse& OnDone)
{
	SendRequest(TEXT("GET"), TEXT("/friends"), FString(), OnDone);
}

void UPhotonBackendClient::SendFriendRequest(const FString& UsernameOrCode, const FOnBackendResponse& OnDone)
{
	TSharedPtr<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("username"), UsernameOrCode);
	Body->SetStringField(TEXT("code"), UsernameOrCode);
	SendRequest(TEXT("POST"), TEXT("/friends/request"), SerializeJson(Body), OnDone);
}
