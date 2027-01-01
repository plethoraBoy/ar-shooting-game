// Copyright Project Photon contributors. Original code.
#include "PhotonGameInstance.h"
#include "PhotonSaveGame.h"
#include "PhotonBackendClient.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	const FString SaveSlotName = TEXT("PhotonProfileV1");
}

void UPhotonGameInstance::Init()
{
	Super::Init();
	LoadOrCreateSave();

	Backend = NewObject<UPhotonBackendClient>(this);
	// LAN/emulator friendly default. Release builds point this at the
	// deployed HTTPS backend (see docs/ARCHITECTURE.md).
	Backend->BaseURL = TEXT("http://127.0.0.1:18080/api/v1");
	if (Save && !Save->AccountToken.IsEmpty())
	{
		Backend->AuthToken = Save->AccountToken;
	}

	EnsureDailyCountersFresh();

	// Silent guest sign-in so online rooms/leaderboards work without friction.
	if (Save)
	{
		FOnBackendResponse Done;
		Done.BindLambda([this](bool bSuccess, const FString& ResponseJson)
		{
			if (bSuccess && Backend && Save)
			{
				Save->AccountToken = Backend->AuthToken;
				SaveNow();
			}
			(void)ResponseJson;
		});
		Backend->GuestLogin(Save->DeviceId, Save->DisplayName, Done);
	}
}

void UPhotonGameInstance::LoadOrCreateSave()
{
	if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
	{
		Save = Cast<UPhotonSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0));
	}
	if (!Save)
	{
		Save = Cast<UPhotonSaveGame>(UGameplayStatics::CreateSaveGameObject(UPhotonSaveGame::StaticClass()));
		Save->DeviceId = FGuid::NewGuid().ToString();
		Save->OwnedBlasters = { FName(TEXT("BlasterMain")) };
		// Starter parts only; the rest unlock via level-ups in AwardProgress.
		Save->OwnedParts = {
			FName(TEXT("OpticStandard")), FName(TEXT("EmitterStandard")),
			FName(TEXT("GripStandard")), FName(TEXT("CellStandard")), FName(TEXT("SkinGunmetal"))
		};
		SaveNow();
	}
	if (Save->DeviceId.IsEmpty())
	{
		Save->DeviceId = FGuid::NewGuid().ToString();
	}
}

bool UPhotonGameInstance::IsDailyChallenge1Complete() const { return Save && Save->DailyMatches >= 1; }
bool UPhotonGameInstance::IsDailyChallenge2Complete() const { return Save && Save->DailyTags >= 10; }
bool UPhotonGameInstance::IsDailyChallenge3Complete() const { return Save && Save->DailyBestWave >= 3; }

void UPhotonGameInstance::SaveNow()
{
	if (Save)
	{
		UGameplayStatics::SaveGameToSlot(Save, SaveSlotName, 0);
	}
}

void UPhotonGameInstance::ResetSave()
{
	if (UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
	{
		UGameplayStatics::DeleteGameInSlot(SaveSlotName, 0);
	}
	LoadOrCreateSave();
}

int32 UPhotonGameInstance::XPRequiredForLevel(int32 Level)
{
	// Quadratic curve: L1->2 = 200 XP, grows steadily. Total XP stored on save.
	return 100 * Level * Level + 100 * Level;
}

bool UPhotonGameInstance::XPForLevel(int32 TotalXP, int32& OutLevel, int32& OutCurrentLevelXP, int32& OutXPToNext)
{
	int32 Level = 1;
	int32 Remaining = TotalXP;
	while (Remaining >= XPRequiredForLevel(Level))
	{
		Remaining -= XPRequiredForLevel(Level);
		++Level;
	}
	OutLevel = Level;
	OutCurrentLevelXP = Remaining;
	OutXPToNext = XPRequiredForLevel(Level) - Remaining;
	return true;
}

int32 UPhotonGameInstance::AwardProgress(int32 XPAmount, int32 CurrencyAmount)
{
	if (!Save)
	{
		return 0;
	}
	const int32 OldLevel = Save->Level;
	Save->XP += FMath::Max(XPAmount, 0);
	Save->Currency += FMath::Max(CurrencyAmount, 0);
	int32 Lvl = 1, Cur = 0, Next = 0;
	XPForLevel(Save->XP, Lvl, Cur, Next);
	Save->Level = Lvl;

	// Deterministic unlocks on level gain (disclosed, no RNG/loot boxes).
	auto GrantPart = [this](const FName& Part)
	{
		if (!Save->OwnedParts.Contains(Part)) { Save->OwnedParts.Add(Part); }
	};
	auto GrantBlaster = [this](const FName& Blaster)
	{
		if (!Save->OwnedBlasters.Contains(Blaster)) { Save->OwnedBlasters.Add(Blaster); }
	};
	if (Lvl >= 2) { GrantPart(FName(TEXT("OpticRedDot"))); GrantPart(FName(TEXT("GripAngled"))); }
	if (Lvl >= 3) { GrantPart(FName(TEXT("EmitterLong"))); GrantBlaster(FName(TEXT("BlasterCompact"))); }
	if (Lvl >= 4) { GrantPart(FName(TEXT("CellXL"))); GrantPart(FName(TEXT("SkinCrimson"))); }
	if (Lvl >= 5) { GrantBlaster(FName(TEXT("BlasterLong"))); GrantPart(FName(TEXT("SkinArctic"))); GrantPart(FName(TEXT("CharmBolt"))); }
	if (Lvl >= 7) { GrantPart(FName(TEXT("SkinGold"))); GrantPart(FName(TEXT("CharmStar"))); }

	SaveNow();
	return FMath::Max(Lvl - OldLevel, 0);
}

FString UPhotonGameInstance::TodayString() const
{
	const FDateTime Now = FDateTime::Now();
	return FString::Printf(TEXT("%04d-%02d-%02d"), Now.GetYear(), Now.GetMonth(), Now.GetDay());
}

void UPhotonGameInstance::EnsureDailyCountersFresh()
{
	if (!Save)
	{
		return;
	}
	const FString Today = TodayString();
	if (Save->DailyChallengeDate != Today)
	{
		Save->DailyChallengeDate = Today;
		Save->DailyMatches = 0;
		Save->DailyTags = 0;
		Save->DailyBestWave = 0;
		SaveNow();
	}
}

FString UPhotonGameInstance::GetDailySummaryText() const
{
	if (!Save)
	{
		return FString();
	}
	return FString::Printf(TEXT("Play 1 match (%d/1) - Tag 10 drones (%d/10) - Reach Solo wave 3 (%d/3)"),
		FMath::Clamp(Save->DailyMatches, 0, 1), FMath::Clamp(Save->DailyTags, 0, 10), FMath::Clamp(Save->DailyBestWave, 0, 3));
}

void UPhotonGameInstance::ClaimDailyChallenge(int32 ChallengeIndex)
{
	if (!Save)
	{
		return;
	}
	// Currency amounts are fixed and disclosed in UI; backend claim endpoint
	// mirrors this when online. Guard: only once per counter reaching goal
	// per day is enforced by deducting a "claimed" offset stored in counters:
	// we simply require completion and grant, then zero that counter to
	// prevent repeat claims today (progress resets tomorrow anyway).
	auto Grant = [this](int32 Amount) { AwardProgress(0, Amount); };
	switch (ChallengeIndex)
	{
	case 1:
		if (IsDailyChallenge1Complete()) { Grant(100); Save->DailyMatches = -1000; SaveNow(); }
		break;
	case 2:
		if (IsDailyChallenge2Complete()) { Grant(150); Save->DailyTags = -1000; SaveNow(); }
		break;
	case 3:
		if (IsDailyChallenge3Complete()) { Grant(200); Save->DailyBestWave = -1000; SaveNow(); }
		break;
	default:
		break;
	}
}
