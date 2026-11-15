// Copyright Epic Games, Inc. All Rights Reserved.

#include "ShooterPickup.h"

// Brock
#include "Managers/FarmFPSUtilities.h"
#include "SaveSystem/FarmFPSSaveGame.h"
#include "SaveSystem/WeaponPickupSaveGameData.h"
#include "SaveSystem/SaveGameManager.h"

// Variant_Shooter
#include "ShooterWeaponHolder.h"
#include "ShooterWeapon.h"

// UE
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

AShooterPickup::AShooterPickup()
{
 	PrimaryActorTick.bCanEverTick = true;

	// create the root
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// create the collision sphere
	SphereCollision = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere Collision"));
	SphereCollision->SetupAttachment(RootComponent);

	SphereCollision->SetRelativeLocation(FVector(0.0f, 0.0f, 84.0f));
	SphereCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SphereCollision->SetCollisionObjectType(ECC_WorldStatic);
	SphereCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	SphereCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	SphereCollision->bFillCollisionUnderneathForNavmesh = true;

	// subscribe to the collision overlap on the sphere
	SphereCollision->OnComponentBeginOverlap.AddDynamic(this, &AShooterPickup::OnOverlap);

	// create the mesh
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(SphereCollision);

	Mesh->SetCollisionProfileName(FName("NoCollision"));
}

void AShooterPickup::BeginPlay()
{
	Super::BeginPlay();

	if (FWeaponTableRow* WeaponData = WeaponType.GetRow<FWeaponTableRow>(FString()); ensure(WeaponData != nullptr))
	{
		_weaponTableRow = WeaponData;
		if (ensure(!_weaponTableRow->WeaponToSpawn.IsNull()))
		{
			_streamHandle = SoftObjectHelper::AsyncLoadSoftClassNoCallback(this, _weaponTableRow->WeaponToSpawn);

			if (ensure(!_weaponTableRow->WeaponDataAsset.IsNull()))
			{
				SoftObjectHelper::AsyncLoadSoftObject(this, _weaponTableRow->WeaponDataAsset, FOnAsyncLoad::CreateWeakLambda(this, [&](UObject* weaponDataAsset)
					{
						if (UWeaponDataAsset* WeaponDataAsset = Cast<UWeaponDataAsset>(weaponDataAsset); ensure(IsValid(WeaponDataAsset)))
						{
							SoftObjectHelper::AsyncLoadSoftObjectNoCallback(this, WeaponDataAsset->ReloadMontage);
							SoftObjectHelper::AsyncLoadSoftObjectNoCallback(this, WeaponDataAsset->EquipMontage);
							SoftObjectHelper::AsyncLoadSoftObjectNoCallback(this, WeaponDataAsset->FiringMontage);
							SoftObjectHelper::AsyncLoadSoftObjectNoCallback(this, WeaponDataAsset->ShootSound);
							SoftObjectHelper::AsyncLoadSoftObjectNoCallback(this, WeaponDataAsset->Mesh);

							if (!WeaponDataAsset->MeshMaterial.IsNull())
							{
								SoftObjectHelper::AsyncLoadSoftObjectNoCallback(this, WeaponDataAsset->MeshMaterial);
							}

							if (!WeaponDataAsset->MuzzleFlashVFX.IsNull())
							{
								SoftObjectHelper::AsyncLoadSoftObjectNoCallback(this, WeaponDataAsset->MuzzleFlashVFX);
							}
						}
					}));
			}
		}
	}

	USaveGameManager* saveGameManager = UFarmFPSUtilities::GetSaveGameManager(this);
	if (ensure(IsValid(saveGameManager)))
	{
		saveGameManager->OnLoadGameData.AddUObject(this, &AShooterPickup::OnGameLoaded);
	}
}

void AShooterPickup::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// clear the respawn timer
	GetWorld()->GetTimerManager().ClearTimer(RespawnTimer);

	USaveGameManager* saveGameManager = UFarmFPSUtilities::GetSaveGameManager(this);
	if (IsValid(saveGameManager))
	{
		saveGameManager->OnLoadGameData.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

FWeaponPickupSaveGameData AShooterPickup::GetWeaponPickupSaveGameData() const
{
	FWeaponPickupSaveGameData saveData;
	saveData.HasBeenPickedUp = HasBeenPickedUp();
	saveData.WeaponTypeTag = GetWeaponTypeTag();

	return saveData;
}

FGameplayTag AShooterPickup::GetWeaponTypeTag() const
{
	if (FWeaponTableRow* WeaponData = WeaponType.GetRow<FWeaponTableRow>(FString()))
	{
		return WeaponData->WeaponTypeTag;
	}

	return FGameplayTag::EmptyTag;
}

void AShooterPickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (FWeaponTableRow* WeaponData = WeaponType.GetRow<FWeaponTableRow>(FString()))
	{
		Mesh->SetStaticMesh(WeaponData->StaticMesh.LoadSynchronous());
	}
}

void AShooterPickup::OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!ensure(_weaponTableRow != nullptr) && ensure(_weaponTableRow->WeaponToSpawn.IsValid()))
	{
		return;
	}

	if (IShooterWeaponHolder* WeaponHolder = Cast<IShooterWeaponHolder>(OtherActor))
	{
		WeaponHolder->AddWeaponClass(_weaponTableRow->WeaponToSpawn.Get());

		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		SetActorTickEnabled(false);

		// schedule the respawn
		//GetWorld()->GetTimerManager().SetTimer(RespawnTimer, this, &AShooterPickup::RespawnPickup, RespawnTime, false);
		_hasBeenPickedUp = true;

		if (_streamHandle.IsValid())
		{
			_streamHandle.Reset();
		}
	}
}

void AShooterPickup::RespawnPickup()
{
	// unhide this pickup
	SetActorHiddenInGame(false);

	// call the BP handler
	BP_OnRespawn();
}

void AShooterPickup::FinishRespawn()
{
	// enable collision
	SetActorEnableCollision(true);

	// enable tick
	SetActorTickEnabled(true);
}

void AShooterPickup::OnGameLoaded(UFarmFPSSaveGame* saveGame)
{
	if (ensure(IsValid(saveGame)))
	{
		TArray<FWeaponPickupSaveGameData> weaponPickupSaveDatas = saveGame->GetWeaponPickupSaveDatas();

		FWeaponPickupSaveGameData* saveData = weaponPickupSaveDatas.FindByPredicate([&](const FWeaponPickupSaveGameData& saveData)
		{
			return saveData.WeaponTypeTag == GetWeaponTypeTag();
		});

		if (saveData)
		{
			_hasBeenPickedUp = saveData->HasBeenPickedUp;
			if (_hasBeenPickedUp)
			{
				SetActorHiddenInGame(true);
				SetActorEnableCollision(false);
				SetActorTickEnabled(false);
			}
		}
	}
}
