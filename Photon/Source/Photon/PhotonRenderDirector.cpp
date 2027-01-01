// Copyright Project Photon contributors. Original code.
#include "PhotonRenderDirector.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/PostProcessComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "ARBlueprintLibrary.h"
#include "ARLightEstimate.h"
#include "ARTraceResult.h"
#include "Materials/MaterialInterface.h"

APhotonRenderDirector::APhotonRenderDirector()
{
	PrimaryActorTick.bCanEverTick = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	SunLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("SunLight"));
	SunLight->SetupAttachment(Root);
	SunLight->SetMobility(EComponentMobility::Movable);
	SunLight->SetIntensity(3.0f);
	SunLight->SetLightColor(FLinearColor(1.0f, 0.96f, 0.90f, 1.0f));
	// 14 degree elevation fallback (negative pitch points rays downward).
	SunLight->SetRelativeRotation(FRotator(-14.0f, -35.0f, 0.0f));
	SunLight->SetCastShadows(true);
	SunLight->DynamicShadowCascades = 1;
	SunLight->DynamicShadowDistanceMovableLight = 700.0f;
	SunLight->ShadowDistanceFadeoutFraction = 0.15f;

	ArenaFloor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArenaFloor"));
	ArenaFloor->SetupAttachment(Root);
	ArenaFloor->SetMobility(EComponentMobility::Movable);
	ArenaFloor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ArenaFloor->SetCastShadow(false);          // floor receives, never casts
	ArenaFloor->bReceivesDecals = false;
	if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		ArenaFloor->SetStaticMesh(Plane);
	}
	if (UMaterialInterface* FloorMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_PhotonArenaFloor.M_PhotonArenaFloor")))
	{
		ArenaFloor->SetMaterial(0, FloorMat);
	}
	ArenaFloor->SetVisibility(false); // shown once placed on a real/fallback plane

	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
	PostProcess->SetupAttachment(Root);
	PostProcess->bUnbound = true;
	PostProcess->bEnabled = true;
	FPostProcessSettings& S = PostProcess->Settings;
	// Req 10: motion blur fully off for AR gameplay.
	S.bOverride_MotionBlurAmount = 1;
	S.MotionBlurAmount = 0.0f;
	S.bOverride_MotionBlurMax = 1;
	S.MotionBlurMax = 0.0f;
	// Req 11: threshold ABOVE 1.0 so the LDR camera texture (<=1) can never
	// bloom; only HDR emissive virtual pixels (>1) cross it.
	S.bOverride_BloomThreshold = 1;
	S.BloomThreshold = 1.2f;
	S.bOverride_BloomIntensity = 1;
	S.BloomIntensity = 0.85f;
	S.bOverride_BloomSizeScale = 1;
	S.BloomSizeScale = 0.35f; // tight, half-res-friendly mobile bloom
}

void APhotonRenderDirector::BeginPlay()
{
	Super::BeginPlay();
	ConfigureSun();

	// Size the engine plane to the requested arena size using its bounds.
	if (ArenaFloor && ArenaFloor->GetStaticMesh())
	{
		const FBoxSphereBounds B = ArenaFloor->GetStaticMesh()->GetBounds();
		const float BaseSize = FMath::Max(B.BoxExtent.X * 2.0f, 1.0f);
		const float Scale = ArenaFloorSizeCm / BaseSize;
		ArenaFloor->SetRelativeScale3D(FVector(Scale, Scale, 1.0f));
	}
}

void APhotonRenderDirector::ConfigureSun()
{
	if (!SunLight) { return; }
	SunLight->DynamicShadowCascades = 1;
	SunLight->DynamicShadowDistanceMovableLight = ShadowDistanceCm;
}

void APhotonRenderDirector::UpdateLightEstimate(float DeltaSeconds)
{
	if (!SunLight) { return; }

	float TargetIntensity = 3.0f;
	FLinearColor TargetColor(1.0f, 0.96f, 0.90f, 1.0f);
	bool bHasEstimate = false;

	if (UARLightEstimate* Est = UARBlueprintLibrary::GetCurrentLightEstimate())
	{
		if (UARBasicLightEstimate* Basic = Cast<UARBasicLightEstimate>(Est))
		{
			const float Lumens = Basic->GetAmbientIntensityLumens();
			const float Kelvin = Basic->GetAmbientColorTemperatureKelvin();
			FLinearColor Ambient = Basic->GetAmbientColor();
			if (Ambient.GetLuminance() < 0.02f)
			{
				Ambient = FLinearColor::White;
			}
			TargetIntensity = FMath::Clamp(Lumens / 900.0f, 0.8f, 6.0f);
			TargetColor = Ambient;
			// Warm tint when the estimate reports a warm (low-Kelvin) scene.
			if (Kelvin > 1.0f && Kelvin < 4500.0f)
			{
				TargetColor = FMath::Lerp(TargetColor, FLinearColor(1.0f, 0.72f, 0.50f, 1.0f), 0.35f);
			}
			bHasEstimate = true;
		}
	}

	// Smooth to avoid flicker when AR confidence/estimate updates jitter.
	SmoothIntensity = FMath::FInterpTo(SmoothIntensity, TargetIntensity, DeltaSeconds, 3.0f);
	SmoothColor = FMath::Lerp(SmoothColor, TargetColor, FMath::Clamp(DeltaSeconds * 3.0f, 0.0f, 1.0f));

	SunLight->SetIntensity(SmoothIntensity);
	SunLight->SetLightColor(SmoothColor);

	// Direction is the fixed 14 degree fallback (cross-platform AR estimate
	// exposes no directional vector). Keep it stable (no per-frame drift).
	SunLight->SetRelativeRotation(FRotator(-FallbackSunElevationDeg, -35.0f, 0.0f));
	(void)bHasEstimate;
}

void APhotonRenderDirector::TryPlaceFloor(float DeltaSeconds)
{
	if (bFloorPlaced || !ArenaFloor) { return; }
	FloorTraceTimer -= DeltaSeconds;
	if (FloorTraceTimer > 0.0f) { return; }
	FloorTraceTimer = 0.5f;

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!PC) { return; }

	bool bPlaced = false;
	FVector PlaceLoc = FVector::ZeroVector;
	FQuat PlaceRot = FQuat::Identity;

	const bool bAR = UARBlueprintLibrary::IsARSupported();
	if (bAR)
	{
		FVector2D ViewSize(1080.0f, 1920.0f);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->GetViewportSize(ViewSize);
		}
		// Lower-center of the screen points at the floor in a standing AR pose.
		const FVector2D FloorScreen(ViewSize.X * 0.5f, ViewSize.Y * 0.74f);
		TArray<FARTraceResult> Hits = UARBlueprintLibrary::LineTraceTrackedObjects(
			FloorScreen, true, true, true, true);
		if (Hits.Num() > 0)
		{
			const FTransform T = Hits[0].GetLocalToWorldTransform();
			PlaceLoc = T.GetLocation() + FVector(0.0f, 0.0f, 0.5f); // 0.5cm above plane, anti-z-fight
			PlaceRot = T.GetRotation();
			bPlaced = true;
		}
	}

	if (!bPlaced)
	{
		// Desktop/editor or no plane yet: place a floor in front of the camera
		// once the view is available, so the scene is still inspectable.
		FVector CamLoc; FRotator CamRot;
		PC->GetPlayerViewPoint(CamLoc, CamRot);
		if (!CamLoc.IsNearlyZero())
		{
			const FVector Fwd = CamRot.Vector();
			PlaceLoc = CamLoc + Fwd * 240.0f + FVector(0.0f, 0.0f, -150.0f);
			PlaceRot = FQuat::Identity;
			bPlaced = true;
		}
	}

	if (bPlaced)
	{
		ArenaFloor->SetWorldLocationAndRotation(PlaceLoc, PlaceRot);
		ArenaFloor->SetVisibility(true);
		bFloorPlaced = true;
	}
}

void APhotonRenderDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateLightEstimate(DeltaSeconds);
	TryPlaceFloor(DeltaSeconds);
}
