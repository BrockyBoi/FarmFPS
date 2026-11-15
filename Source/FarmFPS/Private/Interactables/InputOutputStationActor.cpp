// Fill out your copyright notice in the Description page of Project Settings.

#include "InputOutputStationActor.h"

// Brock
#include "Managers/ActorPool.h"
#include "Managers/DayNightCycleManager.h"
#include "Managers/FarmFPSUtilities.h"

AInputOutputStationActor::AInputOutputStationActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	USceneComponent* root = CreateDefaultSubobject<USceneComponent>("Root");
	RootComponent = root;

	_resourceInputPoint = CreateDefaultSubobject<UAutomaticResourceTransferPoint>("ResourceInputPoint");
	_resourceOutputPoint = CreateDefaultSubobject<UAutomaticResourceTransferPoint>("ResourceOutputPoint");

	_inputInventory = CreateDefaultSubobject<UResourceInventory>("InputInventory");
	_outputInventory = CreateDefaultSubobject<UResourceInventory>("OutputInventory");

	_resourceEndPoint = CreateDefaultSubobject<USceneComponent>("ResourceEndPoint");
	_resourceEndPoint->AttachToComponent(root, FAttachmentTransformRules::KeepRelativeTransform);
}

void AInputOutputStationActor::BeginPlay()
{
	Super::BeginPlay();

	if (ensure(IsValid(_resourceInputPoint)) && ensure(IsValid(_resourceOutputPoint)) && ensure(IsValid(_inputInventory)))
	{
		_resourceInputPoint->SetInventory(_inputInventory);
		_resourceInputPoint->SetParentStation(this);

		_resourceOutputPoint->SetInventory(_outputInventory);
		_resourceOutputPoint->SetParentStation(this);

		_inputInventory->OnResourceCountChanged.AddDynamic(this, &AInputOutputStationActor::OnInputInventoryResourceCountChanged);
		_outputInventory->OnResourceCountChanged.AddDynamic(this, &AInputOutputStationActor::OnOutputInventoryResourceCountChanged);

	}

	UDayNightCycleManager* dayNightCycleManager = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (ensure(IsValid(dayNightCycleManager)))
	{
		dayNightCycleManager->OnDayStateChange.AddUObject(this, &AInputOutputStationActor::OnDayStateChange);
	}
}

void AInputOutputStationActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (_currentSpawnTime >= GetTimeBetweenSpawns())
	{
		if (_resourcesToSpawnFromInputInventory.Num() > 0 && ensure(IsValid(_resourceOutputPoint)))
		{
			AttemptSpawnResources();
		}
		else
		{
			//SetActorTickEnabled(false);
		}
		_currentSpawnTime = 0.f;
	}
	else
	{
		_currentSpawnTime += DeltaTime;
	}
}

void AInputOutputStationActor::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(_inputInventory) && IsValid(_outputInventory))
	{
		_inputInventory->OnResourceCountChanged.RemoveAll(this);
		_outputInventory->OnResourceCountChanged.RemoveAll(this);
	}

	UDayNightCycleManager* dayNightCycleManager = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (IsValid(dayNightCycleManager))
	{
		dayNightCycleManager->OnDayEnd.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AInputOutputStationActor::OnDayStateChange(EDayState dayState)
{
	UDayNightCycleManager* dayNightManager = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (ensure(IsValid(dayNightManager)) && dayNightManager->GetResetDayState() == dayState)
	{
		_resourcesToSpawnFromInputInventory.Empty();
	}
}

float AInputOutputStationActor::GetTimeBetweenSpawns() const
{
	return _defaultTimeBetweenSpawns.GetModifiedValue(this);
}

void AInputOutputStationActor::AttemptSpawnResources()
{
	for (int i = 0; i < _resourcesToSpawnFromInputInventory.Num(); i++)
	{
		ResourcesToSpawnData& data = _resourcesToSpawnFromInputInventory[i];
		SpawnResource(data);

		if (data.AmountToSpawn <= 0)
		{
			_resourcesToSpawnFromInputInventory.RemoveAt(i);
		}
	}
}

AActor* AInputOutputStationActor::SpawnResource(ResourcesToSpawnData& data)
{
	data.AmountToSpawn -= 1;

	UActorPool* actorPool = UFarmFPSUtilities::GetActorPool(this);
	if (ensure(IsValid(actorPool)))
	{
		AActor* pooledActor = actorPool->GetActorFromPool(data.ResourceType, _resourceOutputPoint->GetPlayerCollider()->GetComponentLocation(), EPooledActorType::ResourcePickup);
		if (IsValid(pooledActor))
		{
			if (ensure(IsValid(pooledActor->FindComponentByClass<UPrimitiveComponent>())))
			{
				pooledActor->FindComponentByClass<UPrimitiveComponent>()->AddImpulse(_launchVector);
				return pooledActor;
			}
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("Failed to get pooled actor for resource type %s"), *data.ResourceType.ToString());
		}
	}

	return nullptr;
}

void AInputOutputStationActor::OnInputInventoryResourceCountChanged(const FGameplayTag& resourceType, float amount)
{

}

void AInputOutputStationActor::OnOutputInventoryResourceCountChanged(const FGameplayTag& resourceType, float amount)
{
	if (amount <= 0)
	{
		return;
	}

	if (_outputPhysicalObjectsFromInputInventory)
	{
		bool foundResource = false;
		for (auto& spawnData : _resourcesToSpawnFromInputInventory)
		{
			if (spawnData.ResourceType == resourceType)
			{
				spawnData.AmountToSpawn += amount;
				foundResource = true;
				break;
			}
		}

		if (!foundResource)
		{
			_resourcesToSpawnFromInputInventory.Add({ resourceType, FMath::RoundToInt(amount) });
			SetActorTickEnabled(true);
		}

		_outputInventory->SetResourceAmount(resourceType, 0);
	}
}
