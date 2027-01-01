// Copyright Project Photon contributors. Original code.
#include "PhotonARPawn.h"
#include "PhotonBlaster.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "ARBlueprintLibrary.h"
#include "ARSessionConfig.h"
#include "Engine/World.h"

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

	// Start handheld AR when supported. Config: template D_ARSessionConfig
	// asset if imported with the HandheldAR pack, else a fresh config whose
	// constructor defaults are gravity alignment + plane detection.
	bARSessionActive = false;
	if (UARBlueprintLibrary::IsARSupported())
	{
		UARSessionConfig* Config = LoadObject<UARSessionConfig>(nullptr, TEXT("/Game/HandheldAR/D_ARSessionConfig.D_ARSessionConfig"));
		if (!Config)
		{
			Config = NewObject<UARSessionConfig>(this);
		}
		Config->SetEnableAutoFocus(true);
		UARBlueprintLibrary::StartARSession(Config);
		bARSessionActive = true;
	}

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
		}
	}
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
