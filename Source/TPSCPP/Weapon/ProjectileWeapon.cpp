// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapon/ProjectileWeapon.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Projectile.h"

void AProjectileWeapon::ApplyWeaponData(bool bInitializeRuntimeState)
{
	Super::ApplyWeaponData(bInitializeRuntimeState);
	ProjectileClass = WeaponData.ProjectileClass
		? WeaponData.ProjectileClass
		: ProjectileClass;
}

void AProjectileWeapon::Fire(bool bPlay, const FVector& HitTarget)
{
	Super::Fire(bPlay,HitTarget);

	if (!HasAuthority() || !bPlay) return;

	APawn* InstigatorPawn = Cast<APawn>(GetOwner());
	FTransform SocketTransform;
	const bool bWallShot = GetObstructedShotMuzzle(SocketTransform);
	if (bWallShot || GetMuzzleTransform(GetWeaponMesh(), RTS_World, SocketTransform))
	{
		//From muzzle flash socket to hit location from TraceUnderCrosshairs
		FVector ToTarget = HitTarget - SocketTransform.GetLocation();
		const FRotator TargetRotation = bWallShot ? SocketTransform.Rotator() : ToTarget.Rotation();
		if (ProjectileClass)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.Owner = GetOwner();
			SpawnParams.Instigator = InstigatorPawn;
			UWorld* World = GetWorld();
			if (World)
			{
				AProjectile* SpawnedProjectile = World->SpawnActor<AProjectile>(
					ProjectileClass,
					SocketTransform.GetLocation(),
					TargetRotation,
					SpawnParams
				);
				if (SpawnedProjectile)
				{
					SpawnedProjectile->ApplyWeaponData(WeaponData);
					SpawnedProjectile->SetDamage(Damage);
				}
			}
		}
	}
}

void AProjectileWeapon::PrewarmFireAssets()
{
	Super::PrewarmFireAssets();

	// Projectiles are only spawned on the server, so only prewarm there.
	if (!HasAuthority() || !ProjectileClass)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector PrewarmLocation = GetPrewarmLocation();
	for (int32 Index = 0; Index < PrewarmSpawnCount; ++Index)
	{
		if (AProjectile* PrewarmProjectile = World->SpawnActor<AProjectile>(ProjectileClass, PrewarmLocation, FRotator::ZeroRotator))
		{
			PrewarmProjectile->SetPrewarmDummy(true);
			PrewarmProjectile->Destroy();
		}
	}
}
