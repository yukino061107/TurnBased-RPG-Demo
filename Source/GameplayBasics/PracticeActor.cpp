// Fill out your copyright notice in the Description page of Project Settings.


#include "PracticeActor.h"
#include "Components/SceneComponent.h"

// Sets default values
APracticeActor::APracticeActor()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

}

// Called when the game starts or when spawned
void APracticeActor::BeginPlay()
{
	Super::BeginPlay();
	ReportSpawnInfo();
	if(MaxHealth<0){MaxHealth = 0;}
	CurrentHealth = MaxHealth;
	UE_LOG(LogTemp, Display, TEXT("[Health]%s  Actor CurrentHealth: %d  Actor MaxHealth: %d"),*GetName(), CurrentHealth, MaxHealth);
}
// Called every frame
void APracticeActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

void APracticeActor::ReportSpawnInfo()
{
	UE_LOG(LogTemp, Display, TEXT("[Practice]Actor Name: %s  Actor Location: %s"), *GetName(), *GetActorLocation().ToString());
}

void APracticeActor::ApplyPracticeDamage(int32 DamageAmount) {
	int32 temp = CurrentHealth;
	if (DamageAmount <= 0) {
		UE_LOG(LogTemp, Display, TEXT("[Health]%s DamageAmount: %d Actor CurrentHealth: %d -> %d"), *GetName(), DamageAmount, temp, CurrentHealth);
		return;
	}
	CurrentHealth -= DamageAmount;
	if (CurrentHealth <= 0) { CurrentHealth = 0; }
	UE_LOG(LogTemp, Display, TEXT("[Health]%s DamageAmount: %d Actor CurrentHealth: %d -> %d"), *GetName(), DamageAmount, temp, CurrentHealth);
}

void APracticeActor::ApplyPracticeHeal(int32 HealAmount) {
	if (CurrentHealth <= 0) { 
		UE_LOG(LogTemp, Display, TEXT("[Health]%s 已阵亡，无法治疗"), *GetName());
		return; 
	}
	int32 temp = CurrentHealth;
	if (HealAmount <= 0) {
		UE_LOG(LogTemp, Display, TEXT("[Health]%s HealAmount: %d Actor CurrentHealth: %d -> %d"), *GetName(), HealAmount, temp, CurrentHealth);
		return;
	}
	int32 missingHealth = MaxHealth - CurrentHealth;
	if (HealAmount >= missingHealth) {
		CurrentHealth = MaxHealth;
	}
	else {
		CurrentHealth += HealAmount;
	}
	UE_LOG(LogTemp, Display, TEXT("[Health]%s HealAmount: %d Actor CurrentHealth: %d -> %d"), *GetName(), HealAmount, temp, CurrentHealth);
}

void APracticeActor::ResetPracticeHealth() {
	if (MaxHealth < 0) {
		MaxHealth = 0;
	}
	int32 temp = CurrentHealth;
	CurrentHealth = MaxHealth;
	UE_LOG(LogTemp, Display, TEXT("[Health]%s 角色状态已重置  Actor CurrentHealth: %d -> %d"), *GetName(), temp, CurrentHealth);
}

void APracticeActor::ShowPracticeStatus() {
	UE_LOG(LogTemp, Display, TEXT("[Health]%s 角色当前状态: %d / %d"), *GetName(), CurrentHealth, MaxHealth);
}

bool APracticeActor::IsAlive()const {
	return CurrentHealth > 0;
}
