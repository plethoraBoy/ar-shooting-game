// Copyright Project Photon contributors. Original code.
#include "PhotonARPawn.h"
#include "PhotonBlaster.h"
#include "PhotonGameInstance.h"
#include "PhotonSaveGame.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "ARBlueprintLibrary.h"
#include "ARSessionConfig.h"
#include "Engine/World.h"

#if PLATFORM_ANDROID
#include "AndroidPermissionFunctionLibrary.h"
#include "AndroidPermissionCallbackProxy.h"
#endif

APhotonARPawn::APhotonARPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	USceneComponent* RootComp = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(RootComp);

	CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("CameraComponent"));
	CameraComponent->SetupAttachment(RootComp);
	CameraComponent->SetProjectionMode(ECameraProjectionMode::Perspective);
	CameraComponent->FieldOfView = 72.0f;
}

void APhotonARPawn::BeginPlay()
{
	Super::BeginPlay();

	bARSessionActive = false;

#if PLATFORM_ANDROID
	// CAMERA is a runtime/dangerous permission: request it before starting AR.
	const FString CameraPerm = TEXT("android.permission.CAMERA");
	if (UAndroidPermissionFunctionLibrary::CheckPermission(CameraPerm))
	{
		StartARSessionIfPossible();
	}
	else if (UAndroidPermissionCallbackProxy* Proxy = UAndroidPermissionFunctionLibrary::AcquirePermissions({ CameraPerm }))
	{
		Proxy->OnPermissionsGrantedDelegate.AddUObject(this, &APhotonARPawn::HandleCameraPermissionGranted);
	}
	else
	{
		// No permission proxy available (unexpected); attempt start anyway.
		StartARSessionIfPossible();
	}
#else
	StartARSessionIfPossible();
#endif

	// Spawn + attach the blaster to the camera (lower-right hip pose).
	if (UWorld* World = GetWorld())
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Blaster = World->SpawnActor<APhotonBlaster>(APhotonBlaster::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (Blaster)
		{
			Blaster->AttachToComponent(CameraComponent,
				FAttachmentTransformRules::SnapToTargetNotIncludingScale,
				FName(TEXT("None")));
			Blaster->SetActorRelativeLocation(FVector(34.0f, 24.0f, -26.0f));
			Blaster->SetActorRelativeRotation(FRotator(0.0f, 0.0f, 0.0f));
			Blaster->SetActorScale3D(FVector::OneVector);

			// Apply the player's saved loadout so the in-match blaster matches
			// the Armory (not just the armory preview).
			if (UPhotonGameInstance* GI = Cast<UPhotonGameInstance>(GetGameInstance()))
			{
				if (GI->Save)
				{
					Blaster->ApplyLoadout(GI->Save->Loadout);
				}
			}
		}
	}
}

void APhotonARPawn::HandleCameraPermissionGranted(const TArray<FString>& Permissions, const TArray<bool>& GrantResults)
{
	bool bGranted = false;
	for (bool b : GrantResults) { bGranted |= b; }
	(void)Permissions;
	// Start regardless; if denied the AR session reports unavailable and the
	// HUD shows the honest tracking status / fallback controls.
	StartARSessionIfPossible();
	(void)bGranted;
}

void APhotonARPawn::StartARSessionIfPossible()
{
	if (bARSessionActive)
	{
		return;
	}
	if (!UARBlueprintLibrary::IsARSupported())
	{
		return;
	}

	// Config: template D_ARSessionConfig asset if present, else a fresh config
	// whose constructor defaults are gravity alignment + plane detection.
	UARSessionConfig* Config = LoadObject<UARSessionConfig>(nullptr, TEXT("/Game/HandheldAR/D_ARSessionConfig.D_ARSessionConfig"));
	if (!Config)
	{
		Config = NewObject<UARSessionConfig>(this);
	}
	Config->SetEnableAutoFocus(true);
	UARBlueprintLibrary::StartARSession(Config);
	bARSessionActive = true;
}

void APhotonARPawn::ApplyLoadout(const FPhotonLoadout& Loadout)
{
	if (Blaster)
	{
		Blaster->ApplyLoadout(Loadout);
	}
}

void APhotonARPawn::ApplyFallbackLook(float DeltaYawDegrees, float DeltaPitchDegrees)
{
	if (bARSessionActive)
	{
		return; // Real device motion drives the camera in AR mode.
	}
	FallbackYaw = FMath::Clamp(FallbackYaw + DeltaYawDegrees, -180.0f, 180.0f);
	FallbackPitch = FMath::Clamp(FallbackPitch + DeltaPitchDegrees, -75.0f, 75.0f);
	SetActorRotation(FRotator(FallbackPitch, FallbackYaw, 0.0f));
}

void APhotonARPawn::SetBlasterPreviewPose(bool bPreview)
{
	if (!Blaster)
	{
		return;
	}
	if (bPreview)
	{
		Blaster->SetActorRelativeLocation(FVector(95.0f, 6.0f, -6.0f));
		Blaster->SetActorRelativeRotation(FRotator(0.0f, -12.0f, 0.0f));
	}
	else
	{
		Blaster->SetActorRelativeLocation(FVector(34.0f, 24.0f, -26.0f));
		Blaster->SetActorRelativeRotation(FRotator::ZeroRotator);
	}
}

void APhotonARPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	(void)DeltaSeconds;
}
