// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// UE
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"

// Generated
#include "AutomaticResourceTransferPoint.generated.h"

class AResourcePickupActor;
class AInputOutputStationActor;
class UPrimitiveComponent;
class UResourceInventory;

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class UAutomaticResourceTransferPoint : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UAutomaticResourceTransferPoint();

	void SetGivesResources(bool givesResources);
	void SetInventory(UResourceInventory* inventory);
	void SetParentStation(AInputOutputStationActor* station) { _parentStation = station; }

	void TryDepositResourceAtActor(AResourcePickupActor* resourcePickupActor);

	void SetResourcesAllowed(FGameplayTagContainer& allowedResources);

	UPrimitiveComponent* GetPlayerCollider() const { return _playerCollider; }

protected:
	// Called when the game starts
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnComponentOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(BlueprintReadWrite)
	UPrimitiveComponent* _playerCollider = nullptr;

	TWeakObjectPtr<UResourceInventory> _inventory = nullptr;

	TObjectPtr<AInputOutputStationActor> _parentStation = nullptr;

	UPROPERTY(EditAnywhere, meta = (Categories = "ResourceType."), meta = (EditCondition = "_givesResources == false", EditConditionHides), BlueprintReadOnly)
	FGameplayTagContainer _resourcesAllowed;

	UPROPERTY(EditAnywhere)
	bool _givesResources = false;

	UPROPERTY(EditAnywhere)
	bool _canAccessDuringDay = true;

	UPROPERTY(EditAnywhere)
	bool _canAccessDuringNight = true;

	UPROPERTY(EditAnywhere)
	bool _needsToOverlapPlayer = false;
};
