// Copyright Epic Games, Inc. All Rights Reserved.

#include "ShooterWeapon.h"

// Brock
#include "Data/ModifiedValueData.h"
#include "FarmFPSCharacter.h"
#include "Managers/ActorLookupComponent.h"
#include "Managers/ActorPool.h"
#include "Managers/AudioManager.h"
#include "Managers/PerkManager.h"
#include "Misc/SoftObjectHelper.h"

// Shooter
#include "ShooterProjectile.h"
#include "ShooterWeaponHolder.h"

// UE
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"


FOnWeaponCollected AShooterWeapon::OnWeaponCollected;

AShooterWeapon::AShooterWeapon()
{
	PrimaryActorTick.bCanEverTick = true;

	// create the root
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// create the first person mesh
	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("First Person Mesh"));
	FirstPersonMesh->SetupAttachment(RootComponent);

	FirstPersonMesh->SetCollisionProfileName(FName("NoCollision"));
	FirstPersonMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	FirstPersonMesh->bOnlyOwnerSee = true;

	// create the third person mesh
	ThirdPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Third Person Mesh"));
	ThirdPersonMesh->SetupAttachment(RootComponent);

	ThirdPersonMesh->SetCollisionProfileName(FName("NoCollision"));
	ThirdPersonMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::WorldSpaceRepresentation);
	ThirdPersonMesh->bOwnerNoSee = true;
}

void AShooterWeapon::BeginPlay()
{
	Super::BeginPlay();

	if (!ensure(IsValid(GetOwner())))
	{
		return;
	}

	// subscribe to the owner's destroyed delegate
	GetOwner()->OnDestroyed.AddDynamic(this, &AShooterWeapon::OnOwnerDestroyed);

	// cast the weapon owner
	WeaponOwner = Cast<IShooterWeaponHolder>(GetOwner());
	PawnOwner = Cast<APawn>(GetOwner());

	// fill the first ammo clip
	CurrentBullets = GetMagazineSize();

	// attach the meshes to the owner
	WeaponOwner->AttachWeaponMeshes(this);

	OnWeaponCollected.Broadcast(WeaponResourceType);

	if (!_hasPhysicalRecoil && IsShotGunFireType())
	{
		_hasPhysicalRecoil = true;
	}

	SetActorTickEnabled(false);

	if (ensure(IsValid(WeaponDataAsset)))
	{
		if (ensure(!WeaponDataAsset->Mesh.IsNull()))
		{
			SoftObjectHelper::SetSkeletalMesh(this, WeaponDataAsset->Mesh, GetFirstPersonMesh());
		}

		if (!WeaponDataAsset->MeshMaterial.IsNull())
		{
			SoftObjectHelper::SetSkeletalMeshMaterial(this, WeaponDataAsset->MeshMaterial, GetFirstPersonMesh());
		}

		if (!WeaponDataAsset->MuzzleFlashVFX.IsNull())
		{
			SoftObjectHelper::AsyncLoadSoftObjectNoCallback(this, WeaponDataAsset->MuzzleFlashVFX);
		}
	}

	if (UActorLookupComponent* actorLookup = UFarmFPSUtilities::GetActorLookupComponent(this); ensure(IsValid(actorLookup)))
	{
		actorLookup->PreloadActor(GetWeaponResourceType(), EPooledActorType::Projectile);
	}
}

void AShooterWeapon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bIsCharging)
	{
		_currentTimeCharging += DeltaTime;

		if (_currentTimeCharging >= MaxChargeTime)
		{
			Fire();
		}
	}
}

void AShooterWeapon::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	// clear the refire timer
	GetWorld()->GetTimerManager().ClearTimer(RefireTimer);

	Super::EndPlay(EndPlayReason);
}

void AShooterWeapon::OnOwnerDestroyed(AActor* DestroyedActor)
{
	// ensure this weapon is destroyed when the owner is destroyed
	Destroy();
}

void AShooterWeapon::ActivateWeapon()
{
	// unhide this weapon
	SetActorHiddenInGame(false);

	// notify the owner
	WeaponOwner->OnWeaponActivated(this);

	//WeaponOwner->PlayMontage(EquipMontage);
}

void AShooterWeapon::DeactivateWeapon()
{
	// ensure we're no longer firing this weapon while deactivated
	StopFiring();

	// hide the weapon
	SetActorHiddenInGame(true);

	// notify the owner
	WeaponOwner->OnWeaponDeactivated(this);
}

void AShooterWeapon::StartFiring()
{
	AFarmFPSCharacter* CharacterOwner = Cast<AFarmFPSCharacter>(PawnOwner);

	if (CurrentBullets <= 0 || bIsReloading || (ensure(IsValid(CharacterOwner)) && CharacterOwner->GetIsMeleeing()))
	{
		return;
	}

	// raise the firing flag
	bIsFiring = true;

	// check how much time has passed since we last shot
	// this may be under the refire rate if the weapon shoots slow enough and the player is spamming the trigger
	const float TimeSinceLastShot = GetWorld()->GetTimeSeconds() - TimeOfLastShot;

	if (TimeSinceLastShot > GetFireRate())
	{
		if (bIsChargeableWeapon)
		{
			bIsCharging = true;
			SetActorTickEnabled(true);
		}
		else
		{
			// fire the weapon right away
			Fire();
		}
	}
	else
	{
		// if we're full auto, schedule the next shot
		if (bFullAuto)
		{
			GetWorld()->GetTimerManager().SetTimer(RefireTimer, this, &AShooterWeapon::Fire, TimeSinceLastShot, false);
		}
	}
}

void AShooterWeapon::StopFiring(bool clearTimer)
{
	if (clearTimer)
	{
		// clear the refire timer
		GetWorld()->GetTimerManager().ClearTimer(RefireTimer);
	}

	if (bIsCharging)
	{
		Fire();
	}

	// lower the firing flag
	bIsFiring = false;
}

void AShooterWeapon::SetWeaponFireType(EWeaponFireType fireType)
{
	EWeaponFireType previousFireType = WeaponFireType;

	switch (fireType)
	{
		case EWeaponFireType::Shotgun:
		{
			_hasPhysicalRecoil = true;
			bFullAuto = false;
		}
		case EWeaponFireType::Automatic:
		{
			bFullAuto = true;
		}
	}

	WeaponFireType = fireType;
	OnReloadFinish();
}

void AShooterWeapon::Fire()
{
	if (bFullAuto)
	{
		// schedule the next shot
		GetWorld()->GetTimerManager().SetTimer(RefireTimer, this, &AShooterWeapon::Fire, GetFireRate(), false);
	}

	// ensure the player still wants to fire. They may have let go of the trigger
	if (!bIsFiring || CurrentBullets <= 0 || bIsReloading)
	{
		return;
	}
	
	// fire a projectile at the target
	FireProjectile(WeaponOwner->GetWeaponTargetLocation());

	// update the time of our last shot
	TimeOfLastShot = GetWorld()->GetTimeSeconds();

	// make noise so the AI perception system can hear us
	MakeNoise(ShotLoudness, PawnOwner, PawnOwner->GetActorLocation(), ShotNoiseRange, ShotNoiseTag);

	// are we full auto?
	if (bFullAuto)
	{
		// schedule the next shot
		GetWorld()->GetTimerManager().SetTimer(RefireTimer, this, &AShooterWeapon::Fire, GetFireRate(), false);
	}
	else
	{
		// for semi-auto weapons, schedule the cooldown notification
		GetWorld()->GetTimerManager().SetTimer(RefireTimer, this, &AShooterWeapon::FireCooldownExpired, GetFireRate(), false);
	}

	if (ensure(IsValid(WeaponDataAsset)) && !WeaponDataAsset->ShootSound.IsNull())
	{
		SoftObjectHelper::PlaySpawnedSoundAtLocation(this, WeaponDataAsset->ShootSound, GetActorLocation());
	}

	_currentTimeCharging = 0.f;
	bIsCharging = false;
	SetActorTickEnabled(false);
}

void AShooterWeapon::StartReload()
{
	if (!bIsReloading && CurrentBullets < GetMagazineSize())
	{
		bIsFiring = false;
		bIsReloading = true;

		CurrentBullets = 0;
		WeaponOwner->UpdateWeaponHUD(CurrentBullets, GetMagazineSize());

		float reloadTime = ReloadTime.GetValue().GetModifiedValue(this);

		if (ensure(IsValid(WeaponDataAsset)))
		{
			SoftObjectHelper::AsyncLoadSoftObject(this, WeaponDataAsset->ReloadMontage, FOnAsyncLoad::CreateWeakLambda(this, [this, reloadTime](UObject* montage)
				{
					if (UAnimMontage* anim = Cast<UAnimMontage>(montage); ensure(IsValid(anim)))
					{
						WeaponOwner->PlayMontage(anim, anim->GetPlayLength() / reloadTime);
					}
				}));

			if (!WeaponDataAsset->ReloadSound.IsNull())
			{
				SoftObjectHelper::PlaySpawnedSoundAtLocation(this, WeaponDataAsset->ReloadSound, GetActorLocation());
			}
		}

		GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &AShooterWeapon::OnReloadFinish, reloadTime, false);
	}
}

float AShooterWeapon::GetFireRate() const
{
	float fireRate = RefireRate.GetValue().GetModifiedValue(this);
	if (WeaponFireType == EWeaponFireType::Automatic)
	{
		fireRate *= _automaticFireRateMultiplier;
	}
	else if (WeaponFireType == EWeaponFireType::Shotgun)
	{
		fireRate *= _shotgunFireRateMultiplier;
	}

	return fireRate;
}

void AShooterWeapon::OnReloadFinish()
{
	bIsReloading = false;

	CurrentBullets = GetMagazineSize();

	// update the weapon HUD
	WeaponOwner->UpdateWeaponHUD(CurrentBullets, GetMagazineSize());

	bIsFiring = GetWorld()->GetTimerManager().IsTimerActive(RefireTimer);
}

void AShooterWeapon::FireCooldownExpired()
{
	// notify the owner
	WeaponOwner->OnSemiWeaponRefire();
}

void AShooterWeapon::FireProjectile(const FVector& TargetLocation)
{
	int bulletCount = IsShotGunFireType() ? _shotgunCount : 1;
	for (int i = 0; i < bulletCount; i++)
	{
		// get the projectile transform
		FTransform ProjectileTransform = CalculateProjectileSpawnTransform(TargetLocation);

		UActorPool* actorPool = UFarmFPSUtilities::GetActorPool(this);
		if (ensure(IsValid(actorPool)))
		{
			AShooterProjectile* Projectile = Cast<AShooterProjectile>(actorPool->GetActorFromPool(WeaponResourceType, ProjectileTransform, EPooledActorType::Projectile));
			if (ensure(IsValid(Projectile)))
			{
				Projectile->SetOwningWeapon(this);

				if (bIsChargeableWeapon)
				{
					Projectile->ModifyThroughChargingWeapon(GetPercentCharged());
				}

				Projectile->Shoot();
			}
		}
	}

	if (ensure(IsValid(WeaponDataAsset)))
	{
		// play the firing montage
		SoftObjectHelper::AsyncLoadSoftObject(this, WeaponDataAsset->FiringMontage, FOnAsyncLoad::CreateWeakLambda(this, [this](UObject* montage)
			{
				if (UAnimMontage* anim = Cast<UAnimMontage>(montage); ensure(IsValid(anim)))
				{
					WeaponOwner->PlayMontage(anim);
				}
			}));
	}

	// add recoil
	WeaponOwner->AddWeaponRecoil(FiringRecoil);

	// consume bullets
	--CurrentBullets;

	// if the clip is depleted, reload it
	if (CurrentBullets <= 0)
	{
		StartReload();
	}

	// update the weapon HUD
	WeaponOwner->UpdateWeaponHUD(CurrentBullets, GetMagazineSize());

	if (_hasPhysicalRecoil)
	{
		AFarmFPSCharacter* CharacterOwner = Cast<AFarmFPSCharacter>(PawnOwner);
		if (ensure(IsValid(CharacterOwner)))
		{
			float chargeMultiplier = 1 + (PhysicalRecoilMultiplierBasedOnCharge * GetPercentCharged());
			FVector forwardVec = CharacterOwner->GetFirstPersonCameraComponent()->GetForwardVector();
			float recoilMultiplier = IsShotGunFireType() ? ShotgunPhysicalRecoilMultiplier.GetModifiedValue(this) : PhysicalRecoilMultiplier.GetModifiedValue(this);
			CharacterOwner->LaunchCharacter(-forwardVec * PhysicalRecoilMultiplier.GetModifiedValue(this) * chargeMultiplier * bulletCount, false, false);
		}
	}
}

void AShooterWeapon::OnProjectileSpawned(UObject* projectileObject)
{
}

FTransform AShooterWeapon::CalculateProjectileSpawnTransform(const FVector& TargetLocation) const
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);

	//if (PlayerController && PlayerController->PlayerCameraManager)
	//{
	//	// 2. Fetch data directly from the Player Camera Manager
	//	FVector CameraLocation = PlayerController->PlayerCameraManager->GetCameraLocation();
	//	return FTransform(UKismetMathLibrary::FindLookAtRotation(CameraLocation, TargetLocation), CameraLocation + PlayerController->PlayerCameraManager->GetActorForwardVector() * 50, FVector::OneVector);
	//}
	
	// find the muzzle location
	const FVector MuzzleLoc = FirstPersonMesh->GetSocketLocation(MuzzleSocketName);

	// calculate the spawn location ahead of the muzzle
	const FVector SpawnLoc = MuzzleLoc + ((TargetLocation - MuzzleLoc).GetSafeNormal() * MuzzleOffset);

	// find the aim rotation vector while applying some variance to the target 
	const FRotator AimRot = UKismetMathLibrary::FindLookAtRotation(SpawnLoc, TargetLocation + (UKismetMathLibrary::RandomUnitVector() * AimVariance * (IsShotGunFireType() ? _shotgunAimVarianceMultiplier : 1.f)));

	// return the built transform
	return FTransform(AimRot, SpawnLoc, FVector::OneVector);
}

const TSubclassOf<UAnimInstance> AShooterWeapon::GetFirstPersonAnimInstanceClass() const
{
	if (ensure(IsValid(WeaponDataAsset)) && ensure(!WeaponDataAsset->FirstPersonAnimInstance.IsNull()))
	{
		return WeaponDataAsset->FirstPersonAnimInstance.IsValid() ? WeaponDataAsset->FirstPersonAnimInstance.Get() : WeaponDataAsset->FirstPersonAnimInstance.LoadSynchronous();
	}

	return TSubclassOf<UAnimInstance>();
}

const TSubclassOf<UAnimInstance> AShooterWeapon::GetThirdPersonAnimInstanceClass() const
{
	if (ensure(IsValid(WeaponDataAsset)) && ensure(!WeaponDataAsset->FirstPersonAnimInstance.IsNull()))
	{
		return WeaponDataAsset->ThirdPersonAnimInstance.IsValid() ? WeaponDataAsset->ThirdPersonAnimInstance.Get() : WeaponDataAsset->ThirdPersonAnimInstance.LoadSynchronous();
	}

	return TSubclassOf<UAnimInstance>();
}

int32 AShooterWeapon::GetMagazineSize() const
{
	int magSize = FMath::RoundToInt(MagazineSize.GetValue().GetModifiedValue(this));
	if (WeaponFireType == EWeaponFireType::Automatic)
	{
		magSize = FMath::RoundToInt(magSize * _automaticMagazineSizeMultiplier);
	}
	else if (WeaponFireType == EWeaponFireType::Shotgun)
	{
		magSize = FMath::RoundToInt(magSize * _shotgunMagazineSizeMultiplier);
	}

	return magSize;
}
