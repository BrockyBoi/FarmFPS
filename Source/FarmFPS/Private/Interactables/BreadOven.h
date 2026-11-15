// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// Brock
#include "Resources/ResourceConverterStationActor.h"
#include "MeleeableInterface.h"

// UE 
#include "Components/SphereComponent.h"
#include "CoreMinimal.h"
#include "Delegates/Delegate.h"

// Generated
#include "BreadOven.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOnBreadSpawned, AActor*);

UCLASS()
class ABreadOven : public AResourceConverterStationActor, public IMeleeableInterface
{
	GENERATED_BODY()
	
public:
	ABreadOven();

	UFUNCTION(BlueprintPure)
	float GetHeatMultipler() const;
	
	UFUNCTION(BlueprintPure)
	float GetOvenHeat() const { return _ovenHeat; }

	UFUNCTION(BlueprintPure)
	bool ShouldGainHeatMultiplier() const;

	UFUNCTION(BlueprintPure)
	bool IsHeatTooHigh() const;

	virtual void TryConvertLimitedAmount(int amountToCraft) override;

	virtual void MeleeObject(int damage) override;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnOvenHeatChanged, float);
	FOnOvenHeatChanged OnOvenHeatChanged;

	static FOnBreadSpawned OnBreadSpawned;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;

	virtual void AttemptSpawnResources() override;

	UFUNCTION()
	void OnFireTargetOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	virtual float GetTimeBetweenSpawns() const override;
	virtual AActor* SpawnResource(ResourcesToSpawnData& data) override;

	UFUNCTION(BlueprintCosmetic, BlueprintImplementableEvent)
	void Cosmetic_OnOvenHeatChanged(float newHeat);

	UFUNCTION(BlueprintCosmetic, BlueprintImplementableEvent)
	void Cosmetic_OnOvenKicked();

	UFUNCTION(BlueprintPure)
	FLinearColor GetHeatColorText() const;

	void SetHeatLevel(float newHeat);

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	float _idealHeatMin = 35.f;

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	float _idealHeatMax = 65.f;

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	float _heatGainOnLight = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	float _heatLossOnWater = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	float _heatLostPerSecond = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	float _heatToDestroyBread = 80.f;

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	FModifiedFloatValue _coldHeatSpeedPenalty = 5.f;

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	FModifiedFloatValue _idealHeatSpeedModifier = .5f;

	UPROPERTY(EditDefaultsOnly, Category = "Heat")
	FModifiedFloatValue _heatDissipationPerSecond = .1f;

	UPROPERTY(BlueprintReadOnly)
	float _ovenHeat = 0.f;

	UPROPERTY(EditAnywhere)
	USphereComponent* _fireTargetCollider = nullptr;

	TWeakObjectPtr<UAudioComponent> _fireAudioComponent = nullptr;

	UPROPERTY(EditAnywhere, Category = "Audio")
	float _minFireAmbientVolume = .35f;

	UPROPERTY(EditAnywhere, Category = "Audio")
	float _maxFireAmbientVolume = .75f;

	UPROPERTY(EditDefaultsOnly, Category = "Audio")
	TObjectPtr<USoundBase> _ambientFireSound;

	UPROPERTY(EditDefaultsOnly, Category = "Audio")
	TObjectPtr<USoundBase> _onFireBurnSound;

	UPROPERTY(EditDefaultsOnly, Category = "Heat Colors")
	FLinearColor _coldColor = FLinearColor::Blue;

	UPROPERTY(EditDefaultsOnly, Category = "Heat Colors")
	FLinearColor _goodColor = FLinearColor::Green;

	UPROPERTY(EditDefaultsOnly, Category = "Heat Colors")
	FLinearColor _almostBurningColor = FLinearColor::Yellow;

	UPROPERTY(EditDefaultsOnly, Category = "Heat Colors")
	FLinearColor _burningColor = FLinearColor::Red;
};
