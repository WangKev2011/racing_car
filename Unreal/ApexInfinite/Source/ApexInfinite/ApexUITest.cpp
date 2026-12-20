#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexPreferences.h"
#include "GameFramework/PlayerInput.h"
#include "Camera/CameraComponent.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "ApexGarageUI.h"
#include "ApexPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
class FApexUIVerificationSequence : public IAutomationLatentCommand
{
public:
    explicit FApexUIVerificationSequence(FAutomationTestBase* InTest)
        : Test(InTest)
        , StartTime(FPlatformTime::Seconds())
    {}

    virtual bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now < WaitUntil) return false;

        AApexPlayerController* PC = FindController();
        TSharedPtr<SApexMenuOverlay> UI = SApexMenuOverlay::GetActiveInstance();
        if (!PC || !PC->GetActiveCar() || !UI.IsValid())
        {
            if (Now - StartTime > 10.0)
            {
                Test->AddError(TEXT("Timed out waiting for ApexPlayerController and SApexMenuOverlay."));
                return true;
            }
            return false;
        }

        switch (Stage++)
        {
            case 0:
                if (PC->IsAudioMuted()) PC->ToggleMute();
                PC->EnterGarage(false);
                PC->SelectCar(0);
                PC->SelectPaint(0);
                WaitUntil = Now + 0.30;
                return false;

            case 1:
            {
                VerifyCarSwatchesAndSelector(PC, UI, 0);
                PC->SelectCar(1);
                PC->SelectPaint(2);
                WaitUntil = Now + 0.06;
                return false;
            }

            case 2:
                // Mid-glide sanity check: sliding liquid glass selector should be moving toward Car 1
                Test->TestTrue(TEXT("Sliding vehicle selector moves continuously toward Car 1"),
                    UI->IsCarHighlightValid() && UI->GetCarGlidePosition() > 0.01f);
                WaitUntil = Now + 0.55;
                return false;

            case 3:
                VerifyCarSwatchesAndSelector(PC, UI, 1);
                PC->SelectCar(2);
                PC->SelectPaint(4);
                WaitUntil = Now + 0.60;
                return false;

            case 4:
                VerifyCarSwatchesAndSelector(PC, UI, 2);
                // Select Car 1 before starting drive so we can verify vehicle retention on Return to Garage
                PC->SelectCar(1);
                PC->StartDriving();
                WaitUntil = Now + 0.25;
                return false;

            case 5:
                Test->TestTrue(TEXT("Entered driving state"), PC->GetPlayState() == EApexPlayState::Driving);
                PC->HandlePauseOrBack();
                WaitUntil = Now + 0.25;
                return false;

            case 6:
            {
                Test->TestTrue(TEXT("Esc opens pause overlay with cursor and paused world"),
                    PC->GetPlayState() == EApexPlayState::Paused && PC->IsPaused() && PC->bShowMouseCursor);

                FVector2f PausePos = FVector2f::ZeroVector;
                FVector2f PauseSize = FVector2f::ZeroVector;
                const bool bHasBounds = UI->GetPausePanelBounds(PausePos, PauseSize);
                Test->TestTrue(TEXT("Pause architectural rail has valid rendered bounds"), bHasBounds);
                if (bHasBounds)
                {
                    Test->TestTrue(
                        FString::Printf(TEXT("Pause rail is left-docked architectural layout (x=%.1f, w=%.1f, h=%.1f)"),
                            PausePos.X, PauseSize.X, PauseSize.Y),
                        PausePos.X <= 4.f && PauseSize.X >= 340.f && PauseSize.X <= 420.f && PauseSize.Y >= 300.f);
                }
                Test->TestTrue(TEXT("Pause actions (Continue, Return to Garage, Settings, Help, Mute) are visible and sized"),
                    UI->ArePauseControlsReady());

                ClickExactLabel(TEXT("\u9759\u97F3")); // 静音
                Test->TestTrue(TEXT("Clicking Mute in pause mutes audio"), PC->IsAudioMuted());
                WaitUntil = Now + 0.12;
                return false;
            }

            case 7:
                ClickExactLabel(TEXT("\u5DF2\u9759\u97F3")); // 已静音
                Test->TestFalse(TEXT("Clicking Muted in pause unmutes audio"), PC->IsAudioMuted());
                ClickExactLabel(TEXT("\u8BBE\u7F6E")); // 设置
                Test->TestTrue(TEXT("Clicking Settings opens settings modal"),
                    PC->GetActiveModal() == EApexMenuModal::Settings);
                WaitUntil = Now + 0.12;
                return false;

            case 8:
                if(FParse::Param(FCommandLine::Get(),TEXT("ApexSettingsProbe")) && CheckSettings(PC))
                {
                    --Stage; WaitUntil=Now+.22; return false;
                }
                ClickExactLabel(TEXT("\u5B8C\u6210")); // 完成
                Test->TestTrue(TEXT("Closing Settings returns to pause menu"),
                    PC->GetActiveModal() == EApexMenuModal::None && PC->GetPlayState() == EApexPlayState::Paused);
                WaitUntil = Now + 0.12;
                return false;

            case 9:
                ClickExactLabel(TEXT("\u5E2E\u52A9")); // 帮助
                Test->TestTrue(TEXT("Clicking Help opens help modal"),
                    PC->GetActiveModal() == EApexMenuModal::Help);
                WaitUntil = Now + 0.12;
                return false;

            case 10:
                ClickExactLabel(TEXT("\u5173\u95ED")); // 关闭
                Test->TestTrue(TEXT("Closing Help returns to pause menu"),
                    PC->GetActiveModal() == EApexMenuModal::None && PC->GetPlayState() == EApexPlayState::Paused);
                WaitUntil = Now + 0.12;
                return false;

            case 11:
                ClickExactLabel(TEXT("\u7EE7\u7EED\u9A7E\u9A76")); // 继续驾驶
                Test->TestTrue(TEXT("Clicking Continue resumes driving"),
                    PC->GetPlayState() == EApexPlayState::Driving && !PC->IsPaused());
                PC->HandlePauseOrBack();
                WaitUntil = Now + 0.25;
                return false;

            default:
                ClickExactLabel(TEXT("\u8FD4\u56DE\u8F66\u5E93")); // 返回车库
                Test->TestTrue(TEXT("Clicking Return to Garage re-enters garage retaining active car"),
                    PC->GetPlayState() == EApexPlayState::Garage && !PC->IsPaused() && PC->GetSelectedCarIndex() == 1);
                PC->SelectCar(0);
                PC->SelectPaint(0);
                return true;
        }
    }

private:
    static AApexPlayerController* FindController()
    {
        if (!GEngine) return nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            if (UWorld* World = Context.World())
            {
                if (World->IsGameWorld())
                {
                    if (AApexPlayerController* PC = Cast<AApexPlayerController>(World->GetFirstPlayerController()))
                    {
                        return PC;
                    }
                }
            }
        }
        return nullptr;
    }

    void VerifyCarSwatchesAndSelector(AApexPlayerController* PC, const TSharedPtr<SApexMenuOverlay>& UI, int32 CarIdx)
    {
        const int32 ExpectedSwatches = PC->GetActiveCarInfo().Paints.Num();
        Test->TestEqual(
            FString::Printf(TEXT("Car %d visible swatch count"), CarIdx),
            UI->GetVisibleSwatchCount(), ExpectedSwatches);

        for (int32 SwatchIdx = 0; SwatchIdx < ExpectedSwatches; ++SwatchIdx)
        {
            FVector2f Delta = FVector2f::ZeroVector;
            const bool bMeasured = UI->GetSwatchCenterDelta(SwatchIdx, Delta);
            Test->TestTrue(
                FString::Printf(TEXT("Car %d swatch %d ring/dot centered (dx=%.2f, dy=%.2f)"),
                    CarIdx, SwatchIdx, Delta.X, Delta.Y),
                bMeasured && Delta.Size() <= 0.5f);
        }

        FVector2f CarHighlightDelta = FVector2f::ZeroVector;
        const bool bHighlightMeasured = UI->GetCarHighlightCenterDelta(CarIdx, CarHighlightDelta);
        Test->TestTrue(
            FString::Printf(TEXT("Car %d sliding highlight aligned to tab (dx=%.2f, dy=%.2f)"),
                CarIdx, CarHighlightDelta.X, CarHighlightDelta.Y),
            bHighlightMeasured && CarHighlightDelta.Size() <= 1.5f);
    }

    static TSharedPtr<SWidget> FindExactLabel(TSharedRef<SWidget> Node, const FString& Label)
    {
        if (!Node->GetVisibility().IsVisible()) return nullptr;
        if (Node->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Node)->GetText().ToString().Equals(Label))
        {
            return Node;
        }
        FChildren* Children = Node->GetChildren();
        for (int32 i = 0; i < Children->Num(); ++i)
        {
            if (TSharedPtr<SWidget> Found = FindExactLabel(Children->GetChildAt(i), Label))
            {
                return Found;
            }
        }
        return nullptr;
    }

    void ClickExactLabel(const FString& Label)
    {
        if (!GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized()) return;
        TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow();
        if (!Window.IsValid()) return;

        TSharedPtr<SWidget> Node = FindExactLabel(Window.ToSharedRef(), Label);
        if (!Node.IsValid())
        {
            Test->AddError(FString::Printf(TEXT("Missing visible UI button label: %s"), *Label));
            return;
        }

        ClickWidget(Node.ToSharedRef());
    }

    void ClickWidget(TSharedRef<SWidget> Node,float Fraction=.5f)
    {
        auto Window=GEngine->GameViewport->GetWindow();
        const FGeometry& Geometry = Node->GetTickSpaceGeometry();
        const FVector2D Point = Geometry.LocalToAbsolute(Geometry.GetLocalSize()*FVector2f(Fraction,.5f));
        FSlateApplication& Slate = FSlateApplication::Get();
        FWidgetPath Path = Slate.LocateWindowUnderMouse(Point, { Window.ToSharedRef() }, true);
        if (!Path.IsValid())
        {
            Slate.GeneratePathToWidgetUnchecked(Node, Path, EVisibility::All);
        }
        Slate.RoutePointerMoveEvent(
            Path,
            FPointerEvent(0, Point, Point - FVector2D(2.0, 2.0), {}, EKeys::Invalid, 0, FModifierKeysState()),
            false);

        for (bool bDown : { true, false })
        {
            TSet<FKey> Keys;
            if (bDown) Keys.Add(EKeys::LeftMouseButton);
            FPointerEvent Event(0, Point, Point, Keys, EKeys::LeftMouseButton, 0, FModifierKeysState());
            if (bDown)
            {
                Slate.RoutePointerDownEvent(Path, Event);
            }
            else
            {
                Slate.RoutePointerUpEvent(Path, Event);
            }
        }
    }

    static TSharedPtr<SWidget> FindSlider(TSharedRef<SWidget> W)
    {
        if(!W->GetVisibility().IsVisible()) return nullptr;
        if(W->GetType()==TEXT("SSlider")) return W;
        for(int32 I=0;I<W->GetChildren()->Num();++I)
            if(auto Found=FindSlider(W->GetChildren()->GetChildAt(I))) return Found;
        return nullptr;
    }

    bool CheckSettings(AApexPlayerController* PC)
    {
        const auto* Prefs=GetDefault<UApexPreferences>();
        auto Capture=[](const TCHAR* Name){
            FString Dir;
            if(FParse::Value(FCommandLine::Get(),TEXT("ApexCaptureDir="),Dir))
                FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir,Name),true,false);
        };
        switch(SettingsStage++)
        {
        case 0:
            Capture(TEXT("settings-video.png"));return true;
        case 1:
        {
            auto* Camera=PC->GetActiveCar()->FindComponentByClass<UCameraComponent>();
            Test->TestTrue(TEXT("Default car reflection uses sky lighting"),Camera->PostProcessSettings.ReflectionMethod==EReflectionMethod::None);
            if(PC->CanRayTrace())
            {
                PC->SetRayReflections(true);
                Test->TestTrue(TEXT("Optional hardware reflections switch on immediately"),Camera->PostProcessSettings.ReflectionMethod==EReflectionMethod::Lumen);
                PC->SetRayReflections(false);
            }
            PC->SetSunShadows(false);
            Test->TestTrue(TEXT("Sun shadows toggle separately from reflections"),!Prefs->bSunShadows && !Prefs->bRayReflections);
            ClickExactLabel(TEXT("音频"));return true;
        }
        case 2:
            if(auto Slider=FindSlider(GEngine->GameViewport->GetWindow().ToSharedRef())) ClickWidget(Slider.ToSharedRef(),.36f);
            Test->TestTrue(TEXT("Dragging master changes the live mix"),Prefs->Mix.Master>.29f && Prefs->Mix.Master<.42f);
            Capture(TEXT("settings-audio.png"));return true;
        case 3: ClickExactLabel(TEXT("控制"));return true;
        case 4: ClickExactLabel(TEXT("W"));return true;
        case 5:
        {
            auto Send=[](FKey K){
                FKeyEvent E(K,FModifierKeysState(),0,false,0,0);
                FSlateApplication::Get().ProcessKeyDownEvent(E);
                FSlateApplication::Get().ProcessKeyUpEvent(E);
            };
            Send(EKeys::S);
            Test->TestTrue(TEXT("Conflicting key is rejected"),Prefs->KeyFor("Throttle")==EKeys::W);
            Send(EKeys::I);
            Test->TestTrue(TEXT("Captured key replaces throttle immediately"),Prefs->KeyFor("Throttle")==EKeys::I &&
                PC->PlayerInput->AxisMappings.Contains(FInputAxisKeyMapping("Throttle",EKeys::I)) &&
                !PC->PlayerInput->AxisMappings.Contains(FInputAxisKeyMapping("Throttle",EKeys::W)) &&
                PC->PlayerInput->AxisMappings.Contains(FInputAxisKeyMapping("Throttle",EKeys::Up)));
            return true;
        }
        case 6: Capture(TEXT("settings-controls.png"));return true;
        default: return false;
        }
    }

    FAutomationTestBase* Test = nullptr;
    int32 SettingsStage=0;
    double StartTime = 0.0;
    double WaitUntil = 0.0;
    int32 Stage = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexUITest, "ApexInfinite.UI",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexUITest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FApexUIVerificationSequence(this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexSettingsReload,"ApexInfinite.SettingsReload",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FApexSettingsReload::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("ApexSettingsReadback"))) return true;
    const auto* Prefs=GetDefault<UApexPreferences>();
    TestTrue(TEXT("Volume, lighting and binding survive process restart"),Prefs->Mix.Master>.29f &&
        Prefs->Mix.Master<.42f && !Prefs->bSunShadows && !Prefs->bRayReflections && Prefs->KeyFor("Throttle")==EKeys::I);
    for(const auto& Context : GEngine->GetWorldContexts())
        if(Context.World() && Context.World()->IsGameWorld())
        {
            auto* PC=Context.World()->GetFirstPlayerController();
            TestTrue(TEXT("Saved primary binding reaches the new player's input map"),PC && PC->PlayerInput &&
                PC->PlayerInput->AxisMappings.Contains(FInputAxisKeyMapping("Throttle",EKeys::I)) &&
                !PC->PlayerInput->AxisMappings.Contains(FInputAxisKeyMapping("Throttle",EKeys::W)));
        }
    return true;
}
#endif
