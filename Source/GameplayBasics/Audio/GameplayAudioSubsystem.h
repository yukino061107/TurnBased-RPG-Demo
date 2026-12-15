#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameplayAudioSubsystem.generated.h"

class USoundWave;
class UAudioComponent;


UENUM(BlueprintType)
enum class EGameplaySFX : uint8
{
	UIClick         UMETA(DisplayName = "UI 点击"),
	SkillSelect     UMETA(DisplayName = "切换技能/预瞄"),
	TargetSwitch    UMETA(DisplayName = "切换目标"),
	HitLight        UMETA(DisplayName = "轻击命中"),
	HitHeavy        UMETA(DisplayName = "重击/终结技命中"),
	HealBuff        UMETA(DisplayName = "治疗/增益"),
	UltimateTrigger UMETA(DisplayName = "终结技触发/立绘闪现"),
	UltimateCast    UMETA(DisplayName = "终结技正式释放"),
	BattleStart     UMETA(DisplayName = "遇敌进战转场"),
	Victory         UMETA(DisplayName = "战斗胜利"),
	Defeat          UMETA(DisplayName = "战斗失败"),
	ExploreAttack   UMETA(DisplayName = "箱庭普攻挥击"),
	ExploreTechnique UMETA(DisplayName = "箱庭释放秘技")
};


 //背景音乐轨道类型枚举（箱庭探索 / 回合战斗自动平滑切换）。
UENUM(BlueprintType)
enum class EGameplayBGM : uint8
{
	None    UMETA(DisplayName = "静音"),
	Explore UMETA(DisplayName = "箱庭探索 BGM"),
	Battle  UMETA(DisplayName = "回合战斗 BGM")
};


UCLASS()
class GAMEPLAYBASICS_API UGameplayAudioSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	//便捷静态获取入口：传入任意 Actor / Widget / Controller 即可拿到当前 GameInstance 下的音频子系统
	static UGameplayAudioSubsystem* Get(const UObject* WorldContextObject);

	//播放一次性 2D 音效（如按钮点击、受击打击、治疗铃音、大招爆发等）
	UFUNCTION(BlueprintCallable, Category = "Gameplay|Audio")
	void PlaySFX(EGameplaySFX SFXType, float VolumeMultiplier = 1.0f, float PitchMultiplier = 1.0f);

	//切换循环背景音乐（带平滑淡出旧曲 + 淡入新曲；重复切同一轨道时自动忽略）
	UFUNCTION(BlueprintCallable, Category = "Gameplay|Audio")
	void PlayBGM(EGameplayBGM NewTrack, float FadeDuration = 0.65f);

	//淡出并停止当前背景音乐
	UFUNCTION(BlueprintCallable, Category = "Gameplay|Audio")
	void StopBGM(float FadeDuration = 0.35f);

	//战斗暂停时柔和压低 BGM 音量（Ducking），取消暂停时恢复
	UFUNCTION(BlueprintCallable, Category = "Gameplay|Audio")
	void SetPauseDucking(bool bIsPaused);

protected:
	USoundWave* ResolveSFXSound(EGameplaySFX SFXType);
	USoundWave* ResolveBGMSound(EGameplayBGM Track);

	static const TCHAR* GetSFXAssetPath(EGameplaySFX SFXType);
	static const TCHAR* GetBGMAssetPath(EGameplayBGM Track);
	static float GetDefaultSFXVolume(EGameplaySFX SFXType);
	static float GetDefaultBGMVolume(EGameplayBGM Track);

	//已加载并缓存的一次性音效（UPROPERTY 保护防止 GC）
	UPROPERTY(Transient)
	TMap<EGameplaySFX, TObjectPtr<USoundWave>> CachedSFX;

	//已加载并缓存的 BGM 资产 
	UPROPERTY(Transient)
	TMap<EGameplayBGM, TObjectPtr<USoundWave>> CachedBGM;

	//记录已尝试加载但缺失的资产路径，避免重复磁盘查找与刷屏日志
	TSet<FString> MissingAssetPaths;

	//当前正在播放 BGM 的 2D 音频组件
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveBGMComponent = nullptr;

	//当前正在播放的 BGM 轨道类型 
	EGameplayBGM CurrentBGMTrack = EGameplayBGM::None;

	//当前是否处于暂停压低音量状态 
	bool bAudioDuckedForPause = false;
};
