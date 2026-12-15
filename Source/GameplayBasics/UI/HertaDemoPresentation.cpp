#include "HertaDemoPresentation.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Battle/BattleUnit.h"
#include "Explore/ExploreCharacter.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileMediaSource.h"
#include "MediaPlayer.h"
#include "MediaTexture.h"
#include "MediaSoundComponent.h"
#include "Materials/MaterialInterface.h"
#include "HAL/PlatformTime.h"
#include "Misc/PackageName.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "Audio/GameplayAudioSubsystem.h"

namespace
{
constexpr TCHAR DemoPackage[] = TEXT("/Game/Film/HertaPlatform_Demo/L_HertaPlatform_Demo");
constexpr TCHAR BladeMaterialPath[] = TEXT("/Game/Film/HertaPlatform_Demo/Opening/M_HertaAcheronBattleBlade.M_HertaAcheronBattleBlade");
constexpr double ShatterDuration = .69;
// 严格截断在原视频 2.0s 按钮自动淡出之前，保证未点击时一直停留在行星与小行星带旋转的待机画面
constexpr double TitleLoopOut = 1.92;
// 玩家真正点击“开始游戏”后直接跳转至切场起点（2.48s 压黑边拉镜 -> 陨石横扫清屏）
constexpr double StartWipeSeekTime = 2.48;
// 统一转场 Seek 落地校验阈值（回调与 Tick 共享同一标准，P2-01）
constexpr double StartWipeLandedThreshold = StartWipeSeekTime - 0.15;
// 陨石横扫完全覆盖屏幕的真实媒体时间点（以视频真实播放位置驱动淡出，避免低配解码延迟提前切掉陨石）
constexpr double StartWipeFadeMediaTime = 4.25;

class SHertaGlass final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SHertaGlass) {} SLATE_ATTRIBUTE(float, Phase) SLATE_END_ARGS()
    void Construct(const FArguments& Args) { Phase = Args._Phase; SetCanTick(true); }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920,1080); }
    virtual bool ComputeVolatility() const override { return true; }
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const float T=FMath::Clamp(Phase.Get(0.f),0.f,1.f);
        const FVector2D Size=Geo.GetLocalSize();
        if(T>=1.f || Size.X<10.f || Size.Y<10.f) return Layer;
        const FVector2D At(Size.X*.54,Size.Y*.49);
        const FSlateBrush* White=FCoreStyle::Get().GetBrush("WhiteBrush");
        const float Flash=FMath::Square(FMath::Max(0.f,1.f-T*5.f));
        FSlateDrawElement::MakeBox(Out,Layer,Geo.ToPaintGeometry(),White,ESlateDrawEffect::None,FLinearColor(.77f,.88f,1.f,.53f*Flash));
        const float Drift=FMath::Max(0.f,(T-.13f)/.87f);
        const float Op=FMath::Pow(1.f-T,1.06f);
        const float R=Size.Size()*.69f;
        FRandomStream Stream(17397);
        TArray<FVector2D> Rays;
        TArray<float> Knees;
        for(int32 I=0; I<13; ++I)
        {
            const float A=float(I)*2.f*PI/13.f+Stream.FRandRange(-.12f,.12f);
            Rays.Emplace(FMath::Cos(A),FMath::Sin(A));
            Knees.Add(Stream.FRandRange(.23f,.58f));
        }
        auto Line=[&](const TArray<FVector2D>& Points,int32 LocalLayer,FLinearColor Tint,float Width)
        {
            FSlateDrawElement::MakeLines(Out,LocalLayer,Geo.ToPaintGeometry(),Points,ESlateDrawEffect::None,Tint,true,Width);
        };
        const FLinearColor Body(.39f,.67f,.94f,.85f*Op);
        const FLinearColor Edge(.93f,.97f,1.f,Op);
        for(int32 I=0;I<Rays.Num();++I)
        {
            const int32 J=(I+1)%Rays.Num();
            const FVector2D A=Rays[I], B=Rays[J];
            const FVector2D L=At+A*(R*Knees[I]), N=At+B*(R*Knees[J]);
            const FVector2D P=At+A*R, O=At+B*R;
            const FVector2D Escape=(A+B)*(R*.19f*Drift)+FVector2D(0,Size.Y*.28f*Drift*Drift);
            const FVector2D Split=(A+B)*(R*.05f*Drift);
            TArray<FVector2D> Inner{At+Split,L+Split,N+Split,At+Split};
            TArray<FVector2D> Outer{L+Escape,P+Escape,O+Escape,N+Escape,L+Escape};
            Line(Inner,Layer+1,Body,4.3f);
            Line(Outer,Layer+1,Body,4.6f);
            Line(Inner,Layer+2,Edge,1.3f);
            Line(Outer,Layer+2,Edge,1.45f);
            const FVector2D Chip=(L+N)*.5f+Escape*1.65f;
            TArray<FVector2D> Fragment{Chip,Chip+A*(R*.036f),Chip+B*(R*.055f),Chip};
            Line(Fragment,Layer+3,FLinearColor(.65f,.89f,1.f,Op*.72f),1.25f);
        }
        return Layer+3;
    }
private:
    TAttribute<float> Phase;
};
}

TSharedRef<SWidget> UHertaDemoOpeningWidget::RebuildWidget()
{
    if(WidgetTree && WidgetTree->RootWidget) return Super::RebuildWidget();
    VideoBrush.DrawAs=ESlateBrushDrawType::Image;
    VideoBrush.ImageSize=FVector2D(1920,1080);
    const TWeakObjectPtr<UHertaDemoOpeningWidget> Weak(this);
    auto MediaReady=[Weak]()
    {
        return Weak.IsValid() && Weak->Player && Weak->Player->IsReady();
    };
    return SNew(SOverlay)
        +SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.012f,.025f,.064f,1.f))]
        +SOverlay::Slot()[SNew(SImage).Image(&VideoBrush).Visibility_Lambda([Weak]()
        {
            return Weak.IsValid() && Weak->Player && Weak->Player->IsReady() ? EVisibility::HitTestInvisible : EVisibility::Hidden;
        })]
        +SOverlay::Slot()
        [
            SNew(SConstraintCanvas)
            +SConstraintCanvas::Slot()
            .Anchors(FAnchors(.390f,.725f,.610f,.830f))
            .Offset(FMargin(0))
            [
                SAssignNew(SlateButton,SButton)
                .ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
                .Visibility_Lambda([Weak, MediaReady]()
                {
                    return (MediaReady() && Weak.IsValid() && !Weak->IsStartRequested())
                        ? EVisibility::Visible
                        : EVisibility::Collapsed;
                })
                .OnClicked_Lambda([Weak]() { if(Weak.IsValid()) Weak->RequestStart(); return FReply::Handled(); })
                .AccessibleText(NSLOCTEXT("HertaDemo","OpeningStart","开始游戏"))
            ]
        ]
        +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SButton)
            .Visibility_Lambda([MediaReady]() { return MediaReady() ? EVisibility::Collapsed : EVisibility::Visible; })
            .ContentPadding(FMargin(42,12))
            .OnClicked_Lambda([Weak]() { if(Weak.IsValid()) Weak->RequestStart(); return FReply::Handled(); })
            [
                SNew(STextBlock)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold",25))
                .Text(NSLOCTEXT("HertaDemo","OpeningStart","开始游戏"))
            ]
        ];
}

TSharedPtr<SWidget> UHertaDemoOpeningWidget::GetOpeningFocusWidget() const
{
    return StartButton ? StartButton->GetCachedWidget() : StaticCastSharedPtr<SWidget>(SlateButton);
}

void UHertaDemoOpeningWidget::NativeConstruct()
{
    Super::NativeConstruct();
    bStartRequested=false;
    bQueuedStartAfterLoopSeek=false;
    VideoState=EOpeningVideoState::TitleLooping;
    StateEnteredWallTime=FPlatformTime::Seconds();
    LastLoopSeekAttemptTime=-10.0;
    if(StartButton) StartButton->OnClicked.AddUniqueDynamic(this,&UHertaDemoOpeningWidget::RequestStart);
    Player=NewObject<UMediaPlayer>(this);
    Player->OnSeekCompleted.AddUniqueDynamic(this,&UHertaDemoOpeningWidget::HandleMediaSeekCompleted);
    Player->OnEndReached.AddUniqueDynamic(this,&UHertaDemoOpeningWidget::HandleMediaEndReached);
    Source=NewObject<UFileMediaSource>(this);
    VideoTexture=NewObject<UMediaTexture>(this);
    VideoTexture->NewStyleOutput=true;
    VideoTexture->SetMediaPlayer(Player);
    VideoTexture->UpdateResource();
    VideoBrush.SetResourceObject(VideoTexture);
    if(VideoImage) VideoImage->SetBrushResourceObject(VideoTexture);
    if(APlayerController* PC=GetOwningPlayer())
    {
        VideoSound=NewObject<UMediaSoundComponent>(PC);
        VideoSound->SetMediaPlayer(Player);
        VideoSound->RegisterComponent();
    }
    Source->SetFilePath(TEXT("./Movies/HertaDemo_OpeningPrelude.mp4"));
    Player->PlayOnOpen=true;
    Player->SetLooping(true);
    if(!Player->OpenSource(Source))
        UE_LOG(LogTemp,Warning,TEXT("HERTA_DEMO_OPENING_MEDIA_UNAVAILABLE (Start remains usable)"));
}

void UHertaDemoOpeningWidget::HandleMediaSeekCompleted()
{
    if(!Player || !Player->IsReady()) return;
    const double CurrentSec=Player->GetTime().GetTotalSeconds();

    if(VideoState==EOpeningVideoState::WaitingLoopSeek || VideoState==EOpeningVideoState::LoopSeekTimedOut)
    {
        // 若循环 Seek(0) 期间收到了玩家的点击意图，回跳完成瞬间立即无缝转入陨石切场 Seek（零竞态）
        if(bQueuedStartAfterLoopSeek)
        {
            bQueuedStartAfterLoopSeek=false;
            BeginStartWipeSeek();
            return;
        }
        // LoopSeekTimedOut 仅在确认回到片头后再恢复循环，隔离迟到的异常事件（P1-01）
        if(VideoState==EOpeningVideoState::LoopSeekTimedOut && CurrentSec>=0.75)
        {
            return;
        }
        VideoState=EOpeningVideoState::TitleLooping;
        StateEnteredWallTime=FPlatformTime::Seconds();
        if(!Player->IsPlaying()) Player->Play();
    }
    else if(VideoState==EOpeningVideoState::WaitingWipeSeek)
    {
        // 统一使用 StartWipeLandedThreshold 校验播放位置，过滤迟到的旧 Seek(0) 回调（P2-01）
        if(CurrentSec<StartWipeLandedThreshold)
        {
            return;
        }
        VideoState=EOpeningVideoState::PlayingWipe;
        StateEnteredWallTime=FPlatformTime::Seconds();
        if(!Player->IsPlaying()) Player->Play();
    }
}

void UHertaDemoOpeningWidget::HandleMediaEndReached()
{
    if(bStartRequested)
    {
        VideoState=EOpeningVideoState::WipeReadyToFade;
    }
}

void UHertaDemoOpeningWidget::BeginStartWipeSeek()
{
    if(!Player || !Player->IsReady() || Player->GetDuration().GetTotalSeconds()<=4.0)
    {
        VideoState=EOpeningVideoState::WipeReadyToFade;
        return;
    }

    Player->SetLooping(false);
    if(Player->Seek(FTimespan::FromSeconds(StartWipeSeekTime)))
    {
        VideoState=EOpeningVideoState::WaitingWipeSeek;
        StateEnteredWallTime=FPlatformTime::Seconds();
        if(!Player->IsPlaying()) Player->Play();
        UE_LOG(LogTemp,Display,TEXT("HERTA_DEMO_ORIGINAL_START_WIPE"));
    }
    else
    {
        VideoState=EOpeningVideoState::WipeReadyToFade;
    }
}

void UHertaDemoOpeningWidget::AdvanceApprovedPrelude()
{
    if(!Player || !Player->IsReady())
    {
        // 媒体加载失败或尚未就绪时，只要玩家已点开始直接允许淡出进入实机，绝不卡死在开场界面
        if(bStartRequested)
            VideoState=EOpeningVideoState::WipeReadyToFade;
        return;
    }

    const double CurrentSec=Player->GetTime().GetTotalSeconds();
    const double DurationSec=Player->GetDuration().GetTotalSeconds();
    const double Now=FPlatformTime::Seconds();

    switch(VideoState)
    {
    case EOpeningVideoState::TitleLooping:
        if(DurationSec>2.5 && CurrentSec>=TitleLoopOut)
        {
            // 若解码器短暂拒绝 Seek，按 0.45s 节流重试，避免每帧刷屏请求（P1-01）
            if((Now-LastLoopSeekAttemptTime)>=0.45)
            {
                LastLoopSeekAttemptTime=Now;
                if(Player->Seek(FTimespan::Zero()))
                {
                    VideoState=EOpeningVideoState::WaitingLoopSeek;
                    StateEnteredWallTime=Now;
                }
            }
        }
        else if(!Player->IsPlaying())
        {
            Player->Play();
        }
        break;

    case EOpeningVideoState::WaitingLoopSeek:
        // 情况 A：确认已实际回到片头（<0.75s）-> 视为回跳完成正常推进
        if(CurrentSec<0.75)
        {
            HandleMediaSeekCompleted();
        }
        // 情况 B：超时（>1.2s）且仍未回零 -> 进入独立隔离态 LoopSeekTimedOut，禁止叠加新的 Seek（P1-01）
        else if((Now-StateEnteredWallTime)>1.20)
        {
            if(bQueuedStartAfterLoopSeek)
            {
                bQueuedStartAfterLoopSeek=false;
                VideoState=EOpeningVideoState::WipeReadyToFade;
            }
            else
            {
                VideoState=EOpeningVideoState::LoopSeekTimedOut;
                StateEnteredWallTime=Now;
            }
        }
        break;

    case EOpeningVideoState::LoopSeekTimedOut:
        // 隔离期间不提交任何新 Seek；仅当迟到的 Seek(0) 真正回零后恢复标题循环
        if(CurrentSec<0.75)
        {
            VideoState=EOpeningVideoState::TitleLooping;
            StateEnteredWallTime=Now;
            if(!Player->IsPlaying()) Player->Play();
        }
        break;

    case EOpeningVideoState::WaitingWipeSeek:
        if(CurrentSec>=StartWipeLandedThreshold)
        {
            VideoState=EOpeningVideoState::PlayingWipe;
            StateEnteredWallTime=Now;
            if(!Player->IsPlaying()) Player->Play();
        }
        else if((Now-StateEnteredWallTime)>1.20)
        {
            // 陨石切场 Seek 超时未响应时直接优雅淡出进入实机，绝不卡死在开场界面
            VideoState=EOpeningVideoState::WipeReadyToFade;
        }
        break;

    case EOpeningVideoState::PlayingWipe:
        // 以真实视频播放位置（>= 4.25s 陨石覆盖全屏）为主条件，配合 2.6s 墙钟超时兜底触发淡出（P1-03）
        if(CurrentSec>=StartWipeFadeMediaTime || CurrentSec>=DurationSec-0.12 || (Now-StateEnteredWallTime)>2.60)
        {
            VideoState=EOpeningVideoState::WipeReadyToFade;
        }
        else if(!Player->IsPlaying())
        {
            Player->Play();
        }
        break;

    case EOpeningVideoState::WipeReadyToFade:
        break;
    }
}

void UHertaDemoOpeningWidget::NativeDestruct()
{
    if(Player)
    {
        Player->OnSeekCompleted.RemoveDynamic(this,&UHertaDemoOpeningWidget::HandleMediaSeekCompleted);
        Player->OnEndReached.RemoveDynamic(this,&UHertaDemoOpeningWidget::HandleMediaEndReached);
        Player->Close();
    }
    if(VideoSound) { VideoSound->DestroyComponent(); VideoSound=nullptr; }
    if(StartButton) StartButton->OnClicked.RemoveDynamic(this,&UHertaDemoOpeningWidget::RequestStart);
    Super::NativeDestruct();
}
void UHertaDemoOpeningWidget::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    SlateButton.Reset();
}
void UHertaDemoOpeningWidget::RequestStart()
{
    if(bStartRequested) return;
    bStartRequested=true;
    if(UGameplayAudioSubsystem* Audio=UGameplayAudioSubsystem::Get(this))
    {
        Audio->PlaySFX(EGameplaySFX::UIClick);
    }

    if(!Player || !Player->IsReady() || Player->GetDuration().GetTotalSeconds()<=4.0
       || VideoState==EOpeningVideoState::LoopSeekTimedOut)
    {
        // 媒体不可用或处于 LoopSeekTimedOut 隔离态时，绝不叠加新 Seek，直接优雅淡出进入实机（P1-01）
        VideoState=EOpeningVideoState::WipeReadyToFade;
    }
    else if(VideoState==EOpeningVideoState::WaitingLoopSeek)
    {
        // 循环回跳尚未结束：先登记开始意图，待 OnSeekCompleted 到达后立即无缝发起陨石切场 Seek（P1-02）
        bQueuedStartAfterLoopSeek=true;
    }
    else
    {
        BeginStartWipeSeek();
    }
    OnStartRequested.Broadcast();
}

TSharedRef<SWidget> UHertaDemoShatterWidget::RebuildWidget()
{
    const TWeakObjectPtr<UHertaDemoShatterWidget> Weak(this);
    return SNew(SHertaGlass).Phase_Lambda([Weak]() { return Weak.IsValid()?Weak->GetPhase():1.f; });
}

bool UHertaDemoPresentationSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type==EWorldType::Game || Type==EWorldType::PIE;
}

void UHertaDemoPresentationSubsystem::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    const FString PIEName=World.GetOutermost()->GetName();
    const FString Clean=UWorld::RemovePIEPrefix(PIEName);
    if(Clean!=DemoPackage) return;
    TickerHandle=FTSTicker::GetCoreTicker().AddTicker(
        FTickerDelegate::CreateUObject(this,&UHertaDemoPresentationSubsystem::UpdatePresentation));
}

bool UHertaDemoPresentationSubsystem::UpdatePresentation(float)
{
    UWorld* W=GetWorld();
    if(!W || W->bIsTearingDown) return false;
    if(!bOpeningVisited)
    {
        AGameplayPlayerController* PC=Cast<AGameplayPlayerController>(W->GetFirstPlayerController());
        if(!PC || !PC->IsLocalController() || !PC->GetPawn() || !GEngine || !GEngine->GameViewport) return true;
        Controller=PC;
        bOpeningVisited=true;
        PC->OnControlModeChanged.AddUniqueDynamic(this,&UHertaDemoPresentationSubsystem::OnDemoControlModeChanged);
        AdjustEnemyTurnPanorama();
        BladeMaterial=LoadObject<UMaterialInterface>(nullptr,BladeMaterialPath);
        Opening=CreateWidget<UHertaDemoOpeningWidget>(PC,UHertaDemoOpeningWidget::StaticClass());
        if(Opening)
        {
            bWasPaused=UGameplayStatics::IsGamePaused(W);
            Opening->OnStartRequested.AddUObject(this,&UHertaDemoPresentationSubsystem::BeginLiveExplore);
            Opening->AddToViewport(1000);
            PC->SetControlMode(EGameplayControlMode::UIOnly);
            UGameplayStatics::SetGamePaused(W,true);
            FInputModeUIOnly InputMode;
            if(const TSharedPtr<SWidget> Focus=Opening->GetOpeningFocusWidget()) InputMode.SetWidgetToFocus(Focus.ToSharedRef());
            PC->SetInputMode(InputMode);
            PC->SetShowMouseCursor(true);
            // 开场标题画面期间暂停箱庭 BGM，避免与开场星空音轨重叠；待陨石切场结束进入实机再淡入探索 BGM
            if(UGameplayAudioSubsystem* Audio=UGameplayAudioSubsystem::Get(PC))
            {
                Audio->StopBGM(0.0f);
            }
            UE_LOG(LogTemp,Display,TEXT("HERTA_DEMO_OPENING_SHOWN"));
        }
    }
    const double Now=FPlatformTime::Seconds();
    if(Opening)
    {
        Opening->AdvanceApprovedPrelude();
        if(OpeningFadeStart<0. && Opening->IsReadyToFadeOut())
        {
            OpeningFadeStart=Now;
        }
        if(OpeningFadeStart>=0.)
        {
            const float Progress=FMath::Clamp(static_cast<float>((Now-OpeningFadeStart)/.42),0.f,1.f);
            Opening->SetRenderOpacity(1.f-FMath::SmoothStep(0.f,1.f,Progress));
            if(Progress>=1.f) CompleteOpeningFade();
        }
    }
    if(Shatter)
    {
        const double Phase=(Now-ShatterStart)/ShatterDuration;
        if(Phase>=1.)
        {
            Shatter->RemoveFromParent();
            Shatter=nullptr;
        }
        else Shatter->SetPhase(static_cast<float>(Phase));
    }
    if(Now>=NextPaint)
    {
        NextPaint=Now+.075;
        RefreshWeaponPaint();
    }
    return true;
}

void UHertaDemoPresentationSubsystem::BeginLiveExplore()
{
    // 陨石转场淡出时机已由 UpdatePresentation 实时读取 Opening->IsReadyToFadeOut() 驱动；
    // 若媒体不可用直接满足 IsReadyToFadeOut()，立刻启动平滑淡出
    if(Opening && OpeningFadeStart<0. && Opening->IsReadyToFadeOut())
    {
        OpeningFadeStart=FPlatformTime::Seconds();
    }
}
void UHertaDemoPresentationSubsystem::CompleteOpeningFade()
{
    if(!Opening || !Controller.IsValid()) return;
    Opening->RemoveFromParent();
    Opening=nullptr;
    UGameplayStatics::SetGamePaused(GetWorld(),bWasPaused);
    Controller->SetControlMode(EGameplayControlMode::Explore);
    // 进入实机瞬间补充一次短时预热（避免玩家在开场标题停留超过 25s 后首次切人贴图过期，P2-03）
    if(AExploreCharacter* ExploreChar=Cast<AExploreCharacter>(Controller->GetPawn()))
    {
        ExploreChar->PrestreamExplorePartyTextures(25.0f);
    }
    if(UGameplayAudioSubsystem* Audio=UGameplayAudioSubsystem::Get(Controller.Get()))
    {
        Audio->PlayBGM(EGameplayBGM::Explore, 0.85f);
    }
    UE_LOG(LogTemp,Display,TEXT("HERTA_DEMO_LIVE_EXPLORE_STARTED"));
}

void UHertaDemoPresentationSubsystem::AdjustEnemyTurnPanorama()
{
    if(!Controller.IsValid()) return;
    Controller->bFocusCameraOnEnemyTurn=false;
    for(TActorIterator<ACameraActor> It(GetWorld());It;++It)
    {
        if(!It->ActorHasTag(TEXT("BattleCamera"))) continue;
        const FVector At(-2390,440,990);
        const FVector Look(-790,-635,95);
        It->SetActorLocationAndRotation(At,(Look-At).Rotation());
        if(UCameraComponent* Camera=It->GetCameraComponent()) Camera->SetFieldOfView(65.f);
        UE_LOG(LogTemp,Display,TEXT("HERTA_DEMO_ENEMY_WIDE_CAMERA_CONFIGURED"));
        break;
    }
}

void UHertaDemoPresentationSubsystem::RefreshWeaponPaint()
{
    if(!BladeMaterial || !Controller.IsValid() || !Controller->bIsInEncounterBattle) return;
    for(TActorIterator<ABattleUnit> It(GetWorld());It;++It)
    {
        USkeletalMeshComponent* Mesh=It->FindComponentByClass<USkeletalMeshComponent>();
        if(!Mesh || !Mesh->GetSkeletalMeshAsset() || Mesh->GetSkeletalMeshAsset()->GetFName()!=FName(TEXT("SK_Acheron_Battle"))) continue;
        for(const FName Slot : {FName(TEXT("M_Acheron_Normal_Blade_01")), FName(TEXT("M_Acheron_Normal_Scabbard_01"))})
        {
            const int32 Index=Mesh->GetMaterialIndex(Slot);
            if(Index!=INDEX_NONE && Mesh->GetMaterial(Index)!=BladeMaterial)
            {
                Mesh->SetMaterial(Index,BladeMaterial);
                UE_LOG(LogTemp,Display,TEXT("HERTA_DEMO_BLADE_UV2_BOUND %s"),*Slot.ToString());
            }
        }
    }
}

void UHertaDemoPresentationSubsystem::OnDemoControlModeChanged(EGameplayControlMode Mode)
{
    if(Mode==EGameplayControlMode::Explore)
    {
        bEncounterPresented=false;
        return;
    }
    if(Mode!=EGameplayControlMode::Battle || bEncounterPresented || !Controller.IsValid()
       || !Controller->bIsInEncounterBattle || Opening) return;
    bEncounterPresented=true;
    if(!Shatter) Shatter=CreateWidget<UHertaDemoShatterWidget>(Controller.Get(),UHertaDemoShatterWidget::StaticClass());
    if(Shatter)
    {
        ShatterStart=FPlatformTime::Seconds();
        Shatter->SetPhase(0.f);
        Shatter->SetVisibility(ESlateVisibility::HitTestInvisible);
        if(!Shatter->IsInViewport()) Shatter->AddToViewport(1500);
        UE_LOG(LogTemp,Display,TEXT("HERTA_DEMO_GLASS_SHATTER_STARTED"));
    }
}

void UHertaDemoPresentationSubsystem::Deinitialize()
{
    if(TickerHandle.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(TickerHandle);
    if(Controller.IsValid()) Controller->OnControlModeChanged.RemoveDynamic(this,&UHertaDemoPresentationSubsystem::OnDemoControlModeChanged);
    if(Opening) { Opening->RemoveFromParent();Opening=nullptr; }
    if(Shatter) { Shatter->RemoveFromParent();Shatter=nullptr; }
    Super::Deinitialize();
}
