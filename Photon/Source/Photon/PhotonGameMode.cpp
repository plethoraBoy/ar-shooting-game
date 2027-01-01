// Copyright Project Photon contributors. Original code.
#include "PhotonGameMode.h"
#include "PhotonDrone.h"
#include "PhotonARPawn.h"
#include "PhotonBlaster.h"
#include "PhotonGameInstance.h"
#include "PhotonSaveGame.h"
#include "PhotonBackendClient.h"
#include "PhotonPlayerController.h"
#include "PhotonRenderDirector.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/DamageType.h"
#include "Engine/DamageEvents.h"
#include "ARBlueprintLibrary.h"
#include "ARTraceResult.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

APhotonGameMode::APhotonGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	// Set in DefaultEngine.ini as well; declared here so PIE never falls
	// back to the template BP classes when config paths are missing.
	DefaultPawnClass = APhotonARPawn::StaticClass();
	PlayerControllerClass = APhotonPlayerController::StaticClass();
}

void APhotonGameMode::BeginPlay()
{
	Super::BeginPlay();
	State = EPhotonMatchState::Menu;
	ResetPlayerVitals();

	// AR light-driven sun, shadow config, post settings and arena floor.
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<APhotonRenderDirector>(APhotonRenderDirector::StaticClass(), FTransform::Identity, P);
	}
}

UPhotonGameInstance* APhotonGameMode::GetPhotonInstance() const
{
	return Cast<UPhotonGameInstance>(GetGameInstance());
}

int32 APhotonGameMode::TargetPlayerCount() const
{
	return Mode == EPhotonMatchMode::Teams ? 6 : 4;
}

void APhotonGameMode::ResetPlayerVitals()
{
	PlayerHealth = 100.0f;
	PlayerShield = 50.0f;
	PlayerEnergy = 100.0f;
	PlayerScore = 0;
	PlayerKills = 0;
	PlayerDeaths = 0;
}

FVector APhotonGameMode::GetArenaSpawnPoint(int32 SeedOffset) const
{
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APhotonARPawn* Pawn = PC ? Cast<APhotonARPawn>(PC->GetPawn()) : nullptr;
	if (!Pawn || !Pawn->CameraComponent)
	{
		return FVector(400.0f, 0.0f, 150.0f);
	}

	const FVector CamLoc = Pawn->CameraComponent->GetComponentLocation();
	const FVector CamFwd = Pawn->CameraComponent->GetForwardVector().GetSafeNormal();

	// Prefer a real AR surface hit (drone anchors to the room); fall back to
	// a point in front of the camera when no surface is tracked yet.
	if (Pawn->bARSessionActive)
	{
		TArray<FARTraceResult> Results = UARBlueprintLibrary::LineTraceTrackedObjects3D(
			CamLoc, CamLoc + CamFwd * 700.0f, false, true, false, false);
		if (Results.Num() > 0)
		{
			FVector Hit = Results[0].GetLocalToWorldTransform().GetLocation();
			Hit.Z += 120.0f; // Hover above the surface/drone anchor.
			return Hit;
		}
	}

	FVector Point = CamLoc + CamFwd * 420.0f;
	Point += FVector(0.0f, 0.0f, 40.0f);
	// Deterministic lateral jitter per spawn so waves don't stack on one line.
	const float Lateral = FMath::Sin(static_cast<float>(SeedOffset) * 1.7f) * 130.0f;
	const FVector Right = Pawn->CameraComponent->GetRightVector();
	Point += Right * Lateral;
	return Point;
}

void APhotonGameMode::SpawnDrone(EPhotonDroneType Type, const FVector& AnchorPoint)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FVector SpawnLoc = AnchorPoint + FVector(FMath::RandRange(-60.0f, 60.0f), FMath::RandRange(-60.0f, 60.0f), 220.0f);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APhotonDrone* Drone = World->SpawnActor<APhotonDrone>(APhotonDrone::StaticClass(), SpawnLoc, FRotator::ZeroRotator, Params);
	if (!Drone)
	{
		return;
	}
	Drone->InitializeForType(Type, DifficultyScaleForWave(WaveNumber), AnchorPoint);
	Drone->OnKilled.AddDynamic(this, &APhotonGameMode::HandleDroneKilled);
	Drone->OnAttackPlayer.AddDynamic(this, &APhotonGameMode::HandleDroneAttack);
	++DronesAlive;
}

float APhotonGameMode::DifficultyScaleForWave(int32 Wave) const
{
	return 1.0f + FMath::Max(Wave - 1, 0) * 0.18f;
}

void APhotonGameMode::StartNextWave()
{
	++WaveNumber;
	bWaveInProgress = true;
	bBossWave = (WaveNumber % 5 == 0);
	WaveQueue.Reset();
	WaveQueueIndex = 0;

	const int32 BaseCount = 4 + WaveNumber * 2;
	if (bBossWave)
	{
		WaveQueue.Add(EPhotonDroneType::BossWarden);
		for (int32 i = 0; i < BaseCount / 2; ++i)
		{
			WaveQueue.Add(EPhotonDroneType::Striker);
		}
	}
	else
	{
		for (int32 i = 0; i < BaseCount; ++i)
		{
			const float R = FMath::FRand();
			if (WaveNumber >= 3 && R < 0.18f) { WaveQueue.Add(EPhotonDroneType::Bulwark); }
			else if (WaveNumber >= 2 && R < 0.45f) { WaveQueue.Add(EPhotonDroneType::Striker); }
			else { WaveQueue.Add(EPhotonDroneType::Scout); }
			if (WaveNumber >= 4 && i % 7 == 3) { WaveQueue.Add(EPhotonDroneType::Bulwark); }
		}
	}
	DronesRemainingToSpawn = WaveQueue.Num();
	SpawnTimer = 0.4f;
	WaveIntermissionTimer = 0.0f;

	if (UPhotonGameInstance* GI = GetPhotonInstance())
	{
		if (GI->Save)
		{
			GI->Save->DailyBestWave = FMath::Max(GI->Save->DailyBestWave, WaveNumber);
			GI->Save->BestSoloWave = FMath::Max(GI->Save->BestSoloWave, WaveNumber);
			GI->SaveNow();
		}
	}
}

void APhotonGameMode::TickSoloSpawning(float DeltaSeconds)
{
	if (!bWaveInProgress)
	{
		WaveIntermissionTimer -= DeltaSeconds;
		if (WaveIntermissionTimer <= 0.0f)
		{
			StartNextWave();
		}
		return;
	}

	if (WaveQueueIndex < WaveQueue.Num())
	{
		SpawnTimer -= DeltaSeconds;
		if (SpawnTimer <= 0.0f)
		{
			SpawnTimer = 0.9f;
			const EPhotonDroneType Type = WaveQueue[WaveQueueIndex++];
			--DronesRemainingToSpawn;
			SpawnDrone(Type, GetArenaSpawnPoint(WaveQueueIndex * 3 + WaveNumber));
		}
	}
	else if (DronesAlive <= 0)
	{
		// Wave cleared: bonus + short breather with shield refill.
		bWaveInProgress = false;
		PlayerScore += 250 * WaveNumber;
		PlayerShield = 50.0f;
		WaveIntermissionTimer = 3.0f;
	}
}

void APhotonGameMode::StartSoloMatch()
{
	Mode = EPhotonMatchMode::Solo;
	ResetPlayerVitals();
	WaveNumber = 0;
	DronesAlive = 0;
	DronesRemainingToSpawn = 0;
	bWaveInProgress = false;
	WaveIntermissionTimer = 0.5f;
	RoomCodeDisplay.Empty();
	// Clear any leftover drones from a previous match.
	TArray<AActor*> Drones;
	UGameplayStatics::GetAllActorsOfClass(this, APhotonDrone::StaticClass(), Drones);
	for (AActor* A : Drones) { A->Destroy(); }
	State = EPhotonMatchState::Playing;
	TrackingStatusText = TEXT("Solo - drone survival");
}

void APhotonGameMode::RebuildLocalLobby(int32 TargetPlayers, bool bFillBots)
{
	LobbyPlayers.Reset();
	UPhotonGameInstance* GI = GetPhotonInstance();
	FPhotonLobbyPlayer Local;
	Local.PlayerId = TEXT("local");
	Local.DisplayName = (GI && GI->Save && !GI->Save->DisplayName.IsEmpty()) ? GI->Save->DisplayName : TEXT("You");
	Local.bIsLocal = true;
	Local.bReady = false;
	Local.TeamIndex = 0;
	LobbyPlayers.Add(Local);

	if (bFillBots)
	{
		static const TCHAR* BotNames[] = { TEXT("Nova"), TEXT("Echo"), TEXT("Pixel"), TEXT("Rogue"), TEXT("Sable") };
		for (int32 i = 1; i < TargetPlayers; ++i)
		{
			FPhotonLobbyPlayer Bot;
			Bot.PlayerId = FString::Printf(TEXT("bot_%d"), i);
			Bot.DisplayName = BotNames[(i - 1) % 5];
			Bot.bIsLocal = false;
			Bot.bReady = true;
			Bot.TeamIndex = (Mode == EPhotonMatchMode::Teams) ? (i % 2) : 0;
			LobbyPlayers.Add(Bot);
		}
	}
}

void APhotonGameMode::CreateMultiplayerMatch(EPhotonMatchMode InMode)
{
	Mode = InMode;
	ResetPlayerVitals();
	RoomCodeDisplay.Empty();

	UPhotonGameInstance* GI = GetPhotonInstance();
	bool bFillBots = true;

	if (GI && GI->Backend && !GI->Backend->AuthToken.IsEmpty())
	{
		FOnBackendResponse Done;
		Done.BindLambda([this, InMode](bool bSuccess, const FString& Json)
		{
			if (bSuccess)
			{
				if (UPhotonGameInstance* G2 = GetPhotonInstance())
				{
					RoomCodeDisplay = G2->Backend->CurrentRoomCode;
				}
				TrackingStatusText = TEXT("Online room - waiting for players");
				// Replace bot fill once server room state arrives via poll.
				RebuildLocalLobby(TargetPlayerCount(), false);
				PollBackendRoom();
			}
			else
			{
				TrackingStatusText = TEXT("Backend unreachable - local lobby vs bots (practice)");
				RebuildLocalLobby(TargetPlayerCount(), true);
				if (RoomCodeDisplay.IsEmpty())
				{
					RoomCodeDisplay = TEXT("LOCAL");
				}
			}
			(void)Json;
		});
		GI->Backend->CreateRoom(InMode, TargetPlayerCount(), Done);
		bFillBots = false; // decided in callback
	}

	if (bFillBots && !(GI && GI->Backend && !GI->Backend->AuthToken.IsEmpty()))
	{
		RebuildLocalLobby(TargetPlayerCount(), true);
		RoomCodeDisplay = TEXT("LOCAL");
		TrackingStatusText = TEXT("Offline - local lobby vs bots (practice)");
	}
	State = EPhotonMatchState::Lobby;
}

void APhotonGameMode::JoinMultiplayerByCode(const FString& Code)
{
	const FString Clean = Code.ToUpper().TrimStartAndEnd();
	if (Clean.IsEmpty() || RoomCodeDisplay == Clean)
	{
		return;
	}
	UPhotonGameInstance* GI = GetPhotonInstance();
	if (GI && GI->Backend && !GI->Backend->AuthToken.IsEmpty())
	{
		FOnBackendResponse Done;
		Done.BindLambda([this, Clean](bool bSuccess, const FString& Json)
		{
			(void)Json;
			if (bSuccess)
			{
				RoomCodeDisplay = Clean;
				TrackingStatusText = TEXT("Joined online room");
				RebuildLocalLobby(TargetPlayerCount(), false);
				PollBackendRoom();
			}
			else
			{
				TrackingStatusText = TEXT("Join failed - check code/backend, or host a local lobby");
			}
		});
		GI->Backend->JoinRoom(Clean, Done);
	}
	else
	{
		TrackingStatusText = TEXT("No backend session - host a local lobby instead");
	}
}

void APhotonGameMode::ToggleLocalReady()
{
	for (FPhotonLobbyPlayer& P : LobbyPlayers)
	{
		if (P.bIsLocal)
		{
			P.bReady = !P.bReady;
			if (UPhotonGameInstance* GI = GetPhotonInstance())
			{
				if (GI->Backend && !GI->Backend->CurrentRoomCode.IsEmpty())
				{
					FOnBackendResponse Done;
					GI->Backend->SetPlayerReady(P.bReady, Done);
				}
			}
			break;
		}
	}
}

void APhotonGameMode::SetLocalTeam(int32 TeamIndex)
{
	for (FPhotonLobbyPlayer& P : LobbyPlayers)
	{
		if (P.bIsLocal)
		{
			P.TeamIndex = TeamIndex;
			if (UPhotonGameInstance* GI = GetPhotonInstance())
			{
				if (GI->Backend && !GI->Backend->CurrentRoomCode.IsEmpty())
				{
					FOnBackendResponse Done;
					GI->Backend->SetPlayerTeam(TeamIndex, Done);
				}
			}
			break;
		}
	}
	// Naive balance: move largest bot from the chosen team to the other.
	if (Mode == EPhotonMatchMode::Teams)
	{
		int32 Count0 = 0, Count1 = 0;
		for (const FPhotonLobbyPlayer& P : LobbyPlayers) { (P.TeamIndex == 0 ? Count0 : Count1)++; }
		if (FMath::Abs(Count0 - Count1) > 1)
		{
			for (FPhotonLobbyPlayer& P : LobbyPlayers)
			{
				if (!P.bIsLocal && P.TeamIndex == TeamIndex)
				{
					P.TeamIndex = 1 - TeamIndex;
					break;
				}
			}
		}
	}
}

void APhotonGameMode::HostStartMatch()
{
	if (State != EPhotonMatchState::Lobby)
	{
		return;
	}
	if (UPhotonGameInstance* GI = GetPhotonInstance())
	{
		if (GI->Backend && !GI->Backend->CurrentRoomCode.IsEmpty())
		{
			FOnBackendResponse Done;
			GI->Backend->HostStartMatch(Done);
		}
	}
	EnterCountdown();
}

void APhotonGameMode::EndSoloRun()
{
	if (Mode != EPhotonMatchMode::Solo)
	{
		return;
	}
	if (State != EPhotonMatchState::Playing && State != EPhotonMatchState::Paused)
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
	}
	EndMatch(false);
}

void APhotonGameMode::EnterCountdown()
{
	State = EPhotonMatchState::Countdown;
	CountdownRemaining = 3.0f;
	MatchTimeRemaining = 180.0f;
}

void APhotonGameMode::EnterPlaying()
{
	State = EPhotonMatchState::Playing;
	ResetPlayerVitals();
	BotScoreTimer = 0.0f;
	TrackingStatusText = (Mode == EPhotonMatchMode::Solo) ? TEXT("Solo live") : TEXT("Match live - point phone at opponents / drones");
}

void APhotonGameMode::PauseMatch()
{
	if (State == EPhotonMatchState::Playing || State == EPhotonMatchState::Countdown)
	{
		State = EPhotonMatchState::Paused;
		if (UWorld* World = GetWorld())
		{
			UGameplayStatics::SetGamePaused(World, true);
		}
	}
}

void APhotonGameMode::ResumeMatch()
{
	if (State == EPhotonMatchState::Paused)
	{
		if (UWorld* World = GetWorld())
		{
			UGameplayStatics::SetGamePaused(World, false);
		}
		State = (Mode == EPhotonMatchMode::Solo) ? EPhotonMatchState::Playing : EPhotonMatchState::Playing;
	}
}

void APhotonGameMode::QuitToMenu()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
	}
	// Despawn drones, wipe scoreboard.
	TArray<AActor*> Drones;
	UGameplayStatics::GetAllActorsOfClass(this, APhotonDrone::StaticClass(), Drones);
	for (AActor* A : Drones) { A->Destroy(); }
	DronesAlive = 0;
	bWaveInProgress = false;
	State = EPhotonMatchState::Menu;
	ResetPlayerVitals();
}

bool APhotonGameMode::TryFireShot()
{
	if (State != EPhotonMatchState::Playing)
	{
		return false;
	}
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	if (Now - LastShotTime < 0.12f)
	{
		return false; // server-side equivalent rate limit also applies online
	}
	if (PlayerEnergy < 2.0f)
	{
		return false;
	}
	LastShotTime = Now;
	PlayerEnergy = FMath::Max(PlayerEnergy - 2.0f, 0.0f);

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APhotonARPawn* Pawn = PC ? Cast<APhotonARPawn>(PC->GetPawn()) : nullptr;
	if (!Pawn || !Pawn->CameraComponent)
	{
		return true;
	}

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector TraceEnd = CamLoc + CamRot.Vector() * 4000.0f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(UPhotonShot), true);
	FHitResult Hit;

	APhotonBlaster* Blaster = Pawn->GetBlaster();
	bool bReduceFlashing = false;
	if (UPhotonGameInstance* GI = GetPhotonInstance())
	{
		if (GI->Save) { bReduceFlashing = GI->Save->bReduceFlashing; }
	}

	FVector HitPoint = TraceEnd;
	bool bHitDrone = false;

	if (GetWorld()->LineTraceSingleByChannel(Hit, CamLoc, TraceEnd, ECC_Visibility, Params))
	{
		HitPoint = Hit.Location;
		if (APhotonDrone* Drone = Cast<APhotonDrone>(Hit.GetActor()))
		{
			bHitDrone = true;
			const float Dmg = 34.0f; // tuned: Scout 1 shot, Striker 3, Bulwark 7, Warden 17
			Drone->TakeDamage(Dmg, FDamageEvent(), PC, Pawn);
			HitmarkerFlashTimer = 0.22f;
			PlayerScore += 10;

			if (UPhotonGameInstance* GI = GetPhotonInstance())
			{
				if (GI->Backend && !GI->Backend->CurrentRoomCode.IsEmpty())
				{
					FOnBackendResponse Done;
					GI->Backend->SubmitShotEvent(Drone->GetName(), true, Done);
				}
			}
		}
	}

	if (Blaster)
	{
		Blaster->PlayFireEffects(HitPoint, bHitDrone, bReduceFlashing);
	}
	return true;
}

void APhotonGameMode::DamagePlayer(float Damage)
{
	if (State != EPhotonMatchState::Playing || Damage <= 0.0f)
	{
		return;
	}
	TimeSinceDamage = 0.0f;
	float Remaining = Damage;
	if (PlayerShield > 0.0f)
	{
		const float Absorbed = FMath::Min(PlayerShield, Remaining);
		PlayerShield -= Absorbed;
		Remaining -= Absorbed;
	}
	PlayerHealth -= Remaining;
	DamageFlashTimer = 0.35f;

	if (PlayerHealth <= 0.0f)
	{
		PlayerHealth = 0.0f;
		++PlayerDeaths;
		RespawnTimer = 2.0f;
	}
}

void APhotonGameMode::HandleDroneKilled(APhotonDrone* Drone, int32 ScoreValue)
{
	--DronesAlive;
	PlayerKills += 1;
	PlayerScore += ScoreValue;

	UPhotonGameInstance* GI = GetPhotonInstance();
	if (GI && GI->Save)
	{
		GI->Save->TotalKills += 1;
		GI->Save->DailyTags += 1;
		GI->Save->BestSoloScore = FMath::Max(GI->Save->BestSoloScore, PlayerScore);
		GI->SaveNow();
	}
	(void)Drone;
}

void APhotonGameMode::HandleDroneAttack(APhotonDrone* Drone, float Damage)
{
	(void)Drone;
	DamagePlayer(Damage);
}

void APhotonGameMode::TickShieldRegen(float DeltaSeconds)
{
	TimeSinceDamage += DeltaSeconds;
	if (PlayerHealth > 0.0f && TimeSinceDamage > 4.0f)
	{
		PlayerShield = FMath::Min(PlayerShield + DeltaSeconds * 12.0f, 50.0f);
	}
	PlayerEnergy = FMath::Min(PlayerEnergy + DeltaSeconds * 14.0f, 100.0f);

	if (HitmarkerFlashTimer > 0.0f) { HitmarkerFlashTimer -= DeltaSeconds; }
	if (DamageFlashTimer > 0.0f) { DamageFlashTimer -= DeltaSeconds; }

	// Respawn after being tagged out (health 0).
	if (PlayerHealth <= 0.0f && State == EPhotonMatchState::Playing)
	{
		RespawnTimer -= DeltaSeconds;
		if (RespawnTimer <= 0.0f)
		{
			PlayerHealth = 100.0f;
			PlayerShield = 50.0f;
		}
	}
}

void APhotonGameMode::TickMultiplayerBots(float DeltaSeconds)
{
	BotScoreTimer -= DeltaSeconds;
	if (BotScoreTimer > 0.0f)
	{
		return;
	}
	BotScoreTimer = 2.5f;

	// Local practice simulation only. When the backend room is authoritative
	// (CurrentRoomCode set and LobbyPlayers came from server), poll updates
	// overwrite these; bots here have PlayerId bot_*.
	for (FPhotonLobbyPlayer& P : LobbyPlayers)
	{
		if (P.bIsLocal || !P.PlayerId.StartsWith(TEXT("bot_")))
		{
			continue;
		}
		const int32 Gain = FMath::RandRange(0, 3) * 25;
		P.Score += Gain;
		if (Gain >= 50)
		{
			P.Kills += 1;
			// Bot tagged the local player sometimes (only FFA/Teams vs local).
			if (FMath::FRand() < 0.35f)
			{
				DamagePlayer(6.0f);
			}
		}
	}
	// Keep local lobby mirror score in sync.
	for (FPhotonLobbyPlayer& P : LobbyPlayers)
	{
		if (P.bIsLocal)
		{
			P.Score = PlayerScore;
			P.Kills = PlayerKills;
			P.Deaths = PlayerDeaths;
		}
	}
}

void APhotonGameMode::PollBackendRoom()
{
	UPhotonGameInstance* GI = GetPhotonInstance();
	if (!GI || !GI->Backend || GI->Backend->CurrentRoomCode.IsEmpty())
	{
		return;
	}
	FOnBackendResponse Done;
	Done.BindLambda([this](bool bSuccess, const FString& Json)
	{
		if (bSuccess)
		{
			ApplyBackendRoomJson(Json);
		}
	});
	GI->Backend->PollRoomState(Done);
}

void APhotonGameMode::ApplyBackendRoomJson(const FString& Json)
{
	TSharedPtr<FJsonObject> Root;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return;
	}
	TSharedPtr<FJsonObject> Room = Root;
	TSharedPtr<FJsonObject> Data;
	if (Root->HasField(TEXT("data")) && (Data = Root->GetObjectField(TEXT("data"))).IsValid())
	{
		Room = Data;
	}
	// room_full shape: { code, status, mode, members:[{user_id,username,
	// display_name,team,ready}], scores:[{user_id,team,score,kills,deaths}] }
	const TArray<TSharedPtr<FJsonValue>>* MembersArr = nullptr;
	if (!Room->TryGetArrayField(TEXT("members"), MembersArr) || !MembersArr)
	{
		return;
	}

	// Index authoritative match stats by user id.
	TMap<FString, TSharedPtr<FJsonObject>> ScoreByUser;
	const TArray<TSharedPtr<FJsonValue>>* ScoresArr = nullptr;
	if (Room->TryGetArrayField(TEXT("scores"), ScoresArr) && ScoresArr)
	{
		for (const TSharedPtr<FJsonValue>& SV : *ScoresArr)
		{
			TSharedPtr<FJsonObject> SObj = SV->AsObject();
			if (SObj.IsValid())
			{
				FString Uid;
				if (SObj->TryGetStringField(TEXT("user_id"), Uid))
				{
					ScoreByUser.Add(Uid, SObj);
				}
			}
		}
	}

	const FString LocalId = (GetPhotonInstance() && GetPhotonInstance()->Backend)
		? GetPhotonInstance()->Backend->CurrentPlayerId : FString();

	TArray<FPhotonLobbyPlayer> Parsed;
	for (const TSharedPtr<FJsonValue>& V : *MembersArr)
	{
		TSharedPtr<FJsonObject> Obj = V->AsObject();
		if (!Obj.IsValid())
		{
			continue;
		}
		FPhotonLobbyPlayer P;
		Obj->TryGetStringField(TEXT("user_id"), P.PlayerId);
		if (!Obj->TryGetStringField(TEXT("display_name"), P.DisplayName) || P.DisplayName.IsEmpty())
		{
			Obj->TryGetStringField(TEXT("username"), P.DisplayName);
		}
		double TeamD = 0.0;
		if (Obj->TryGetNumberField(TEXT("team"), TeamD)) { P.TeamIndex = (int32)TeamD; }
		Obj->TryGetBoolField(TEXT("ready"), P.bReady);
		P.bIsLocal = (!LocalId.IsEmpty() && P.PlayerId.Equals(LocalId));

		if (const TSharedPtr<FJsonObject>* ScoreObj = ScoreByUser.Find(P.PlayerId))
		{
			double D = 0.0;
			if ((*ScoreObj)->TryGetNumberField(TEXT("score"), D)) { P.Score = (int32)D; }
			if ((*ScoreObj)->TryGetNumberField(TEXT("kills"), D)) { P.Kills = (int32)D; }
			if ((*ScoreObj)->TryGetNumberField(TEXT("deaths"), D)) { P.Deaths = (int32)D; }
		}
		Parsed.Add(P);
	}
	if (Parsed.Num() > 0)
	{
		LobbyPlayers = Parsed;
	}
	FString Code;
	if (Room->TryGetStringField(TEXT("code"), Code) && !Code.IsEmpty())
	{
		RoomCodeDisplay = Code;
	}
	FString Status;
	if (Room->TryGetStringField(TEXT("status"), Status) && !Status.IsEmpty())
	{
		if (Status == TEXT("InProgress") && State == EPhotonMatchState::Lobby)
		{
			// Host started from another client or countdown elapsed server-side.
			EnterCountdown();
		}
	}
}

void APhotonGameMode::EndMatch(bool bWon)
{
	State = EPhotonMatchState::Results;
	bLocalPlayerWon = bWon;

	int32 XP = PlayerKills * 12 + PlayerScore / 20;
	int32 Currency = 60 + PlayerKills * 8;
	if (Mode == EPhotonMatchMode::Solo)
	{
		XP += WaveNumber * 25;
		Currency += WaveNumber * 15;
		if (WaveNumber >= 3) { XP += 100; }
	}
	if (bWon)
	{
		XP += 150;
		Currency += 120;
	}
	LastAwardedXP = XP;
	LastAwardedCurrency = Currency;

	UPhotonGameInstance* GI = GetPhotonInstance();
	if (GI && GI->Save)
	{
		LastLevelsGained = GI->AwardProgress(XP, Currency);
		GI->Save->MatchesPlayed += 1;
		GI->Save->DailyMatches += 1;
		if (bWon) { GI->Save->MatchesWon += 1; }
		GI->SaveNow();

		if (GI->Backend && !GI->Backend->CurrentRoomCode.IsEmpty())
		{
			FOnBackendResponse Done;
			GI->Backend->SubmitMatchResult(PlayerScore, PlayerKills, PlayerDeaths, bWon, Done);
		}
	}
}

void APhotonGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HitmarkerFlashTimer > 0.0f || DamageFlashTimer > 0.0f || State == EPhotonMatchState::Playing)
	{
		TickShieldRegen(DeltaSeconds);
	}
	else
	{
		TickShieldRegen(DeltaSeconds);
	}

	// Tracking status for UI (honest device state).
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APhotonARPawn* Pawn = PC ? Cast<APhotonARPawn>(PC->GetPawn()) : nullptr;
	if (Pawn && Pawn->bARSessionActive)
	{
		const EARTrackingQuality Q = UARBlueprintLibrary::GetTrackingQuality();
		TrackingStatusText = (Q == EARTrackingQuality::OrientationAndPosition) ? TEXT("AR tracking: good - scan a well-lit space")
			: (Q == EARTrackingQuality::OrientationOnly) ? TEXT("AR tracking: limited - move phone slowly")
			: TEXT("AR tracking: poor - find light/texture");
	}
	else if (State == EPhotonMatchState::Playing && Mode == EPhotonMatchMode::Solo)
	{
		TrackingStatusText = TEXT("AR unavailable on this device/preview - touch-drag fallback look");
	}

	switch (State)
	{
	case EPhotonMatchState::Countdown:
		CountdownRemaining -= DeltaSeconds;
		if (CountdownRemaining <= 0.0f)
		{
			EnterPlaying();
		}
		break;

	case EPhotonMatchState::Playing:
		if (Mode == EPhotonMatchMode::Solo)
		{
			TickSoloSpawning(DeltaSeconds);
			// Solo has 3 lives: downed 3 times ends the run (game over -> results).
			if (PlayerDeaths >= 3)
			{
				EndMatch(false);
			}
		}
		else
		{
			MatchTimeRemaining -= DeltaSeconds;
			TickMultiplayerBots(DeltaSeconds);

			// Backend poll (presence + authoritative scores) at ~0.5 Hz.
			BackendPollTimer -= DeltaSeconds;
			if (BackendPollTimer <= 0.0f)
			{
				BackendPollTimer = 2.0f;
				PollBackendRoom();
			}

			if (MatchTimeRemaining <= 0.0f)
			{
				// Winner = highest score (FFA) or team total (Teams).
				bool bWon = false;
				if (Mode == EPhotonMatchMode::FreeForAll)
				{
					int32 Best = PlayerScore;
					bWon = true;
					for (const FPhotonLobbyPlayer& P : LobbyPlayers)
					{
						if (!P.bIsLocal && P.Score > Best) { bWon = false; break; }
					}
				}
				else
				{
					int32 MyTeam = 0, OtherTeam = 0;
					int32 LocalTeam = 0;
					for (const FPhotonLobbyPlayer& P : LobbyPlayers) { if (P.bIsLocal) { LocalTeam = P.TeamIndex; } }
					for (const FPhotonLobbyPlayer& P : LobbyPlayers)
					{
						if (P.TeamIndex == LocalTeam) { MyTeam += P.Score; } else { OtherTeam += P.Score; }
					}
					bWon = MyTeam >= OtherTeam;
				}
				EndMatch(bWon);
			}
		}
		break;

	case EPhotonMatchState::Lobby:
		BackendPollTimer -= DeltaSeconds;
		if (BackendPollTimer <= 0.0f)
		{
			BackendPollTimer = 2.0f;
			PollBackendRoom();
		}
		break;

	default:
		break;
	}
}

FString APhotonGameMode::GetLobbySummaryText() const
{
	FString Out = FString::Printf(TEXT("Room: %s\n"), RoomCodeDisplay.IsEmpty() ? TEXT("(host to create)") : *RoomCodeDisplay);
	Out += FString::Printf(TEXT("%s\n"), *TrackingStatusText);
	for (const FPhotonLobbyPlayer& P : LobbyPlayers)
	{
		const FString Team = (Mode == EPhotonMatchMode::Teams) ? (P.TeamIndex == 0 ? TEXT("[Alpha] ") : TEXT("[Bravo] ")) : TEXT("");
		const FString Ready = P.bReady ? TEXT("READY") : TEXT("... ");
		Out += FString::Printf(TEXT("%s%s%s %s\n"), *Team, *Ready, *P.DisplayName, P.bIsLocal ? TEXT("(you)") : TEXT(""));
	}
	if (Mode == EPhotonMatchMode::FreeForAll)
	{
		Out += TEXT("\nFree For All - up to 4 players, last standing/highest score wins.");
	}
	else if (Mode == EPhotonMatchMode::Teams)
	{
		Out += TEXT("\nTeams - up to 6 players (3v3). Combined team score wins.");
	}
	return Out;
}

FString APhotonGameMode::GetResultsSummaryText() const
{
	TArray<FPhotonLobbyPlayer> Sorted = LobbyPlayers;
	Sorted.Sort([](const FPhotonLobbyPlayer& A, const FPhotonLobbyPlayer& B) { return A.Score > B.Score; });

	FString Out;
	Out += bLocalPlayerWon ? TEXT("VICTORY!\n") : TEXT("Match over\n");
	if (Mode == EPhotonMatchMode::Solo)
	{
		Out += FString::Printf(TEXT("Waves survived: %d\nScore: %d\nTags: %d  Downed: %d\n"),
			WaveNumber, PlayerScore, PlayerKills, PlayerDeaths);
	}
	else
	{
		Out += TEXT("Podium\n");
		for (int32 i = 0; i < FMath::Min(Sorted.Num(), 3); ++i)
		{
			Out += FString::Printf(TEXT("%d. %s - %d pts\n"), i + 1, *Sorted[i].DisplayName, Sorted[i].Score);
		}
		Out += FString::Printf(TEXT("You: %d pts, %d tags, %d downed\n"), PlayerScore, PlayerKills, PlayerDeaths);
	}
	Out += TEXT("--------------------\n");
	Out += FString::Printf(TEXT("+%d XP  +%d L-Bucks\n"), LastAwardedXP, LastAwardedCurrency);
	if (LastLevelsGained > 0)
	{
		Out += FString::Printf(TEXT("LEVEL UP! +%d level(s)\n"), LastLevelsGained);
	}
	return Out;
}
