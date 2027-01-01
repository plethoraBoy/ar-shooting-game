// Copyright Project Photon contributors. Original code.
#include "PhotonPlayerController.h"
#include "PhotonGameMode.h"
#include "PhotonARPawn.h"
#include "PhotonRootWidget.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Blueprint/UserWidget.h"

void APhotonPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// Build input actions/mapping in code so the project ships without
	// editor-authored input assets.
	FireAction = NewObject<UInputAction>(this, TEXT("IA_Fire"));
	FireAction->ValueType = EInputActionValueType::Boolean;
	PauseAction = NewObject<UInputAction>(this, TEXT("IA_Pause"));
	PauseAction->ValueType = EInputActionValueType::Boolean;
	LookAction = NewObject<UInputAction>(this, TEXT("IA_LookFallback"));
	LookAction->ValueType = EInputActionValueType::Axis2D;

	MappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Photon"));
	MappingContext->MapKey(FireAction, EKeys::LeftMouseButton);
	MappingContext->MapKey(FireAction, EKeys::SpaceBar);
	MappingContext->MapKey(FireAction, EKeys::Gamepad_RightTrigger);
	MappingContext->MapKey(PauseAction, EKeys::Escape);
	MappingContext->MapKey(PauseAction, EKeys::P);
	MappingContext->MapKey(LookAction, EKeys::Mouse2D);

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(MappingContext, 0);
	}

	RootWidget = CreateWidget<UPhotonRootWidget>(this, UPhotonRootWidget::StaticClass());
	if (RootWidget)
	{
		RootWidget->AddToViewport(10);
	}

	// Menus need pointer input; gameplay HUD buttons use GameAndUI too
	// (FIRE/AIM are touch controls). RootWidget manages the mode per screen.
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
}

void APhotonPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EIC->BindAction(FireAction, ETriggerEvent::Started, this, &APhotonPlayerController::OnFireStarted);
		EIC->BindAction(PauseAction, ETriggerEvent::Started, this, &APhotonPlayerController::OnPauseStarted);
		EIC->BindAction(LookAction, ETriggerEvent::Triggered, this, &APhotonPlayerController::OnLook);
	}
}

void APhotonPlayerController::OnFireStarted(const FInputActionValue& Value)
{
	(void)Value;
	RequestFire();
}

void APhotonPlayerController::RequestFire()
{
	if (APhotonGameMode* GM = Cast<APhotonGameMode>(GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr))
	{
		if (GM->State == EPhotonMatchState::Playing)
		{
			GM->TryFireShot();
		}
	}
}

void APhotonPlayerController::OnPauseStarted(const FInputActionValue& Value)
{
	(void)Value;
	TogglePause();
}

void APhotonPlayerController::TogglePause()
{
	APhotonGameMode* GM = Cast<APhotonGameMode>(GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr);
	if (!GM)
	{
		return;
	}
	if (GM->State == EPhotonMatchState::Paused)
	{
		GM->ResumeMatch();
	}
	else if (GM->State == EPhotonMatchState::Playing || GM->State == EPhotonMatchState::Countdown)
	{
		GM->PauseMatch();
	}
	if (RootWidget)
	{
		RootWidget->RefreshScreenFromGameMode();
	}
}

void APhotonPlayerController::OnLook(const FInputActionValue& Value)
{
	// Desktop/editor fallback only. On AR devices the tracked camera pose
	// drives aim and this path is inert (pawn ignores it while AR active).
	APhotonARPawn* CachedPawn = Cast<APhotonARPawn>(GetPawn());
	if (!CachedPawn || CachedPawn->bARSessionActive)
	{
		return;
	}
	if (!IsInputKeyDown(EKeys::RightMouseButton) && !IsInputKeyDown(EKeys::MiddleMouseButton))
	{
		return;
	}
	const FVector2D Delta = Value.Get<FVector2D>();
	CachedPawn->ApplyFallbackLook(Delta.X * 0.45f, -Delta.Y * 0.45f);
}
