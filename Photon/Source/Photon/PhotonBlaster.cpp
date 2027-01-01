// Copyright Project Photon contributors. Original code.
#include "PhotonBlaster.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

APhotonBlaster::APhotonBlaster()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	auto MakeSlot = [this](const FName& Name, const FVector& RelLoc) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Root);
		Mesh->SetRelativeLocation(RelLoc);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		return Mesh;
	};

	BodyMesh = MakeSlot(TEXT("BodyMesh"), FVector::ZeroVector);
	OpticMesh = MakeSlot(TEXT("OpticMesh"), FVector(8.0, 0.0, 14.0));
	EmitterMesh = MakeSlot(TEXT("EmitterMesh"), FVector(26.0, 0.0, 3.0));
	GripMesh = MakeSlot(TEXT("GripMesh"), FVector(-4.0, 0.0, -11.0));
	CellMesh = MakeSlot(TEXT("CellMesh"), FVector(2.0, 9.0, 2.0));
	CharmMesh = MakeSlot(TEXT("CharmMesh"), FVector(-12.0, 7.0, -8.0));

	MuzzleSocket = CreateDefaultSubobject<USceneComponent>(TEXT("MuzzleSocket"));
	MuzzleSocket->SetupAttachment(Root);
	MuzzleSocket->SetRelativeLocation(FVector(34.0, 0.0, 3.0));

	BeamMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeamMesh"));
	BeamMesh->SetupAttachment(Root);
	BeamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BeamMesh->SetCastShadow(false);
	BeamMesh->SetVisibility(false);

	// Cylinder axis is Z; beam orientation is computed in PlayFireEffects.
	MuzzleFlashMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MuzzleFlashMesh"));
	MuzzleFlashMesh->SetupAttachment(MuzzleSocket);
	MuzzleFlashMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MuzzleFlashMesh->SetCastShadow(false);
	MuzzleFlashMesh->SetVisibility(false);

	ImpactMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ImpactMesh"));
	ImpactMesh->SetupAttachment(Root);
	ImpactMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ImpactMesh->SetCastShadow(false);
	ImpactMesh->SetVisibility(false);

	MuzzleLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleLight"));
	MuzzleLight->SetupAttachment(MuzzleSocket);
	MuzzleLight->SetIntensity(0.0f);
	MuzzleLight->SetAttenuationRadius(260.0f);
	MuzzleLight->SetCastShadows(false);
}

void APhotonBlaster::LoadSlotMesh(UStaticMeshComponent* Slot, const FString& AssetPath, const FString& FallbackShape)
{
	if (!Slot)
	{
		return;
	}
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *AssetPath);
	if (!Mesh && !FallbackShape.IsEmpty())
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, *FallbackShape);
	}
	if (Mesh)
	{
		Slot->SetStaticMesh(Mesh);
	}
}

void APhotonBlaster::BeginPlay()
{
	Super::BeginPlay();

	const FString Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FString Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const FString Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const FString Cone = TEXT("/Engine/BasicShapes/Cone.Cone");

	// Production meshes (imported GLBs land in /Game/Assets). Fallbacks
	// guarantee a readable blaster silhouette before/without import.
	LoadSlotMesh(BodyMesh, TEXT("/Game/Assets/SM_BlasterMain.SM_BlasterMain"), Cube);
	LoadSlotMesh(OpticMesh, TEXT("/Game/Assets/SM_AttachOptic.SM_AttachOptic"), Cube);
	LoadSlotMesh(EmitterMesh, TEXT("/Game/Assets/SM_AttachEmitterBarrel.SM_AttachEmitterBarrel"), Cyl);
	LoadSlotMesh(GripMesh, TEXT("/Game/Assets/SM_AttachGrip.SM_AttachGrip"), Cube);
	LoadSlotMesh(CellMesh, TEXT("/Game/Assets/SM_AttachCellXL.SM_AttachCellXL"), Cyl);
	LoadSlotMesh(CharmMesh, TEXT("/Game/Assets/SM_AttachCharm.SM_AttachCharm"), Cone);

	if (UStaticMesh* CylMesh = LoadObject<UStaticMesh>(nullptr, *Cyl))
	{
		BeamMesh->SetStaticMesh(CylMesh);
	}
	if (UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, *Sphere))
	{
		MuzzleFlashMesh->SetStaticMesh(SphereMesh);
		ImpactMesh->SetStaticMesh(SphereMesh);
	}

	// Emissive-tinted beam/flash materials from the engine basic material.
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		BeamMaterial = UMaterialInstanceDynamic::Create(Base, this);
		BeamMaterial->SetVectorParameterValue(FName(TEXT("Color")), AccentColor);
		BeamMesh->SetMaterial(0, BeamMaterial);
		FlashMaterial = UMaterialInstanceDynamic::Create(Base, this);
		FlashMaterial->SetVectorParameterValue(FName(TEXT("Color")), FLinearColor(1.0f, 0.75f, 0.25f, 1.0f));
		MuzzleFlashMesh->SetMaterial(0, FlashMaterial);
		ImpactMesh->SetMaterial(0, FlashMaterial);
	}

	// Fallback shapes are 100cm units; scale the assembled fallback blaster
	// to prop size. Imported GLB meshes replace this visually via their own bounds.
	const FVector BoundsExtent = BodyMesh->Bounds.BoxExtent;
	if (BoundsExtent.X > 60.0f)
	{
		BodyMesh->SetRelativeScale3D(FVector(0.46f, 0.16f, 0.16f));
	}
	BaseRelativeLocation = GetRootComponent() ? GetRootComponent()->GetRelativeLocation() : FVector::ZeroVector;

	ApplyLoadout(Loadout);
}

void APhotonBlaster::ApplyLoadout(const FPhotonLoadout& NewLoadout)
{
	Loadout = NewLoadout;

	// Blaster variant bodies (production GLB imports) with graceful fallback.
	const FString BodyPath = (Loadout.BlasterId == FName(TEXT("BlasterCompact")))
		? TEXT("/Game/Assets/SM_BlasterCompact.SM_BlasterCompact")
		: (Loadout.BlasterId == FName(TEXT("BlasterLong")))
			? TEXT("/Game/Assets/SM_BlasterLong.SM_BlasterLong")
			: TEXT("/Game/Assets/SM_BlasterMain.SM_BlasterMain");
	if (UStaticMesh* Body = LoadObject<UStaticMesh>(nullptr, *BodyPath))
	{
		BodyMesh->SetStaticMesh(Body);
		BodyMesh->SetRelativeScale3D(FVector::OneVector);
	}
	if (OpticMesh) { OpticMesh->SetVisibility(Loadout.OpticId != FName(TEXT("None"))); }
	if (EmitterMesh) { EmitterMesh->SetVisibility(Loadout.EmitterId != FName(TEXT("None"))); }
	if (GripMesh) { GripMesh->SetVisibility(Loadout.GripId != FName(TEXT("None"))); }
	if (CellMesh) { CellMesh->SetVisibility(Loadout.CellId != FName(TEXT("None"))); }
	if (CharmMesh) { CharmMesh->SetVisibility(Loadout.CharmId != FName(TEXT("None"))); }
	SetAccentColor(Loadout.AccentColor);
}

void APhotonBlaster::SetAccentColor(FLinearColor Color)
{
	AccentColor = Color;
	if (BeamMaterial)
	{
		BeamMaterial->SetVectorParameterValue(FName(TEXT("Color")), Color);
	}
}

FVector APhotonBlaster::GetMuzzleWorldLocation() const
{
	return MuzzleSocket ? MuzzleSocket->GetComponentLocation() : GetActorLocation();
}

void APhotonBlaster::PlayFireEffects(const FVector& HitWorldLocation, bool bHit, bool bReduceFlashing)
{
	RecoilAmount = 1.0f;

	const FVector Muzzle = GetMuzzleWorldLocation();
	const FVector Direction = (HitWorldLocation - Muzzle);
	const float Length = FMath::Max(Direction.Size(), 1.0f);

	// Beam: cylinder (Z axis) stretched muzzle->hit, oriented via quaternion.
	BeamMesh->SetVisibility(true);
	BeamMesh->SetWorldLocation(Muzzle + Direction * 0.5f);
	BeamMesh->SetWorldRotation(FQuat::FindBetweenVectors(FVector::UpVector, Direction / Length).Rotator());
	BeamMesh->SetWorldScale3D(FVector(0.012f, 0.012f, Length / 100.0f));
	BeamTimeRemaining = 0.09f;

	if (!bReduceFlashing)
	{
		MuzzleFlashMesh->SetVisibility(true);
		MuzzleFlashMesh->SetRelativeScale3D(FVector(0.35f));
		FlashTimeRemaining = 0.06f;
		if (MuzzleLight)
		{
			MuzzleLight->SetIntensity(3500.0f);
		}
	}

	if (bHit)
	{
		PlayHitMarkerEffects(HitWorldLocation);
	}
}

void APhotonBlaster::PlayHitMarkerEffects(const FVector& HitWorldLocation)
{
	// ImpactMesh is attached to Root; convert world hit into root local space.
	if (Root)
	{
		const FVector Local = Root->GetComponentTransform().InverseTransformPosition(HitWorldLocation);
		ImpactMesh->SetRelativeLocation(Local);
	}
	ImpactMesh->SetVisibility(true);
	ImpactMesh->SetRelativeScale3D(FVector(0.18f));
	ImpactTimeRemaining = 0.22f;
}

void APhotonBlaster::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Recoil: kick back along local -X, recover smoothly.
	RecoilAmount = FMath::FInterpTo(RecoilAmount, 0.0f, DeltaSeconds, 10.0f);
	if (Root)
	{
		const FVector Loc = Root->GetRelativeLocation();
		Root->SetRelativeLocation(FVector(Loc.X, Loc.Y, BaseRelativeLocation.Z - RecoilAmount * 1.6f));
	}

	if (BeamTimeRemaining > 0.0f)
	{
		BeamTimeRemaining -= DeltaSeconds;
		if (BeamTimeRemaining <= 0.0f)
		{
			BeamMesh->SetVisibility(false);
		}
	}

	if (FlashTimeRemaining > 0.0f)
	{
		FlashTimeRemaining -= DeltaSeconds;
		const float S = FMath::Max(FlashTimeRemaining / 0.06f, 0.0f) * 0.35f;
		MuzzleFlashMesh->SetRelativeScale3D(FVector(S));
		if (FlashTimeRemaining <= 0.0f)
		{
			MuzzleFlashMesh->SetVisibility(false);
			if (MuzzleLight)
			{
				MuzzleLight->SetIntensity(0.0f);
			}
		}
	}

	if (ImpactTimeRemaining > 0.0f)
	{
		ImpactTimeRemaining -= DeltaSeconds;
		const float G = 1.0f - FMath::Max(ImpactTimeRemaining / 0.22f, 0.0f);
		ImpactMesh->SetRelativeScale3D(FVector(0.18f + G * 0.5f));
		if (ImpactTimeRemaining <= 0.0f)
		{
			ImpactMesh->SetVisibility(false);
		}
	}
}
