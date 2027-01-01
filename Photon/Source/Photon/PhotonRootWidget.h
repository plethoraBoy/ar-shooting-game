// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PhotonTypes.h"
#include "PhotonRootWidget.generated.h"

class UCanvasPanel;
class UTextBlock;
class UButton;
class UProgressBar;
class UBorder;
class UEditableTextBox;
class APhotonGameMode;
class UPhotonGameInstance;
class APhotonPlayerController;

/**
 * Entire game UI built in C++ (UMG). One root widget owns every screen;
 * screens are CanvasPanels toggled by ShowScreen(). GameMode state drives
 * automatic transitions (Lobby -> HUD -> Results). All buttons are wired
 * to real actions (backend calls failsoft to offline/local play with the
 * UI stating connection state honestly).
 */
UCLASS(BlueprintType, Blueprintable)
class UPhotonRootWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Photon|UI")
	void ShowScreen(FName ScreenName);

	UFUNCTION(BlueprintCallable, Category = "Photon|UI")
	void RefreshScreenFromGameMode();

	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

protected:
	UFUNCTION() void OnGuestPlay();
	UFUNCTION() void OnPlaySolo();
	UFUNCTION() void OnPlayFFA();
	UFUNCTION() void OnPlayTeams();
	UFUNCTION() void OnJoinRoomClicked();
	UFUNCTION() void OnHostStartClicked();
	UFUNCTION() void OnToggleReadyClicked();
	UFUNCTION() void OnToggleTeamClicked();
	UFUNCTION() void OnLeaveLobbyClicked();
	UFUNCTION() void OnOpenBlasterClicked();
	UFUNCTION() void OnOpenInventoryClicked();
	UFUNCTION() void OnOpenChallengesClicked();
	UFUNCTION() void OnOpenLeaderboardClicked();
	UFUNCTION() void OnOpenFriendsClicked();
	UFUNCTION() void OnOpenSettingsClicked();
	UFUNCTION() void OnOpenProfileClicked();
	UFUNCTION() void OnBackToMenuClicked();
	UFUNCTION() void OnCustomizeBackClicked();
	UFUNCTION() void OnPauseButtonClicked();
	UFUNCTION() void OnResumeClicked();
	UFUNCTION() void OnQuitToMenuClicked();
	UFUNCTION() void OnResultsMenuClicked();
	UFUNCTION() void OnResultsPlayAgainClicked();
	UFUNCTION() void OnFireButtonClicked();
	UFUNCTION() void OnCycleBlasterClicked();
	UFUNCTION() void OnCycleOpticClicked();
	UFUNCTION() void OnCycleEmitterClicked();
	UFUNCTION() void OnCycleGripClicked();
	UFUNCTION() void OnCycleCellClicked();
	UFUNCTION() void OnCycleSkinClicked();
	UFUNCTION() void OnCycleCharmClicked();
	UFUNCTION() void OnSaveLoadoutClicked();
	UFUNCTION() void OnClaimChallenge1Clicked();
	UFUNCTION() void OnClaimChallenge2Clicked();
	UFUNCTION() void OnClaimChallenge3Clicked();
	UFUNCTION() void OnClaimDailyRewardClicked();
	UFUNCTION() void OnToggleHapticsClicked();
	UFUNCTION() void OnToggleFlashClicked();
	UFUNCTION() void OnResetSaveClicked();
	UFUNCTION() void OnSendFriendRequestClicked();
	UFUNCTION() void OnEndSoloRunClicked();

private:
	// ---- construction helpers ----
	UCanvasPanel* MakeScreenPanel(const FName& Name, FLinearColor Background);
	void AddFullScreenBackground(UCanvasPanel* Panel, FLinearColor Color);
	UTextBlock* AddText(UWidget* Parent, const FString& Text, int32 FontSize, FLinearColor Color,
		FVector2D AnchorMin, FVector2D AnchorMax, FVector2D OffsetMin, FVector2D OffsetMax,
		bool bCenterJustify = false, bool bWrap = true);
	UButton* AddButton(UWidget* Parent, const FString& Label, FLinearColor Background,
		FVector2D AnchorMin, FVector2D AnchorMax, FVector2D OffsetMin, FVector2D OffsetMax);
	UProgressBar* AddBar(UWidget* Parent, FLinearColor Fill,
		FVector2D AnchorMin, FVector2D AnchorMax, FVector2D OffsetMin, FVector2D OffsetMax);
	void Place(UCanvasPanel* Parent, UWidget* Child, FVector2D AnchorMin, FVector2D AnchorMax, FVector2D OffsetMin, FVector2D OffsetMax);
	void BuildSplash();
	void BuildOnboarding();
	void BuildMenu();
	void BuildLobby();
	void BuildHud();
	void BuildPause();
	void BuildResults();
	void BuildCustomize();
	void BuildInventory();
	void BuildChallenges();
	void BuildLeaderboard();
	void BuildFriends();
	void BuildSettings();
	void BuildProfile();

	APhotonGameMode* ResolveGameMode();
	UPhotonGameInstance* ResolveInstance();
	APhotonPlayerController* ResolveController();
	void RefreshMenuProfile();
	void RefreshCustomizeText();
	void RefreshInventoryText();
	void RefreshChallengesText();
	void RefreshSettingsText();
	void RefreshProfileText();
	void SetCursorForScreen();
	void CycleLoadoutField(int32 FieldIndex);
	FLinearColor TeamAccentColor() const;

	UPROPERTY() TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY() TObjectPtr<UCanvasPanel> SplashPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> OnboardingPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> MenuPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> LobbyPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> HudPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> PausePanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> ResultsPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> CustomizePanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> InventoryPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> ChallengesPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> LeaderboardPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> FriendsPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> SettingsPanel;
	UPROPERTY() TObjectPtr<UCanvasPanel> ProfilePanel;

	UPROPERTY() TObjectPtr<UTextBlock> SplashStatusText;
	UPROPERTY() TObjectPtr<UEditableTextBox> NameTextBox;
	UPROPERTY() TObjectPtr<UTextBlock> MenuProfileText;
	UPROPERTY() TObjectPtr<UTextBlock> MenuStatusText;
	UPROPERTY() TObjectPtr<UTextBlock> LobbyText;
	UPROPERTY() TObjectPtr<UEditableTextBox> RoomCodeTextBox;
	UPROPERTY() TObjectPtr<UTextBlock> LobbyStatusText;

	UPROPERTY() TObjectPtr<UProgressBar> HealthBar;
	UPROPERTY() TObjectPtr<UProgressBar> ShieldBar;
	UPROPERTY() TObjectPtr<UProgressBar> EnergyBar;
	UPROPERTY() TObjectPtr<UTextBlock> ScoreText;
	UPROPERTY() TObjectPtr<UTextBlock> TimerText;
	UPROPERTY() TObjectPtr<UTextBlock> WaveText;
	UPROPERTY() TObjectPtr<UTextBlock> HitmarkerText;
	UPROPERTY() TObjectPtr<UTextBlock> CountdownText;
	UPROPERTY() TObjectPtr<UTextBlock> TrackingHudText;
	UPROPERTY() TObjectPtr<UBorder> DamageBorder;

	UPROPERTY() TObjectPtr<UTextBlock> ResultsText;
	UPROPERTY() TObjectPtr<UTextBlock> CustomizeText;
	UPROPERTY() TObjectPtr<UTextBlock> InventoryText;
	UPROPERTY() TObjectPtr<UTextBlock> ChallengesText;
	UPROPERTY() TObjectPtr<UTextBlock> LeaderboardText;
	UPROPERTY() TObjectPtr<UTextBlock> FriendsText;
	UPROPERTY() TObjectPtr<UEditableTextBox> FriendCodeTextBox;
	UPROPERTY() TObjectPtr<UTextBlock> SettingsText;
	UPROPERTY() TObjectPtr<UTextBlock> ProfileDetailText;

	FName CurrentScreen = TEXT("Splash");
	float SplashTimer = 0.0f;
	float TickRefreshTimer = 0.0f;
	bool bOpenedCustomizeFromPause = false;
	bool bConfirmResetSave = false;
	int32 LastShownWave = -1;
	FString PendingLeaderboardText;
	bool bLeaderboardDirty = false;
	FString PendingFriendsText;
	bool bFriendsDirty = false;
};
