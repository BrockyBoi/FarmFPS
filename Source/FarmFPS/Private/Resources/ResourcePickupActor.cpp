// Fill out your copyright notice in the Description page of Project Settings.

#include "ResourcePickupActor.h"

// Modules
#include "FarmFPSCharacter.h"

//Brock
#include "Interactables/AutomaticResourceTransferPoint.h"
#include "Managers/ActorPool.h"
#include "Managers/AudioManager.h"
#include "Managers/DayNightCycleManager.h"
#include "Managers/FarmFPSUtilities.h"
#include "Managers/ObjectiveManager.h"
#include "Managers/ObjectiveTypeTag.h"
#include "Misc/SoftObjectHelper.h"
#include "Resources/ResourceInventory.h"

// UE
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"

FOnCollected AResourcePickupActor::OnCollected;
FOnResourceSpawned AResourcePickupActor::OnResourceSpawned;

AResourcePickupActor::AResourcePickupActor()
{
	PrimaryActorTick.bCanEverTick = true;

	_capsuleCollider = CreateDefaultSubobject<UCapsuleComponent>("Capsule Collider");
	SetRootComponent(_capsuleCollider);

	_staticMesh = CreateDefaultSubobject<UStaticMeshComponent>("Static Mesh");
	_staticMesh->SetupAttachment(RootComponent);
}

void AResourcePickupActor::BeginPlay()
{
	Super::BeginPlay();
}

void AResourcePickupActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (_isMovingToActor && ensure(_actorToMoveTo.IsValid()) && ensure(_inventoryOfActorMovingTowards.IsValid()))
	{
		FVector endLocation = _customEndLocation != FVector::ZeroVector ? _customEndLocation : _actorToMoveTo->GetActorLocation();
		SetActorLocation(FMath::Lerp(_startingMovementLocation, endLocation, _timeMovedToActor / _timeToMoveToActor));
		_timeMovedToActor += DeltaTime;

		if (_timeMovedToActor >= _timeToMoveToActor)
		{
			AddResourcesToInventory(_inventoryOfActorMovingTowards.Get());

			UActorPool* actorPool = UFarmFPSUtilities::GetActorPool(this);
			if (ensure(IsValid(actorPool)))
			{
				actorPool->AddActorToPool(_resourceType, this, EPooledActorType::ResourcePickup);
			}

			if (ensure(!_onCollectResourceSound.IsNull()))
			{
				SoftObjectHelper::PlaySpawnedSoundAtLocation(this, _onCollectResourceSound, GetActorLocation());
			}

			OnCollected.Broadcast(_resourceType);
		}
	}
	else
	{
		//AddActorLocalRotation(FRotator(0.f, _rotationRate * DeltaTime * _rotationVariance, 0.f));
	}
}

void AResourcePickupActor::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
}

void AResourcePickupActor::AddActorToPool()
{
	_isMovingToActor = false;
	_isPlayerPickupPreventionTimeOver = false;
	_timeMovedToActor = 0;
	_actorToMoveTo = nullptr;
	_inventoryOfActorMovingTowards = nullptr;

	if (IsValid(_capsuleCollider))
	{
		_capsuleCollider->SetPhysicsLinearVelocity(FVector::ZeroVector);
		_capsuleCollider->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		_capsuleCollider->OnComponentHit.RemoveAll(this);
		_capsuleCollider->SetSimulatePhysics(false);
	}

	EnableAllCollision(false);

	GetWorld()->GetTimerManager().ClearTimer(_pickupPreventionTimerHandle);

	UDayNightCycleManager* dayNightCycle = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (IsValid(dayNightCycle))
	{
		dayNightCycle->OnDayStateChange.RemoveAll(this);
	}

	SetActorTickEnabled(false);
}

void AResourcePickupActor::RemoveFromPool()
{
	_isMovingToActor = false;
	_isPlayerPickupPreventionTimeOver = false;
	_isBeingThrownByPlayer = false;

	EnableAllCollision(true);

	_capsuleCollider->SetPhysicsLinearVelocity(FVector::ZeroVector);
	_capsuleCollider->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);

	_startingHeight = GetActorLocation().Z;
	_rotationVariance = FMath::RandRange(.9f, 1.f);
	_bounceVariance = FMath::RandRange(.9f, 1.f);

	GetWorld()->GetTimerManager().SetTimer(_pickupPreventionTimerHandle, this, &AResourcePickupActor::OnPlayerPickupPreventionTimerEnd, _timeCannotMoveToPlayerAfterSpawn, false);

	if (ensure(IsValid(_capsuleCollider)))
	{
		_capsuleCollider->OnComponentHit.AddDynamic(this, &AResourcePickupActor::OnGroundHit);
	}

	UDayNightCycleManager* dayNightCycle = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (ensure(IsValid(dayNightCycle)))
	{
		dayNightCycle->OnDayStateChange.RemoveAll(this);
		dayNightCycle->OnDayStateChange.AddUObject(this, &AResourcePickupActor::OnDayStateChange);
	}

	if (ensure(!_staticMeshClass.IsNull()))
	{
		_staticMesh->SetStaticMesh(_staticMeshClass.IsValid() ? _staticMeshClass.Get() : _staticMeshClass.LoadSynchronous());

		if (!_customMaterialClass.IsNull())
		{
			if (UMaterialInstance* instance = _customMaterialClass.IsValid() ? _customMaterialClass.Get() : _customMaterialClass.LoadSynchronous(); ensure(IsValid(instance)))
			{
				_staticMesh->SetMaterial(0, instance);
			}
		}
	}

	OnResourceSpawned.Broadcast(this);
}

bool AResourcePickupActor::AttemptMoveToActor(AActor* actor, UResourceInventory* actorInventory, const FVector& customEndLocation)
{
	if (!_isMovingToActor && ensure(IsValid(actor)) && ensure(IsValid(actorInventory)) && actorInventory->CanAddResource(_resourceType))
	{
		_actorToMoveTo = actor;
		_inventoryOfActorMovingTowards = actorInventory;
		_customEndLocation = customEndLocation;
		StartMovingTowardsActor();

		return true;
	}

	return false;
}

bool AResourcePickupActor::CanBeCollectedByPlayer() const
{
	return !_isMovingToActor && _isPlayerPickupPreventionTimeOver && !_isBeingThrownByPlayer;
}

void AResourcePickupActor::OnThrownOnGround()
{
	Cosmetic_OnHitGround();
}

void AResourcePickupActor::EnableAllCollision(bool enableCollision)
{
	if (ensure(IsValid(_staticMesh)) && ensure(IsValid(_capsuleCollider)))
	{
		_capsuleCollider->SetSimulatePhysics(enableCollision);

		if (!enableCollision)
		{
			_capsuleCollider->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			_staticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		else
		{
			_capsuleCollider->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}
}

void AResourcePickupActor::OnGroundHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (ensure(IsValid(OtherActor)))
	{
		if (_isBeingThrownByPlayer)
		{
			OnThrownOnGround();
		}
		_isBeingThrownByPlayer = false;
	}
}

void AResourcePickupActor::OnPlayerPickupPreventionTimerEnd()
{
	_isPlayerPickupPreventionTimeOver = true;
	
	AFarmFPSCharacter* player = Cast<AFarmFPSCharacter>(UFarmFPSUtilities::GetPlayerCharacter(this));
	if (ensure(IsValid(player)) && CanBeCollectedByPlayer() && player->IsPickupInRangeOfPlayer(this))
	{
		_actorToMoveTo = player;
		AttemptMoveToActor(_actorToMoveTo.Get(), player->FindComponentByClass<UResourceInventory>());
	}
}

void AResourcePickupActor::StartMovingTowardsActor()
{
	_startingMovementLocation = GetActorLocation();
	_isMovingToActor = true;

	EnableAllCollision(false);
	SetActorTickEnabled(true);
}

void AResourcePickupActor::OnDayStateChange(EDayState dayState)
{
	UDayNightCycleManager* dayNightManager = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (ensure(IsValid(dayNightManager)) && dayNightManager->GetResetDayState() == dayState)
	{
		UActorPool* actorPool = UFarmFPSUtilities::GetActorPool(this);
		if (ensure(IsValid(actorPool)))
		{
			actorPool->AddActorToPool(_resourceType, this, EPooledActorType::ResourcePickup);
		}
	}
}

void AResourcePickupActor::AddResourcesToInventory(UResourceInventory* inventory)
{
	if (ensure(IsValid(inventory)) && ensure(inventory->CanAddResource(_resourceType)))
	{
		inventory->AddResource(_resourceType, _resourceAmount);

		UObjectiveManager* objectiveManager = UFarmFPSUtilities::GetObjectiveManager(this);
		if (ensure(IsValid(objectiveManager)))
		{
			objectiveManager->IncrementObjectiveProgress(ObjectiveTypeTag::CollectResource, _resourceType, _resourceAmount);
		}
	}
}
