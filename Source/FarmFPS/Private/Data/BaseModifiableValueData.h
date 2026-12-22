// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

// Brock
#include "Data/ModifiedValueData.h"

// UE
#include "CoreMinimal.h"

// Generated
#include "BaseModifiableValueData.generated.h"

USTRUCT(BlueprintType)
struct FBaseModifiableValueData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FModifiedFloatValue BaseModifiedValue;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	bool IsValueLimited;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (EditCondition = "IsValueLimited", EditConditionHides))
	float MaxLimit = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (EditCondition = "IsValueLimited", EditConditionHides))
	float MinLimit = 0;
};
