// Copyright Project Photon contributors. Original code.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhotonTypes.h"
#include "PhotonDrone.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDroneKilled, APhotonDrone*, Drone, int32, ScoreValue);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDroneDamagedPlayer, APhotonDrone*, Drone, float, Damage);

/**
 * Solo-mode drone enemy. Hovers around an anchor point in the player's
 * real space (placed via AR trace or camera-forward fallback on desktop),
 * strafes, and periodically fires at the player. Death notifies the
 * GameMode, which owns score/waves/rewards.
 */
UCLASS(BlueprintType, Blueprintable)
class APhotonDrone : public AActor
{
	GENERATED_BODY()

public:
	APhotonDrone();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Drone")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Drone")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Drone")
	TObjectPtr<UStaticMeshComponent> EyeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Drone|FX")
	TObjectPtr<UStaticMeshComponent> ExplosionMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Photon|Drone|FX")
	TObjectPtr<UPointLightComponent> ExplosionLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Drone")
	EPhotonDroneType DroneType = EPhotonDroneType::Scout;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Drone")
	float MaxHealth = 30.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Drone")
	float MaxShield = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Drone")
	int32 ScoreValue = 100;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Drone")
	int32 XPValue = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Photon|Drone")
	bool bCanAttackPlayer = true;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Drone")
	float Health = 30.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Drone")
	float Shield = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Photon|Drone")
	bool bDead = false;

	UPROPERTY(BlueprintAssignable, Category = "Photon|Drone")
	FOnDroneKilled OnKilled;

	UPROPERTY(BlueprintAssignable, Category = "Photon|Drone")
	FOnDroneDamagedPlayer OnAttackPlayer;

	UFUNCTION(BlueprintCallable, Category = "Photon|Drone")
	void InitializeForType(EPhotonDroneType Type, float DifficultyScale, const FVector& InAnchorPoint);

	UFUNCTION(BlueprintCallable, Category = "Photon|Drone")
	float GetShieldFraction() const { return MaxShield > 0.0f ? FMath::Clamp(Shield / MaxShield, 0.0f, 1.0f) : 0.0f; }

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void ApplyTypeStats();
	void Die();
	void LoadMeshForType();

	FVector AnchorPoint;
	FVector SpawnPoint;
	FVector KnockbackVelocity;
	float BobPhase = 0.0f;
	float StrafePhase = 0.0f;
	float AttackTimer = 0.0f;
	float DeathTimer = 0.0f;
	float FlashTimer = 0.0f;
	float PreferredRange = 320.0f;
};
