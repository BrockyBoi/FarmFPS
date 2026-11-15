// Fill out your copyright notice in the Description page of Project Settings.

#include "BreadStand.h"

// Brock
#include "FarmFPSCharacter.h"
#include "Characters/Customer.h"
#include "Managers/BreadRequirementManager.h"
#include "Managers/CustomerQueue.h"
#include "Managers/DayNightCycleManager.h"
#include "Managers/FarmFPSUtilities.h"
#include "Resources/ResourceTypeTag.h"

FOnBreadAddedToStand ABreadStand::OnBreadAddedToStand;

ABreadStand::ABreadStand() : Super()
{
	_customerQueue = CreateDefaultSubobject<UCustomerQueue>("CustomerQueue");
}

int ABreadStand::GetBreadPropActorCount(const FGameplayTag& resourceType) const
{
	const FBreadPropData& data = ensure(_breadPropSpawnDatas.Contains(resourceType)) ? _breadPropSpawnDatas[resourceType] : _emptyData;
	return data.BreadPropsInScene.Num();
}

void ABreadStand::AddBreadProps(const FGameplayTag& resourceType, int count)
{
	if (ensure(_breadPropSpawnDatas.Contains(resourceType)) && count > 0)
	{
		FBreadPropData& breadPropData = _breadPropSpawnDatas[resourceType];
		if (ensure(IsValid(breadPropData.BreadSpawnLocationComponent)))
		{
			FVector startLoc = breadPropData.BreadSpawnLocationComponent->GetComponentLocation() + (FVector::UpVector * breadPropData.BreadPropHeight * breadPropData.BreadPropsInScene.Num());
			for (int i = 0; i < count; i++)
			{
				AActor* breadProp = GetWorld()->SpawnActor<AActor>(breadPropData.BreadPropClass, startLoc + (FVector::UpVector * breadPropData.BreadPropHeight * i), FRotator::ZeroRotator);
				if (ensure(IsValid(breadProp)))
				{
					breadPropData.BreadPropsInScene.Add(breadProp);
				}
			}

			OnBreadAddedToStand.Broadcast();
		}
	}
}

FBreadPropData& ABreadStand::GetBreadPropData(const FGameplayTag& breadType)
{
	return ensure(_breadPropSpawnDatas.Contains(breadType)) ? _breadPropSpawnDatas[breadType] : _emptyData;
}

void ABreadStand::SetBreadPropDataSpawnLocation(const FGameplayTag& breadType, USceneComponent* sceneComponent)
{
	GetBreadPropData(breadType).BreadSpawnLocationComponent = sceneComponent;
}

const FVector ABreadStand::GetNextCustomerQueuePosition()
{
	return ensure(IsValid(_customerQueue)) ? _customerQueue->GetEndQueuePosition() : FVector::ZeroVector;
}

const FModifiedResourceValue ABreadStand::GetPriceForResource(const FGameplayTag& resourceType) const
{
	for (const FModifiedResourceValue& priceData : _priceDataArray)
	{
		if (priceData.ResourceTag == resourceType)
		{
			return priceData;
		}
	}

	return FModifiedResourceValue();
}

void ABreadStand::OnInputInventoryResourceCountChanged(const FGameplayTag& resourceType, float amount)
{
	if (ensure(_breadPropSpawnDatas.Contains(resourceType)))
	{
		FBreadPropData& breadPropData = _breadPropSpawnDatas[resourceType];
		int breadCountDifference = amount - breadPropData.BreadPropsInScene.Num();
		if (breadCountDifference > 0)
		{
			AddBreadProps(resourceType, breadCountDifference);
		}
		else if (breadCountDifference < 0)
		{
			int startingCount = breadPropData.BreadPropsInScene.Num() - 1;
			for (int i = startingCount; i > startingCount + breadCountDifference; i--)
			{
				TArray<AActor*>& breadProps = breadPropData.BreadPropsInScene;
				AActor* breadProp = breadProps[i];
				if (ensure(IsValid(breadProp)))
				{
					breadProps.RemoveAt(i);
					breadProp->Destroy();
				}
			}
		}
	}

	if (_isCurrentlySellingBreadToCustomer)
	{
		return;
	}

	if (ensure(IsValid(_customerQueue)))
	{
		ACustomer* customer = _customerQueue->GetFrontOfQueue();
		if (IsValid(customer))
		{
			customer->AttemptBuyBreadAtFrontOfQueue();
		}
	}
}
