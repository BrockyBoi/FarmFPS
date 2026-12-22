// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// Brock
#include "Data/ModifiedValueData.h"
#include "Misc/CachedModifiableValueDataTableRowHandle.h"

// UE
#include "AIController.h"
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameplayTagContainer.h"

// Generated
#include "Customer.generated.h"

class ABreadStand;
class UCustomerQueue;
enum class EDayState : uint8;

enum class ECustomerState
{
	MovingToBreadStand,
	MovingToSpotInQueue,
	InQueue,
	MovingOutOfMap
};

DECLARE_MULTICAST_DELEGATE(FOnCustomerServed)

UCLASS()
class ACustomer : public ACharacter
{
	GENERATED_BODY()

public:
	ACustomer();

	void AttemptBuyBreadAtFrontOfQueue();

	void FindSpotInQueue();
	void MoveToBreadStand();
	void MoveToNextSpotInQueue(const FVector& nextSpot);
	void MoveOutOfMap();

	UFUNCTION(BlueprintPure)
	const FGameplayTagContainer& GetResourcesDesired() const { return _resourcesDesired; }

	UFUNCTION(BlueprintPure)
	const int GetAmountDesired() const { return _amountBreadDesired.GetValue().GetModifiedValue(this); }

	void AddDesiredResource(const FGameplayTag& resourceType);

	static FOnCustomerServed OnCustomerServed;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason);

	virtual void PossessedBy(AController* NewController) override;

	UFUNCTION()
	void OnMoveFinishedMovingToBreadStand(FAIRequestID RequestID, EPathFollowingResult::Type Result);
	
	UFUNCTION()
	void OnMoveFinishedOutOfMap(FAIRequestID RequestID, EPathFollowingResult::Type Result);

	UFUNCTION()
	void OnMoveFinishedInQueue(FAIRequestID RequestID, EPathFollowingResult::Type Result);

	void OnDayStateChange(EDayState state);

	UFUNCTION(BlueprintCosmetic, BlueprintImplementableEvent)
	void Cosmetic_SetBreadDesiredUI();

	void SortDesiredResources();

	UPROPERTY(EditDefaultsOnly, meta = (Categories = "ResourceType."))
	FGameplayTagContainer _resourcesDesired;

	TArray<FGameplayTag> _resourcedDesiredByValue;

	UPROPERTY(EditDefaultsOnly)
	FModifiedFloatValue _bonusMoneyValue = 1.f;

	UPROPERTY(EditDefaultsOnly, Category = "Audio")
	TObjectPtr<USoundBase> _onBoughtBreadSound;

	//int _amountDesired = 0;

	UPROPERTY(EditDefaultsOnly, Category = "Tunables")
	FCachedModifiableValueDataTableRowHandle _amountBreadDesired = 1;

	//UPROPERTY(EditDefaultsOnly)
	//FModifiedIntValue _minCanDesire;

	//UPROPERTY(EditDefaultsOnly)
	//FModifiedIntValue _maxCanDesire;

	UPROPERTY(EditDefaultsOnly)
	float _moveAcceptanceRadius = 5.f;

	UPROPERTY(EditDefaultsOnly)
	FModifiedFloatValue _customerMoveSpeed = 600;

	FVector _startLocation = FVector::ZeroVector;
	FVector _nextDestination = FVector::ZeroVector;

	TWeakObjectPtr<ABreadStand> _breadStand;
	TWeakObjectPtr<UCustomerQueue> _customerQueue;

	UPROPERTY(Transient)
	AAIController* _aiController = nullptr;

	ECustomerState _currentState = ECustomerState::MovingToBreadStand;
};
