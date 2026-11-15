// Fill out your copyright notice in the Description page of Project Settings.

#include "BreadOven.h"

// Brock
#include "Managers/AudioManager.h"
#include "Projectiles/CropResourceProjectile.h"
#include "Resources/ResourceConverterComponent.h"
#include "Resources/ResourceInventory.h"
#include "Resources/ResourceTypeTag.h"

// UE
#include "Components/AudioComponent.h"

FOnBreadSpawned ABreadOven::OnBreadSpawned;

ABreadOven::ABreadOven() : Super()
{
	PrimaryActorTick.bCanEverTick = true;
	_fireTargetCollider = CreateDefaultSubobject<USphereComponent>("Fire Target Collider");
	_fireTargetCollider->SetupAttachment(RootComponent);
}

void ABreadOven::BeginPlay()
{
	Super::BeginPlay();

	if (ensure(IsValid(_fireTargetCollider)))
	{
		_fireTargetCollider->OnComponentBeginOverlap.AddDynamic(this, &ABreadOven::OnFireTargetOverlap);
	}

	SetActorTickEnabled(false);
}

void ABreadOven::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	
	SetHeatLevel(_ovenHeat - (_heatLostPerSecond * DeltaTime));
}

void ABreadOven::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(_fireTargetCollider))
	{
		_fireTargetCollider->OnComponentBeginOverlap.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void ABreadOven::AttemptSpawnResources()
{
	for (int i = 0; i < _resourcesToSpawnFromInputInventory.Num(); i++)
	{
		ResourcesToSpawnData& data = _resourcesToSpawnFromInputInventory[i];
		if (data.ResourceType == GetCurrentCraftingRecipe().ResourceProduct.ResourceTag)
		{
			SpawnResource(data);

			if (data.AmountToSpawn <= 0)
			{
				_resourcesToSpawnFromInputInventory.RemoveAt(i);
			}
		}
	}
}

void ABreadOven::OnFireTargetOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	ACropResourceProjectile* cropProjectile = Cast<ACropResourceProjectile>(OtherActor);
	if (IsValid(cropProjectile))
	{
		if (cropProjectile->GetProjectileType() == ResourceTypeTag::Light)
		{
			SetHeatLevel(_ovenHeat + _heatGainOnLight);

		}
		else if (cropProjectile->GetProjectileType() == ResourceTypeTag::Water)
		{
			SetHeatLevel(_ovenHeat - _heatLossOnWater);
		}
	}
}

float ABreadOven::GetHeatMultipler() const
{
	if (ShouldGainHeatMultiplier())
	{
		return _idealHeatSpeedModifier.GetModifiedValue(this);
	}
	else if (_ovenHeat < _idealHeatMin)
	{
		return _coldHeatSpeedPenalty.GetModifiedValue(this);
	}
	return 1.0f;
}

bool ABreadOven::ShouldGainHeatMultiplier() const
{
	return _ovenHeat >= _idealHeatMin && _ovenHeat <= _idealHeatMax;
}

bool ABreadOven::IsHeatTooHigh() const
{
	return _ovenHeat >= _heatToDestroyBread;
}

void ABreadOven::TryConvertLimitedAmount(int amountToCraft)
{
	if (ensure(IsValid(_resourceConverter)))
	{
		const FCraftingData& craftingData = GetCurrentCraftingRecipe();
		if (_resourceConverter->TryConvertResources(_inputInventory, _outputInventory, craftingData, amountToCraft))
		{
			OnStartConvertingResources.Broadcast();
		}
	}
}

void ABreadOven::MeleeObject(int damage)
{
	SetCurrentRecipeIndex((_currentRecipeIndex + 1) % _craftingRecipes.Num());

	Cosmetic_OnOvenKicked();
}

float ABreadOven::GetTimeBetweenSpawns() const
{
	return Super::GetTimeBetweenSpawns() * GetHeatMultipler();
}

AActor* ABreadOven::SpawnResource(ResourcesToSpawnData& data)
{
	if (IsHeatTooHigh())
	{
		UAudioManager::SpawnSoundAtLocation(this, _onFireBurnSound, GetActorLocation());
		data.AmountToSpawn--;
		return nullptr;
	}

	AActor* bread = Super::SpawnResource(data);
	if (ensure(IsValid(bread)))
	{
		OnBreadSpawned.Broadcast(bread);
		return bread;
	}

	return nullptr;
}

FLinearColor ABreadOven::GetHeatColorText() const
{
	if (_ovenHeat < _idealHeatMin)
	{
		return _coldColor;
		//return FMath::Lerp(FLinearColor::Blue, FLinearColor::Green, _ovenHeat / _idealHeatMin);
	}
	else if (_ovenHeat >= _idealHeatMin && _ovenHeat <= _idealHeatMax)
	{
		return _goodColor;
	}
	else if (_ovenHeat > _idealHeatMax && _ovenHeat < _heatToDestroyBread)
	{
		return _almostBurningColor;
		//return FMath::Lerp(FLinearColor::Green, FLinearColor::Yellow, (_ovenHeat - _idealHeatMax) / (_heatToDestroyBread - _idealHeatMax));
	}
	else if (_ovenHeat >= _heatToDestroyBread)
	{
		return _burningColor;
	}
	return FLinearColor();
}

void ABreadOven::SetHeatLevel(float newHeat)
{
	float previousHeat = _ovenHeat;
	_ovenHeat = FMath::Clamp(newHeat, 0.f, 100.f);

	// If was at 0 and now higher
	if (FMath::IsNearlyZero(previousHeat) && !FMath::IsNearlyZero(_ovenHeat))
	{
		_fireAudioComponent = UAudioManager::SpawnSoundAtLocation(this, _ambientFireSound, GetActorLocation());
		if (ensure(_fireAudioComponent.IsValid()))
		{
			_fireAudioComponent->bAutoDestroy = false;
			_fireAudioComponent->bAutoActivate = true;
		}

		SetActorTickEnabled(true);
	}
	// If was higher than 0, but is now 0
	else if (!FMath::IsNearlyZero(previousHeat) && FMath::IsNearlyZero(_ovenHeat))
	{
		SetActorTickEnabled(false);

		if (_fireAudioComponent.IsValid())
		{
			_fireAudioComponent->Stop();
			_fireAudioComponent = nullptr;
		}
	}

	if (_fireAudioComponent.IsValid())
	{
		_fireAudioComponent->SetVolumeMultiplier(FMath::Lerp(_minFireAmbientVolume, _maxFireAmbientVolume, newHeat / 100.f));
	}

	OnOvenHeatChanged.Broadcast(_ovenHeat);
	Cosmetic_OnOvenHeatChanged(_ovenHeat);
}
