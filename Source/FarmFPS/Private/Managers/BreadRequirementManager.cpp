// Fill out your copyright notice in the Description page of Project Settings.

#include "BreadRequirementManager.h"

// Brock
#include "CustomerSpawnerManager.h"
#include "DayNightCycleManager.h"
#include "FarmFPSCharacter.h"
#include "FarmFPSUtilities.h"
#include "Interactables/BreadStand.h"
#include "Managers/PerkManager.h"
#include "Managers/PerkModifierTypeTag.h"
#include "Resources/ResourceInventory.h"
#include "Resources/ResourceTypeTag.h"
#include "SaveSystem/SaveGameManager.h"

UBreadRequirementManager::UBreadRequirementManager()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UBreadRequirementManager::BeginPlay()
{
	Super::BeginPlay();

	UDayNightCycleManager* dayNightCycleManager = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (ensure(IsValid(dayNightCycleManager)))
	{
		if (dayNightCycleManager->IsDay())
		{
			_currentBreadSold = 0;
			_metRequirementForDay = false;
		}

		dayNightCycleManager->OnDayStateChange.AddUObject(this, &UBreadRequirementManager::OnDayStateChange);
	}

	USaveGameManager* saveGameManager = UFarmFPSUtilities::GetSaveGameManager(this);
	if (ensure(IsValid(saveGameManager)))
	{
		saveGameManager->OnLoadGameData.AddUObject(this, &UBreadRequirementManager::OnGameLoaded);
	}
}

void UBreadRequirementManager::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	UDayNightCycleManager* dayNightCycleManager = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (IsValid(dayNightCycleManager))
	{
		dayNightCycleManager->OnDayStateChange.RemoveAll(this);
	}

	USaveGameManager* saveGameManager = UFarmFPSUtilities::GetSaveGameManager(this);
	if (IsValid(saveGameManager))
	{
		saveGameManager->OnLoadGameData.RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void UBreadRequirementManager::SellBread(int breadAmount)
{
	_currentBreadSold += breadAmount;
	OnBreadSold.Broadcast(_currentBreadSold);
	if (!_metRequirementForDay && HasSoldBreadNeeded())
	{
		RequirementsMet();
	}
}

FBreadRequirementManagerSaveGameData UBreadRequirementManager::GetBreadRequriementSaveGameData() const
{
	FBreadRequirementManagerSaveGameData saveData;
	saveData.ConsecutiveDaysMetRequirement = _consecutiveDaysSoldBreadRequirement;
	saveData.BreadSoldDuringPreviousDay = _currentBreadSold;

	// TODO: Remove this logic from this save
	ABreadStand* breadStand = UFarmFPSUtilities::GetBreadStand(this);
	if (IsValid(breadStand))
	{
		saveData.BreadActorsOnBreadStand = breadStand->GetBreadPropActorCount(ResourceTypeTag::Bread);
	}

	// TODO: Remove this logic from this save
	UCustomerSpawnerManager* customerSpawner = UFarmFPSUtilities::GetCustomerSpawnerManager(this);
	if (IsValid(customerSpawner))
	{
		saveData.CustomersStillInScene = customerSpawner->GetCurrentAmountOfCustomersInLevel();
	}

	return saveData;
}

void UBreadRequirementManager::OnGameLoaded(UFarmFPSSaveGame* saveGame)
{
	if (ensure(saveGame))
	{
		const FBreadRequirementManagerSaveGameData& data = saveGame->GetBreadRequirmentSaveData();
		_consecutiveDaysSoldBreadRequirement = data.ConsecutiveDaysMetRequirement;
		_currentBreadSold = data.BreadSoldDuringPreviousDay;

		// TODO: Remove this logic from this save
		ABreadStand* breadStand = UFarmFPSUtilities::GetBreadStand(this);
		if (IsValid(breadStand) && IsValid(breadStand->GetInputInventory()))
		{
			breadStand->GetInputInventory()->AddResource(ResourceTypeTag::Bread, data.BreadActorsOnBreadStand);
		}

		// TODO: Remove this logic from this save
		UCustomerSpawnerManager* customerSpawner = UFarmFPSUtilities::GetCustomerSpawnerManager(this);
		if (IsValid(customerSpawner))
		{
			customerSpawner->SpawnCustomersFromSave(data.CustomersStillInScene);
		}
	}
}

void UBreadRequirementManager::OnDayStateChange(EDayState dayState)
{
	UDayNightCycleManager* dayNightManager = UFarmFPSUtilities::GetDayNightCycleManager(this);
	if (ensure(IsValid(dayNightManager)))
	{
		if (dayState == EDayState::Day)
		{
			_currentBreadSold = 0;
			_metRequirementForDay = false;
		}
		else if (dayState == dayNightManager->GetResetDayState())
		{
			if (!HasSoldBreadNeeded())
			{
				DayFailed();
			}
		}
	}
}

void UBreadRequirementManager::RequirementsMet()
{
	_consecutiveDaysSoldBreadRequirement++;
	OnRequirementsMet.Broadcast();
	_metRequirementForDay = true;

	UPerkManager* perkManager = UFarmFPSUtilities::GetPlayerPerkManager(this);
	if (ensure(IsValid(perkManager)))
	{
		perkManager->SetPerkData(PerkModifierTypeTag::BonusDailyBreadRewardModifier, FPerkData(0, 1 + (_bonusMultiplierPerDaySold.GetValue().GetBaseValue() * _consecutiveDaysSoldBreadRequirement)));
	}
}

void UBreadRequirementManager::DayFailed()
{
	_consecutiveDaysSoldBreadRequirement = 0;
	OnDayFailed.Broadcast();
	_currentBreadSold = 0;

	UPerkManager* perkManager = UFarmFPSUtilities::GetPlayerPerkManager(this);
	if (ensure(IsValid(perkManager)))
	{
		perkManager->SetPerkData(PerkModifierTypeTag::BonusDailyBreadRewardModifier, FPerkData(0, 1));
		perkManager->SetPerkData(PerkModifierTypeTag::DailyBreadIncreaseAmount, FPerkData(0, 1));
	}
}
