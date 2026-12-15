#include "Explore/GameplayPlayerController.h"
#include "Explore/GameplayGameInstance.h"
#include "Battle/BattleManager.h"
#include "Battle/BattleUnit.h"
#include "Blueprint/UserWidget.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "UI/BattleHUDWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Explore/ExploreCharacter.h"
#include "Explore/ExploreEnemy.h"
#include "Data/BattleUnitDataAsset.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "UI/ExploreHUDWidget.h"
#include "UI/UltimateSplashWidget.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/SkillDataAsset.h"
#include "Audio/GameplayAudioSubsystem.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"


AGameplayPlayerController::AGameplayPlayerController()
{
	// 默认先关闭鼠标，待 BeginPlay 根据是否进战切换，提前开启点击与悬停事件以便战斗态交互
	bShowMouseCursor = false;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
}

void AGameplayPlayerController::BeginPlay()
{
	Super::BeginPlay();

	BindBattleManagerInLevel();
	FindBattleCameraInLevel();
	BindExploreEnemiesInLevel();

	APawn* StartPawn = GetPawn();
	if (IsValid(StartPawn))
		ExploreSafeReturnTransform = StartPawn->GetActorTransform();

	const bool bHasPresetBattleUnits = IsValid(BattleManager) && !BattleManager->InitialUnits.IsEmpty();

	if (bAutoStartBattleOnBeginPlay == true && bHasPresetBattleUnits) {
		EnterBattleFlow();       //接管并进入战斗流程
	}
	else {
		SetControlMode(EGameplayControlMode::Explore);
		ShowExploreHUD();
		if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
			Audio->PlayBGM(EGameplayBGM::Explore, 0.8f);
		}
	}
}

void AGameplayPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bIsBattlePaused) {
		SetBattlePaused(false);
	}
	if (UWorld* World = GetWorld()) {
		World->GetTimerManager().ClearTimer(ReturnToExploreTimerHandle);
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
	}
	PendingBattleReturnResult = EBattleResult::None;

	if (IsValid(BattleManager))
	{
		BattleManager->OnBattleEnded.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleEnded);
		BattleManager->OnTurnStarted.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleTurnStarted);
		BattleManager->OnActionSelectionChanged.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleActionSelectionChanged);
		BattleManager->OnUltimateConfirmStarted.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleUltimateConfirmStarted);
		BattleManager->OnUltimateStarted.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleUltimateStarted);
		BattleManager->OnUltimateFinished.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleUltimateFinished);
		BattleManager->OnUltimateSequenceFinished.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleUltimateSequenceFinished);
		BattleManager = nullptr;
	}
	DestroyDynamicBattleCameras();
	ClearCurrentHUD();
	UnbindExploreEnemiesInLevel();
	ActiveEncounterEnemy = nullptr;
	ActiveEncounterEnemies.Reset();
	bIsInEncounterBattle = false;

	Super::EndPlay(EndPlayReason);
}

void AGameplayPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (InputComponent == nullptr)
	{
		return;
	}

	InputComponent->BindKey(EKeys::Q, IE_Pressed, this, &AGameplayPlayerController::RequestNormalAttack).bConsumeInput = false;
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AGameplayPlayerController::RequestCombatSkill).bConsumeInput = false;
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AGameplayPlayerController::RequestCycleEnemyTarget).bConsumeInput = false;
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &AGameplayPlayerController::RequestCycleAllyTarget).bConsumeInput = false;

	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &AGameplayPlayerController::HandleUltimateKey1).bConsumeInput = false;
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &AGameplayPlayerController::HandleUltimateKey2).bConsumeInput = false;
	InputComponent->BindKey(EKeys::Three, IE_Pressed, this, &AGameplayPlayerController::HandleUltimateKey3).bConsumeInput = false;
	InputComponent->BindKey(EKeys::Four, IE_Pressed, this, &AGameplayPlayerController::HandleUltimateKey4).bConsumeInput = false;
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AGameplayPlayerController::RequestConfirmPendingUltimate).bConsumeInput = false;

	InputComponent->BindKey(EKeys::B, IE_Pressed, this, &AGameplayPlayerController::RequestToggleBattleSpeed).bConsumeInput = false;
	InputComponent->BindKey(EKeys::V, IE_Pressed, this, &AGameplayPlayerController::RequestToggleAutoBattle).bConsumeInput = false;

	FInputKeyBinding& PauseEscBinding = InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AGameplayPlayerController::ToggleBattlePause);
	PauseEscBinding.bConsumeInput = false;
	PauseEscBinding.bExecuteWhenPaused = true;

#if !UE_BUILD_SHIPPING
	InputComponent->BindKey(EKeys::F1, IE_Pressed, this, &AGameplayPlayerController::DebugToggleExploreBattleMode);
	InputComponent->BindKey(EKeys::P, IE_Pressed, this, &AGameplayPlayerController::DebugFillAllAlliesEnergy).bConsumeInput = false;
	InputComponent->BindKey(EKeys::O, IE_Pressed, this, &AGameplayPlayerController::DebugRefillTechniquePoints).bConsumeInput = false;
#endif

}

bool AGameplayPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// 直接在底层 InputKey 拦截滚轮事件，绕开 EnhancedInput 与 GameOnly 视口对 MouseWheelAxis 的吞噬
	if (CurrentControlMode == EGameplayControlMode::Explore && Params.Event == IE_Pressed)
	{
		if (Params.Key == EKeys::MouseScrollUp)
		{
			HandleExploreZoomIn();
		}
		else if (Params.Key == EKeys::MouseScrollDown)
		{
			HandleExploreZoomOut();
		}
	}
	// 战斗模式下左键点击 3D 场景中的敌方/我方单位模型切换选中目标
	else if (CurrentControlMode == EGameplayControlMode::Battle
		&& Params.Key == EKeys::LeftMouseButton
		&& Params.Event == IE_Pressed)
	{
		TrySelectBattleTargetUnderCursor();
	}
	return Super::InputKey(Params);
}

//查找并绑定关卡内的 ABattleManager 并监听其OnBattleEnded
void AGameplayPlayerController::BindBattleManagerInLevel()
{
	if (IsValid(BattleManager)) {
		BattleManager->OnBattleEnded.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleEnded);
		BattleManager->OnTurnStarted.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleTurnStarted);
		BattleManager->OnActionSelectionChanged.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleActionSelectionChanged);
		BattleManager->OnUltimateConfirmStarted.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleUltimateConfirmStarted);
		BattleManager->OnUltimateStarted.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleUltimateStarted);
		BattleManager->OnUltimateFinished.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleUltimateFinished);
		BattleManager->OnUltimateSequenceFinished.RemoveDynamic(this, &AGameplayPlayerController::HandleBattleUltimateSequenceFinished);
		BattleManager = nullptr;
	}
	BattleManager = Cast<ABattleManager>(
		UGameplayStatics::GetActorOfClass(GetWorld(), ABattleManager::StaticClass())
	);

	if (IsValid(BattleManager)){
		BattleManager->OnBattleEnded.AddUniqueDynamic(this, &AGameplayPlayerController::HandleBattleEnded);
		BattleManager->OnTurnStarted.AddUniqueDynamic(this, &AGameplayPlayerController::HandleBattleTurnStarted);
		BattleManager->OnActionSelectionChanged.AddUniqueDynamic(this, &AGameplayPlayerController::HandleBattleActionSelectionChanged);
		BattleManager->OnUltimateConfirmStarted.AddUniqueDynamic(this, &AGameplayPlayerController::HandleBattleUltimateConfirmStarted);
		BattleManager->OnUltimateStarted.AddUniqueDynamic(this, &AGameplayPlayerController::HandleBattleUltimateStarted);
		BattleManager->OnUltimateFinished.AddUniqueDynamic(this, &AGameplayPlayerController::HandleBattleUltimateFinished);
		BattleManager->OnUltimateSequenceFinished.AddUniqueDynamic(this, &AGameplayPlayerController::HandleBattleUltimateSequenceFinished);
		UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 已绑定 BattleManager: %s"), *GetNameSafe(BattleManager));
	}
	else{
		UE_LOG(LogTemp, Warning, TEXT("[GameplayPlayerController] 当前关卡未找到 ABattleManager"));
	}
}

//切换控制模式与鼠标显隐(回合战斗中显示鼠标，回到箱庭隐藏)
void AGameplayPlayerController::SetControlMode(EGameplayControlMode NewMode)
{
	CurrentControlMode = NewMode;

	switch (NewMode)
	{
	case EGameplayControlMode::Explore:
	{
		bShowMouseCursor = false;
		bEnableClickEvents = false;
		bEnableMouseOverEvents = false;
		SetInputMode(FInputModeGameOnly());
		break;
	}
	case EGameplayControlMode::Battle:
	{
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		FInputModeGameAndUI GameAndUIMode;
		GameAndUIMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		GameAndUIMode.SetHideCursorDuringCapture(false);
		SetInputMode(GameAndUIMode);
		break;
	}
	case EGameplayControlMode::UIOnly:
	{
		bShowMouseCursor = true;
		bEnableClickEvents = true;
		bEnableMouseOverEvents = true;
		FInputModeUIOnly UIOnlyMode;
		UIOnlyMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(UIOnlyMode);
		break;
	}
	}
	UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 切换控制模式: %s | bShowMouseCursor=%s"),
		*UEnum::GetValueAsString(CurrentControlMode),
		bShowMouseCursor ? TEXT("true") : TEXT("false"));

	OnControlModeChanged.Broadcast(CurrentControlMode);
}

//接管并进入战斗流程
void AGameplayPlayerController::EnterBattleFlow()
{
	if (!IsValid(BattleManager)) {
		BindBattleManagerInLevel();
		if (BattleManager == nullptr) {
			UE_LOG(LogTemp, Warning, TEXT("[GameplayPlayerController] 当前关卡未找到 ABattleManager"));
			return;
		}
	}

	SetControlMode(EGameplayControlMode::Battle);
	ShowBattleHUD();
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
		Audio->PlayBGM(EGameplayBGM::Battle, 0.55f);
	}

	if (BattleManager->CurrentPhase == EBattlePhase::NotStarted && !BattleManager->InitialUnits.IsEmpty())
		BattleManager->StartBattleFromInitialUnits();
}

//退出战斗流程回到探索状态
void AGameplayPlayerController::ExitBattleFlow()
{
	SetBattlePaused(false);
	if (IsValid(BattleManager)) {
		BattleManager->ResetBattleTimeDilation();
	}
	else if (UWorld* World = GetWorld()) {
		UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
	}
	HideUltimateSplashOverlay();
	ClearDetailInspectShowcaseUnit();
	SetBattleCharacterKeyLightEnabled(false);
	SetControlMode(EGameplayControlMode::Explore);
	ShowExploreHUD();
	if (AExploreCharacter* ExploreChar = Cast<AExploreCharacter>(GetPawn())) {
		ExploreChar->RefreshNearbyEnemiesAlert();
	}
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
		Audio->PlayBGM(EGameplayBGM::Explore, 0.65f);
	}
}

//创建并显示主战斗 HUD
void AGameplayPlayerController::ShowBattleHUD()
{
	SwitchHUDWidget(BattleHUDClass);
}

//创建并显示箱庭 HUD
void AGameplayPlayerController::ShowExploreHUD()
{
	SwitchHUDWidget(ExploreHUDClass);

	UExploreHUDWidget* ExploreHUD = Cast<UExploreHUDWidget>(CurrentHUDWidget);
	if (IsValid(ExploreHUD))
		if (AExploreCharacter* ExploreChar = Cast<AExploreCharacter>(GetPawn()))
			ExploreHUD->InitializeWithExploreCharacter(ExploreChar);

}

//卸载并清空当前屏幕上的主 HUD 控件
void AGameplayPlayerController::ClearCurrentHUD()
{
	if (IsValid(CurrentHUDWidget)) {
		CurrentHUDWidget->RemoveFromParent();
		CurrentHUDWidget = nullptr;
	}
}

//内部统一切换 HUD 控件的复用方法
void AGameplayPlayerController::SwitchHUDWidget(TSubclassOf<UUserWidget> NewWidgetClass)
{
	ClearCurrentHUD();
	if (NewWidgetClass == nullptr)
		return;
	CurrentHUDWidget=CreateWidget<UUserWidget>(this, NewWidgetClass);
	if (IsValid(CurrentHUDWidget))
		CurrentHUDWidget->AddToViewport();
}

//便捷获取强类型的全局 GameInstance
UGameplayGameInstance* AGameplayPlayerController::GetGameplayGameInstance() const
{
	return Cast<UGameplayGameInstance>(GetGameInstance());
}

//获取当前绑定的 BattleManager
ABattleManager* AGameplayPlayerController::GetBattleManager() const
{
	return BattleManager.Get();
}

//指令转发:当前角色释放普攻(Q)
void AGameplayPlayerController::RequestNormalAttack()
{
	if (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(BattleManager))
		return;
	//终结技确认阶段屏蔽 Q，防止穿透普通选技；自动战斗托管期间不响应手动 Q
	if (BattleManager->IsWaitingUltimateConfirm() || BattleManager->IsAutoBattleEnabled())
		return;
	if (BattleManager->SubmitPlayerNormalAttack()) {
		if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
			Audio->PlaySFX(EGameplaySFX::SkillSelect);
	}
}
//指令转发:战斗中释放战技(E)；箱庭探索模式下若未绑定 EnhancedInput TechniqueAction 则兜底触发箱庭秘技
void AGameplayPlayerController::RequestCombatSkill()
{
	if (CurrentControlMode == EGameplayControlMode::Explore) {
		if (AExploreCharacter* ExploreChar = Cast<AExploreCharacter>(GetPawn())) {
			if (ExploreChar->TechniqueAction == nullptr)
				ExploreChar->PerformExploreTechnique();
		}
		return;
	}
	if (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(BattleManager))
		return;
	//终结技确认阶段屏蔽 E，防止穿透普通选技；自动战斗托管期间不响应手动 E
	if (BattleManager->IsWaitingUltimateConfirm() || BattleManager->IsAutoBattleEnabled())
		return;
	if (BattleManager->SubmitPlayerCombatSkill()) {
		if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
			Audio->PlaySFX(EGameplaySFX::SkillSelect, 1.0f, 1.08f);
	}
}
//指令转发:循环切换下一个存活敌方目标(TAB)
void AGameplayPlayerController::RequestCycleEnemyTarget()
{
	if (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(BattleManager))
		return;
	if (BattleManager->bIsExecutingUltimate)
		return;
	if (BattleManager->IsWaitingUltimateConfirm()) {
		const USkillDataAsset* UltSkill = IsValid(BattleManager->CurrentUltimateUnit) ? BattleManager->CurrentUltimateUnit->GetUltimateSkill() : nullptr;
		if (UltSkill == nullptr || UltSkill->TargetType != ESkillTargetType::SingleEnemy)
			return;
	}

	ABattleUnit* Target = BattleManager->CycleSelectedTargetByTeam(EBattleTeam::Enemy);
	if (!IsValid(Target))
		return;
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::TargetSwitch);
	UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 选中目标：%s"), *Target->GetUnitName().ToString());
}
//指令转发:循环切换下一个存活我方目标(R)
void AGameplayPlayerController::RequestCycleAllyTarget()
{
	if (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(BattleManager))
		return;
	if (BattleManager->bIsExecutingUltimate)
		return;
	if (BattleManager->IsWaitingUltimateConfirm()) {
		const USkillDataAsset* UltSkill = IsValid(BattleManager->CurrentUltimateUnit) ? BattleManager->CurrentUltimateUnit->GetUltimateSkill() : nullptr;
		if (UltSkill == nullptr || UltSkill->TargetType != ESkillTargetType::SingleAlly)
			return;
	}

	ABattleUnit* Target = BattleManager->CycleSelectedTargetByTeam(EBattleTeam::Ally);
	if (!IsValid(Target))
		return;
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::TargetSwitch, 1.0f, 1.08f);
	UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 选中目标：%s"), *Target->GetUnitName().ToString());
}
//指令转发:按我方小队序号提交终结技预约（1/2/3/4）
void AGameplayPlayerController::RequestUltimateForAllyIndex(int32 AllyIndex)
{
	if (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(BattleManager) || AllyIndex < 0)
		return;
	int32 AllyCounter = 0;
	for (int32 i = 0;i < BattleManager->BattleSlots.Num();++i) {
		if (BattleManager->BattleSlots[i].Team == EBattleTeam::Ally) {
			if (AllyCounter == AllyIndex) {
				ABattleUnit* Unit = BattleManager->BattleSlots[i].Unit;
				BattleManager->RequestUltimate(Unit);
				return;
			}
			++AllyCounter;
		}
	}
}
//指令转发:按空格键正式确认释放当前待确认的终结技（Space）
void AGameplayPlayerController::RequestConfirmPendingUltimate()
{
	if (CurrentControlMode == EGameplayControlMode::Battle && IsValid(BattleManager)) {
		BattleManager->ConfirmCurrentUltimate();
	}
}

void AGameplayPlayerController::RequestToggleBattleSpeed()
{
	if (CurrentControlMode != EGameplayControlMode::Battle || bIsBattlePaused || !IsValid(BattleManager) || BattleManager->IsBattleEnded())
		return;
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick, 1.0f, 1.1f);
	BattleManager->ToggleBattleSpeed();
}

void AGameplayPlayerController::RequestToggleAutoBattle()
{
	if (CurrentControlMode != EGameplayControlMode::Battle || bIsBattlePaused || !IsValid(BattleManager) || BattleManager->IsBattleEnded())
		return;
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick, 1.0f, 1.05f);
	BattleManager->ToggleAutoBattle();
}

void AGameplayPlayerController::SetBattlePaused(bool bPause)
{
	// 非战斗态不允许开启暂停，但允许随时解除暂停防卡死
	if (bPause && (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(BattleManager) || BattleManager->IsBattleEnded()))
	{
		return;
	}

	bIsBattlePaused = bPause;
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, bPause);
	}

	if (!bPause && IsValid(BattleManager))
	{
		// 解除暂停后恢复当前 1x / 2x 战斗倍速
		BattleManager->ApplyBattleTimeDilation();
	}

	if (UBattleHUDWidget* BattleHUD = Cast<UBattleHUDWidget>(CurrentHUDWidget))
	{
		BattleHUD->SetPauseOverlayVisible(bPause);
	}

	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
	{
		Audio->SetPauseDucking(bPause);
	}
}

void AGameplayPlayerController::ToggleBattlePause()
{
	if (bIsBattlePaused)
	{
		if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
			Audio->PlaySFX(EGameplaySFX::UIClick);
		SetBattlePaused(false);
		return;
	}

	if (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(BattleManager) || BattleManager->IsBattleEnded())
	{
		return;
	}

	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this))
		Audio->PlaySFX(EGameplaySFX::UIClick);
	SetBattlePaused(true);
}

void AGameplayPlayerController::RetreatFromBattleToExplore()
{
	SetBattlePaused(false);

	if (bIsInEncounterBattle)
	{
		PendingBattleReturnResult = EBattleResult::None;
		ReturnToExploreAfterBattle();
		return;
	}

	if (IsValid(BattleManager))
	{
		BattleManager->CleanupBattleArena();
	}
	ExitBattleFlow();
}
//调试指令：按F1 在探索和战斗之间切换
void AGameplayPlayerController::DebugToggleExploreBattleMode()
{
	if (bIsInEncounterBattle) {
		ReturnToExploreAfterBattle();
		return;
	}
	if (CurrentControlMode == EGameplayControlMode::Battle) {
		ExitBattleFlow();
	}
	else {
		SetControlMode(EGameplayControlMode::Battle);
		ShowBattleHUD();
	}
}
//调试指令:按 P 给当前场上我方全体存活角色充满能量
void AGameplayPlayerController::DebugFillAllAlliesEnergy()
{
	if (CurrentControlMode != EGameplayControlMode::Battle || bIsBattlePaused)
		return;
	if (!IsValid(BattleManager) || BattleManager->IsBattleEnded())
		return;
	for (auto Unit : BattleManager->GetAliveUnitsByTeam(EBattleTeam::Ally)) {
		if (!IsValid(Unit)||!Unit->bIsAlive)
			continue;
		Unit->AddEnergy(Unit->MaxEnergy);
		UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] %s 已充能完成"), *Unit->GetUnitName().ToString());
	}
}

//调试指令:按 O 一键回满箱庭秘技点
void AGameplayPlayerController::DebugRefillTechniquePoints()
{
	if (bIsBattlePaused)
		return;
	UGameplayGameInstance* GI = GetGameplayGameInstance();
	if (!IsValid(GI))
		return;
	GI->SetTechniquePoints(GI->MaxTechniquePoints);
	UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 秘技点已回满 (%d/%d)"),
		GI->GetTechniquePoints(), GI->MaxTechniquePoints);
}

//监听 ABattleManager::OnBattleEnded 的回调，记录战绩到 GameInstance 并对外转发
void AGameplayPlayerController::HandleBattleEnded(EBattleResult Result) 
{
	SetBattlePaused(false);
	UGameplayGameInstance* GI = GetGameplayGameInstance();
	if (IsValid(GI))
		GI->SetLastBattleResult(Result);
	UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 战斗结果：%s"), *UEnum::GetValueAsString(Result));
	OnControllerBattleEnded.Broadcast(Result);

	if (bIsInEncounterBattle) {
		PendingBattleReturnResult = Result;
		if (bAutoReturnToExploreOnBattleEnd) 
			if (UWorld* World = GetWorld()) {
				World->GetTimerManager().ClearTimer(ReturnToExploreTimerHandle);
				World->GetTimerManager().SetTimer(
					ReturnToExploreTimerHandle,
					this,
					&AGameplayPlayerController::ReturnToExploreAfterBattle,
					ReturnToExploreDelay,
					false
				);
			}
	}
	if (CurrentControlMode != EGameplayControlMode::Explore)
		SwitchToBattlePanoramicCamera(TurnCameraBlendTime);
}

void AGameplayPlayerController::HandleUltimateKey1() { RequestUltimateForAllyIndex(0); }
void AGameplayPlayerController::HandleUltimateKey2() { RequestUltimateForAllyIndex(1); }
void AGameplayPlayerController::HandleUltimateKey3() { RequestUltimateForAllyIndex(2); }
void AGameplayPlayerController::HandleUltimateKey4() { RequestUltimateForAllyIndex(3); }

void AGameplayPlayerController::HandleExploreZoomIn()
{
	if (CurrentControlMode != EGameplayControlMode::Explore)
		return;
	if (AExploreCharacter* ExploreChar = Cast<AExploreCharacter>(GetPawn()))
		ExploreChar->ZoomCamera(1.0f);
}

void AGameplayPlayerController::HandleExploreZoomOut()
{
	if (CurrentControlMode != EGameplayControlMode::Explore)
		return;
	if (AExploreCharacter* ExploreChar = Cast<AExploreCharacter>(GetPawn()))
		ExploreChar->ZoomCamera(-1.0f);
}

void AGameplayPlayerController::HandleExploreMouseWheelAxis(float AxisValue)
{
	if (CurrentControlMode != EGameplayControlMode::Explore || FMath::IsNearlyZero(AxisValue))
		return;
	if (AExploreCharacter* ExploreChar = Cast<AExploreCharacter>(GetPawn()))
		ExploreChar->ZoomCamera(AxisValue);
}


bool AGameplayPlayerController::StartEncounterBattle(AExploreEnemy* EncounterEnemy, bool bIsPlayerAmbush)
{

	//防重入与合法性守门
	if (bIsInEncounterBattle || !IsValid(EncounterEnemy))
		return false;
	if (!IsValid(BattleManager)) {
		BindBattleManagerInLevel();
		if (!IsValid(BattleManager)) {
			UE_LOG(LogTemp, Warning, TEXT("[GameplayPlayerController] 进战失败：关卡内未找到 ABattleManager"));
			if (UGameplayGameInstance* GI = GetGameplayGameInstance()) {
				GI->ClearPendingOpeningEnemyDamage();
				GI->ClearPendingEnemyParty();
			}
			EncounterEnemy->ResetEncounterTrigger();
			return false;
		}
	}
	
	//先校验敌我阵容，再切镜头
	UGameplayGameInstance* GI = GetGameplayGameInstance();
	if (!IsValid(GI)) {
		UE_LOG(LogTemp, Warning, TEXT("[GameplayPlayerController] 进战失败：GameInstance 不是 UGameplayGameInstance"));
		EncounterEnemy->ResetEncounterTrigger();
		return false;
	}
	TArray<UBattleUnitDataAsset*> AllyParty = GI->GetAllyParty();
	TArray<UBattleUnitDataAsset*> EnemyParty = GI->GetPendingEnemyParty();
	if (EnemyParty.IsEmpty())
		EnemyParty = EncounterEnemy->GetEncounterEnemyParty();
	if (AllyParty.IsEmpty() || EnemyParty.IsEmpty()) {
		UE_LOG(LogTemp, Warning, TEXT("[GameplayPlayerController] 进战失败：敌我阵容为空 (Allies=%d, Enemies=%d)"),
			AllyParty.Num(), EnemyParty.Num());
		GI->ClearPendingOpeningEnemyDamage();
		GI->ClearPendingEnemyParty();
		EncounterEnemy->ResetEncounterTrigger();
		return false;
	}
	
	//记录本场遇敌并上锁
	bIsInEncounterBattle = true;
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(ReturnToExploreTimerHandle);
	PendingBattleReturnResult = EBattleResult::None;

	ActiveEncounterEnemy = EncounterEnemy;
	if (!ActiveEncounterEnemies.Contains(EncounterEnemy))
		ActiveEncounterEnemies.Add(EncounterEnemy);

	//切换控制模式->隐藏箱庭主角->平滑切战斗全景镜头->挂载 BattleHUD
	SetControlMode(EGameplayControlMode::Battle);
	SetExploreCharacterActiveForBattle(false);
	if (!IsValid(BattleCameraActor))
		FindBattleCameraInLevel();
	if (IsValid(BattleCameraActor))
		SetViewTargetWithBlend(BattleCameraActor, CameraBlendTime, VTBlend_Cubic);
	ShowBattleHUD();
	if (UGameplayAudioSubsystem* Audio = UGameplayAudioSubsystem::Get(this)) {
		Audio->PlayBGM(EGameplayBGM::Battle, 0.55f);
	}

	//动态生成单位开战，开战失败则完整回滚
	if (!BattleManager->StartBattleFromPartyData(AllyParty, EnemyParty, bIsPlayerAmbush)) {
		UE_LOG(LogTemp, Warning, TEXT("[GameplayPlayerController] StartBattleFromPartyData 开战失败，正在回滚回箱庭"));
		GI->ClearPendingOpeningEnemyDamage();
		GI->ClearPendingEnemyParty();
		bIsInEncounterBattle = false;
		ActiveEncounterEnemy = nullptr;
		ActiveEncounterEnemies.Reset();
		EncounterEnemy->ResetEncounterTrigger();
		SetExploreCharacterActiveForBattle(true);
		if (IsValid(GetPawn()))
			SetViewTargetWithBlend(GetPawn(), CameraBlendTime, VTBlend_Cubic);
		ExitBattleFlow();
		return false;
	}
	return true;
}

bool AGameplayPlayerController::StartMultiEnemyEncounterBattle(const TArray<AExploreEnemy*>& EncounterEnemies, bool bIsPlayerAmbush)
{
	if (bIsInEncounterBattle || EncounterEnemies.IsEmpty())
		return false;

	TArray<AExploreEnemy*> ValidEnemies;
	TArray<UBattleUnitDataAsset*> MergedEnemyParty;
	for (AExploreEnemy* Enemy : EncounterEnemies) {
		if (!IsValid(Enemy) || !Enemy->CanTriggerEncounter())
			continue;
		// 先校验该箱庭怪是否配置了有效参战阵容，避免空阵容怪物误入 ActiveEncounterEnemies 并在胜后被凭空销毁（P1-03）
		const TArray<UBattleUnitDataAsset*> SingleEnemyParty = Enemy->GetEncounterEnemyParty();
		if (SingleEnemyParty.IsEmpty()) {
			UE_LOG(LogTemp, Warning, TEXT("[GameplayPlayerController] 跳过无有效参战阵容的箱庭怪物：%s"), *GetNameSafe(Enemy));
			continue;
		}
		ValidEnemies.Add(Enemy);
		MergedEnemyParty.Append(SingleEnemyParty);
	}
	if (ValidEnemies.IsEmpty() || MergedEnemyParty.IsEmpty())
		return false;

	if (UGameplayGameInstance* GI = GetGameplayGameInstance())
		GI->SetPendingEnemyParty(MergedEnemyParty);

	ActiveEncounterEnemies.Reset();
	for (AExploreEnemy* Enemy : ValidEnemies)
		ActiveEncounterEnemies.Add(Enemy);

	if (!StartEncounterBattle(ValidEnemies[0], bIsPlayerAmbush)) {
		ActiveEncounterEnemies.Reset();
		return false;
	}
	return true;
}

void AGameplayPlayerController::FindBattleCameraInLevel()
{
	BattleCameraActor = nullptr;
	UWorld* World = GetWorld();
	if (!IsValid(World) || BattleCameraTag.IsNone())
		return;

	TArray<AActor*> TaggedActors;
	UGameplayStatics::GetAllActorsWithTag(World, BattleCameraTag, TaggedActors);
	if (!TaggedActors.IsEmpty() && IsValid(TaggedActors[0])) {
		BattleCameraActor = TaggedActors[0];
		UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 已找到战斗全景相机: %s"), *GetNameSafe(BattleCameraActor));
	}
	else {
		UE_LOG(LogTemp, Warning, TEXT("[GameplayPlayerController] 关卡中未找到带标签 \"%s\" 的战斗相机"), *BattleCameraTag.ToString());
	}
}

void AGameplayPlayerController::BindExploreEnemiesInLevel()
{
	UnbindExploreEnemiesInLevel();

	if (!IsValid(BattleManager))
		return;
	UWorld* World = GetWorld();
	if (!IsValid(World))
		return;

	TArray<AActor*> FoundActors;
	UGameplayStatics::GetAllActorsOfClass(World, AExploreEnemy::StaticClass(), FoundActors);
	for (auto& Actor : FoundActors) {
		AExploreEnemy* Enemy = Cast<AExploreEnemy>(Actor);
		if (IsValid(Enemy)) {
			Enemy->OnEncounterTriggered.AddUniqueDynamic(this, &AGameplayPlayerController::HandleExploreEnemyTriggeredEncounter);
			BoundExploreEnemies.Add(Enemy);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 已订阅箱庭敌人数量: %d"), BoundExploreEnemies.Num());
}

void AGameplayPlayerController::UnbindExploreEnemiesInLevel()
{
	for (auto& Enemy : BoundExploreEnemies) {
		if (IsValid(Enemy)) {
			Enemy->OnEncounterTriggered.RemoveDynamic(this, &AGameplayPlayerController::HandleExploreEnemyTriggeredEncounter);
		}
	}
	BoundExploreEnemies.Reset();
}

void AGameplayPlayerController::SetExploreCharacterActiveForBattle(bool bShowForExplore)
{
	APawn* ControlledPawn = GetPawn();
	if (!IsValid(ControlledPawn))
		return;
	ControlledPawn->SetActorHiddenInGame(!bShowForExplore);
	ControlledPawn->SetActorEnableCollision(bShowForExplore);
	if (!bShowForExplore)
		if (AExploreCharacter* ExploreChar = Cast<AExploreCharacter>(ControlledPawn))
			if (UCharacterMovementComponent* MoveComp = ExploreChar->GetCharacterMovement())
				MoveComp->StopMovementImmediately();
}

void AGameplayPlayerController::HandleExploreEnemyTriggeredEncounter(AExploreEnemy* Enemy, AExploreCharacter* PlayerCharacter, bool bIsPlayerAmbush)
{
	// 统一交由 StartEncounterBattle 处理（内部会自动重绑 BattleManager，失败时完整回滚开场伤害缓存与怪物遇敌锁，P1-03）
	StartEncounterBattle(Enemy, bIsPlayerAmbush);
}

void AGameplayPlayerController::ReturnToExploreAfterBattle()
{
	SetBattlePaused(false);
	//清返回定时器，防重入
	if (UWorld* World = GetWorld())
		World->GetTimerManager().ClearTimer(ReturnToExploreTimerHandle);
	if (!bIsInEncounterBattle)
		return;

	//用局部变量暂存胜负和遇敌怪物，再清空控制器状态
	const EBattleResult FinalResult = (PendingBattleReturnResult != EBattleResult::None)
		? PendingBattleReturnResult
		: (IsValid(BattleManager) ? BattleManager->BattleResult : EBattleResult::None);
	AExploreEnemy* EncounterEnemy = ActiveEncounterEnemy;
	TArray<TObjectPtr<AExploreEnemy>> AllEncounterEnemies = ActiveEncounterEnemies;
	if (IsValid(EncounterEnemy) && !AllEncounterEnemies.Contains(EncounterEnemy))
		AllEncounterEnemies.Add(EncounterEnemy);
	bIsInEncounterBattle = false;
	ActiveEncounterEnemy = nullptr;
	ActiveEncounterEnemies.Reset();
	PendingBattleReturnResult = EBattleResult::None;

	//清理战斗场前同步我方血量比例到 GameInstance（探索 HUD 与下场战斗开局血量完全一致，P2-02）：
	// - 胜利：保留存活队友战后真实血量，阵亡队友按 50% 血量复苏；
	// - 战败/撤退回安全点（模拟星铁界域定锚）：全队恢复满血 100%。
	if (UGameplayGameInstance* GI = GetGameplayGameInstance()) {
		if (IsValid(BattleManager)) {
			for (const FBattleSlot& Slot : BattleManager->BattleSlots) {
				if (Slot.Team == EBattleTeam::Ally && IsValid(Slot.Unit) && IsValid(Slot.Unit->UnitData)) {
					float SyncedRatio = 1.0f;
					if (FinalResult == EBattleResult::Victory) {
						SyncedRatio = (Slot.Unit->bIsAlive && Slot.Unit->MaxHP > 0.0f)
							? FMath::Clamp(Slot.Unit->CurrentHP / Slot.Unit->MaxHP, 0.05f, 1.0f)
							: 0.50f;
					}
					GI->SetPartyMemberHealthRatio(Slot.Unit->UnitData, SyncedRatio);
				}
			}
		}
		GI->ClearPendingEnemyParty();
	}
	if (IsValid(BattleManager))
		BattleManager->CleanupBattleArena();

	//按胜负分支处理箱庭敌人与主角位置
	if (FinalResult == EBattleResult::Victory) {
		for (AExploreEnemy* DefeatedEnemy : AllEncounterEnemies) {
			if (!IsValid(DefeatedEnemy))
				continue;
			BoundExploreEnemies.Remove(DefeatedEnemy);
			DefeatedEnemy->OnEncounterTriggered.RemoveDynamic(this, &AGameplayPlayerController::HandleExploreEnemyTriggeredEncounter);
			DefeatedEnemy->MarkDefeated();
			UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 战斗胜利！已清理被击败的箱庭敌人: %s"), *GetNameSafe(DefeatedEnemy));

			if (bDestroyDefeatedEnemy)
				DefeatedEnemy->Destroy();
		}
	}
	else {
		// 战败或撤退：先传回主角安全点、再将本场拉入的全部箱庭怪物归位解锁，最后才恢复主角碰撞
		if (APawn* ExplorePawn = GetPawn(); IsValid(ExplorePawn))
		{
			ExplorePawn->SetActorTransform(ExploreSafeReturnTransform, false, nullptr, ETeleportType::TeleportPhysics);
		}
		for (AExploreEnemy* ResetEnemy : AllEncounterEnemies) {
			if (!IsValid(ResetEnemy))
				continue;
			ResetEnemy->SetActorLocation(ResetEnemy->InitialLocation);
			ResetEnemy->ResetEncounterTrigger();
			UE_LOG(LogTemp, Display, TEXT("[GameplayPlayerController] 战斗失败/撤退，主角已回安全点并重置箱庭敌人: %s"), *GetNameSafe(ResetEnemy));
		}
	}

	//恢复箱庭主角显隐与碰撞->镜头平滑切回主角->切回 箱庭模式 与 箱庭HUD
	SetExploreCharacterActiveForBattle(true);
	if (APawn* ExplorePawn = GetPawn();IsValid(ExplorePawn))
		SetViewTargetWithBlend(ExplorePawn, CameraBlendTime, VTBlend_Cubic);
	ExitBattleFlow();
}



void AGameplayPlayerController::EnsureDynamicBattleCameras()
{
	UWorld* World = GetWorld();
	if (!IsValid(World))
		return;

	//把控制器设为 Owner ,且 AlwaysSpawn 保证就算位置有轻微碰撞重叠也能顺利生成相机
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (!IsValid(BattleDynamicCameraA)) 
		BattleDynamicCameraA = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),
			FTransform::Identity, Params);
	if (!IsValid(BattleDynamicCameraB))
		BattleDynamicCameraB = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),
			FTransform::Identity, Params);

	if (IsValid(BattleDynamicCameraA) && BattleDynamicCameraA->GetCameraComponent() != nullptr)
		BattleDynamicCameraA->GetCameraComponent()->SetFieldOfView(BattleCameraFOV);
	if (IsValid(BattleDynamicCameraB) && BattleDynamicCameraB->GetCameraComponent() != nullptr)
		BattleDynamicCameraB->GetCameraComponent()->SetFieldOfView(BattleCameraFOV);
}

void AGameplayPlayerController::UpdateAllyBattleVisibility(ABattleUnit* SoloAlly, bool bHideEnemies)
{
	if (!IsValid(BattleManager))
		return;

	const TArray<ABattleUnit*> Allies = BattleManager->GetAliveUnitsByTeam(EBattleTeam::Ally);
	for (ABattleUnit* Unit : Allies) {
		if (!IsValid(Unit))
			continue;
		const bool bShouldHide = bSoloActiveAllyInTurnFocus && IsValid(SoloAlly) && (Unit != SoloAlly);
		Unit->SetActorHiddenInGame(bShouldHide);
	}

	const TArray<ABattleUnit*> Enemies = BattleManager->GetAliveUnitsByTeam(EBattleTeam::Enemy);
	for (ABattleUnit* Enemy : Enemies) {
		if (!IsValid(Enemy))
			continue;
		Enemy->SetActorHiddenInGame(bHideEnemies);
		Enemy->RefreshOverheadHealthWidget();
	}

	BattleManager->UpdateBattleTargetReticles();
}

void AGameplayPlayerController::SetBattleCharacterKeyLightEnabled(bool bEnable, const FVector& WorldLoc,
	float IntensityLumens, float AttenuationRadius)
{
	if (!bEnable) {
		if (IsValid(BattleCharacterKeyLight) && BattleCharacterKeyLight->PointLightComponent != nullptr) {
			BattleCharacterKeyLight->PointLightComponent->SetVisibility(false);
		}
		return;
	}

	if (!IsValid(BattleCharacterKeyLight)) {
		UWorld* World = GetWorld();
		if (!IsValid(World))
			return;

		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		BattleCharacterKeyLight = World->SpawnActor<APointLight>(APointLight::StaticClass(), FTransform::Identity, SpawnParams);
		if (IsValid(BattleCharacterKeyLight) && BattleCharacterKeyLight->PointLightComponent != nullptr) {
			UPointLightComponent* LightComp = BattleCharacterKeyLight->PointLightComponent;
			LightComp->SetMobility(EComponentMobility::Movable);
			LightComp->SetCastShadows(false);
			LightComp->SetIntensityUnits(ELightUnits::Lumens);
			LightComp->SetLightColor(FLinearColor(1.0f, 0.975f, 0.945f));
			LightComp->SetSourceRadius(110.0f);
			LightComp->SetSpecularScale(0.12f);
			LightComp->SetVisibility(false);
		}
	}

	if (IsValid(BattleCharacterKeyLight) && BattleCharacterKeyLight->PointLightComponent != nullptr) {
		BattleCharacterKeyLight->SetActorLocation(WorldLoc);
		BattleCharacterKeyLight->PointLightComponent->SetIntensity(IntensityLumens);
		BattleCharacterKeyLight->PointLightComponent->SetAttenuationRadius(AttenuationRadius);
		BattleCharacterKeyLight->PointLightComponent->SetVisibility(true);
	}
}

void AGameplayPlayerController::DestroyDynamicBattleCameras()
{
	if (IsValid(BattleCharacterKeyLight)) {
		BattleCharacterKeyLight->Destroy();
		BattleCharacterKeyLight = nullptr;
	}
	if (IsValid(BattleDynamicCameraA)) {
		BattleDynamicCameraA->Destroy();
		BattleDynamicCameraA = nullptr;
	}
	if (IsValid(BattleDynamicCameraB)) {
		BattleDynamicCameraB->Destroy();
		BattleDynamicCameraB = nullptr;
	}
}

void AGameplayPlayerController::ClearDetailInspectShowcaseUnit()
{
	if (ABattleUnit* PrevUnit = CurrentDetailInspectUnit.Get()) {
		PrevUnit->SetDetailInspectShowcaseActive(false);
	}
	CurrentDetailInspectUnit.Reset();
}

void AGameplayPlayerController::SwitchToBattlePanoramicCamera(float BlendTime)
{
	ClearDetailInspectShowcaseUnit();
	SetBattleCharacterKeyLightEnabled(false);
	UpdateAllyBattleVisibility(nullptr);
	if (!IsValid(BattleCameraActor))
		FindBattleCameraInLevel();
	if (!IsValid(BattleCameraActor))
		return;
	const float FinalBlend = (BlendTime >= 0.0f) ? BlendTime : CameraBlendTime;
	SetViewTargetWithBlend(BattleCameraActor, FinalBlend, VTBlend_Cubic);

}

void AGameplayPlayerController::FocusBattleCameraOnUnit(ABattleUnit* TargetUnit, EBattleCameraShotType ShotType)
{
	//总开关关闭、指定全景或目标无效时，统一退回战斗全景
	if (!bEnableDynamicBattleCamera || ShotType == EBattleCameraShotType::Panoramic || !IsValid(TargetUnit)) {
		SwitchToBattlePanoramicCamera();
		return;
	}

	// 战况详情面板特写与终结技特写使用独立正面展示待机（彻底与战斗内普攻/战技姿势隔离）：
	// 进详情/切人或进入终结技确认特写时启用独立正面展示待机；切回任意回合镜头时立即无损还原原战斗姿势
	const bool bUseShowcasePose = (ShotType == EBattleCameraShotType::DetailInspect)
		|| (ShotType == EBattleCameraShotType::UltimateCutIn
			&& IsValid(TargetUnit->UnitData)
			&& TargetUnit->UnitData->DetailInspectIdleAnim != nullptr);
	if (bUseShowcasePose) {
		if (CurrentDetailInspectUnit.Get() != TargetUnit) {
			ClearDetailInspectShowcaseUnit();
			TargetUnit->SetDetailInspectShowcaseActive(true);
			CurrentDetailInspectUnit = TargetUnit;
		}
	}
	else {
		ClearDetailInspectShowcaseUnit();
	}

	//按镜头类型 选择相机位置、注视点、时间与队友显隐
	FVector CamWorldLoc = FVector::ZeroVector;
	FVector LookWorldLoc = FVector::ZeroVector;
	float BlendTime = TurnCameraBlendTime;

	if (ShotType == EBattleCameraShotType::AllyTeamFront) {
		// 我方全体正面全景镜头（4 位队友全部现身，同时临时隐藏敌方单位，彻底杜绝大体型怪物挡在镜头前）
		UpdateAllyBattleVisibility(nullptr, true);

		FVector AllyCenter = TargetUnit->GetActorLocation();
		FVector ForwardSum = TargetUnit->GetActorForwardVector().GetSafeNormal2D();
		float TotalSpan = 630.0f;
		if (IsValid(BattleManager)) {
			const TArray<ABattleUnit*> Allies = BattleManager->GetAliveUnitsByTeam(EBattleTeam::Ally);
			FVector SumPos = FVector::ZeroVector;
			FVector SumFwd = FVector::ZeroVector;
			int32 Count = 0;
			for (ABattleUnit* Ally : Allies) {
				if (IsValid(Ally)) {
					SumPos += Ally->GetActorLocation();
					SumFwd += Ally->GetActorForwardVector().GetSafeNormal2D();
					++Count;
				}
			}
			if (Count > 0) {
				AllyCenter = SumPos / static_cast<float>(Count);
				if (!SumFwd.IsNearlyZero())
					ForwardSum = SumFwd.GetSafeNormal2D();

				// 计算最左到最右队友的实际横向跨度，保证无论站位间距多宽都能完整框住全员并留出优雅边距
				const FVector RightAxis = FVector::CrossProduct(FVector::UpVector, ForwardSum).GetSafeNormal();
				float MinProj = FLT_MAX;
				float MaxProj = -FLT_MAX;
				for (ABattleUnit* Ally : Allies) {
					if (IsValid(Ally)) {
						const float Proj = FVector::DotProduct(Ally->GetActorLocation() - AllyCenter, RightAxis);
						MinProj = FMath::Min(MinProj, Proj);
						MaxProj = FMath::Max(MaxProj, Proj);
					}
				}
				if (MaxProj >= MinProj) {
					TotalSpan = (MaxProj - MinProj);
				}
			}
		}

		// 按水平 FOV 动态反推最佳拍摄距离：全员横向宽度 + 两侧肩宽(220cm)占屏幕 74%，左右留白避开行动条与技能键
		const float HalfFovRad = FMath::DegreesToRadians(FMath::Clamp(BattleCameraFOV, 35.0f, 90.0f) * 0.5f);
		const float RequiredHalfWidth = (TotalSpan + 220.0f) * 0.5f;
		const float OptimalDist = FMath::Max(680.0f, RequiredHalfWidth / (0.74f * FMath::Max(0.2f, FMath::Tan(HalfFovRad))));

		CamWorldLoc = AllyCenter + ForwardSum * OptimalDist + FVector(0.0f, 0.0f, 152.0f);
		LookWorldLoc = AllyCenter + FVector(0.0f, 0.0f, 114.0f);
		BlendTime = TurnCameraBlendTime;
	}
	else if (ShotType == EBattleCameraShotType::TurnFocus && TargetUnit->Team == EBattleTeam::Ally) {
		// 我方行动过肩构图：自动计算当前存活敌方全体中心，保证无论 1~4 号位谁行动，
		// 行动者稳居画面左侧 1/4 近景、敌方全体整齐排布在画面中右侧远方，其余队友不挡镜头
		UpdateAllyBattleVisibility(TargetUnit);

		const FVector AllyPos = TargetUnit->GetActorLocation();
		FVector EnemyCenter = AllyPos + TargetUnit->GetActorForwardVector().GetSafeNormal2D() * 760.0f;
		if (IsValid(BattleManager)) {
			const TArray<ABattleUnit*> AliveEnemies = BattleManager->GetAliveUnitsByTeam(EBattleTeam::Enemy);
			FVector SumPos = FVector::ZeroVector;
			int32 ValidCount = 0;
			for (ABattleUnit* Unit : AliveEnemies) {
				if (IsValid(Unit)) {
					SumPos += Unit->GetActorLocation();
					++ValidCount;
				}
			}
			if (ValidCount > 0)
				EnemyCenter = SumPos / static_cast<float>(ValidCount);
		}

		FVector ToEnemy = (EnemyCenter - AllyPos).GetSafeNormal2D();
		if (ToEnemy.IsNearlyZero())
			ToEnemy = TargetUnit->GetActorForwardVector().GetSafeNormal2D();
		const FVector RightDir = FVector::CrossProduct(FVector::UpVector, ToEnemy).GetSafeNormal();

		// 直接读取骨骼网格体纯包围盒（避开 OverheadHPWidgetComp 等附加组件污染身高）
		FVector BoundsOrigin = TargetUnit->GetActorLocation() + FVector(0.f, 0.f, 90.f);
		FVector BoundsExtent(45.f, 45.f, 90.f);
		if (USkeletalMeshComponent* UnitMesh = TargetUnit->GetCharacterMesh()) {
			BoundsOrigin = UnitMesh->Bounds.Origin;
			BoundsExtent = UnitMesh->Bounds.BoxExtent;
		}
		const float UnitHeight = FMath::Max(140.0f, BoundsExtent.Z * 2.0f);
		const float HeightScale = FMath::Clamp(UnitHeight / 175.0f, 1.0f, 1.55f);

		const FVector ScaledCamOffset(
			AllyTurnCameraOffset.X * HeightScale,
			AllyTurnCameraOffset.Y * HeightScale,
			AllyTurnCameraOffset.Z * FMath::Lerp(1.0f, HeightScale, 0.72f)
		);
		const FVector ScaledLookOffset(
			AllyTurnLookAtOffset.X,
			AllyTurnLookAtOffset.Y * FMath::Lerp(1.0f, HeightScale, 0.65f),
			AllyTurnLookAtOffset.Z * FMath::Lerp(1.0f, HeightScale, 0.72f)
		);

		CamWorldLoc = AllyPos
			+ ToEnemy * ScaledCamOffset.X
			+ RightDir * ScaledCamOffset.Y
			+ FVector(0.0f, 0.0f, ScaledCamOffset.Z);

		LookWorldLoc = FVector(EnemyCenter.X, EnemyCenter.Y, AllyPos.Z)
			+ ToEnemy * ScaledLookOffset.X
			+ RightDir * ScaledLookOffset.Y
			+ FVector(0.0f, 0.0f, ScaledLookOffset.Z);

		BlendTime = TurnCameraBlendTime;
	}
	else if (ShotType == EBattleCameraShotType::DetailInspect) {
		// 战况详情正面特写：按被查看单位的实际包围盒身高自适应机位距离与注视高度，
		// 确保风堇、星、黄泉、萨姆及大体型精英怪都能完整拍到头部与上半身，同时隐藏所有锁定准星与干扰队友
		if (IsValid(BattleManager)) {
			const TArray<ABattleUnit*> Allies = BattleManager->GetAliveUnitsByTeam(EBattleTeam::Ally);
			for (ABattleUnit* Ally : Allies) {
				if (IsValid(Ally)) {
					Ally->SetActorHiddenInGame(Ally != TargetUnit);
					Ally->SetTargetReticleMode(0);
				}
			}
			const TArray<ABattleUnit*> Enemies = BattleManager->GetAliveUnitsByTeam(EBattleTeam::Enemy);
			for (ABattleUnit* Enemy : Enemies) {
				if (IsValid(Enemy)) {
					Enemy->SetActorHiddenInGame(Enemy != TargetUnit);
					Enemy->RefreshOverheadHealthWidget();
					Enemy->SetTargetReticleMode(0);
				}
			}
		}

		FVector BoundsOrigin = TargetUnit->GetActorLocation() + FVector(0.f, 0.f, 90.f);
		FVector BoundsExtent(45.f, 45.f, 90.f);
		if (USkeletalMeshComponent* UnitMesh = TargetUnit->GetCharacterMesh()) {
			BoundsOrigin = UnitMesh->Bounds.Origin;
			BoundsExtent = UnitMesh->Bounds.BoxExtent;
		}
		const float UnitHeight = FMath::Max(135.0f, BoundsExtent.Z * 2.0f);
		const float UnitWidth  = FMath::Max(80.0f, FMath::Max(BoundsExtent.X, BoundsExtent.Y) * 2.0f);
		const float FrontDepth = FMath::Max(40.0f, FMath::Max(BoundsExtent.X, BoundsExtent.Y));
		const float RefSize    = FMath::Max(UnitHeight, UnitWidth * 0.92f);

		// 60° FOV 下按模型实际长宽厚自适应距离（上限 780cm，兼容原初巨像等超大型 Boss 绝不贴脸）
		const float InspectDist = FMath::Clamp(FrontDepth + RefSize * 1.55f, 260.0f, 780.0f);
		// 直接基于包围盒真实几何中心略微抬高，兼容任意 Pivot 原点的怪物与角色模型
		const float LookZ = BoundsOrigin.Z + BoundsExtent.Z * 0.14f;
		const float CamZ  = BoundsOrigin.Z + BoundsExtent.Z * 0.18f;

		const FVector Fwd = TargetUnit->GetActorForwardVector().GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
		// 人物/怪物略偏左侧构图，优雅避开右侧详情面板
		CamWorldLoc = FVector(BoundsOrigin.X, BoundsOrigin.Y, CamZ)
			+ Fwd * InspectDist
			+ Right * (-RefSize * 0.14f);
		LookWorldLoc = FVector(BoundsOrigin.X, BoundsOrigin.Y, LookZ)
			+ Right * (-RefSize * 0.34f);

		BlendTime = DetailCameraBlendTime;
	}
	else if (ShotType == EBattleCameraShotType::UltimateCutIn) {
		// 终结技准备正面特写：区分高大机甲（萨姆低角度威武微仰）与标准角色（星/黄泉/风堇正前方微俯七分身居中特写）
		UpdateAllyBattleVisibility(TargetUnit, true);

		FVector BoundsOrigin = TargetUnit->GetActorLocation() + FVector(0.f, 0.f, 90.f);
		FVector BoundsExtent(45.f, 45.f, 90.f);
		if (USkeletalMeshComponent* UnitMesh = TargetUnit->GetCharacterMesh()) {
			BoundsOrigin = UnitMesh->Bounds.Origin;
			BoundsExtent = UnitMesh->Bounds.BoxExtent;
		}
		const float UnitHeight = FMath::Max(135.0f, BoundsExtent.Z * 2.0f);

		const FVector Fwd = TargetUnit->GetActorForwardVector().GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();

		const bool bIsSamMech = IsValid(TargetUnit->UnitData)
			&& TargetUnit->UnitData->GetFName() == FName(TEXT("DA_Unit_Ally_SingleDPS"));

		if (bIsSamMech) {
			// 萨姆等高大机甲：保持威武低角度微仰特写
			const float CutInDist = FMath::Clamp(UnitHeight * 1.42f, 260.0f, 410.0f);
			const float LookZ = BoundsOrigin.Z + BoundsExtent.Z * 0.22f;
			const float CamZ  = BoundsOrigin.Z + BoundsExtent.Z * 0.14f;
			CamWorldLoc = FVector(BoundsOrigin.X, BoundsOrigin.Y, CamZ)
				+ Fwd * CutInDist
				+ Right * (UnitHeight * 0.16f);
			LookWorldLoc = FVector(BoundsOrigin.X, BoundsOrigin.Y, LookZ);
		}
		else {
			const float MeshTopZ = BoundsOrigin.Z + BoundsExtent.Z;
			const float MeshHeight = FMath::Max(120.0f, BoundsExtent.Z * 2.0f);
			const FName AssetName = IsValid(TargetUnit->UnitData) ? TargetUnit->UnitData->GetFName() : NAME_None;

			if (AssetName == FName(TEXT("DA_Unit_Ally_Healer"))) {
				// 风堇：保留已验收满意的高位温柔俯拍构图
				const float CutInDist = MeshHeight * 1.15f;
				const float LookZ = MeshTopZ - MeshHeight * 0.28f;
				const float CamZ  = MeshTopZ + MeshHeight * 0.06f;
				CamWorldLoc = FVector(BoundsOrigin.X, BoundsOrigin.Y, CamZ)
					+ Fwd * CutInDist
					+ Right * (CutInDist * -0.05f);
				LookWorldLoc = FVector(BoundsOrigin.X, BoundsOrigin.Y, LookZ);
			}
			else if (AssetName == FName(TEXT("DA_Unit_Ally_AOEDPS"))) {
				// 黄泉：左前 20° 侧颜 + 略微低角仰拍（6°），头顶留白且下方优雅露出一半大腿
				const float CutInDist = MeshHeight * 0.86f;
				const float LookZ = MeshTopZ - MeshHeight * 0.33f;
				const float CamZ  = LookZ - CutInDist * 0.10f;
				const FVector BodyXY(TargetUnit->GetActorLocation().X, TargetUnit->GetActorLocation().Y, 0.0f);
				CamWorldLoc = BodyXY + FVector(0.0f, 0.0f, CamZ)
					+ Fwd * CutInDist
					+ Right * (-CutInDist * 0.36f);
				LookWorldLoc = BodyXY + FVector(0.0f, 0.0f, LookZ);
			}
			else {
				// 星：右前 7° 举帽 + 略微低角仰拍（6°），头顶留白且下方优雅露出一半大腿
				const float CutInDist = MeshHeight * 0.94f;
				const float LookZ = MeshTopZ - MeshHeight * 0.33f;
				const float CamZ  = LookZ - CutInDist * 0.10f;
				const FVector BodyXY(TargetUnit->GetActorLocation().X, TargetUnit->GetActorLocation().Y, 0.0f);
				CamWorldLoc = BodyXY + FVector(0.0f, 0.0f, CamZ)
					+ Fwd * CutInDist
					+ Right * (CutInDist * 0.12f);
				LookWorldLoc = BodyXY + FVector(0.0f, 0.0f, LookZ);
			}
		}
		BlendTime = UltimateCameraBlendTime;
	}
	else {
		UpdateAllyBattleVisibility(nullptr);
		const FTransform UnitTransform = TargetUnit->GetActorTransform();
		CamWorldLoc = UnitTransform.TransformPosition(AllyTurnCameraOffset);
		LookWorldLoc = UnitTransform.TransformPosition(AllyTurnLookAtOffset);
		BlendTime = TurnCameraBlendTime;
	}

	//相机从 CamWorldLoc 望向 LookWorldLoc 的朝向角
	const FRotator CamWorldRot = (LookWorldLoc - CamWorldLoc).Rotation();

	// A\B 双机位乒乓交替
	EnsureDynamicBattleCameras();
	ACameraActor* NextCam = bUseBattleCameraANext ? BattleDynamicCameraA.Get() : BattleDynamicCameraB.Get();
	bUseBattleCameraANext = !bUseBattleCameraANext;
	if (!IsValid(NextCam))
		return;
	NextCam->SetActorLocationAndRotation(CamWorldLoc, CamWorldRot);
	SetViewTargetWithBlend(NextCam, BlendTime, VTBlend_Cubic);

	// 同步摆位超柔和微补光灯（仅约 5~8 lux，轻抬月台逆光阴影，绝不过曝二次元五官与肤色）
	if (ShotType == EBattleCameraShotType::AllyTeamFront) {
		// 全员正面队列镜头：3.2m 处轻柔广域补光（~7 lux）
		const FVector ToCamDir = (CamWorldLoc - LookWorldLoc).GetSafeNormal2D();
		const FVector TeamLightLoc = LookWorldLoc + ToCamDir * 320.0f + FVector(0.0f, 0.0f, 110.0f);
		SetBattleCharacterKeyLightEnabled(true, TeamLightLoc, 900.0f, 1300.0f);
	}
	else if (IsValid(TargetUnit)) {
		FVector ChestLoc = TargetUnit->GetActorLocation() + FVector(0.0f, 0.0f, 120.0f);
		if (USkeletalMeshComponent* UnitMesh = TargetUnit->GetCharacterMesh()) {
			ChestLoc = UnitMesh->Bounds.Origin + FVector(0.0f, 0.0f, UnitMesh->Bounds.BoxExtent.Z * 0.25f);
		}
		// 退到 210cm 处柔光漫射，距离平方衰减更平缓；TurnFocus 轻提阴影(420 lm)，详情/大招微补(240 lm)保留完整五官层次
		FVector ToCamDir = (CamWorldLoc - ChestLoc).GetSafeNormal2D();
		if (ToCamDir.IsNearlyZero())
			ToCamDir = TargetUnit->GetActorForwardVector().GetSafeNormal2D();
		const FVector CamRight = FVector::CrossProduct(FVector::UpVector, -ToCamDir).GetSafeNormal();
		const FVector KeyLightLoc = ChestLoc + ToCamDir * 210.0f + CamRight * 45.0f + FVector(0.0f, 0.0f, 65.0f);
		const float KeyLumens = (ShotType == EBattleCameraShotType::TurnFocus) ? 420.0f : 240.0f;
		SetBattleCharacterKeyLightEnabled(true, KeyLightLoc, KeyLumens, 560.0f);
	}
}

void AGameplayPlayerController::RestoreBattleCameraAfterDetailInspect()
{
	ClearDetailInspectShowcaseUnit();

	//已经回到箱庭探索态或没有BattleManager
	if (CurrentControlMode == EGameplayControlMode::Explore || !IsValid(BattleManager))
		return;

	//战斗已结束，切回全景展示结算页面
	if (BattleManager->IsBattleEnded()) {
		SwitchToBattlePanoramicCamera(DetailCameraBlendTime);
		return;
	}

	//正在等待终结技确认或正在放终结技，均保持大招正面特写
	if ((BattleManager->bIsExecutingUltimate || BattleManager->IsWaitingUltimateConfirm())
		&& IsValid(BattleManager->CurrentUltimateUnit))
	{
		FocusBattleCameraOnUnit(BattleManager->CurrentUltimateUnit, EBattleCameraShotType::UltimateCutIn);
		return;
	}

	//正在我方回合(或开启了敌方回合聚焦)
	if (IsValid(BattleManager->CurrentActiveUnit)
		&& (BattleManager->CurrentActiveUnit->Team == EBattleTeam::Ally || bFocusCameraOnEnemyTurn)) {
		if (BattleManager->CurrentActiveUnit->Team == EBattleTeam::Ally
			&& BattleManager->CurrentActionSelection == EBattleActionSelection::CombatSkill)
		{
			if (USkillDataAsset* CombatSkill = BattleManager->CurrentActiveUnit->GetCombatSkill()) {
				if (CombatSkill->TargetType == ESkillTargetType::AllAllies) {
					FocusBattleCameraOnUnit(BattleManager->CurrentActiveUnit, EBattleCameraShotType::AllyTeamFront);
					return;
				}
			}
		}
		FocusBattleCameraOnUnit(BattleManager->CurrentActiveUnit, EBattleCameraShotType::TurnFocus);
		return;
	}

	//其余情况，退回战斗全景(敌方攻击)
	SwitchToBattlePanoramicCamera(DetailCameraBlendTime);
}

void AGameplayPlayerController::HandleBattleTurnStarted(ABattleUnit* ActiveUnit)
{
	if (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(ActiveUnit))
		return;

	if (ActiveUnit->Team == EBattleTeam::Ally || bFocusCameraOnEnemyTurn)
		FocusBattleCameraOnUnit(ActiveUnit, EBattleCameraShotType::TurnFocus);
	else
		SwitchToBattlePanoramicCamera(TurnCameraBlendTime);
}

void AGameplayPlayerController::HandleBattleActionSelectionChanged(EBattleActionSelection NewSelection, ECombatSkillPrepareState NewPrepareState)
{
	(void)NewPrepareState;
	if (CurrentControlMode != EGameplayControlMode::Battle || !IsValid(BattleManager))
		return;
	if (!BattleManager->IsPlayerTurn() || !IsValid(BattleManager->CurrentActiveUnit))
		return;

	ABattleUnit* ActiveUnit = BattleManager->CurrentActiveUnit;
	USkillDataAsset* ActiveSkill = (NewSelection == EBattleActionSelection::CombatSkill)
		? ActiveUnit->GetCombatSkill()
		: ActiveUnit->GetNormalAttackSkill();

	const bool bIsAllySkill = (ActiveSkill != nullptr) && (
		ActiveSkill->TargetType == ESkillTargetType::SingleAlly
		|| ActiveSkill->TargetType == ESkillTargetType::AllAllies
		|| ActiveSkill->TargetType == ESkillTargetType::Self
	);

	if (bIsAllySkill) {
		FocusBattleCameraOnUnit(ActiveUnit, EBattleCameraShotType::AllyTeamFront);
	}
	else {
		FocusBattleCameraOnUnit(ActiveUnit, EBattleCameraShotType::TurnFocus);
	}
}

bool AGameplayPlayerController::TrySelectBattleTargetUnderCursor()
{
	if (!IsValid(BattleManager) || !BattleManager->IsPlayerTurn())
		return false;
	if (BattleManager->IsWaitingUltimateConfirm() || BattleManager->bIsExecutingUltimate)
		return false;

	// 获取鼠标当前屏幕像素位置
	float MouseX = 0.0f;
	float MouseY = 0.0f;
	if (!GetMousePosition(MouseX, MouseY))
		return false;
	const FVector2D MousePos(MouseX, MouseY);

	// 决定当前允许点击切换的阵营（单体友方技点我方，其余攻击技点敌方）
	EBattleTeam TargetTeam = EBattleTeam::Enemy;
	if (IsValid(BattleManager->CurrentActiveUnit) && BattleManager->CurrentActionSelection == EBattleActionSelection::CombatSkill) {
		if (USkillDataAsset* CombatSkill = BattleManager->CurrentActiveUnit->GetCombatSkill()) {
			if (CombatSkill->TargetType == ESkillTargetType::SingleAlly || CombatSkill->TargetType == ESkillTargetType::AllAllies)
				TargetTeam = EBattleTeam::Ally;
		}
	}

	const TArray<ABattleUnit*> Candidates = BattleManager->GetAliveUnitsByTeam(TargetTeam);
	ABattleUnit* BestUnit = nullptr;
	float BestDistSq = FLT_MAX;

	for (ABattleUnit* Unit : Candidates) {
		if (!IsValid(Unit) || Unit->IsHidden())
			continue;

		FVector BoundsOrigin = FVector::ZeroVector;
		FVector BoundsExtent = FVector::ZeroVector;
		Unit->GetActorBounds(false, BoundsOrigin, BoundsExtent);
		const float HalfH = FMath::Max(70.0f, BoundsExtent.Z);
		const float HalfW = FMath::Max(45.0f, FMath::Max(BoundsExtent.X, BoundsExtent.Y));

		// 将单位脚底、胸口、头顶投影到屏幕空间，形成精准 2D 命中框（不依赖碰撞通道）
		FVector2D ScreenHead, ScreenFeet, ScreenCenter;
		const bool bProjHead = ProjectWorldLocationToScreen(BoundsOrigin + FVector(0.f, 0.f, HalfH), ScreenHead, true);
		const bool bProjFeet = ProjectWorldLocationToScreen(BoundsOrigin - FVector(0.f, 0.f, HalfH), ScreenFeet, true);
		const bool bProjMid  = ProjectWorldLocationToScreen(BoundsOrigin, ScreenCenter, true);
		if (!bProjMid)
			continue;

		const float BoxHalfH = (bProjHead && bProjFeet)
			? FMath::Clamp(FMath::Abs(ScreenFeet.Y - ScreenHead.Y) * 0.55f, 55.0f, 360.0f)
			: 110.0f;
		const float BoxHalfW = FMath::Clamp(BoxHalfH * (HalfW / FMath::Max(60.0f, HalfH)) * 1.15f, 48.0f, 180.0f);

		if (FMath::Abs(MousePos.X - ScreenCenter.X) <= BoxHalfW
			&& FMath::Abs(MousePos.Y - ScreenCenter.Y) <= BoxHalfH)
		{
			const float DistSq = FVector2D::DistSquared(MousePos, ScreenCenter);
			if (DistSq < BestDistSq) {
				BestDistSq = DistSq;
				BestUnit = Unit;
			}
		}
	}

	if (IsValid(BestUnit)) {
		BattleManager->SelectTarget(BestUnit);
		return true;
	}
	return false;
}

void AGameplayPlayerController::ShowUltimateSplashOverlay(ABattleUnit* Caster, USkillDataAsset* UltimateSkill)
{
	HideUltimateSplashOverlay();

	if (!IsValid(Caster) || Caster->UnitData == nullptr)
		return;

	UTexture2D* SplashTex = Caster->UnitData->UltimateSplashTexture.Get();
	FLinearColor ThemeCol = Caster->UnitData->UltimateThemeColor;

	// 兜底自动按角色 DataAsset 匹配立绘与主题色（即使编辑器未手动指定也能 100% 生效）
	if (SplashTex == nullptr) {
		const FName AssetName = Caster->UnitData->GetFName();
		const TCHAR* FallbackPath = nullptr;
		if (AssetName == FName(TEXT("DA_Unit_Ally_Buffer"))) {
			FallbackPath = TEXT("/Game/UI/UltimateSplashes/T_UltSplash_Stelle.T_UltSplash_Stelle");
			ThemeCol = FLinearColor(1.0f, 0.80f, 0.30f, 1.0f);
		}
		else if (AssetName == FName(TEXT("DA_Unit_Ally_SingleDPS"))) {
			FallbackPath = TEXT("/Game/UI/UltimateSplashes/T_UltSplash_Firefly.T_UltSplash_Firefly");
			ThemeCol = FLinearColor(0.46f, 0.96f, 0.66f, 1.0f);
		}
		else if (AssetName == FName(TEXT("DA_Unit_Ally_AOEDPS"))) {
			FallbackPath = TEXT("/Game/UI/UltimateSplashes/T_UltSplash_Acheron.T_UltSplash_Acheron");
			ThemeCol = FLinearColor(0.76f, 0.22f, 0.96f, 1.0f);
		}
		else if (AssetName == FName(TEXT("DA_Unit_Ally_Healer"))) {
			FallbackPath = TEXT("/Game/UI/UltimateSplashes/T_UltSplash_Hyacine.T_UltSplash_Hyacine");
			ThemeCol = FLinearColor(0.38f, 0.94f, 0.84f, 1.0f);
		}
		if (FallbackPath != nullptr) {
			SplashTex = LoadObject<UTexture2D>(nullptr, FallbackPath);
		}
	}

	if (SplashTex == nullptr)
		return;

	UUltimateSplashWidget* SplashWidget = CreateWidget<UUltimateSplashWidget>(this, UUltimateSplashWidget::StaticClass());
	if (!IsValid(SplashWidget))
		return;

	ActiveUltimateSplashWidget = SplashWidget;
	SplashWidget->AddToViewport(320);

	const FText SkillName = (UltimateSkill != nullptr) ? UltimateSkill->SkillName : FText::GetEmpty();
	SplashWidget->PlayUltimateSplash(SplashTex, Caster->GetUnitName(), SkillName, ThemeCol, 0.85f);
}

void AGameplayPlayerController::HideUltimateSplashOverlay()
{
	if (IsValid(ActiveUltimateSplashWidget)) {
		ActiveUltimateSplashWidget->RemoveFromParent();
	}
	ActiveUltimateSplashWidget = nullptr;
}

void AGameplayPlayerController::HandleBattleUltimateConfirmStarted(ABattleUnit* Caster, USkillDataAsset* UltimateSkill)
{
	if (CurrentControlMode == EGameplayControlMode::Explore || !IsValid(Caster))
		return;
	//进入终结技确认阶段时，立即切至该角色正面特写，并全屏弹出角色立绘演出（0.85 秒后自然淡出露出二次确认画面）
	FocusBattleCameraOnUnit(Caster, EBattleCameraShotType::UltimateCutIn);
	ShowUltimateSplashOverlay(Caster, UltimateSkill);
}

void AGameplayPlayerController::HandleBattleUltimateStarted(ABattleUnit* Caster, USkillDataAsset* UltimateSkill)
{
	HideUltimateSplashOverlay();

	if (CurrentControlMode == EGameplayControlMode::Explore || !IsValid(Caster))
		return;

	// 星/风堇等友方群体增益/治疗终结技在确认释放瞬间，切换至我方全员正面全景，完整展示全队加速/回血效果
	const bool bIsAllyUltimate = (UltimateSkill != nullptr) && (
		UltimateSkill->TargetType == ESkillTargetType::AllAllies
		|| UltimateSkill->TargetType == ESkillTargetType::SingleAlly
		|| UltimateSkill->TargetType == ESkillTargetType::Self
	);
	if (bIsAllyUltimate) {
		FocusBattleCameraOnUnit(Caster, EBattleCameraShotType::AllyTeamFront);
	}
}

void AGameplayPlayerController::HandleBattleUltimateFinished(ABattleUnit* Caster)
{
	//单个终结技结束时暂不恢复普通镜头，交由 OnUltimateSequenceFinished 在整轮队列清空后统一恢复，防止多人连大之间闪回
	(void)Caster;
}

void AGameplayPlayerController::HandleBattleUltimateSequenceFinished()
{
	HideUltimateSplashOverlay();
	if (CurrentControlMode != EGameplayControlMode::Battle)
		return;
	RestoreBattleCameraAfterDetailInspect();
}
