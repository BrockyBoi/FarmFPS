// Fill out your copyright notice in the Description page of Project Settings.

#include "DayNightCycleManager.h"

// Brock
#include "Characters/Customer.h"
#include "Managers/AudioManager.h"
#include "Managers/PerkManager.h"
#include "Managers/TutorialScreenManager.h"
#include "Misc/SoftObjectHelper.h"
#include "SaveSystem/SaveGameManager.h"
#include "TradeOffUpgradeManager.h"

// UE
#include "Components/AudioComponent.h"
#include "EngineUtils.h"
#include "Engine/DirectionalLight.h"
#include "Kismet/GameplayStatics.h"

FStaticOnDayStateChange UDayNightCycleManager::OnDayStateChange;

UDayNightCycleManager::UDayNightCycleManager()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UDayNightCycleManager::BeginPlay()
{
	Super::BeginPlay();

	for (TActorIterator<ADirectionalLight> ActorItr(GetWorld()); ActorItr; ++ActorItr)
	{
		AActor* actor = *ActorItr;
		if (IsValid(actor))
		{
			if (!_sunLight.IsValid() && actor->Tags.Contains(TEXT("Sun")))
			{
				_sunLight = *ActorItr;
			}

			if (!_moonLight.IsValid() && actor->Tags.Contains(TEXT("Moon")))
			{
				_moonLight = *ActorItr;
			}
		}
	}

	TArray<AActor*> actors;
	UGameplayStatics::GetAllActorsWithTag(this, TEXT("NightSky"), actors);
	if (actors.Num() > 0)
	{
		_nightSkyActor = actors[0];
		SetNightSkyOpacityPercentage(0.f);
	}

	USaveGameManager* saveGameManager = UFarmFPSUtilities::GetSaveGameManager(this);
	if (ensure(IsValid(saveGameManager)))
	{
		saveGameManager->OnLoadGameData.AddUObject(this, &UDayNightCycleManager::EndDayFromLoading);

		if (!saveGameManager->HasSaveGame())
		{
			StartDay();

			UPerkManager* perkManager = UFarmFPSUtilities::GetPlayerPerkManager(this);
			if (ensure(IsValid(perkManager)))
			{
				perkManager->OnPerkLevelChange.AddDynamic(this, &UDayNightCycleManager::OnPlayerPerkValueChange);
				_modifiedDayLength = _dayLength.GetModifiedValue(this);
			}
			else
			{
				_modifiedDayLength = _dayLength.GetValue().GetBaseValue();
			}
		}
	}

	UTradeOffUpgradeManager* tradeOffUpgradeManager = UFarmFPSUtilities::GetTradeOffUpgradeManager(this);
	if (ensure(IsValid(tradeOffUpgradeManager)))
	{
		tradeOffUpgradeManager->OnTradeOffAnyInput.AddDynamic(this, &UDayNightCycleManager::StartDay);
	}

	ACustomer::OnCustomerServed.AddUObject(this, &UDayNightCycleManager::OnCustomerServed);
}

void UDayNightCycleManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UTradeOffUpgradeManager* tradeOffUpgradeManager = UFarmFPSUtilities::GetTradeOffUpgradeManager(this);
	if (IsValid(tradeOffUpgradeManager))
	{
		tradeOffUpgradeManager->OnTradeOffAnyInput.RemoveAll(this);
	}

	USaveGameManager* saveGameManager = UFarmFPSUtilities::GetSaveGameManager(this);
	if (IsValid(saveGameManager))
	{
		saveGameManager->OnLoadGameData.RemoveAll(this);
	}

	UPerkManager* perkManager = UFarmFPSUtilities::GetPlayerPerkManager(this);
	if (IsValid(perkManager))
	{
		perkManager->OnPerkLevelChange.RemoveAll(this);
	}

	ACustomer::OnCustomerServed.RemoveAll(this);

	Super::EndPlay(EndPlayReason);
}

void UDayNightCycleManager::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (GetCurrentDayState() == EDayState::Day && ensure(_sunLight.IsValid()))
	{
		if (_CHEATIsUnlimitedDay)
		{
			return;
		}

		if (!FMath::IsNearlyZero(_adjustedTimeElapsed))
		{
			_adjustedTimeElapsed += DeltaTime;

			_timeElapsed = FMath::Lerp(_timeElapsed, _adjustedTimeElapsed, .1f);
			if (FMath::IsNearlyEqual(_timeElapsed, _adjustedTimeElapsed, .01))
			{
				_adjustedTimeElapsed = 0.f;
			}
		}
		else
		{
			_timeElapsed += DeltaTime;
		}

		float dayLength = GetModifiedDayLength();

		// If player has not finished basic tutorial then simply keep the timer at mid day until it's completed
		UTutorialScreenManager* tutorialManager = UFarmFPSUtilities::GetTutorialScreenManager(this);
		if (ensure(IsValid(tutorialManager)) && !tutorialManager->HasPlayerCompletedBasicTutorial())
		{
			_timeElapsed = FMath::Clamp(_timeElapsed, 0, dayLength / 2);
		}

		float dayPercentage = _timeElapsed / dayLength;
		float lerpedPitch = FMath::Lerp(0.f, _finalDayAngle, dayPercentage) + 180.f;

		FRotator rotation(lerpedPitch, 0.f, 0.f);
		_sunLight->SetActorRotation(rotation);

		if (dayPercentage <= _percentageOfDayWhenNightSkyIsGone)
		{
			float endTime = dayLength * _percentageOfDayWhenNightSkyIsGone;
			float lerpedValue = FMath::Lerp(1, 0.f, _timeElapsed / endTime);
			SetNightSkyOpacityPercentage(lerpedValue);
		}
		else if (dayPercentage >= _percentageOfDayWhenNightSkyShows)
		{
			float startTime = dayLength * _percentageOfDayWhenNightSkyShows;
			float lerpedValue = FMath::Lerp(0, 1.f, (_timeElapsed - startTime) / (dayLength  -startTime));
			SetNightSkyOpacityPercentage(lerpedValue);
		}

		if (_timeElapsed >= dayLength)
		{
			EndDay();
		}
	}

	if (GetCurrentDayState() == EDayState::MidNight && ensure(_moonLight.IsValid()))
	{
		if (_timeElapsed >= _timeToReachPeakMoon)
		{
			_moonLight->SetActorRotation(FRotator(250.f, 0.f, 0.f));
			_sunLight->SetActorHiddenInGame(true);
			SetComponentTickEnabled(false);
			return;
		}

		_timeElapsed += DeltaTime;
		float lerpedPitch = FMath::Lerp(0.f, 250.f, _timeElapsed / _timeToReachPeakMoon);

		FRotator rotation(lerpedPitch, 0.f, 0.f);
		_moonLight->SetActorRotation(rotation);

		if (_timeElapsed >= _timeToReachPeakMoon)
		{
			GetMusicAudioComponent(_nightTimeMusic)->Play();
			GetMusicAudioComponent(_nightTimeMusic)->FadeIn(0.5f, 1.f);
		}
	}

	if (GetCurrentDayState() == EDayState::NightTransitionToDay && ensure(_moonLight.IsValid()))
	{
		_timeElapsed += DeltaTime;
		float lerpedPitch = FMath::Lerp(70.f, 200.f, _timeElapsed / _timeToReachPeakMoon) + 180.f;

		FRotator rotation(lerpedPitch, 0.f, 0.f);
		_moonLight->SetActorRotation(rotation);

		if (_timeElapsed >= _timeToReachPeakMoon)
		{
			GenerateDailyTradeOff();
			SetComponentTickEnabled(false);
			_timeElapsed = 0;
		}
	}
}

void UDayNightCycleManager::ForceEndDay()
{
	EndDay();
}

void UDayNightCycleManager::ForceSetTimeLeft(float secondsLeftInDay)
{
	float dayLength = GetModifiedDayLength();
	_timeElapsed = FMath::Clamp(dayLength - secondsLeftInDay, 0, dayLength);
}

float UDayNightCycleManager::GetModifiedDayLength() const
{
	return _modifiedDayLength;
}

void UDayNightCycleManager::TransitionToNextDay()
{
	SoftObjectHelper::PlaySpawned2DSound(this, _onNightEndSound);
	GetMusicAudioComponent(_nightTimeMusic)->FadeOut(0.5f, 0.f);

	SetDayState(EDayState::NightTransitionToDay);
}

float UDayNightCycleManager::GetPercentageDayElapsed() const
{
	if (_currentDayState == EDayState::Day)
	{
		return _timeElapsed / _modifiedDayLength;
	}

	return 0.0f;
}

FLinearColor UDayNightCycleManager::GetDayProgressBarColor() const
{
	FLinearColor color = FLinearColor::Gray;

	float percentage = GetPercentageDayElapsed();
	if (percentage <= .5f)
	{
		color = FLinearColor::LerpUsingHSV(_startOfDayColor, _midDayColor, percentage / .5f);
	}
	else if (percentage <= _percentageToShowWarningColors)
	{
		color = FLinearColor::LerpUsingHSV(_midDayColor, _endOfDayColor, (percentage - .5f) / .4f);
	}
	else
	{
		color = FLinearColor::LerpUsingHSV(_endOfDayColor, _warningColor, FMath::Clamp(FMath::Sin(GetWorld()->GetTimeSeconds() * _sinWaveMultiplier), 0, 1));
	}

	return color;
}

void UDayNightCycleManager::CHEAT_StartDay()
{
	if (GetCurrentDayState() == EDayState::MidNight)
	{
		TransitionToNextDay();
	}
}

void UDayNightCycleManager::CHEAT_StartNight()
{
	if (GetCurrentDayState() == EDayState::Day)
	{
		EndDay();
	}
}

void UDayNightCycleManager::CHEAT_UnlimitedDay(bool isUnlimited)
{
	_CHEATIsUnlimitedDay = isUnlimited;
}

void UDayNightCycleManager::StartDay()
{
	SetDayState(EDayState::Day);
	if (OnDayBegin.IsBound())
	{
		OnDayBegin.Broadcast();
	}

	BPOnDayBegin.Broadcast();

	if (ensure(_sunLight.IsValid()) && ensure(_moonLight.IsValid()))
	{
		_sunLight->SetActorHiddenInGame(false);
		_moonLight->SetActorHiddenInGame(true);

		FRotator rotation(90.f, 0.f, 0.f);
		_sunLight->SetActorRotation(rotation);
	}

	if (ensure(!_onDayStartSound.IsNull()) && ensure(!_daytimeMusic.IsNull()))
	{
		SoftObjectHelper::PlaySpawned2DSound(this, _onDayStartSound);

		TObjectPtr<UAudioComponent> musicAudioComponent = GetMusicAudioComponent(_daytimeMusic);
		if (ensure(IsValid(musicAudioComponent)))
		{
			musicAudioComponent->FadeIn(0.5f, 1.f);
			musicAudioComponent->Play();
		}
	}
}

void UDayNightCycleManager::EndDay()
{
	if (IsValid(GetMusicAudioComponent(_daytimeMusic)))
	{
		GetMusicAudioComponent(_daytimeMusic)->FadeOut(2.f, 0.f);
	}

	SetDayState(EDayState::MidNight);
	if (OnDayEnd.IsBound())
	{
		OnDayEnd.Broadcast();
	}

	BPOnDayEnd.Broadcast();

	_timeElapsed = 0.f;

	if (ensure(_sunLight.IsValid()) && ensure(_moonLight.IsValid()))
	{
		_sunLight->SetActorHiddenInGame(true);
		_moonLight->SetActorHiddenInGame(false);

		FRotator moonRotation(90.f, 0.f, 0.f);
		_moonLight->SetActorRotation(moonRotation);
	}

	FTimerHandle timerHandle;
	//GetWorld()->GetTimerManager().SetTimer(timerHandle, this, &UDayNightCycleManager::StartDay, _timeUntilAutoStartNextDay, false);

	SoftObjectHelper::PlaySpawned2DSound(this, _onDayEndSound);
}

TObjectPtr<UAudioComponent> UDayNightCycleManager::GetMusicAudioComponent(TSoftObjectPtr<USoundBase> musicClip)
{
	if (!_audioManager.IsValid() && ensure(IsValid(GetOwner())))
	{
		_audioManager = GetOwner()->FindComponentByClass<UAudioManager>();
	}

	if (ensure(_audioManager.IsValid()))
	{
		return _audioManager->GetMusicAudioComponent(musicClip.IsValid() ? musicClip.Get() : musicClip.LoadSynchronous());
	}

	return nullptr;
}

void UDayNightCycleManager::OnPlayerPerkValueChange(const FGameplayTag& resourceType, const FPerkData& perkData)
{
	if (resourceType == PerkModifierTypeTag::DayLength)
	{
		_modifiedDayLength = _dayLength.GetModifiedValue(this);
	}
}

void UDayNightCycleManager::EndDayFromLoading(UFarmFPSSaveGame*)
{
	UPerkManager* perkManager = UFarmFPSUtilities::GetPlayerPerkManager(this);
	if (ensure(IsValid(perkManager)))
	{
		perkManager->OnPerkLevelChange.AddDynamic(this, &UDayNightCycleManager::OnPlayerPerkValueChange);
		_modifiedDayLength = _dayLength.GetModifiedValue(this);
	}
	else
	{
		_modifiedDayLength = _dayLength.GetValue().GetBaseValue();
	}

	EndDay();
}

void UDayNightCycleManager::SetDayState(EDayState newDayState)
{
	_timeElapsed = 0.f;
	_adjustedTimeElapsed = 0.f;
	_currentDayState = newDayState;
	OnDayStateChange.Broadcast(newDayState);
	SetComponentTickEnabled(true);
}

void UDayNightCycleManager::GenerateDailyTradeOff()
{
	SetDayState(EDayState::WaitingForTradeOff);
	if (ensure(_sunLight.IsValid()) && ensure(_moonLight.IsValid()))
	{
		_sunLight->SetActorHiddenInGame(false);
		_moonLight->SetActorHiddenInGame(true);

		FRotator rotation(90.f, 0.f, 0.f);
		_sunLight->SetActorRotation(rotation);
	}

	if (OnWaitingForTradeOff.IsBound())
	{
		OnWaitingForTradeOff.Broadcast();
	}

	BPOnWaitingForTradeOff.Broadcast();
}

void UDayNightCycleManager::OnCustomerServed()
{
	if (IsDay())
	{
		if (FMath::IsNearlyZero(_adjustedTimeElapsed))
		{
			_adjustedTimeElapsed = FMath::Clamp(_timeElapsed - _timeToRemoveOnCustomerServed.GetModifiedValue(this), 0, GetModifiedDayLength());
		}
		else
		{
			_adjustedTimeElapsed = FMath::Clamp(_adjustedTimeElapsed - _timeToRemoveOnCustomerServed.GetModifiedValue(this), 0, GetModifiedDayLength());
		}
	}
}

void UDayNightCycleManager::SetNightSkyOpacityPercentage(float percent)
{
	if (!_nightSkyActor.IsValid())
	{
		return;
	}

	if (UMeshComponent* mesh = _nightSkyActor->FindComponentByClass<UMeshComponent>(); ensure(IsValid(mesh)))
	{
		mesh->SetScalarParameterValueOnMaterials(TEXT("Intensity"), percent);
	}
}

