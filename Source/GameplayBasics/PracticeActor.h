// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PracticeActor.generated.h"

UCLASS()
class GAMEPLAYBASICS_API APracticeActor : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	APracticeActor();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;
	void ReportSpawnInfo();

	UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="Battle")
	int32 MaxHealth = 100;
	UPROPERTY(VisibleInstanceOnly,BlueprintReadOnly,Category="Battle")
	int32 CurrentHealth = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Battle",meta=(ClampMin="1"))
	int32 Speed = 100;

	UFUNCTION(BlueprintCallable,Category="Battle")
	void ApplyPracticeDamage(int32 DamageAmount);

	UFUNCTION(BlueprintCallable,Category="Battle")
	void ApplyPracticeHeal(int32 HealAmount);

	UFUNCTION(BlueprintCallable,Category="Battle")
	void ResetPracticeHealth();

	UFUNCTION(BlueprintCallable,Category="Battle")
	void ShowPracticeStatus();

	UFUNCTION(BlueprintPure,Category="Battle")
	bool IsAlive()const;
};
