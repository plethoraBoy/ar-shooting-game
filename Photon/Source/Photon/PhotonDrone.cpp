// Copyright Project Photon contributors. Original code.
#include "PhotonDrone.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/DamageType.h"
#include "Math/UnrealMathUtility.h"

APhotonDrone::APhotonDrone()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(Root);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BodyMesh->SetCollisionObjectType(ECC_WorldDynamic);
	BodyMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	BodyMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	BodyMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);

	EyeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EyeMesh"));
	EyeMesh->SetupAttachment(Root);
	EyeMesh->SetRelativeLocation(FVector(14.0, 0.0, 4.0));
	EyeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EyeMesh->SetCastShadow(false);

	ExplosionMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExplosionMesh"));
	ExplosionMesh->SetupAttachment(Root);
	ExplosionMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExplosionMesh->SetCastShadow(false);
	ExplosionMesh->SetVisibility(false);

	ExplosionLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ExplosionLight"));
	ExplosionLight->SetupAttachment(Root);
	ExplosionLight->SetIntensity(0.0f);
	ExplosionLight->SetAttenuationRadius(420.0f);
	ExplosionLight->SetCastShadows(false);
}

void APhotonDrone::BeginPlay()
{
	Super::BeginPlay();
	ApplyTypeStats();
	LoadMeshForType();
	Health = MaxHealth;
	Shield = MaxShield;
	BobPhase = FMath::FRand() * 6.28f;
	StrafePhase = FMath::FRand() * 6.28f;
	AttackTimer = 1.2f + FMath::FRand() * 1.5f;
}

void APhotonDrone::ApplyTypeStats()
{
	switch (DroneType)
	{
	case EPhotonDroneType::Scout:
		MaxHealth = 30.0f; MaxShield = 0.0f; ScoreValue = 100; XPValue = 10; PreferredRange = 340.0f;
		break;
	case EPhotonDroneType::Striker:
		MaxHealth = 70.0f; MaxShield = 10.0f; ScoreValue = 200; XPValue = 22; PreferredRange = 300.0f;
		break;
	case EPhotonDroneType::Bulwark:
		MaxHealth = 160.0f; MaxShield = 70.0f; ScoreValue = 350; XPValue = 40; PreferredRange = 260.0f;
		break;
	case EPhotonDroneType::BossWarden:
		MaxHealth = 450.0f; MaxShield = 120.0f; ScoreValue = 1000; XPValue = 150; PreferredRange = 380.0f;
		break;
	}
}

void APhotonDrone::LoadMeshForType()
{
	auto TryLoad = [this](const FString& Path) -> UStaticMesh*
	{
		return LoadObject<UStaticMesh>(nullptr, *Path);
	};

	const FString Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FString Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const FString Cyl = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	UStaticMesh* Mesh = nullptr;
	switch (DroneType)
	{
	case EPhotonDroneType::Scout: Mesh = TryLoad(TEXT("/Game/Assets/drone_scout/StaticMeshes/SM_DroneScout.SM_DroneScout")); break;
	case EPhotonDroneType::Striker: Mesh = TryLoad(TEXT("/Game/Assets/drone_striker/StaticMeshes/SM_DroneStriker.SM_DroneStriker")); break;
	case EPhotonDroneType::Bulwark: Mesh = TryLoad(TEXT("/Game/Assets/drone_bulwark/StaticMeshes/SM_DroneBulwark.SM_DroneBulwark")); break;
	case EPhotonDroneType::BossWarden: Mesh = TryLoad(TEXT("/Game/Assets/drone_warden/StaticMeshes/SM_DroneWarden.SM_DroneWarden")); break;
	}
	if (!Mesh)
	{
		Mesh = TryLoad(Cube);
	}
	if (Mesh)
	{
		BodyMesh->SetStaticMesh(Mesh);
		// GLB imports are metre-scale; engine fallback shapes are 100cm.
		const bool bIsProduction = Mesh->GetName().StartsWith(TEXT("SM_Drone"));
		const float Scale = bIsProduction ? 1.0f : (DroneType == EPhotonDroneType::BossWarden ? 0.9f : 0.34f);
		BodyMesh->SetRelativeScale3D(FVector(Scale));
	}
	if (UStaticMesh* Eye = TryLoad(Sphere)) { EyeMesh->SetStaticMesh(Eye); EyeMesh->SetRelativeScale3D(FVector(0.09f)); }
	if (UStaticMesh* Exp = TryLoad(Sphere)) { ExplosionMesh->SetStaticMesh(Exp); }
	if (UStaticMesh* CylMesh = TryLoad(Cyl)) { (void)CylMesh; }
}

void APhotonDrone::InitializeForType(EPhotonDroneType Type, float DifficultyScale, const FVector& InAnchorPoint)
{
	DroneType = Type;
	AnchorPoint = InAnchorPoint;
	SpawnPoint = GetActorLocation();
	ApplyTypeStats();
	MaxHealth *= DifficultyScale;
	MaxShield *= DifficultyScale;
	Health = MaxHealth;
	Shield = MaxShield;
	LoadMeshForType();
}

float APhotonDrone::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bDead || DamageAmount <= 0.0f)
	{
		return 0.0f;
	}

	float Remaining = DamageAmount;
	if (Shield > 0.0f)
	{
		const float Absorbed = FMath::Min(Shield, Remaining);
		Shield -= Absorbed;
		Remaining -= Absorbed;
	}
	Health -= Remaining;
	FlashTimer = 0.12f;

	// Knockback away from the shooter.
	if (DamageCauser)
	{
		const FVector Away = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal();
		KnockbackVelocity += Away * 140.0f + FVector(0.0f, 0.0f, 40.0f);
	}

	if (Health <= 0.0f)
	{
		Health = 0.0f;
		Die();
	}
	return DamageAmount;
}

void APhotonDrone::Die()
{
	bDead = true;
	DeathTimer = 0.45f;
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetVisibility(false);
	EyeMesh->SetVisibility(false);
	ExplosionMesh->SetVisibility(true);
	ExplosionMesh->SetRelativeScale3D(FVector(0.2f));
	ExplosionLight->SetIntensity(6000.0f);
	OnKilled.Broadcast(this, ScoreValue);
}

void APhotonDrone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;

	if (bDead)
	{
		DeathTimer -= DeltaSeconds;
		const float G = 1.0f - FMath::Clamp(DeathTimer / 0.45f, 0.0f, 1.0f);
		ExplosionMesh->SetRelativeScale3D(FVector(0.2f + G * 1.4f));
		ExplosionLight->SetIntensity((1.0f - G) * 6000.0f);
		if (DeathTimer <= 0.0f)
		{
			Destroy();
		}
		return;
	}

	BobPhase += DeltaSeconds * 2.2f;
	StrafePhase += DeltaSeconds * 0.55f;

	FVector Target = AnchorPoint;
	Target.Z += FMath::Sin(BobPhase) * 14.0f;
	Target += FVector(FMath::Sin(StrafePhase) * 55.0f, FMath::Cos(StrafePhase * 0.8f) * 55.0f, 0.0f);

	FVector NewLocation = FMath::VInterpTo(GetActorLocation(), Target, DeltaSeconds, 2.2f);
	NewLocation += KnockbackVelocity * DeltaSeconds;
	KnockbackVelocity = FMath::VInterpTo(KnockbackVelocity, FVector::ZeroVector, DeltaSeconds, 4.0f);
	SetActorLocation(NewLocation);

	// Face the player anchor (drones always track the participant).
	const FVector ToAnchor = (AnchorPoint - GetActorLocation());
	if (!ToAnchor.IsNearlyZero())
	{
		SetActorRotation(ToAnchor.Rotation());
	}

	// Hit flash: quick scale pulse on the eye so feedback reads even without custom materials.
	if (FlashTimer > 0.0f)
	{
		FlashTimer -= DeltaSeconds;
		const float S = 0.09f + (FlashTimer > 0.0f ? 0.10f : 0.0f);
		EyeMesh->SetRelativeScale3D(FVector(S));
	}

	if (bCanAttackPlayer)
	{
		AttackTimer -= DeltaSeconds;
		if (AttackTimer <= 0.0f)
		{
			AttackTimer = (DroneType == EPhotonDroneType::BossWarden ? 1.1f : 2.0f) + FMath::FRand() * 1.2f;
			const float Dmg = DroneType == EPhotonDroneType::BossWarden ? 14.0f
				: DroneType == EPhotonDroneType::Bulwark ? 10.0f
				: DroneType == EPhotonDroneType::Striker ? 8.0f : 5.0f;
			OnAttackPlayer.Broadcast(this, Dmg);
			// Eye pulse telegraphs the shot.
			EyeMesh->SetRelativeScale3D(FVector(0.20f));
		}
	}
	(void)Time;
}
