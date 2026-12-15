#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Subsystems/WorldSubsystem.h"
#include "Styling/SlateBrush.h"
#include "Containers/Ticker.h"
#include "Explore/GameplayPlayerController.h"
#include "HertaDemoPresentation.generated.h"

class UButton;
class UImage;
class UMediaPlayer;
class UMediaTexture;
class UFileMediaSource;
class UMediaSoundComponent;
class UMaterialInterface;
class SButton;

UCLASS()
class GAMEPLAYBASICS_API UHertaDemoOpeningWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    FSimpleMulticastDelegate OnStartRequested;
    TSharedPtr<SWidget> GetOpeningFocusWidget() const;
    void AdvanceApprovedPrelude();
    bool IsStartRequested() const { return bStartRequested; }
    bool IsPlayingStartWipe() const { return VideoState == EOpeningVideoState::WaitingWipeSeek || VideoState == EOpeningVideoState::PlayingWipe; }
    bool IsReadyToFadeOut() const { return VideoState == EOpeningVideoState::WipeReadyToFade; }
    UFUNCTION(BlueprintCallable, Category="Demo|Presentation")
    void RequestStart();
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UImage> VideoImage;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UButton> StartButton;
private:
    enum class EOpeningVideoState : uint8
    {
        TitleLooping,
        WaitingLoopSeek,
        LoopSeekTimedOut,
        WaitingWipeSeek,
        PlayingWipe,
        WipeReadyToFade
    };

    UFUNCTION()
    void HandleMediaSeekCompleted();

    UFUNCTION()
    void HandleMediaEndReached();

    void BeginStartWipeSeek();

    UPROPERTY(Transient) TObjectPtr<UMediaPlayer> Player;
    UPROPERTY(Transient) TObjectPtr<UMediaTexture> VideoTexture;
    UPROPERTY(Transient) TObjectPtr<UFileMediaSource> Source;
    UPROPERTY(Transient) TObjectPtr<UMediaSoundComponent> VideoSound;
    FSlateBrush VideoBrush;
    TSharedPtr<SButton> SlateButton;
    EOpeningVideoState VideoState = EOpeningVideoState::TitleLooping;
    double StateEnteredWallTime = -10.0;
    double LastLoopSeekAttemptTime = -10.0;
    bool bStartRequested = false;
    bool bQueuedStartAfterLoopSeek = false;
};

UCLASS()
class GAMEPLAYBASICS_API UHertaDemoShatterWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetPhase(float InPhase) { Phase = InPhase; }
    float GetPhase() const { return Phase; }
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    float Phase = 0.f;
};

UCLASS()
class GAMEPLAYBASICS_API UHertaDemoPresentationSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
private:
    bool UpdatePresentation(float DeltaSeconds);
    void BeginLiveExplore();
    void CompleteOpeningFade();
    void AdjustEnemyTurnPanorama();
    void RefreshWeaponPaint();
    UFUNCTION() void OnDemoControlModeChanged(EGameplayControlMode Mode);

    FTSTicker::FDelegateHandle TickerHandle;
    TWeakObjectPtr<AGameplayPlayerController> Controller;
    UPROPERTY(Transient) TObjectPtr<UHertaDemoOpeningWidget> Opening;
    UPROPERTY(Transient) TObjectPtr<UHertaDemoShatterWidget> Shatter;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> BladeMaterial;
    double OpeningFadeStart = -1.0;
    double ShatterStart = -10.0;
    double NextPaint = 0.0;
    bool bOpeningVisited = false;
    bool bEncounterPresented = false;
    bool bWasPaused = false;
};
