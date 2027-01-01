// Copyright Project Photon contributors. Original code.
#include "PhotonRootWidget.h"
#include "PhotonGameMode.h"
#include "PhotonGameInstance.h"
#include "PhotonSaveGame.h"
#include "PhotonBackendClient.h"
#include "PhotonPlayerController.h"
#include "PhotonARPawn.h"
#include "PhotonBlaster.h"
#include "ARBlueprintLibrary.h"

#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/ProgressBar.h"
#include "Components/Border.h"
#include "Components/EditableTextBox.h"
#include "Blueprint/WidgetTree.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const FLinearColor C_BG(0.030f, 0.050f, 0.100f, 0.97f);
	const FLinearColor C_Accent(0.000f, 0.800f, 1.000f, 1.0f);
	const FLinearColor C_Accent2(1.000f, 0.450f, 0.150f, 1.0f);
	const FLinearColor C_Good(0.200f, 0.900f, 0.400f, 1.0f);
	const FLinearColor C_Bad(1.000f, 0.250f, 0.300f, 1.0f);
	const FLinearColor C_Text(0.950f, 0.970f, 1.000f, 1.0f);
	const FLinearColor C_Dim(0.620f, 0.680f, 0.780f, 1.0f);
	const FLinearColor C_BtnPri(0.000f, 0.380f, 0.550f, 1.0f);
	const FLinearColor C_BtnSec(0.120f, 0.160f, 0.240f, 1.0f);
	const FLinearColor C_BtnTeam(0.550f, 0.220f, 0.050f, 1.0f);

	FName UniqueName(const TCHAR* Prefix)
	{
		static int32 Counter = 0;
		++Counter;
		return FName(*FString::Printf(TEXT("%s_%d"), Prefix, Counter));
	}

	FString FormatClock(float Seconds)
	{
		const int32 Total = FMath::Max(FMath::RoundToInt(Seconds), 0);
		return FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60);
	}
}

void UPhotonRootWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// IMPORTANT: build the widget tree here, not in NativeConstruct.
	// UUserWidget::RebuildWidget reads WidgetTree->RootWidget and takes its
	// Slate widget BEFORE OnWidgetRebuilt -> NativeConstruct runs, so a tree
	// first assembled in NativeConstruct would never be rooted on screen.
	BuildSplash();
	BuildOnboarding();
	BuildMenu();
	BuildLobby();
	BuildHud();
	BuildPause();
	BuildResults();
	BuildCustomize();
	BuildInventory();
	BuildChallenges();
	BuildLeaderboard();
	BuildFriends();
	BuildSettings();
	BuildProfile();

	ShowScreen(TEXT("Splash"));
	SplashTimer = 0.0f;
}

void UPhotonRootWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// Tree is built in NativeOnInitialized; nothing extra required here.
}

// ============================ helpers ============================

namespace
{
	FAnchors MakeAnchors(FVector2D Minimum, FVector2D Maximum)
	{
		FAnchors Anchors;
		Anchors.Minimum = Minimum;
		Anchors.Maximum = Maximum;
		return Anchors;
	}
}

void UPhotonRootWidget::Place(UCanvasPanel* Parent, UWidget* Child, FVector2D AnchorMin, FVector2D AnchorMax, FVector2D OffsetMin, FVector2D OffsetMax)
{
	(void)Parent;
	if (UCanvasPanelSlot* PanelSlot = Cast<UCanvasPanelSlot>(Child->Slot))
	{
		PanelSlot->SetAnchors(MakeAnchors(AnchorMin, AnchorMax));
		PanelSlot->SetOffsets(FMargin(OffsetMin.X, OffsetMin.Y, OffsetMax.X, OffsetMax.Y));
	}
}

UCanvasPanel* UPhotonRootWidget::MakeScreenPanel(const FName& Name, FLinearColor Background)
{
	// Dedicated root canvas holds every screen panel; hiding one screen
	// must never hide its siblings (so the root is NOT a screen itself).
	if (!RootCanvas)
	{
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PhotonRootCanvas"));
		WidgetTree->RootWidget = RootCanvas;
	}
	UCanvasPanel* Panel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), Name);
	UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(Panel);
	PanelSlot->SetAnchors(MakeAnchors(FVector2D(0.0f, 0.0f), FVector2D(1.0f, 1.0f)));
	PanelSlot->SetOffsets(FMargin(0.0f));
	AddFullScreenBackground(Panel, Background);
	Panel->SetVisibility(ESlateVisibility::Hidden);
	return Panel;
}

void UPhotonRootWidget::AddFullScreenBackground(UCanvasPanel* Panel, FLinearColor Color)
{
	if (Color.A <= 0.0f)
	{
		return;
	}
	UBorder* Bg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), UniqueName(TEXT("BG")));
	Bg->SetBrushColor(Color);
	UCanvasPanelSlot* PanelSlot = Panel->AddChildToCanvas(Bg);
	PanelSlot->SetAnchors(MakeAnchors(FVector2D(0.0f, 0.0f), FVector2D(1.0f, 1.0f)));
	PanelSlot->SetOffsets(FMargin(0.0f));
}

UTextBlock* UPhotonRootWidget::AddText(UWidget* Parent, const FString& Text, int32 FontSize, FLinearColor Color,
	FVector2D AnchorMin, FVector2D AnchorMax, FVector2D OffsetMin, FVector2D OffsetMax, bool bCenterJustify, bool bWrap)
{
	UTextBlock* TB = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), UniqueName(TEXT("TB")));
	TB->SetText(FText::FromString(Text));
	FSlateFontInfo Font = TB->GetFont();
	Font.Size = FontSize;
	TB->SetFont(Font);
	TB->SetColorAndOpacity(FSlateColor(Color));
	if (bCenterJustify) { TB->SetJustification(ETextJustify::Center); }
	TB->SetAutoWrapText(bWrap);

	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(Parent))
	{
		Canvas->AddChildToCanvas(TB);
		Place(Canvas, TB, AnchorMin, AnchorMax, OffsetMin, OffsetMax);
	}
	else if (UPanelWidget* PW = Cast<UPanelWidget>(Parent))
	{
		PW->AddChild(TB);
	}
	return TB;
}

UButton* UPhotonRootWidget::AddButton(UWidget* Parent, const FString& Label, FLinearColor Background,
	FVector2D AnchorMin, FVector2D AnchorMax, FVector2D OffsetMin, FVector2D OffsetMax)
{
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), UniqueName(TEXT("Btn")));
	Btn->SetBackgroundColor(Background);

	UTextBlock* TB = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), UniqueName(TEXT("BtnTB")));
	TB->SetText(FText::FromString(Label));
	FSlateFontInfo Font = TB->GetFont();
	Font.Size = 22;
	TB->SetFont(Font);
	TB->SetColorAndOpacity(FSlateColor(C_Text));
	TB->SetJustification(ETextJustify::Center);
	Btn->AddChild(TB);

	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(Parent))
	{
		Canvas->AddChildToCanvas(Btn);
		Place(Canvas, Btn, AnchorMin, AnchorMax, OffsetMin, OffsetMax);
	}
	else if (UPanelWidget* PW = Cast<UPanelWidget>(Parent))
	{
		PW->AddChild(Btn);
	}
	return Btn;
}

UProgressBar* UPhotonRootWidget::AddBar(UWidget* Parent, FLinearColor Fill,
	FVector2D AnchorMin, FVector2D AnchorMax, FVector2D OffsetMin, FVector2D OffsetMax)
{
	UProgressBar* Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), UniqueName(TEXT("Bar")));
	Bar->SetFillColorAndOpacity(Fill);
	Bar->SetPercent(1.0f);
	if (UCanvasPanel* Canvas = Cast<UCanvasPanel>(Parent))
	{
		Canvas->AddChildToCanvas(Bar);
		Place(Canvas, Bar, AnchorMin, AnchorMax, OffsetMin, OffsetMax);
	}
	else if (UPanelWidget* PW = Cast<UPanelWidget>(Parent))
	{
		PW->AddChild(Bar);
	}
	return Bar;
}

APhotonGameMode* UPhotonRootWidget::ResolveGameMode()
{
	if (UWorld* World = GetWorld())
	{
		return Cast<APhotonGameMode>(World->GetAuthGameMode());
	}
	return nullptr;
}

UPhotonGameInstance* UPhotonRootWidget::ResolveInstance()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		return Cast<UPhotonGameInstance>(GI);
	}
	return nullptr;
}

APhotonPlayerController* UPhotonRootWidget::ResolveController()
{
	if (UWorld* World = GetWorld())
	{
		return Cast<APhotonPlayerController>(World->GetFirstPlayerController());
	}
	return nullptr;
}

FLinearColor UPhotonRootWidget::TeamAccentColor() const
{
	APhotonGameMode* GM = const_cast<UPhotonRootWidget*>(this)->ResolveGameMode();
	if (GM)
	{
		for (const FPhotonLobbyPlayer& P : GM->LobbyPlayers)
		{
			if (P.bIsLocal)
			{
				return P.TeamIndex == 0 ? C_Accent : C_Accent2;
			}
		}
	}
	return C_Accent;
}

// ============================ screens ============================

void UPhotonRootWidget::BuildSplash()
{
	SplashPanel = MakeScreenPanel(TEXT("Splash"), C_BG);
	AddText(SplashPanel, TEXT("PHOTON"), 72, C_Accent, FVector2D(0.1f, 0.28f), FVector2D(0.9f, 0.40f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	AddText(SplashPanel, TEXT("AR LASER TAG PARTY"), 26, C_Text, FVector2D(0.1f, 0.40f), FVector2D(0.9f, 0.46f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	SplashStatusText = AddText(SplashPanel, TEXT("Starting AR..."), 18, C_Dim, FVector2D(0.1f, 0.55f), FVector2D(0.9f, 0.62f), FVector2D(0, 0), FVector2D(0, 0), true);
	AddText(SplashPanel, TEXT("Play only in a clear, well-lit private space.\nPivot in place - do not walk while staring at your phone.\nContains flashing effects (reducible in Settings)."),
		16, C_Dim, FVector2D(0.08f, 0.78f), FVector2D(0.92f, 0.92f), FVector2D(0, 0), FVector2D(0, 0), true);
}

void UPhotonRootWidget::BuildOnboarding()
{
	OnboardingPanel = MakeScreenPanel(TEXT("Onboarding"), C_BG);
	AddText(OnboardingPanel, TEXT("WELCOME, PLAYER"), 34, C_Accent, FVector2D(0.08f, 0.06f), FVector2D(0.92f, 0.13f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	AddText(OnboardingPanel,
		TEXT("Your phone is the blaster. No vests, no extra gear.\n\n")
		TEXT("SAFETY FIRST\n")
		TEXT("- Play in a private, well-lit, obstacle-free space (living room, yard).\n")
		TEXT("- Everyone in the room must consent. Never point gameplay at bystanders.\n")
		TEXT("- Stand and pivot to aim - never walk/run while looking at the screen.\n")
		TEXT("- Camera permission powers AR. Location stays on-device for nearby play.\n\n")
		TEXT("Pick a display name (guest account - no password needed), or change it later in Profile."),
		18, C_Text, FVector2D(0.08f, 0.15f), FVector2D(0.92f, 0.52f), FVector2D(0, 0), FVector2D(0, 0));
	NameTextBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), UniqueName(TEXT("NameBox")));
	NameTextBox->SetHintText(FText::FromString(TEXT("Display name")));
	OnboardingPanel->AddChildToCanvas(NameTextBox);
	Place(OnboardingPanel, NameTextBox, FVector2D(0.15f, 0.54f), FVector2D(0.85f, 0.60f), FVector2D(0, 0), FVector2D(0, 0));
	UButton* PlayBtn = AddButton(OnboardingPanel, TEXT("PLAY AS GUEST"), C_BtnPri, FVector2D(0.18f, 0.64f), FVector2D(0.82f, 0.72f), FVector2D(0, 0), FVector2D(0, 0));
	PlayBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnGuestPlay);
	AddText(OnboardingPanel, TEXT("Progress/inventory sync to the Photon backend when online.\nFully playable offline (Solo + local practice lobbies)."),
		15, C_Dim, FVector2D(0.08f, 0.76f), FVector2D(0.92f, 0.84f), FVector2D(0, 0), FVector2D(0, 0), true);
}

void UPhotonRootWidget::BuildMenu()
{
	MenuPanel = MakeScreenPanel(TEXT("Menu"), C_BG);
	AddText(MenuPanel, TEXT("PHOTON"), 40, C_Accent, FVector2D(0.08f, 0.02f), FVector2D(0.92f, 0.09f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	MenuProfileText = AddText(MenuPanel, TEXT("Player"), 18, C_Text, FVector2D(0.08f, 0.09f), FVector2D(0.92f, 0.16f), FVector2D(0, 0), FVector2D(0, 0), true);
	MenuStatusText = AddText(MenuPanel, TEXT(""), 14, C_Dim, FVector2D(0.08f, 0.16f), FVector2D(0.92f, 0.19f), FVector2D(0, 0), FVector2D(0, 0), true);

	UButton* SoloBtn = AddButton(MenuPanel, TEXT("SOLO - DRONE SURVIVAL"), C_BtnPri, FVector2D(0.14f, 0.21f), FVector2D(0.86f, 0.28f), FVector2D(0, 0), FVector2D(0, 0));
	SoloBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnPlaySolo);
	UButton* FFABtn = AddButton(MenuPanel, TEXT("FREE FOR ALL  (UP TO 4)"), C_BtnSec, FVector2D(0.14f, 0.295f), FVector2D(0.86f, 0.360f), FVector2D(0, 0), FVector2D(0, 0));
	FFABtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnPlayFFA);
	UButton* TeamsBtn = AddButton(MenuPanel, TEXT("TEAMS 3v3  (UP TO 6)"), C_BtnTeam, FVector2D(0.14f, 0.375f), FVector2D(0.86f, 0.440f), FVector2D(0, 0), FVector2D(0, 0));
	TeamsBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnPlayTeams);

	// Two-column secondary row grid.
	UButton* B1 = AddButton(MenuPanel, TEXT("BLASTER"), C_BtnSec, FVector2D(0.06f, 0.46f), FVector2D(0.49f, 0.52f), FVector2D(0, 0), FVector2D(0, 0));
	B1->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenBlasterClicked);
	UButton* B2 = AddButton(MenuPanel, TEXT("INVENTORY"), C_BtnSec, FVector2D(0.51f, 0.46f), FVector2D(0.94f, 0.52f), FVector2D(0, 0), FVector2D(0, 0));
	B2->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenInventoryClicked);

	UButton* B3 = AddButton(MenuPanel, TEXT("DAILIES"), C_BtnSec, FVector2D(0.06f, 0.54f), FVector2D(0.49f, 0.60f), FVector2D(0, 0), FVector2D(0, 0));
	B3->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenChallengesClicked);
	UButton* B4 = AddButton(MenuPanel, TEXT("LEADERBOARD"), C_BtnSec, FVector2D(0.51f, 0.54f), FVector2D(0.94f, 0.60f), FVector2D(0, 0), FVector2D(0, 0));
	B4->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenLeaderboardClicked);

	UButton* B5 = AddButton(MenuPanel, TEXT("FRIENDS"), C_BtnSec, FVector2D(0.06f, 0.62f), FVector2D(0.49f, 0.68f), FVector2D(0, 0), FVector2D(0, 0));
	B5->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenFriendsClicked);
	UButton* B6 = AddButton(MenuPanel, TEXT("PROFILE"), C_BtnSec, FVector2D(0.51f, 0.62f), FVector2D(0.94f, 0.68f), FVector2D(0, 0), FVector2D(0, 0));
	B6->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenProfileClicked);

	UButton* B7 = AddButton(MenuPanel, TEXT("CLAIM DAILY REWARD"), C_BtnPri, FVector2D(0.14f, 0.71f), FVector2D(0.86f, 0.77f), FVector2D(0, 0), FVector2D(0, 0));
	B7->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnClaimDailyRewardClicked);

	UButton* B8 = AddButton(MenuPanel, TEXT("SETTINGS"), C_BtnSec, FVector2D(0.30f, 0.80f), FVector2D(0.70f, 0.86f), FVector2D(0, 0), FVector2D(0, 0));
	B8->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenSettingsClicked);

	AddText(MenuPanel, TEXT("Same-room play: everyone uses their own phone.\nShare the 4-letter room code, or join nearby/hosted lobby."),
		14, C_Dim, FVector2D(0.08f, 0.89f), FVector2D(0.92f, 0.97f), FVector2D(0, 0), FVector2D(0, 0), true);
}

void UPhotonRootWidget::BuildLobby()
{
	LobbyPanel = MakeScreenPanel(TEXT("Lobby"), C_BG);
	AddText(LobbyPanel, TEXT("MATCH LOBBY"), 32, C_Accent, FVector2D(0.08f, 0.03f), FVector2D(0.92f, 0.10f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	LobbyText = AddText(LobbyPanel, TEXT("..."), 20, C_Text, FVector2D(0.08f, 0.11f), FVector2D(0.92f, 0.42f), FVector2D(0, 0), FVector2D(0, 0));
	LobbyStatusText = AddText(LobbyPanel, TEXT(""), 16, C_Dim, FVector2D(0.08f, 0.43f), FVector2D(0.92f, 0.48f), FVector2D(0, 0), FVector2D(0, 0), true);

	RoomCodeTextBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), UniqueName(TEXT("RoomBox")));
	RoomCodeTextBox->SetHintText(FText::FromString(TEXT("ROOM CODE (4 LETTERS)")));
	LobbyPanel->AddChildToCanvas(RoomCodeTextBox);
	Place(LobbyPanel, RoomCodeTextBox, FVector2D(0.10f, 0.50f), FVector2D(0.62f, 0.57f), FVector2D(0, 0), FVector2D(0, 0));

	UButton* JoinBtn = AddButton(LobbyPanel, TEXT("JOIN"), C_BtnPri, FVector2D(0.65f, 0.50f), FVector2D(0.90f, 0.57f), FVector2D(0, 0), FVector2D(0, 0));
	JoinBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnJoinRoomClicked);

	UButton* ReadyBtn = AddButton(LobbyPanel, TEXT("READY"), C_Good, FVector2D(0.10f, 0.60f), FVector2D(0.49f, 0.68f), FVector2D(0, 0), FVector2D(0, 0));
	ReadyBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnToggleReadyClicked);
	UButton* TeamBtn = AddButton(LobbyPanel, TEXT("SWITCH TEAM"), C_BtnSec, FVector2D(0.51f, 0.60f), FVector2D(0.90f, 0.68f), FVector2D(0, 0), FVector2D(0, 0));
	TeamBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnToggleTeamClicked);

	UButton* StartBtn = AddButton(LobbyPanel, TEXT("HOST: START MATCH"), C_BtnPri, FVector2D(0.10f, 0.71f), FVector2D(0.90f, 0.80f), FVector2D(0, 0), FVector2D(0, 0));
	StartBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnHostStartClicked);

	UButton* LeaveBtn = AddButton(LobbyPanel, TEXT("LEAVE LOBBY"), C_BtnSec, FVector2D(0.25f, 0.84f), FVector2D(0.75f, 0.90f), FVector2D(0, 0), FVector2D(0, 0));
	LeaveBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnLeaveLobbyClicked);
}

void UPhotonRootWidget::BuildHud()
{
	HudPanel = MakeScreenPanel(TEXT("Hud"), FLinearColor(0, 0, 0, 0));

	// Damage vignette border (bottom layer, alpha animated).
	DamageBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), UniqueName(TEXT("DmgBorder")));
	DamageBorder->SetBrushColor(FLinearColor(1.0f, 0.1f, 0.1f, 0.0f));
	UCanvasPanelSlot* DmgSlot = HudPanel->AddChildToCanvas(DamageBorder);
	DmgSlot->SetAnchors(MakeAnchors(FVector2D(0.0f, 0.0f), FVector2D(1.0f, 1.0f)));
	DmgSlot->SetOffsets(FMargin(0.0f));

	ScoreText = AddText(HudPanel, TEXT("SCORE 0"), 22, C_Text, FVector2D(0.03f, 0.02f), FVector2D(0.45f, 0.08f), FVector2D(0, 0), FVector2D(0, 0));
	TimerText = AddText(HudPanel, TEXT("3:00"), 26, C_Accent, FVector2D(0.40f, 0.02f), FVector2D(0.60f, 0.08f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	WaveText = AddText(HudPanel, TEXT(""), 18, C_Dim, FVector2D(0.03f, 0.08f), FVector2D(0.45f, 0.13f), FVector2D(0, 0), FVector2D(0, 0));

	UButton* PauseBtn = AddButton(HudPanel, TEXT("II"), C_BtnSec, FVector2D(0.88f, 0.02f), FVector2D(0.97f, 0.09f), FVector2D(0, 0), FVector2D(0, 0));
	PauseBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnPauseButtonClicked);

	AddText(HudPanel, TEXT("+"), 44, C_Accent, FVector2D(0.47f, 0.42f), FVector2D(0.53f, 0.52f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	HitmarkerText = AddText(HudPanel, TEXT("X"), 54, C_Accent2, FVector2D(0.45f, 0.38f), FVector2D(0.55f, 0.50f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	HitmarkerText->SetVisibility(ESlateVisibility::Hidden);
	CountdownText = AddText(HudPanel, TEXT(""), 64, C_Text, FVector2D(0.25f, 0.30f), FVector2D(0.75f, 0.38f), FVector2D(0, 0), FVector2D(0, 0), true, false);

	// Vitals bottom-left.
	AddText(HudPanel, TEXT("HEALTH"), 14, C_Text, FVector2D(0.03f, 0.74f), FVector2D(0.20f, 0.78f), FVector2D(0, 0), FVector2D(0, 0), false, false);
	HealthBar = AddBar(HudPanel, C_Good, FVector2D(0.03f, 0.78f), FVector2D(0.38f, 0.815f), FVector2D(0, 0), FVector2D(0, 0));
	AddText(HudPanel, TEXT("SHIELD"), 14, C_Text, FVector2D(0.03f, 0.825f), FVector2D(0.20f, 0.86f), FVector2D(0, 0), FVector2D(0, 0), false, false);
	ShieldBar = AddBar(HudPanel, C_Accent, FVector2D(0.03f, 0.86f), FVector2D(0.38f, 0.89f), FVector2D(0, 0), FVector2D(0, 0));
	AddText(HudPanel, TEXT("ENERGY"), 14, C_Text, FVector2D(0.03f, 0.895f), FVector2D(0.20f, 0.925f), FVector2D(0, 0), FVector2D(0, 0), false, false);
	EnergyBar = AddBar(HudPanel, C_Accent2, FVector2D(0.03f, 0.925f), FVector2D(0.38f, 0.955f), FVector2D(0, 0), FVector2D(0, 0));

	TrackingHudText = AddText(HudPanel, TEXT(""), 14, C_Dim, FVector2D(0.30f, 0.93f), FVector2D(0.68f, 0.98f), FVector2D(0, 0), FVector2D(0, 0), true);
	AddText(HudPanel, TEXT("AIM = CENTER  -  POINT PHONE LIKE A BLASTER"), 14, C_Text, FVector2D(0.28f, 0.86f), FVector2D(0.72f, 0.90f), FVector2D(0, 0), FVector2D(0, 0), true, false);

	UButton* FireBtn = AddButton(HudPanel, TEXT("FIRE"), C_BtnTeam, FVector2D(0.74f, 0.78f), FVector2D(0.97f, 0.94f), FVector2D(0, 0), FVector2D(0, 0));
	FireBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnFireButtonClicked);
}

void UPhotonRootWidget::BuildPause()
{
	PausePanel = MakeScreenPanel(TEXT("Pause"), FLinearColor(0.03f, 0.05f, 0.10f, 0.92f));
	AddText(PausePanel, TEXT("PAUSED"), 40, C_Accent, FVector2D(0.1f, 0.08f), FVector2D(0.9f, 0.16f), FVector2D(0, 0), FVector2D(0, 0), true, false);

	UButton* ResumeBtn = AddButton(PausePanel, TEXT("RESUME"), C_BtnPri, FVector2D(0.18f, 0.22f), FVector2D(0.82f, 0.32f), FVector2D(0, 0), FVector2D(0, 0));
	ResumeBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnResumeClicked);
	UButton* ArmoryBtn = AddButton(PausePanel, TEXT("BLASTER ARMORY"), C_BtnSec, FVector2D(0.18f, 0.36f), FVector2D(0.82f, 0.46f), FVector2D(0, 0), FVector2D(0, 0));
	ArmoryBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenBlasterClicked);
	UButton* SettingsBtn = AddButton(PausePanel, TEXT("SETTINGS"), C_BtnSec, FVector2D(0.18f, 0.50f), FVector2D(0.82f, 0.60f), FVector2D(0, 0), FVector2D(0, 0));
	SettingsBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenSettingsClicked);
	UButton* EndRunBtn = AddButton(PausePanel, TEXT("END SOLO RUN"), C_BtnTeam, FVector2D(0.18f, 0.64f), FVector2D(0.82f, 0.74f), FVector2D(0, 0), FVector2D(0, 0));
	EndRunBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnEndSoloRunClicked);
	UButton* QuitBtn = AddButton(PausePanel, TEXT("QUIT TO MENU"), C_BtnSec, FVector2D(0.18f, 0.78f), FVector2D(0.82f, 0.88f), FVector2D(0, 0), FVector2D(0, 0));
	QuitBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnQuitToMenuClicked);
}

void UPhotonRootWidget::BuildResults()
{
	ResultsPanel = MakeScreenPanel(TEXT("Results"), C_BG);
	AddText(ResultsPanel, TEXT("RESULTS"), 36, C_Accent, FVector2D(0.1f, 0.05f), FVector2D(0.9f, 0.12f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	ResultsText = AddText(ResultsPanel, TEXT("..."), 22, C_Text, FVector2D(0.08f, 0.14f), FVector2D(0.92f, 0.62f), FVector2D(0, 0), FVector2D(0, 0));
	UButton* AgainBtn = AddButton(ResultsPanel, TEXT("PLAY AGAIN"), C_BtnPri, FVector2D(0.14f, 0.66f), FVector2D(0.86f, 0.76f), FVector2D(0, 0), FVector2D(0, 0));
	AgainBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnResultsPlayAgainClicked);
	UButton* MenuBtn = AddButton(ResultsPanel, TEXT("MAIN MENU"), C_BtnSec, FVector2D(0.14f, 0.80f), FVector2D(0.86f, 0.90f), FVector2D(0, 0), FVector2D(0, 0));
	MenuBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnResultsMenuClicked);
}

void UPhotonRootWidget::BuildCustomize()
{
	CustomizePanel = MakeScreenPanel(TEXT("Customize"), FLinearColor(0.03f, 0.05f, 0.10f, 0.55f));
	AddText(CustomizePanel, TEXT("BLASTER ARMORY"), 32, C_Accent, FVector2D(0.08f, 0.02f), FVector2D(0.92f, 0.09f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	CustomizeText = AddText(CustomizePanel, TEXT(""), 20, C_Text, FVector2D(0.06f, 0.10f), FVector2D(0.62f, 0.42f), FVector2D(0, 0), FVector2D(0, 0));
	AddText(CustomizePanel, TEXT("Your blaster is centered in view.\nChanges apply instantly."), 15, C_Dim,
		FVector2D(0.06f, 0.42f), FVector2D(0.62f, 0.50f), FVector2D(0, 0), FVector2D(0, 0));

	// Right column slot cyclers.
	UButton* CycBlaster = AddButton(CustomizePanel, TEXT("BLASTER >"), C_BtnSec, FVector2D(0.64f, 0.10f), FVector2D(0.96f, 0.165f), FVector2D(0, 0), FVector2D(0, 0));
	CycBlaster->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnCycleBlasterClicked);
	UButton* CycOptic = AddButton(CustomizePanel, TEXT("OPTIC >"), C_BtnSec, FVector2D(0.64f, 0.18f), FVector2D(0.96f, 0.245f), FVector2D(0, 0), FVector2D(0, 0));
	CycOptic->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnCycleOpticClicked);
	UButton* CycEmitter = AddButton(CustomizePanel, TEXT("EMITTER >"), C_BtnSec, FVector2D(0.64f, 0.26f), FVector2D(0.96f, 0.325f), FVector2D(0, 0), FVector2D(0, 0));
	CycEmitter->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnCycleEmitterClicked);
	UButton* CycGrip = AddButton(CustomizePanel, TEXT("GRIP >"), C_BtnSec, FVector2D(0.64f, 0.34f), FVector2D(0.96f, 0.405f), FVector2D(0, 0), FVector2D(0, 0));
	CycGrip->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnCycleGripClicked);
	UButton* CycCell = AddButton(CustomizePanel, TEXT("ENERGY CELL >"), C_BtnSec, FVector2D(0.64f, 0.42f), FVector2D(0.96f, 0.485f), FVector2D(0, 0), FVector2D(0, 0));
	CycCell->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnCycleCellClicked);
	UButton* CycSkin = AddButton(CustomizePanel, TEXT("SKIN / ACCENT >"), C_BtnSec, FVector2D(0.64f, 0.50f), FVector2D(0.96f, 0.565f), FVector2D(0, 0), FVector2D(0, 0));
	CycSkin->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnCycleSkinClicked);
	UButton* CycCharm = AddButton(CustomizePanel, TEXT("CHARM >"), C_BtnSec, FVector2D(0.64f, 0.58f), FVector2D(0.96f, 0.645f), FVector2D(0, 0), FVector2D(0, 0));
	CycCharm->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnCycleCharmClicked);

	UButton* SaveBtn = AddButton(CustomizePanel, TEXT("SAVE LOADOUT"), C_BtnPri, FVector2D(0.10f, 0.72f), FVector2D(0.90f, 0.82f), FVector2D(0, 0), FVector2D(0, 0));
	SaveBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnSaveLoadoutClicked);
	UButton* BackBtn = AddButton(CustomizePanel, TEXT("BACK"), C_BtnSec, FVector2D(0.25f, 0.86f), FVector2D(0.75f, 0.93f), FVector2D(0, 0), FVector2D(0, 0));
	BackBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnCustomizeBackClicked);
}

void UPhotonRootWidget::BuildInventory()
{
	InventoryPanel = MakeScreenPanel(TEXT("Inventory"), C_BG);
	AddText(InventoryPanel, TEXT("INVENTORY"), 32, C_Accent, FVector2D(0.08f, 0.03f), FVector2D(0.92f, 0.10f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	InventoryText = AddText(InventoryPanel, TEXT("..."), 19, C_Text, FVector2D(0.08f, 0.12f), FVector2D(0.92f, 0.78f), FVector2D(0, 0), FVector2D(0, 0));
	UButton* BackBtn = AddButton(InventoryPanel, TEXT("BACK"), C_BtnSec, FVector2D(0.28f, 0.84f), FVector2D(0.72f, 0.91f), FVector2D(0, 0), FVector2D(0, 0));
	BackBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnBackToMenuClicked);
}

void UPhotonRootWidget::BuildChallenges()
{
	ChallengesPanel = MakeScreenPanel(TEXT("Challenges"), C_BG);
	AddText(ChallengesPanel, TEXT("DAILY CHALLENGES"), 32, C_Accent, FVector2D(0.08f, 0.03f), FVector2D(0.92f, 0.10f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	ChallengesText = AddText(ChallengesPanel, TEXT("..."), 20, C_Text, FVector2D(0.08f, 0.12f), FVector2D(0.92f, 0.40f), FVector2D(0, 0), FVector2D(0, 0));
	AddText(ChallengesPanel, TEXT("Rewards: 100 / 150 / 200 L-Bucks. No auto-renew, no loot-box odds - fixed payouts."),
		15, C_Dim, FVector2D(0.08f, 0.42f), FVector2D(0.92f, 0.48f), FVector2D(0, 0), FVector2D(0, 0), true);
	UButton* Claim1Btn = AddButton(ChallengesPanel, TEXT("CLAIM: PLAY 1 MATCH"), C_BtnPri, FVector2D(0.14f, 0.51f), FVector2D(0.86f, 0.59f), FVector2D(0, 0), FVector2D(0, 0));
	Claim1Btn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnClaimChallenge1Clicked);
	UButton* Claim2Btn = AddButton(ChallengesPanel, TEXT("CLAIM: 10 TAGS"), C_BtnPri, FVector2D(0.14f, 0.62f), FVector2D(0.86f, 0.70f), FVector2D(0, 0), FVector2D(0, 0));
	Claim2Btn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnClaimChallenge2Clicked);
	UButton* Claim3Btn = AddButton(ChallengesPanel, TEXT("CLAIM: SOLO WAVE 3"), C_BtnPri, FVector2D(0.14f, 0.73f), FVector2D(0.86f, 0.81f), FVector2D(0, 0), FVector2D(0, 0));
	Claim3Btn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnClaimChallenge3Clicked);
	UButton* BackBtn = AddButton(ChallengesPanel, TEXT("BACK"), C_BtnSec, FVector2D(0.28f, 0.86f), FVector2D(0.72f, 0.93f), FVector2D(0, 0), FVector2D(0, 0));
	BackBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnBackToMenuClicked);
}

void UPhotonRootWidget::BuildLeaderboard()
{
	LeaderboardPanel = MakeScreenPanel(TEXT("Leaderboard"), C_BG);
	AddText(LeaderboardPanel, TEXT("LEADERBOARD"), 32, C_Accent, FVector2D(0.08f, 0.03f), FVector2D(0.92f, 0.10f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	LeaderboardText = AddText(LeaderboardPanel, TEXT("Loading..."), 19, C_Text, FVector2D(0.08f, 0.12f), FVector2D(0.92f, 0.74f), FVector2D(0, 0), FVector2D(0, 0));
	UButton* RefreshBtn = AddButton(LeaderboardPanel, TEXT("REFRESH"), C_BtnPri, FVector2D(0.10f, 0.78f), FVector2D(0.54f, 0.86f), FVector2D(0, 0), FVector2D(0, 0));
	RefreshBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnOpenLeaderboardClicked);
	UButton* BackBtn = AddButton(LeaderboardPanel, TEXT("BACK"), C_BtnSec, FVector2D(0.56f, 0.78f), FVector2D(0.90f, 0.86f), FVector2D(0, 0), FVector2D(0, 0));
	BackBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnBackToMenuClicked);
}

void UPhotonRootWidget::BuildFriends()
{
	FriendsPanel = MakeScreenPanel(TEXT("Friends"), C_BG);
	AddText(FriendsPanel, TEXT("FRIENDS"), 32, C_Accent, FVector2D(0.08f, 0.03f), FVector2D(0.92f, 0.10f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	FriendsText = AddText(FriendsPanel, TEXT("Loading..."), 19, C_Text, FVector2D(0.08f, 0.12f), FVector2D(0.92f, 0.58f), FVector2D(0, 0), FVector2D(0, 0));
	FriendCodeTextBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), UniqueName(TEXT("FriendBox")));
	FriendCodeTextBox->SetHintText(FText::FromString(TEXT("FRIEND USERNAME OR CODE")));
	FriendsPanel->AddChildToCanvas(FriendCodeTextBox);
	Place(FriendsPanel, FriendCodeTextBox, FVector2D(0.08f, 0.62f), FVector2D(0.62f, 0.69f), FVector2D(0, 0), FVector2D(0, 0));
	UButton* SendBtn = AddButton(FriendsPanel, TEXT("ADD"), C_BtnPri, FVector2D(0.65f, 0.62f), FVector2D(0.92f, 0.69f), FVector2D(0, 0), FVector2D(0, 0));
	SendBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnSendFriendRequestClicked);
	AddText(FriendsPanel, TEXT("Nearby discovery is opt-in. Friend codes only connect consenting players."),
		14, C_Dim, FVector2D(0.08f, 0.72f), FVector2D(0.92f, 0.78f), FVector2D(0, 0), FVector2D(0, 0), true);
	UButton* BackBtn = AddButton(FriendsPanel, TEXT("BACK"), C_BtnSec, FVector2D(0.28f, 0.84f), FVector2D(0.72f, 0.91f), FVector2D(0, 0), FVector2D(0, 0));
	BackBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnBackToMenuClicked);
}

void UPhotonRootWidget::BuildSettings()
{
	SettingsPanel = MakeScreenPanel(TEXT("Settings"), C_BG);
	AddText(SettingsPanel, TEXT("SETTINGS"), 32, C_Accent, FVector2D(0.08f, 0.03f), FVector2D(0.92f, 0.10f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	SettingsText = AddText(SettingsPanel, TEXT("..."), 18, C_Text, FVector2D(0.08f, 0.12f), FVector2D(0.92f, 0.34f), FVector2D(0, 0), FVector2D(0, 0));
	UButton* HapticsBtn = AddButton(SettingsPanel, TEXT("HAPTICS: TOGGLE"), C_BtnSec, FVector2D(0.12f, 0.38f), FVector2D(0.88f, 0.48f), FVector2D(0, 0), FVector2D(0, 0));
	HapticsBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnToggleHapticsClicked);
	UButton* FlashBtn = AddButton(SettingsPanel, TEXT("REDUCE FLASHING FX: TOGGLE"), C_BtnSec, FVector2D(0.12f, 0.52f), FVector2D(0.88f, 0.62f), FVector2D(0, 0), FVector2D(0, 0));
	FlashBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnToggleFlashClicked);
	UButton* ResetBtn = AddButton(SettingsPanel, TEXT("RESET SAVE DATA"), C_BtnTeam, FVector2D(0.12f, 0.66f), FVector2D(0.88f, 0.74f), FVector2D(0, 0), FVector2D(0, 0));
	ResetBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnResetSaveClicked);
	UButton* BackBtn = AddButton(SettingsPanel, TEXT("BACK"), C_BtnSec, FVector2D(0.28f, 0.84f), FVector2D(0.72f, 0.91f), FVector2D(0, 0), FVector2D(0, 0));
	BackBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnBackToMenuClicked);
}

void UPhotonRootWidget::BuildProfile()
{
	ProfilePanel = MakeScreenPanel(TEXT("Profile"), C_BG);
	AddText(ProfilePanel, TEXT("PROFILE"), 32, C_Accent, FVector2D(0.08f, 0.03f), FVector2D(0.92f, 0.10f), FVector2D(0, 0), FVector2D(0, 0), true, false);
	ProfileDetailText = AddText(ProfilePanel, TEXT("..."), 20, C_Text, FVector2D(0.08f, 0.12f), FVector2D(0.92f, 0.78f), FVector2D(0, 0), FVector2D(0, 0));
	UButton* BackBtn = AddButton(ProfilePanel, TEXT("BACK"), C_BtnSec, FVector2D(0.28f, 0.84f), FVector2D(0.72f, 0.91f), FVector2D(0, 0), FVector2D(0, 0));
	BackBtn->OnClicked.AddDynamic(this, &UPhotonRootWidget::OnBackToMenuClicked);
}

// ============================ screen mgmt ============================

void UPhotonRootWidget::ShowScreen(FName ScreenName)
{
	auto Show = [](UCanvasPanel* P, bool bShow) { if (P) { P->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Hidden); } };
	Show(SplashPanel, ScreenName == TEXT("Splash"));
	Show(OnboardingPanel, ScreenName == TEXT("Onboarding"));
	Show(MenuPanel, ScreenName == TEXT("Menu"));
	Show(LobbyPanel, ScreenName == TEXT("Lobby"));
	Show(HudPanel, ScreenName == TEXT("Hud"));
	Show(PausePanel, ScreenName == TEXT("Pause"));
	Show(ResultsPanel, ScreenName == TEXT("Results"));
	Show(CustomizePanel, ScreenName == TEXT("Customize"));
	Show(InventoryPanel, ScreenName == TEXT("Inventory"));
	Show(ChallengesPanel, ScreenName == TEXT("Challenges"));
	Show(LeaderboardPanel, ScreenName == TEXT("Leaderboard"));
	Show(FriendsPanel, ScreenName == TEXT("Friends"));
	Show(SettingsPanel, ScreenName == TEXT("Settings"));
	Show(ProfilePanel, ScreenName == TEXT("Profile"));
	CurrentScreen = ScreenName;
	SetCursorForScreen();

	if (ScreenName == TEXT("Menu")) { RefreshMenuProfile(); }
	if (ScreenName == TEXT("Customize")) { RefreshCustomizeText(); }
	if (ScreenName == TEXT("Inventory")) { RefreshInventoryText(); }
	if (ScreenName == TEXT("Challenges")) { RefreshChallengesText(); }
	if (ScreenName == TEXT("Settings")) { RefreshSettingsText(); }
	if (ScreenName == TEXT("Profile")) { RefreshProfileText(); }
}

void UPhotonRootWidget::SetCursorForScreen()
{
	APhotonPlayerController* PC = ResolveController();
	if (!PC)
	{
		return;
	}
	const bool bInMatch = (CurrentScreen == TEXT("Hud"));
	PC->bShowMouseCursor = !bInMatch;
}

void UPhotonRootWidget::RefreshScreenFromGameMode()
{
	APhotonGameMode* GM = ResolveGameMode();
	if (!GM)
	{
		return;
	}
	switch (GM->State)
	{
	case EPhotonMatchState::Paused:
		if (CurrentScreen != TEXT("Customize") && CurrentScreen != TEXT("Settings"))
		{
			ShowScreen(TEXT("Pause"));
		}
		break;
	case EPhotonMatchState::Playing:
	case EPhotonMatchState::Countdown:
		if (CurrentScreen != TEXT("Customize"))
		{
			ShowScreen(TEXT("Hud"));
		}
		break;
	case EPhotonMatchState::Results:
		if (ResultsText) { ResultsText->SetText(FText::FromString(GM->GetResultsSummaryText())); }
		ShowScreen(TEXT("Results"));
		break;
	case EPhotonMatchState::Lobby:
		if (CurrentScreen == TEXT("Menu") || CurrentScreen == TEXT("Results"))
		{
			ShowScreen(TEXT("Lobby"));
		}
		break;
	case EPhotonMatchState::Menu:
		if (CurrentScreen == TEXT("Hud") || CurrentScreen == TEXT("Pause") || CurrentScreen == TEXT("Results") || CurrentScreen == TEXT("Lobby"))
		{
			ShowScreen(TEXT("Menu"));
		}
		break;
	}
}

// ============================ refreshers ============================

void UPhotonRootWidget::RefreshMenuProfile()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (!GI || !GI->Save || !MenuProfileText)
	{
		return;
	}
	int32 Lvl = 1, Cur = 0, Next = 0;
	UPhotonGameInstance::XPForLevel(GI->Save->XP, Lvl, Cur, Next);
	MenuProfileText->SetText(FText::FromString(FString::Printf(TEXT("%s  -  Level %d  (%d XP)  -  %d L-Bucks"),
		*GI->Save->DisplayName, GI->Save->Level, GI->Save->XP, GI->Save->Currency)));
	if (MenuStatusText)
	{
		APhotonGameMode* GM = ResolveGameMode();
		const bool bOnline = GI->Backend && GI->Backend->bIsOnline;
		MenuStatusText->SetText(FText::FromString(FString::Printf(TEXT("%s%s"),
			bOnline ? TEXT("Backend: online  -  ") : TEXT("Backend: offline (local play)  -  "),
			GM ? *GM->TrackingStatusText : TEXT(""))));
	}
}

void UPhotonRootWidget::RefreshCustomizeText()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (!GI || !GI->Save || !CustomizeText)
	{
		return;
	}
	const FPhotonLoadout& L = GI->Save->Loadout;
	CustomizeText->SetText(FText::FromString(FString::Printf(
		TEXT("BLASTER\n  %s\nOPTIC\n  %s\nEMITTER\n  %s\nGRIP\n  %s\nENERGY CELL\n  %s\nSKIN\n  %s\nCHARM\n  %s"),
		*L.BlasterId.ToString(), *L.OpticId.ToString(), *L.EmitterId.ToString(), *L.GripId.ToString(),
		*L.CellId.ToString(), *L.SkinId.ToString(), *L.CharmId.ToString())));
}

void UPhotonRootWidget::RefreshInventoryText()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (!GI || !GI->Save || !InventoryText)
	{
		return;
	}
	FString Out = TEXT("BLASTERS OWNED\n");
	for (const FName& B : GI->Save->OwnedBlasters)
	{
		Out += FString::Printf(TEXT("  %s%s\n"), *B.ToString(), B == GI->Save->Loadout.BlasterId ? TEXT("  [equipped]") : TEXT(""));
	}
	Out += TEXT("\nPARTS OWNED\n");
	for (const FName& P : GI->Save->OwnedParts)
	{
		Out += FString::Printf(TEXT("  %s\n"), *P.ToString());
	}
	Out += TEXT("\nEquipped loadout is edited in the Blaster Armory.\nEarn L-Bucks and unlocks from matches, daily challenges, and level-ups. No paid loot boxes, no auto-renewing passes.");
	InventoryText->SetText(FText::FromString(Out));
}

void UPhotonRootWidget::RefreshChallengesText()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (!GI || !GI->Save || !ChallengesText)
	{
		return;
	}
	GI->EnsureDailyCountersFresh();
	ChallengesText->SetText(FText::FromString(FString::Printf(
		TEXT("Today (%s)\n\n1) Play 1 match ......... %s  (+100)\n2) Tag 10 drones ........ %s  (+150)\n3) Reach Solo wave 3 ..... %s  (+200)\n"),
		*GI->Save->DailyChallengeDate,
		GI->IsDailyChallenge1Complete() ? TEXT("COMPLETE - claim below") : TEXT("in progress"),
		GI->IsDailyChallenge2Complete() ? TEXT("COMPLETE - claim below") : TEXT("in progress"),
		GI->IsDailyChallenge3Complete() ? TEXT("COMPLETE - claim below") : TEXT("in progress"))));
}

void UPhotonRootWidget::RefreshSettingsText()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (!GI || !GI->Save || !SettingsText)
	{
		return;
	}
	SettingsText->SetText(FText::FromString(FString::Printf(
		TEXT("Haptics: %s\nReduce flashing FX: %s %s\n\nReduce Flashing dims muzzle flashes\nand hit flashes for photosensitivity.\n%s"),
		GI->Save->bHapticsEnabled ? TEXT("ON") : TEXT("OFF"),
		GI->Save->bReduceFlashing ? TEXT("ON") : TEXT("OFF"),
		GI->Save->bReduceFlashing ? TEXT("(photosafe)") : TEXT(""),
		bConfirmResetSave ? TEXT("Tap RESET again to confirm wiping all local progress.") : TEXT(""))));
}

void UPhotonRootWidget::RefreshProfileText()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (!GI || !GI->Save || !ProfileDetailText)
	{
		return;
	}
	int32 Lvl = 1, Cur = 0, Next = 0;
	UPhotonGameInstance::XPForLevel(GI->Save->XP, Lvl, Cur, Next);
	ProfileDetailText->SetText(FText::FromString(FString::Printf(
		TEXT("Name: %s\nLevel: %d  (XP %d, %d to next)\nL-Bucks: %d\n\nMatches played: %d\nMatches won: %d\nTotal tags: %d\nBest Solo wave: %d\nBest Solo score: %d\n\nEquipped blaster: %s"),
		*GI->Save->DisplayName, Lvl, Cur, Next, GI->Save->Currency,
		GI->Save->MatchesPlayed, GI->Save->MatchesWon, GI->Save->TotalKills,
		GI->Save->BestSoloWave, GI->Save->BestSoloScore,
		*GI->Save->Loadout.BlasterId.ToString())));
}

void UPhotonRootWidget::CycleLoadoutField(int32 FieldIndex)
{
	UPhotonGameInstance* GI = ResolveInstance();
	APhotonGameMode* GM = ResolveGameMode();
	if (!GI || !GI->Save)
	{
		return;
	}
	FPhotonLoadout& L = GI->Save->Loadout;

	auto Cycle = [](FName& Current, const TArray<FName>& Options)
	{
		int32 Idx = Options.IndexOfByKey(Current);
		Idx = (Idx + 1) % Options.Num();
		Current = Options[Idx];
	};

	switch (FieldIndex)
	{
	case 0: Cycle(L.BlasterId, { TEXT("BlasterMain"), TEXT("BlasterCompact"), TEXT("BlasterLong") }); break;
	case 1: Cycle(L.OpticId, { TEXT("OpticStandard"), TEXT("OpticRedDot"), TEXT("None") }); break;
	case 2: Cycle(L.EmitterId, { TEXT("EmitterStandard"), TEXT("EmitterLong"), TEXT("None") }); break;
	case 3: Cycle(L.GripId, { TEXT("GripStandard"), TEXT("GripAngled"), TEXT("None") }); break;
	case 4: Cycle(L.CellId, { TEXT("CellStandard"), TEXT("CellXL"), TEXT("None") }); break;
	case 5:
	{
		struct SkinDef { FName Id; FLinearColor Accent; };
		const TArray<SkinDef> Skins = {
			{ TEXT("SkinGunmetal"), FLinearColor(0.0f, 0.85f, 1.0f, 1.0f) },
			{ TEXT("SkinCrimson"), FLinearColor(1.0f, 0.15f, 0.25f, 1.0f) },
			{ TEXT("SkinArctic"), FLinearColor(0.75f, 0.90f, 1.0f, 1.0f) },
			{ TEXT("SkinToxic"), FLinearColor(0.40f, 1.00f, 0.20f, 1.0f) },
			{ TEXT("SkinViolet"), FLinearColor(0.70f, 0.30f, 1.00f, 1.0f) },
			{ TEXT("SkinGold"), FLinearColor(1.00f, 0.75f, 0.20f, 1.0f) }
		};
		int32 Idx = Skins.IndexOfByPredicate([&L](const SkinDef& S) { return S.Id == L.SkinId; });
		Idx = (Idx + 1) % Skins.Num();
		L.SkinId = Skins[Idx].Id;
		L.AccentColor = Skins[Idx].Accent;
		break;
	}
	case 6: Cycle(L.CharmId, { TEXT("None"), TEXT("CharmBolt"), TEXT("CharmStar") }); break;
	default: break;
	}

	if (GM)
	{
		if (APhotonPlayerController* PC = ResolveController())
		{
			if (APhotonARPawn* Pawn = Cast<APhotonARPawn>(PC->GetPawn()))
			{
				Pawn->ApplyLoadout(L);
			}
		}
	}
	GI->SaveNow();
	RefreshCustomizeText();
}

// ============================ handlers ============================

void UPhotonRootWidget::OnGuestPlay()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (GI && GI->Save)
	{
		FString Name = NameTextBox ? NameTextBox->GetText().ToString().TrimStartAndEnd() : FString();
		if (!Name.IsEmpty())
		{
			GI->Save->DisplayName = Name;
		}
		GI->Save->bOnboardingDone = true;
		GI->SaveNow();
		if (GI->Backend)
		{
			FOnBackendResponse Done;
			GI->Backend->GuestLogin(GI->Save->DeviceId, GI->Save->DisplayName, Done);
		}
	}
	ShowScreen(TEXT("Menu"));
}

void UPhotonRootWidget::OnPlaySolo()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->StartSoloMatch();
	}
	ShowScreen(TEXT("Hud"));
}

void UPhotonRootWidget::OnPlayFFA()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->CreateMultiplayerMatch(EPhotonMatchMode::FreeForAll);
	}
	ShowScreen(TEXT("Lobby"));
}

void UPhotonRootWidget::OnPlayTeams()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->CreateMultiplayerMatch(EPhotonMatchMode::Teams);
	}
	ShowScreen(TEXT("Lobby"));
}

void UPhotonRootWidget::OnJoinRoomClicked()
{
	APhotonGameMode* GM = ResolveGameMode();
	const FString Code = RoomCodeTextBox ? RoomCodeTextBox->GetText().ToString() : FString();
	if (GM && !Code.TrimStartAndEnd().IsEmpty())
	{
		GM->JoinMultiplayerByCode(Code);
		if (LobbyStatusText) { LobbyStatusText->SetText(FText::FromString(TEXT("Joining... (backend)"))); }
	}
}

void UPhotonRootWidget::OnHostStartClicked()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->HostStartMatch();
	}
}

void UPhotonRootWidget::OnToggleReadyClicked()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->ToggleLocalReady();
	}
}

void UPhotonRootWidget::OnToggleTeamClicked()
{
	APhotonGameMode* GM = ResolveGameMode();
	if (!GM)
	{
		return;
	}
	int32 LocalTeam = 0;
	for (const FPhotonLobbyPlayer& P : GM->LobbyPlayers)
	{
		if (P.bIsLocal) { LocalTeam = P.TeamIndex; }
	}
	GM->SetLocalTeam(1 - LocalTeam);
}

void UPhotonRootWidget::OnLeaveLobbyClicked()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->QuitToMenu();
	}
	ShowScreen(TEXT("Menu"));
}

void UPhotonRootWidget::OnOpenBlasterClicked()
{
	APhotonGameMode* GM = ResolveGameMode();
	bOpenedCustomizeFromPause = false;
	if (GM && GM->State == EPhotonMatchState::Playing)
	{
		GM->PauseMatch();
		bOpenedCustomizeFromPause = true;
	}
	else if (GM && GM->State == EPhotonMatchState::Paused)
	{
		bOpenedCustomizeFromPause = true;
	}

	if (APhotonPlayerController* PC = ResolveController())
	{
		if (APhotonARPawn* Pawn = Cast<APhotonARPawn>(PC->GetPawn()))
		{
			// Ensure current saved loadout is on the blaster before preview.
			if (UPhotonGameInstance* GI = ResolveInstance())
			{
				if (GI->Save) { Pawn->ApplyLoadout(GI->Save->Loadout); }
			}
			Pawn->SetBlasterPreviewPose(true);
		}
	}
	ShowScreen(TEXT("Customize"));
}

void UPhotonRootWidget::OnCustomizeBackClicked()
{
	if (APhotonPlayerController* PC = ResolveController())
	{
		if (APhotonARPawn* Pawn = Cast<APhotonARPawn>(PC->GetPawn()))
		{
			Pawn->SetBlasterPreviewPose(false);
		}
	}
	if (bOpenedCustomizeFromPause)
	{
		ShowScreen(TEXT("Pause"));
	}
	else
	{
		ShowScreen(TEXT("Menu"));
	}
	bOpenedCustomizeFromPause = false;
}

void UPhotonRootWidget::OnOpenInventoryClicked()
{
	RefreshInventoryText();
	ShowScreen(TEXT("Inventory"));
}

void UPhotonRootWidget::OnOpenChallengesClicked()
{
	RefreshChallengesText();
	ShowScreen(TEXT("Challenges"));
}

void UPhotonRootWidget::OnOpenLeaderboardClicked()
{
	ShowScreen(TEXT("Leaderboard"));
	if (LeaderboardText) { LeaderboardText->SetText(FText::FromString(TEXT("Loading leaderboard..."))); }
	UPhotonGameInstance* GI = ResolveInstance();
	if (GI && GI->Backend)
	{
		FOnBackendResponse Done;
		Done.BindLambda([this](bool bSuccess, const FString& Json)
		{
			FString Out;
			if (!bSuccess)
			{
				UPhotonGameInstance* G2 = ResolveInstance();
				Out = TEXT("Backend unreachable - showing local records.\n\n");
				if (G2 && G2->Save)
				{
					Out += FString::Printf(TEXT("You\nLevel %d - Best Solo %d pts (wave %d)\nTotal tags %d"),
						G2->Save->Level, G2->Save->BestSoloScore, G2->Save->BestSoloWave, G2->Save->TotalKills);
				}
			}
			else
			{
				TSharedPtr<FJsonObject> Root;
				TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
				Out = TEXT("TOP PLAYERS\n\n");
				if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid())
				{
					const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
					TSharedPtr<FJsonObject> Data;
					if (Root->HasField(TEXT("data")) && (Data = Root->GetObjectField(TEXT("data"))).IsValid())
					{
						Data->TryGetArrayField(TEXT("entries"), Arr);
						if (!Arr) { Data->TryGetArrayField(TEXT("leaderboard"), Arr); }
					}
					if (!Arr)
					{
						Root->TryGetArrayField(TEXT("leaders"), Arr);
						if (!Arr) { Root->TryGetArrayField(TEXT("entries"), Arr); }
						if (!Arr) { Root->TryGetArrayField(TEXT("leaderboard"), Arr); }
					}
					if (Arr)
					{
						int32 Rank = 1;
						for (const TSharedPtr<FJsonValue>& V : *Arr)
						{
							TSharedPtr<FJsonObject> E = V->AsObject();
							if (!E.IsValid()) { continue; }
							FString Name; E->TryGetStringField(TEXT("display_name"), Name);
							if (Name.IsEmpty()) { E->TryGetStringField(TEXT("username"), Name); }
							if (Name.IsEmpty()) { E->TryGetStringField(TEXT("name"), Name); }
							double Score = 0.0;
							if (!E->TryGetNumberField(TEXT("score"), Score))
							{
								E->TryGetNumberField(TEXT("xp"), Score);
							}
							Out += FString::Printf(TEXT("%d. %s - %d XP\n"), Rank++, Name.IsEmpty() ? TEXT("Player") : *Name, (int32)Score);
						}
					}
				}
				if (Out == TEXT("TOP PLAYERS\n\n")) { Out += TEXT("(no entries yet - be the first!)"); }
			}
			PendingLeaderboardText = Out;
			bLeaderboardDirty = true;
		});
		GI->Backend->FetchLeaderboard(Done);
	}
}

void UPhotonRootWidget::OnOpenFriendsClicked()
{
	ShowScreen(TEXT("Friends"));
	if (FriendsText) { FriendsText->SetText(FText::FromString(TEXT("Loading friends..."))); }
	UPhotonGameInstance* GI = ResolveInstance();
	if (GI && GI->Backend)
	{
		FOnBackendResponse Done;
		Done.BindLambda([this](bool bSuccess, const FString& Json)
		{
			FString Out;
			if (!bSuccess)
			{
				Out = TEXT("Backend unreachable (offline mode).\n\nFriends sync when the backend is reachable.\nLocal play does not need accounts: share the room code in person.");
			}
			else
			{
				Out = TEXT("FRIENDS\n\n");
				TSharedPtr<FJsonObject> Root;
				TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
				if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid())
				{
					const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
					TSharedPtr<FJsonObject> Data;
					if (Root->HasField(TEXT("data")) && (Data = Root->GetObjectField(TEXT("data"))).IsValid())
					{
						Data->TryGetArrayField(TEXT("friends"), Arr);
					}
					if (!Arr) { Root->TryGetArrayField(TEXT("friends"), Arr); }
					if (Arr)
					{
						for (const TSharedPtr<FJsonValue>& V : *Arr)
						{
							TSharedPtr<FJsonObject> E = V->AsObject();
							if (!E.IsValid()) { continue; }
							FString Name; E->TryGetStringField(TEXT("display_name"), Name);
							if (Name.IsEmpty()) { E->TryGetStringField(TEXT("username"), Name); }
							if (!Name.IsEmpty()) { Out += FString::Printf(TEXT("  %s\n"), *Name); }
						}
					}
				}
				if (Out == TEXT("FRIENDS\n\n")) { Out += TEXT("(no friends yet - add by username/code above)"); }
			}
			PendingFriendsText = Out;
			bFriendsDirty = true;
		});
		GI->Backend->FetchFriendsList(Done);
	}
}

void UPhotonRootWidget::OnOpenSettingsClicked()
{
	RefreshSettingsText();
	ShowScreen(TEXT("Settings"));
}

void UPhotonRootWidget::OnOpenProfileClicked()
{
	RefreshProfileText();
	ShowScreen(TEXT("Profile"));
}

void UPhotonRootWidget::OnBackToMenuClicked()
{
	APhotonGameMode* GM = ResolveGameMode();
	if (GM && GM->State == EPhotonMatchState::Paused)
	{
		ShowScreen(TEXT("Pause"));
	}
	else
	{
		ShowScreen(TEXT("Menu"));
	}
}

void UPhotonRootWidget::OnPauseButtonClicked()
{
	if (APhotonPlayerController* PC = ResolveController())
	{
		PC->TogglePause();
	}
}

void UPhotonRootWidget::OnResumeClicked()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->ResumeMatch();
	}
	ShowScreen(TEXT("Hud"));
}

void UPhotonRootWidget::OnQuitToMenuClicked()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->QuitToMenu();
	}
	ShowScreen(TEXT("Menu"));
}

void UPhotonRootWidget::OnEndSoloRunClicked()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->EndSoloRun();
	}
	RefreshScreenFromGameMode();
}

void UPhotonRootWidget::OnResultsMenuClicked()
{
	if (APhotonGameMode* GM = ResolveGameMode())
	{
		GM->QuitToMenu();
	}
	ShowScreen(TEXT("Menu"));
}

void UPhotonRootWidget::OnResultsPlayAgainClicked()
{
	APhotonGameMode* GM = ResolveGameMode();
	if (!GM)
	{
		return;
	}
	if (GM->Mode == EPhotonMatchMode::Solo)
	{
		GM->StartSoloMatch();
		ShowScreen(TEXT("Hud"));
	}
	else
	{
		GM->CreateMultiplayerMatch(GM->Mode);
		ShowScreen(TEXT("Lobby"));
	}
}

void UPhotonRootWidget::OnFireButtonClicked()
{
	if (APhotonPlayerController* PC = ResolveController())
	{
		PC->RequestFire();
	}
}

void UPhotonRootWidget::OnCycleBlasterClicked() { CycleLoadoutField(0); }
void UPhotonRootWidget::OnCycleOpticClicked() { CycleLoadoutField(1); }
void UPhotonRootWidget::OnCycleEmitterClicked() { CycleLoadoutField(2); }
void UPhotonRootWidget::OnCycleGripClicked() { CycleLoadoutField(3); }
void UPhotonRootWidget::OnCycleCellClicked() { CycleLoadoutField(4); }
void UPhotonRootWidget::OnCycleSkinClicked() { CycleLoadoutField(5); }
void UPhotonRootWidget::OnCycleCharmClicked() { CycleLoadoutField(6); }

void UPhotonRootWidget::OnSaveLoadoutClicked()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (GI && GI->Save)
	{
		GI->SaveNow();
		if (GI->Backend)
		{
			const FPhotonLoadout& L = GI->Save->Loadout;
			const FString Json = FString::Printf(
				TEXT("{\"blaster_id\":\"%s\",\"optic_id\":\"%s\",\"emitter_id\":\"%s\",\"grip_id\":\"%s\",\"cell_id\":\"%s\",\"skin_id\":\"%s\",\"charm_id\":\"%s\"}"),
				*L.BlasterId.ToString(), *L.OpticId.ToString(), *L.EmitterId.ToString(), *L.GripId.ToString(),
				*L.CellId.ToString(), *L.SkinId.ToString(), *L.CharmId.ToString());
			FOnBackendResponse Done;
			GI->Backend->SaveLoadoutToBackend(Json, Done);
		}
	}
	OnCustomizeBackClicked();
}

void UPhotonRootWidget::OnClaimChallenge1Clicked()
{
	if (UPhotonGameInstance* GI = ResolveInstance()) { GI->ClaimDailyChallenge(1); }
	RefreshChallengesText();
	RefreshMenuProfile();
}

void UPhotonRootWidget::OnClaimChallenge2Clicked()
{
	if (UPhotonGameInstance* GI = ResolveInstance()) { GI->ClaimDailyChallenge(2); }
	RefreshChallengesText();
	RefreshMenuProfile();
}

void UPhotonRootWidget::OnClaimChallenge3Clicked()
{
	if (UPhotonGameInstance* GI = ResolveInstance()) { GI->ClaimDailyChallenge(3); }
	RefreshChallengesText();
	RefreshMenuProfile();
}

void UPhotonRootWidget::OnClaimDailyRewardClicked()
{
	if (UPhotonGameInstance* GI = ResolveInstance())
	{
		GI->ClaimDailyChallenge(1);
		GI->ClaimDailyChallenge(2);
		GI->ClaimDailyChallenge(3);
	}
	RefreshMenuProfile();
}

void UPhotonRootWidget::OnToggleHapticsClicked()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (GI && GI->Save)
	{
		GI->Save->bHapticsEnabled = !GI->Save->bHapticsEnabled;
		GI->SaveNow();
	}
	RefreshSettingsText();
}

void UPhotonRootWidget::OnToggleFlashClicked()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (GI && GI->Save)
	{
		GI->Save->bReduceFlashing = !GI->Save->bReduceFlashing;
		GI->SaveNow();
	}
	RefreshSettingsText();
}

void UPhotonRootWidget::OnResetSaveClicked()
{
	UPhotonGameInstance* GI = ResolveInstance();
	if (!GI)
	{
		return;
	}
	if (!bConfirmResetSave)
	{
		bConfirmResetSave = true;
		RefreshSettingsText();
		return;
	}
	bConfirmResetSave = false;
	GI->ResetSave();
	ShowScreen(TEXT("Onboarding"));
}

void UPhotonRootWidget::OnSendFriendRequestClicked()
{
	UPhotonGameInstance* GI = ResolveInstance();
	const FString Who = FriendCodeTextBox ? FriendCodeTextBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (GI && GI->Backend && !Who.IsEmpty())
	{
		FOnBackendResponse Done;
		Done.BindLambda([this, Who](bool bSuccess, const FString& Json)
		{
			(void)Json;
			PendingFriendsText = bSuccess
				? FString::Printf(TEXT("Friend request sent to %s.\n\nThey accept in their Friends list."), *Who)
				: FString::Printf(TEXT("Could not reach backend to add %s.\n\nCheck connection, or play same-room with a room code."), *Who);
			bFriendsDirty = true;
		});
		GI->Backend->SendFriendRequest(Who, Done);
	}
}

// ============================ tick ============================

void UPhotonRootWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (bLeaderboardDirty && LeaderboardText)
	{
		LeaderboardText->SetText(FText::FromString(PendingLeaderboardText));
		bLeaderboardDirty = false;
	}
	if (bFriendsDirty && FriendsText)
	{
		FriendsText->SetText(FText::FromString(PendingFriendsText));
		bFriendsDirty = false;
	}

	APhotonGameMode* GM = ResolveGameMode();

	// Splash sequencing.
	if (CurrentScreen == TEXT("Splash"))
	{
		SplashTimer += InDeltaTime;
		if (SplashStatusText && SplashTimer < 0.2f)
		{
			const bool bAR = UARBlueprintLibrary::IsARSupported();
			SplashStatusText->SetText(FText::FromString(bAR
				? TEXT("AR supported on this device - starting camera...")
				: TEXT("AR not available here (editor/desktop preview) -\ntouch/mouse fallback controls active.")));
		}
		if (SplashTimer >= 1.8f)
		{
			UPhotonGameInstance* GI = ResolveInstance();
			const bool bDone = GI && GI->Save && GI->Save->bOnboardingDone;
			ShowScreen(bDone ? TEXT("Menu") : TEXT("Onboarding"));
		}
		return;
	}

	// GameMode-driven transitions (except when armory is open over pause/menu).
	if (GM && CurrentScreen != TEXT("Customize"))
	{
		RefreshScreenFromGameMode();
	}

	TickRefreshTimer -= InDeltaTime;

	if (CurrentScreen == TEXT("Hud") && GM)
	{
		if (HealthBar) { HealthBar->SetPercent(FMath::Clamp(GM->PlayerHealth / 100.0f, 0.0f, 1.0f)); }
		if (ShieldBar) { ShieldBar->SetPercent(FMath::Clamp(GM->PlayerShield / 50.0f, 0.0f, 1.0f)); }
		if (EnergyBar) { EnergyBar->SetPercent(FMath::Clamp(GM->PlayerEnergy / 100.0f, 0.0f, 1.0f)); }
		if (ScoreText) { ScoreText->SetText(FText::FromString(FString::Printf(TEXT("SCORE %d   TAGS %d"), GM->PlayerScore, GM->PlayerKills))); }
		if (TimerText)
		{
			TimerText->SetText(FText::FromString(GM->Mode == EPhotonMatchMode::Solo
				? FString::Printf(TEXT("WAVE %d"), GM->WaveNumber)
				: FormatClock(GM->MatchTimeRemaining)));
		}
		if (WaveText)
		{
			WaveText->SetText(FText::FromString(GM->Mode == EPhotonMatchMode::Solo
				? FString::Printf(TEXT("Drones: %d active, %d incoming"), GM->DronesAlive, GM->DronesRemainingToSpawn)
				: TEXT("")));
		}
		if (TrackingHudText) { TrackingHudText->SetText(FText::FromString(GM->TrackingStatusText)); }
		if (HitmarkerText)
		{
			HitmarkerText->SetVisibility(GM->HitmarkerFlashTimer > 0.0f ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
		}
		if (DamageBorder)
		{
			const float A = GM->DamageFlashTimer > 0.0f ? (GM->DamageFlashTimer / 0.35f) * 0.55f : 0.0f;
			DamageBorder->SetBrushColor(FLinearColor(1.0f, 0.1f, 0.1f, A));
		}
		if (CountdownText)
		{
			FString CD;
			if (GM->State == EPhotonMatchState::Countdown)
			{
				CD = FString::FromInt(FMath::CeilToInt(GM->CountdownRemaining));
			}
			else if (GM->Mode == EPhotonMatchMode::Solo && GM->State == EPhotonMatchState::Playing && GM->DronesAlive == 0 && GM->DronesRemainingToSpawn == 0 && GM->WaveNumber > 0)
			{
				CD = FString::Printf(TEXT("WAVE %d CLEAR!"), GM->WaveNumber);
			}
			CountdownText->SetText(FText::FromString(CD));
		}
	}
	else if (CurrentScreen == TEXT("Lobby") && GM && TickRefreshTimer <= 0.0f)
	{
		TickRefreshTimer = 0.35f;
		if (LobbyText) { LobbyText->SetText(FText::FromString(GM->GetLobbySummaryText())); }
	}
	else if (CurrentScreen == TEXT("Menu") && TickRefreshTimer <= 0.0f)
	{
		TickRefreshTimer = 0.6f;
		RefreshMenuProfile();
	}
}
