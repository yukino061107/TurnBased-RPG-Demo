#include "Audio/GameplayAudioSubsystem.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

void UGameplayAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	CurrentBGMTrack = EGameplayBGM::None;
	bAudioDuckedForPause = false;
}

void UGameplayAudioSubsystem::Deinitialize()
{
	StopBGM(0.0f);
	CachedSFX.Reset();
	CachedBGM.Reset();
	MissingAssetPaths.Reset();
	Super::Deinitialize();
}

UGameplayAudioSubsystem* UGameplayAudioSubsystem::Get(const UObject* WorldContextObject)
{
	if (!IsValid(WorldContextObject))
	{
		return nullptr;
	}

	const UWorld* World = WorldContextObject->GetWorld();
	if (!IsValid(World))
	{
		return nullptr;
	}

	UGameInstance* GI = World->GetGameInstance();
	return IsValid(GI) ? GI->GetSubsystem<UGameplayAudioSubsystem>() : nullptr;
}

void UGameplayAudioSubsystem::PlaySFX(EGameplaySFX SFXType, float VolumeMultiplier, float PitchMultiplier)
{
	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return;
	}

	USoundWave* Sound = ResolveSFXSound(SFXType);
	if (!IsValid(Sound))
	{
		return;
	}

	const float FinalVolume = FMath::Clamp(GetDefaultSFXVolume(SFXType) * VolumeMultiplier, 0.0f, 2.0f);
	const float FinalPitch = FMath::Clamp(PitchMultiplier, 0.5f, 2.0f);

	// PlaySound2D 为非空间化 2D 播放，不受 3D 摄像机运镜距离衰减影响，且暂停期间 UI 点击声也能正常发声
	UGameplayStatics::PlaySound2D(World, Sound, FinalVolume, FinalPitch, 0.0f, nullptr, nullptr, true);
}

void UGameplayAudioSubsystem::PlayBGM(EGameplayBGM NewTrack, float FadeDuration)
{
	if (NewTrack == EGameplayBGM::None)
	{
		StopBGM(FadeDuration);
		return;
	}

	// 已在播放同一首且音频组件仍活跃时无需重头播放
	if (CurrentBGMTrack == NewTrack && IsValid(ActiveBGMComponent) && ActiveBGMComponent->IsPlaying())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		return;
	}

	// 先解析并验证目标新曲有效，再淡出旧音乐并更新轨道标识（避免新曲加载失败导致旧音乐平白静音，P2-03）
	USoundWave* BGMSound = ResolveBGMSound(NewTrack);
	if (!IsValid(BGMSound))
	{
		return;
	}

	// 平滑淡出旧 BGM
	if (IsValid(ActiveBGMComponent))
	{
		if (FadeDuration > KINDA_SMALL_NUMBER && ActiveBGMComponent->IsPlaying())
		{
			ActiveBGMComponent->FadeOut(FadeDuration, 0.0f);
		}
		else
		{
			ActiveBGMComponent->Stop();
		}
		ActiveBGMComponent = nullptr;
	}

	CurrentBGMTrack = NewTrack;

	BGMSound->bLooping = true;
	constexpr float PauseDuckFactor = 0.32f;
	const float TargetVolume = GetDefaultBGMVolume(NewTrack) * (bAudioDuckedForPause ? PauseDuckFactor : 1.0f);

	// 基础音量恒为 1.0，统一由 FadeIn / AdjustVolume 控制最终响度，避免零淡入分支与暂停恢复二次衰减（P2-01）
	UAudioComponent* NewComp = UGameplayStatics::CreateSound2D(
		World,
		BGMSound,
		1.0f,
		1.0f,
		0.0f,
		nullptr,
		false,
		true);

	if (IsValid(NewComp))
	{
		// 设为 UI 音频，保证战斗暂停时音乐柔和压低而非硬切静音
		NewComp->bIsUISound = true;
		NewComp->bAutoDestroy = true;
		if (FadeDuration > KINDA_SMALL_NUMBER)
		{
			NewComp->FadeIn(FadeDuration, TargetVolume);
		}
		else
		{
			NewComp->Play();
			NewComp->AdjustVolume(0.0f, TargetVolume);
		}
		ActiveBGMComponent = NewComp;
	}
}

void UGameplayAudioSubsystem::StopBGM(float FadeDuration)
{
	CurrentBGMTrack = EGameplayBGM::None;
	if (!IsValid(ActiveBGMComponent))
	{
		return;
	}

	if (FadeDuration > KINDA_SMALL_NUMBER && ActiveBGMComponent->IsPlaying())
	{
		ActiveBGMComponent->FadeOut(FadeDuration, 0.0f);
	}
	else
	{
		ActiveBGMComponent->Stop();
	}
	ActiveBGMComponent = nullptr;
}

void UGameplayAudioSubsystem::SetPauseDucking(bool bIsPaused)
{
	bAudioDuckedForPause = bIsPaused;
	if (IsValid(ActiveBGMComponent) && ActiveBGMComponent->IsPlaying())
	{
		constexpr float PauseDuckFactor = 0.32f;
		const float TargetVolume = GetDefaultBGMVolume(CurrentBGMTrack) * (bIsPaused ? PauseDuckFactor : 1.0f);
		ActiveBGMComponent->AdjustVolume(0.22f, TargetVolume);
	}
}

USoundWave* UGameplayAudioSubsystem::ResolveSFXSound(EGameplaySFX SFXType)
{
	if (const TObjectPtr<USoundWave>* Found = CachedSFX.Find(SFXType))
	{
		if (IsValid(*Found))
		{
			return Found->Get();
		}
	}

	const TCHAR* AssetPath = GetSFXAssetPath(SFXType);
	if (AssetPath == nullptr || *AssetPath == TEXT('\0'))
	{
		return nullptr;
	}

	const FString PathStr(AssetPath);
	if (MissingAssetPaths.Contains(PathStr))
	{
		return nullptr;
	}

	USoundWave* Loaded = LoadObject<USoundWave>(nullptr, AssetPath);
	if (IsValid(Loaded))
	{
		CachedSFX.Add(SFXType, Loaded);
		return Loaded;
	}

	MissingAssetPaths.Add(PathStr);
	UE_LOG(LogTemp, Verbose, TEXT("[AudioSubsystem] 尚未导入音效资产：%s（运行 Scripts/generate_and_import_audio.py 后自动生效）"), AssetPath);
	return nullptr;
}

USoundWave* UGameplayAudioSubsystem::ResolveBGMSound(EGameplayBGM Track)
{
	if (const TObjectPtr<USoundWave>* Found = CachedBGM.Find(Track))
	{
		if (IsValid(*Found))
		{
			return Found->Get();
		}
	}

	const TCHAR* AssetPath = GetBGMAssetPath(Track);
	if (AssetPath == nullptr || *AssetPath == TEXT('\0'))
	{
		return nullptr;
	}

	const FString PathStr(AssetPath);
	if (MissingAssetPaths.Contains(PathStr))
	{
		return nullptr;
	}

	USoundWave* Loaded = LoadObject<USoundWave>(nullptr, AssetPath);
	if (IsValid(Loaded))
	{
		CachedBGM.Add(Track, Loaded);
		return Loaded;
	}

	MissingAssetPaths.Add(PathStr);
	UE_LOG(LogTemp, Verbose, TEXT("[AudioSubsystem] 尚未导入 BGM 资产：%s（运行 Scripts/generate_and_import_audio.py 后自动生效）"), AssetPath);
	return nullptr;
}

const TCHAR* UGameplayAudioSubsystem::GetSFXAssetPath(EGameplaySFX SFXType)
{
	switch (SFXType)
	{
	case EGameplaySFX::UIClick:          return TEXT("/Game/Audio/SFX_UI_Click.SFX_UI_Click");
	case EGameplaySFX::SkillSelect:      return TEXT("/Game/Audio/SFX_Skill_Select.SFX_Skill_Select");
	case EGameplaySFX::TargetSwitch:     return TEXT("/Game/Audio/SFX_Target_Switch.SFX_Target_Switch");
	case EGameplaySFX::HitLight:         return TEXT("/Game/Audio/SFX_Hit_Light.SFX_Hit_Light");
	case EGameplaySFX::HitHeavy:         return TEXT("/Game/Audio/SFX_Hit_Heavy.SFX_Hit_Heavy");
	case EGameplaySFX::HealBuff:         return TEXT("/Game/Audio/SFX_Heal_Buff.SFX_Heal_Buff");
	case EGameplaySFX::UltimateTrigger:  return TEXT("/Game/Audio/SFX_Ultimate_Trigger.SFX_Ultimate_Trigger");
	case EGameplaySFX::UltimateCast:     return TEXT("/Game/Audio/SFX_Ultimate_Cast.SFX_Ultimate_Cast");
	case EGameplaySFX::BattleStart:      return TEXT("/Game/Audio/SFX_Battle_Start.SFX_Battle_Start");
	case EGameplaySFX::Victory:          return TEXT("/Game/Audio/SFX_Victory.SFX_Victory");
	case EGameplaySFX::Defeat:           return TEXT("/Game/Audio/SFX_Defeat.SFX_Defeat");
	case EGameplaySFX::ExploreAttack:    return TEXT("/Game/Audio/SFX_Explore_Attack.SFX_Explore_Attack");
	case EGameplaySFX::ExploreTechnique: return TEXT("/Game/Audio/SFX_Explore_Technique.SFX_Explore_Technique");
	default:                             return TEXT("");
	}
}

const TCHAR* UGameplayAudioSubsystem::GetBGMAssetPath(EGameplayBGM Track)
{
	switch (Track)
	{
	case EGameplayBGM::Explore: return TEXT("/Game/Audio/BGM_Explore.BGM_Explore");
	case EGameplayBGM::Battle:  return TEXT("/Game/Audio/BGM_Battle.BGM_Battle");
	default:                    return TEXT("");
	}
}

float UGameplayAudioSubsystem::GetDefaultSFXVolume(EGameplaySFX SFXType)
{
	switch (SFXType)
	{
	case EGameplaySFX::UIClick:          return 0.45f;
	case EGameplaySFX::SkillSelect:      return 0.50f;
	case EGameplaySFX::TargetSwitch:     return 0.35f;
	case EGameplaySFX::HitLight:         return 0.72f;
	case EGameplaySFX::HitHeavy:         return 0.85f;
	case EGameplaySFX::HealBuff:         return 0.65f;
	case EGameplaySFX::UltimateTrigger:  return 0.80f;
	case EGameplaySFX::UltimateCast:     return 0.88f;
	case EGameplaySFX::BattleStart:      return 0.78f;
	case EGameplaySFX::Victory:          return 0.75f;
	case EGameplaySFX::Defeat:           return 0.72f;
	case EGameplaySFX::ExploreAttack:    return 0.65f;
	case EGameplaySFX::ExploreTechnique: return 0.72f;
	default:                             return 0.60f;
	}
}

float UGameplayAudioSubsystem::GetDefaultBGMVolume(EGameplayBGM Track)
{
	switch (Track)
	{
	case EGameplayBGM::Explore: return 0.24f;
	case EGameplayBGM::Battle:  return 0.28f;
	default:                    return 0.0f;
	}
}
