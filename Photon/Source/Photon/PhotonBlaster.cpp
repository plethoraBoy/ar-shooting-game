// Copyright Project Photon contributors. Original code.
#include "PhotonBlaster.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	UStaticMesh* LoadMesh(const TCHAR* Path)
	{
		return LoadObject<UStaticMesh>(nullptr, Path);
	}

	// Production GLBs keep the original Sculta frame (pivot near the grip
	// bottom). This offset centers the assembled model on the component root.
	const FVector ModelCenterOffset(-2.9f, 0.0f, -10.5f);

	// Bounds centers of the default category parts in the original frame,
	// exported by assets_src/blender/modular_export.py (cm). Used to place
	// the recentered alternative attachments at the correct sockets.
	struct FSocketSet { FVector Optic, Emitter, Grip, Cell; };
	FSocketSet SocketsFor(FName BlasterId)
	{
		if (BlasterId == FName(TEXT("BlasterCompact")))
		{
			return { FVector(2.4f, 0, 18.9f), FVector(16.5f, 0, 12.0f), FVector(-1.0f, 0, 5.2f), FVector(-1.5f, 0, 11.5f) };
		}
		if (BlasterId == FName(TEXT("BlasterLong")))
		{
			return { FVector(-1.5f, 0, 18.5f), FVector(30.2f, 0, 11.8f), FVector(-1.5f, 0, 5.6f), FVector(-3.0f, 0, 11.5f) };
		}
		return { FVector(-1.3f, 0, 18.6f), FVector(18.2f, 0, 12.0f), FVector(7.0f, 0, 5.6f), FVector(-2.5f, 0, 11.5f) };
	}

	FString VariantFolder(FName BlasterId)
	{
		if (BlasterId == FName(TEXT("BlasterCompact"))) { return TEXT("blaster_compact"); }
		if (BlasterId == FName(TEXT("BlasterLong"))) { return TEXT("blaster_long"); }
		return TEXT("blaster_main");
	}

	FString VariantAsset(FName BlasterId)
	{
		if (BlasterId == FName(TEXT("BlasterCompact"))) { return TEXT("SM_BlasterCompact"); }
		if (BlasterId == FName(TEXT("BlasterLong"))) { return TEXT("SM_BlasterLong"); }
		return TEXT("SM_BlasterMain");
	}
}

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

	// Fallback-shape offsets (used only if production assets are absent).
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

void APhotonBlaster::BeginPlay()
{
	Super::BeginPlay();

	const FString Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FString Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const FString Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const FString Cone = TEXT("/Engine/BasicShapes/Cone.Cone");

	// Guaranteed-visible fallback shapes.
	if (UStaticMesh* CubeMesh = LoadMesh(*Cube)) { BodyMesh->SetStaticMesh(CubeMesh); }
	if (UStaticMesh* CubeMesh = LoadMesh(*Cube)) { OpticMesh->SetStaticMesh(CubeMesh); }
	if (UStaticMesh* CylMesh = LoadMesh(*Cyl)) { EmitterMesh->SetStaticMesh(CylMesh); }
	if (UStaticMesh* CubeMesh = LoadMesh(*Cube)) { GripMesh->SetStaticMesh(CubeMesh); }
	if (UStaticMesh* CylMesh = LoadMesh(*Cyl)) { CellMesh->SetStaticMesh(CylMesh); }
	if (UStaticMesh* ConeMesh = LoadMesh(*Cone)) { CharmMesh->SetStaticMesh(ConeMesh); }

	if (UStaticMesh* CylMesh = LoadMesh(*Cyl)) { BeamMesh->SetStaticMesh(CylMesh); }
	if (UStaticMesh* SphereMesh = LoadMesh(*Sphere))
	{
		MuzzleFlashMesh->SetStaticMesh(SphereMesh);
		ImpactMesh->SetStaticMesh(SphereMesh);
	}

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

	BaseRelativeLocation = GetRootComponent() ? GetRootComponent()->GetRelativeLocation() : FVector::ZeroVector;
	ApplyLoadout(Loadout);
}

void APhotonBlaster::ApplyLoadout(const FPhotonLoadout& NewLoadout)
{
	Loadout = NewLoadout;
	SetAccentColor(Loadout.AccentColor);

	const FString Folder = VariantFolder(Loadout.BlasterId);
	const FString Asset = VariantAsset(Loadout.BlasterId);
	const FString BodyName = Asset + TEXT("_Body");
	const FString BodyPath = FString::Printf(TEXT("/Game/Assets/%s_body/StaticMeshes/%s.%s"),
		*Folder, *BodyName, *BodyName);

	UStaticMesh* ProdBody = LoadMesh(*BodyPath);
	const bool bProduction = (ProdBody != nullptr);

	if (bProduction)
	{
		BodyMesh->SetStaticMesh(ProdBody);
		BodyMesh->SetRelativeScale3D(FVector::OneVector);
		BodyMesh->SetRelativeLocation(ModelCenterOffset);

		struct FSlotBinding
		{
			UStaticMeshComponent* Comp;
			FName Choice;
			const TCHAR* DefaultPart;
			const TCHAR* AltAsset;
			FVector AltSocket;
		};

		const FSocketSet S = SocketsFor(Loadout.BlasterId);
		const FSlotBinding Bindings[] = {
			{ OpticMesh,   Loadout.OpticId,   TEXT("Optic"),   TEXT("SM_AltOptic"),   S.Optic },
			{ EmitterMesh, Loadout.EmitterId, TEXT("Emitter"), TEXT("SM_AltEmitter"), S.Emitter },
			{ GripMesh,    Loadout.GripId,    TEXT("Grip"),    TEXT("SM_AltGrip"),    S.Grip },
			{ CellMesh,    Loadout.CellId,    TEXT("Cell"),    TEXT("SM_AltCell"),    S.Cell },
		};

		for (const FSlotBinding& B : Bindings)
		{
			bool bUseAlt = false;
			if (B.Choice == FName(TEXT("None")))
			{
				B.Comp->SetStaticMesh(nullptr);
				B.Comp->SetVisibility(false);
				continue;
			}
			// "Upgraded" choices use the standalone alternative model.
			if (B.Choice == FName(TEXT("OpticRedDot")) || B.Choice == FName(TEXT("EmitterLong")) ||
				B.Choice == FName(TEXT("GripAngled")) || B.Choice == FName(TEXT("CellXL")))
			{
				bUseAlt = true;
			}

			UStaticMesh* Mesh = nullptr;
			if (bUseAlt)
			{
				static const TMap<FString, FString> AltFolder = {
					{ TEXT("SM_AltOptic"), TEXT("attach_optic_centered") },
					{ TEXT("SM_AltEmitter"), TEXT("attach_emitter_barrel_centered") },
					{ TEXT("SM_AltGrip"), TEXT("attach_grip_centered") },
					{ TEXT("SM_AltCell"), TEXT("attach_energy_cell_xl_centered") },
				};
				if (const FString* AltFolderName = AltFolder.Find(B.AltAsset))
				{
					Mesh = LoadMesh(*FString::Printf(TEXT("/Game/Assets/%s/StaticMeshes/%s.%s"),
						**AltFolderName, B.AltAsset, B.AltAsset));
				}
				B.Comp->SetRelativeLocation(B.AltSocket + ModelCenterOffset);
				B.Comp->SetRelativeScale3D(FVector(1.15f));
			}
			else
			{
				const FString PartName = FString::Printf(TEXT("%s_%s"), *Asset, B.DefaultPart);
				const FString PartFolder = FString::Printf(TEXT("%s_%s"), *Folder, *FString(B.DefaultPart).ToLower());
				Mesh = LoadMesh(*FString::Printf(TEXT("/Game/Assets/%s/StaticMeshes/%s.%s"),
					*PartFolder, *PartName, *PartName));
				B.Comp->SetRelativeLocation(ModelCenterOffset);
				B.Comp->SetRelativeScale3D(FVector::OneVector);
			}

			if (Mesh)
			{
				B.Comp->SetStaticMesh(Mesh);
				B.Comp->SetVisibility(true);
			}
			else
			{
				B.Comp->SetVisibility(false);
			}
		}

		// Charm (cosmetic only).
		if (Loadout.CharmId != FName(TEXT("None")))
		{
			UStaticMesh* Charm = LoadMesh(TEXT("/Game/Assets/attach_charm_centered/StaticMeshes/SM_AltCharm.SM_AltCharm"));
			if (Charm)
			{
				CharmMesh->SetStaticMesh(Charm);
				CharmMesh->SetRelativeLocation(FVector(-15.9f, 6.0f, -6.5f));
				CharmMesh->SetRelativeScale3D(FVector(1.0f));
				CharmMesh->SetVisibility(true);
			}
		}
		else
		{
			CharmMesh->SetVisibility(false);
		}

		MuzzleSocket->SetRelativeLocation(FVector(23.1f, 0.0f, 1.5f));
	}
	else
	{
		// Fallback primitive blaster: keep constructor offsets and scale.
		const FVector BoundsExtent = BodyMesh->Bounds.BoxExtent;
		if (BoundsExtent.X > 60.0f)
		{
			BodyMesh->SetRelativeScale3D(FVector(0.46f, 0.16f, 0.16f));
		}
		OpticMesh->SetVisibility(Loadout.OpticId != FName(TEXT("None")));
		EmitterMesh->SetVisibility(Loadout.EmitterId != FName(TEXT("None")));
		GripMesh->SetVisibility(Loadout.GripId != FName(TEXT("None")));
		CellMesh->SetVisibility(Loadout.CellId != FName(TEXT("None")));
		CharmMesh->SetVisibility(Loadout.CharmId != FName(TEXT("None")));
	}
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
