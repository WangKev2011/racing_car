#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexRegions.h"
#include "ApexPreferences.h"
#include "GameFramework/PlayerInput.h"
#include "Camera/CameraComponent.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"
#include "Scalability.h"
#include "HAL/FileManager.h"
#include "ApexGarageUI.h"
#include "ApexPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SWindow.h"
#include "Widgets/Layout/SScrollBox.h"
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

        if (FParse::Param(FCommandLine::Get(), TEXT("ApexBookmarkProbe")) && CheckFavorite(PC))
        {
            WaitUntil = Now + .40;
            return false;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ApexRegionProbe")) && CheckRegions(PC))
        {
            WaitUntil = Now + .70;
            return false;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ApexWorkshopProbe")) && CheckWorkshop(PC))
        {
            WaitUntil = Now + .4;
            return false;
        }
        // A previous test may leave car 2 selected. Allow the full-width slide back
        // to finish before checking alignment, while retaining the pixel tolerance.
        if ((Stage == 1 || (Stage >= 3 && Stage <= 5)) && Now < WaitUntil + .75)
        {
            FVector2f Delta;
            if (UI->GetCarHighlightCenterDelta(PC->GetSelectedCarIndex(), Delta) && Delta.Size() > 1.5f)
                return false;
        }
        switch (Stage++)
        {
            case 0:
                for (const auto& Binding : UApexPreferences::Bindings())
                    Test->TestTrue(TEXT("Season shortcuts removed from default controls"),
                        Binding.DefaultKey!=EKeys::Q && Binding.DefaultKey!=EKeys::E);
                if (PC->IsAudioMuted()) PC->ToggleMute();
                PC->EnterGarage(false);
                PC->SelectCar(0);
                PC->SelectPaint(0);
                WaitUntil = Now + 0.30;
                return false;

            case 1:
            {
                VerifyCarSwatchesAndSelector(PC, UI, 0);
                if (!bGuideCaptured && FParse::Param(FCommandLine::Get(),TEXT("ApexGarageProbe")))
                {
                    auto Window=GEngine->GameViewport->GetWindow().ToSharedRef();
                    if (!bGarageHovered)
                    {
                        bGarageHovered=true;
                        auto Help=FindExactLabel(Window,TEXT("帮助"));
                        if (!Test->TestNotNull(TEXT("Garage help label"),Help.Get())) return true;
                        const FVector2D P=Help->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(.5f,.5f));
                        auto& Slate=FSlateApplication::Get();
                        const auto Path=Slate.LocateWindowUnderMouse(P,{Window},true);
                        Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,P,P-FVector2D(2.,0.),{},EKeys::Invalid,0,FModifierKeysState()),false);
                        WaitUntil=Now+.18;
                        --Stage;
                        return false;
                    }
                    auto Regions=FindWidget(Window,TEXT("GarageRegions"));
                    auto Guide=FindWidget(Window,TEXT("GarageGuide"));
                    if (Test->TestNotNull(TEXT("Visible region selector"),Regions.Get())
                        && Test->TestNotNull(TEXT("Hover reveals quick controls"),Guide.Get()))
                    {
                        const auto Bottom=Regions->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(1.f,1.f));
                        const auto Top=Guide->GetTickSpaceGeometry().GetAbsolutePosition();
                        Test->TestTrue(TEXT("Hover guide leaves the entire region selector clear"),Top.Y>Bottom.Y);
                        auto DriveLabel=FindExactLabel(Window,TEXT("直接上路"));
                        auto DriveKey=FindExactLabel(Window,TEXT("Shift+Enter"));
                        if (Test->TestNotNull(TEXT("Drive button label"),DriveLabel.Get()) &&
                            Test->TestNotNull(TEXT("Drive button shortcut"),DriveKey.Get()))
                        {
                            // The slot expands up to the shortcut. Measure the text at its desired width.
                            const auto Right=DriveLabel->GetTickSpaceGeometry().LocalToAbsolute(
                                FVector2f(DriveLabel->GetDesiredSize().X,0.f));
                            Test->TestTrue(TEXT("Drive now and its shortcut have separate columns"),
                                DriveKey->GetTickSpaceGeometry().GetAbsolutePosition().X>=Right.X+4.f);
                        }
                        Capture(TEXT("garage-shortcuts.png"));
                        bGuideCaptured=true;
                        --Stage;
                        return false;
                    }
                }
                if (bGuideCaptured && FScreenshotRequest::IsScreenshotRequested()) { --Stage; return false; }
                VerifyShowcaseDrag(PC, UI);
                PC->SelectCar(1);
                PC->SelectPaint(2);
                if (bGuideCaptured) Capture(TEXT("garage-switch-first.png"));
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
                if (bGuideCaptured)
                {
                    Capture(TEXT("garage-switch-settled.png"));
                    bGuideCaptured=false;
                    --Stage;
                    WaitUntil=Now+.12;
                    return false;
                }
                PC->SelectCar(2);
                PC->SelectPaint(4);
                WaitUntil = Now + 0.60;
                return false;

            case 4:
                VerifyCarSwatchesAndSelector(PC, UI, 2);
                PC->SelectCar(3);
                PC->SelectPaint(1);
                WaitUntil = Now + 0.60;
                return false;

            case 5:
                VerifyCarSwatchesAndSelector(PC, UI, PC->GetSelectedCarIndex());
                if (PC->GetSelectedCarIndex()+1 < ApexTune::CarCount)
                {
                    PC->SelectCar(PC->GetSelectedCarIndex()+1);
                    --Stage;
                    WaitUntil = Now + .60;
                    return false;
                }
                VerifyGarageShortcuts(PC);
                // Select Car 1 before starting drive so we can verify vehicle retention on Return to Garage
                PC->SelectCar(1);
                ClickExactLabel(TEXT("直接上路"));
                Test->TestTrue(TEXT("Direct drive button immediately starts the selected car"),
                    PC->GetPlayState()==EApexPlayState::Driving && PC->GetActiveCar()->CurrentCarIndex()==1
                    && PC->GetActiveModal()==EApexMenuModal::None);
                WaitUntil = Now + 0.25;
                return false;

            case 6:
                Test->TestTrue(TEXT("Entered driving state"), PC->GetPlayState() == EApexPlayState::Driving);
                PC->HandlePauseOrBack();
                WaitUntil = Now + 0.25;
                return false;

            case 7:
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

            case 8:
                ClickExactLabel(TEXT("\u5DF2\u9759\u97F3")); // 已静音
                Test->TestFalse(TEXT("Clicking Muted in pause unmutes audio"), PC->IsAudioMuted());
                ClickExactLabel(TEXT("\u8BBE\u7F6E")); // 设置
                Test->TestTrue(TEXT("Clicking Settings opens settings modal"),
                    PC->GetActiveModal() == EApexMenuModal::Settings);
                WaitUntil = Now + 0.12;
                return false;

            case 9:
                if(FParse::Param(FCommandLine::Get(),TEXT("ApexSettingsProbe")) && CheckSettings(PC))
                {
                    --Stage; WaitUntil=Now+.22; return false;
                }
                ClickExactLabel(TEXT("\u5B8C\u6210")); // 完成
                Test->TestTrue(TEXT("Closing Settings returns to pause menu"),
                    PC->GetActiveModal() == EApexMenuModal::None && PC->GetPlayState() == EApexPlayState::Paused);
                WaitUntil = Now + 0.12;
                return false;

            case 10:
                ClickExactLabel(TEXT("\u5E2E\u52A9")); // 帮助
                Test->TestTrue(TEXT("Clicking Help opens help modal"),
                    PC->GetActiveModal() == EApexMenuModal::Help);
                WaitUntil = Now + 0.12;
                return false;

            case 11:
                ClickExactLabel(TEXT("\u5173\u95ED")); // 关闭
                Test->TestTrue(TEXT("Closing Help returns to pause menu"),
                    PC->GetActiveModal() == EApexMenuModal::None && PC->GetPlayState() == EApexPlayState::Paused);
                WaitUntil = Now + 0.12;
                return false;

            case 12:
                ClickExactLabel(TEXT("\u7EE7\u7EED\u9A7E\u9A76")); // 继续驾驶
                Test->TestTrue(TEXT("Clicking Continue resumes driving"),
                    PC->GetPlayState() == EApexPlayState::Driving && !PC->IsPaused());
                PC->HandlePauseOrBack();
                WaitUntil = Now + 0.25;
                return false;

            case 13:
                ClickExactLabel(TEXT("帮助"));
                Test->TestTrue(TEXT("Help opened from pause"),PC->GetActiveModal()==EApexMenuModal::Help);
                WaitUntil = Now + .12;
                return false;

            case 14:
                PressMenuKey(EKeys::Virtual_Gamepad_Back.GetVirtualKey());
                PressMenuKey(EKeys::Virtual_Gamepad_Back.GetVirtualKey(),false,true);
                Test->TestTrue(TEXT("Holding controller Back closes only Help, leaving pause in focus"),
                    PC->GetActiveModal()==EApexMenuModal::None && PC->GetPlayState()==EApexPlayState::Paused
                    && PC->IsPaused() && UI->HasKeyboardFocus());
                WaitUntil = Now + .12;
                return false;

            case 15:
                PressMenuKey(EKeys::Virtual_Gamepad_Back.GetVirtualKey());
                Test->TestTrue(TEXT("Controller Back resumes driving and releases the overlay"),
                    PC->GetPlayState()==EApexPlayState::Driving && !PC->IsPaused() && !UI->HasKeyboardFocus());
                // The viewport routes the next key through player input on the next tick.
                PressMenuKey(EKeys::Gamepad_Special_Right);
                WaitUntil = Now + .25;
                return false;

            case 16:
                Test->TestTrue(TEXT("The controller menu button opens pause from the road"),
                    PC->GetPlayState()==EApexPlayState::Paused && PC->IsPaused() && UI->HasKeyboardFocus());
                PressMenuKey(EKeys::Virtual_Gamepad_Accept.GetVirtualKey());
                Test->TestTrue(TEXT("Controller confirm at the pause root continues the drive"),
                    PC->GetPlayState()==EApexPlayState::Driving && !PC->IsPaused() && !UI->HasKeyboardFocus());
                PC->PauseDriving();
                WaitUntil = Now + .12;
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

        if (PC->GetCatalog().IsValidIndex(CarIdx) && GEngine && GEngine->GameViewport)
        {
            const FApexCarInfo& Info = PC->GetCatalog()[CarIdx];
            const FString TabText = Info.Brand.ToString() + TEXT("\n") + Info.Model.ToString();
            auto Window = GEngine->GameViewport->GetWindow();
            Test->TestTrue(
                FString::Printf(TEXT("Car %d selector shows full brand+model '%s'"), CarIdx, *TabText),
                Window.IsValid() && FindExactLabel(Window.ToSharedRef(), TabText).IsValid());
        }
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

    static void PressMenuKey(FKey Key,bool bShift=false,bool bRepeat=false)
    {
        const FModifierKeysState Mods(bShift,false,false,false,false,false,false,false,false);
        auto& Slate=FSlateApplication::Get();
        Slate.ProcessKeyDownEvent(FKeyEvent(Key,Mods,0,bRepeat,0,0));
        Slate.ProcessKeyUpEvent(FKeyEvent(Key,Mods,0,false,0,0));
    }

    void ConfirmGarageButton(const FString& Label)
    {
        auto Button=FindExactLabel(GEngine->GameViewport->GetWindow().ToSharedRef(),Label);
        while(Button && Button->GetType()!=TEXT("SButton")) Button=Button->GetParentWidget();
        if(!Test->TestNotNull(*FString::Printf(TEXT("Focusable button for %s"),*Label),Button.Get())) return;
        FSlateApplication::Get().SetKeyboardFocus(Button,EFocusCause::Navigation);
        if(Test->TestTrue(TEXT("Navigation reached the requested garage button"),Button->HasKeyboardFocus()))
            PressMenuKey(EKeys::Enter);
    }

    void VerifyGarageShortcuts(AApexPlayerController* PC)
    {
        // The pawn is disabled in the garage. Route through Slate, with no
        // change to the player's saved bindings or the live driving map.
        auto* Prefs=GetMutableDefault<UApexPreferences>();
        const auto Saved=Prefs->KeyOverrides;
        Prefs->KeyOverrides.Reset();
        Prefs->KeyOverrides.Add("Throttle",EKeys::G);
        Prefs->KeyOverrides.Add("Camera",EKeys::H);
        Test->TestTrue(TEXT("Older bindings keep priority over new G and H defaults"),
            Prefs->KeyFor("Throttle")==EKeys::G && Prefs->KeyFor("Camera")==EKeys::H &&
            !Prefs->KeyFor("PilotMode").IsValid() && !Prefs->KeyFor("ScenicView").IsValid());
        Prefs->KeyOverrides.Reset();
        Test->TestTrue(TEXT("Freeing G and H restores shortcuts"),
            Prefs->KeyFor("PilotMode")==EKeys::G && Prefs->KeyFor("ScenicView")==EKeys::H);
        PressMenuKey(EKeys::Tab);
        Test->TestEqual(TEXT("Garage Tab wraps from last car to first"),PC->GetSelectedCarIndex(),0);
        PressMenuKey(EKeys::Tab,false,true);
        Test->TestEqual(TEXT("Garage ignores repeat events"),PC->GetSelectedCarIndex(),0);
        PressMenuKey(EKeys::Tab,true);
        Test->TestEqual(TEXT("Garage Shift+Tab wraps backwards"),PC->GetSelectedCarIndex(),ApexTune::CarCount-1);
        FString Reason;
        Test->TestTrue(TEXT("Alternate garage shortcut is valid"),Prefs->AssignKey(TEXT("NextCar"),EKeys::J,Reason));
        PressMenuKey(EKeys::J);
        Test->TestEqual(TEXT("Garage uses the remapped NextCar action"),PC->GetSelectedCarIndex(),0);
        Prefs->KeyOverrides=Saved;

        const float Torque=PC->TuneDraft().Torque;
        const int32 Slot=PC->TuneSlot(), Region=PC->GetCurrentRegionIndex();
        const bool bFilled=PC->TuneSlotFilled(Slot);
        PressMenuKey(EKeys::Enter);
        Test->TestTrue(TEXT("Enter still opens pre-drive setup"),PC->GetActiveModal()==EApexMenuModal::PreDrive);
        PC->SetTuneValue(EApexTuneParam::Torque,Torque>100.f ? 90.f : 110.f);
        PC->CloseTuneEditor();
        PressMenuKey(EKeys::Enter,true);
        Test->TestTrue(TEXT("Quick start cannot bypass unsaved setup"),PC->IsTunePromptOpen()
            && PC->GetPlayState()==EApexPlayState::Garage);
        PressMenuKey(EKeys::Virtual_Gamepad_Back.GetVirtualKey());
        Test->TestTrue(TEXT("Controller Back cancels the prompt without discarding the draft"),
            !PC->IsTunePromptOpen() && PC->GetActiveModal()==EApexMenuModal::PreDrive && PC->TuneDraft().Torque!=Torque);
        PressMenuKey(EKeys::Virtual_Gamepad_Back.GetVirtualKey());
        Test->TestTrue(TEXT("Controller Back still asks before leaving unsaved setup"),PC->IsTunePromptOpen());
        PC->ResolveTunePrompt(1);
        PC->SelectRegion(ApexRegions::Snow);
        const FLinearColor Paint=PC->TunePaint();
        PressMenuKey(EKeys::Enter,true);
        Test->TestTrue(TEXT("Shift+Enter drives the current setup at the chosen marker without saving"),
            PC->GetPlayState()==EApexPlayState::Driving && PC->GetActiveModal()==EApexMenuModal::None
            && PC->GetCurrentRegionIndex()==ApexRegions::Snow && PC->GetActiveCar()->CurrentCarIndex()==0
            && PC->TuneDraft().Torque==Torque && PC->TunePaint().Equals(Paint)
            && PC->TuneSlot()==Slot && PC->TuneSlotFilled(Slot)==bFilled);
        PC->EnterGarage(false);
        PC->SelectRegion(ApexRegions::Akina);
        ConfirmGarageButton(ApexRegions::Name(ApexRegions::Snow));
        Test->TestTrue(TEXT("Focused region receives Enter without opening setup"),
            PC->GetCurrentRegionIndex()==ApexRegions::Snow && PC->GetActiveModal()==EApexMenuModal::None
            && PC->GetPlayState()==EApexPlayState::Garage);
        ConfirmGarageButton(TEXT("直接上路"));
        Test->TestTrue(TEXT("Enter on Drive Now starts at the selected region without opening setup"),
            PC->GetPlayState()==EApexPlayState::Driving && PC->GetActiveModal()==EApexMenuModal::None
            && PC->GetCurrentRegionIndex()==ApexRegions::Snow);
        PC->EnterGarage(false);
        PC->SelectRegion(Region);
        PC->ResetShowcase();
    }

    void VerifyShowcaseDrag(AApexPlayerController* PC, TSharedPtr<SApexMenuOverlay> UI)
    {
        FSlateApplication& Slate=FSlateApplication::Get();
        auto Window=GEngine->GameViewport->GetWindow();
        const FGeometry& G=UI->GetTickSpaceGeometry();
        auto Point=[&](float X){return FVector2D(G.LocalToAbsolute(G.GetLocalSize()*FVector2f(X,.5f)));};
        const FVector2D A=Point(.25f), B=Point(.75f);
        const double Initial=PC->GetShowcaseYaw();
        for(int32 I=0;I<2;++I)
        {
            auto Path=Slate.LocateWindowUnderMouse(A,{Window.ToSharedRef()},true);
            if(!Test->TestTrue(TEXT("Garage car area receives mouse input"),Path.IsValid())) return;
            TSet<FKey> Held{EKeys::LeftMouseButton};
            Slate.RoutePointerDownEvent(Path,FPointerEvent(0,A,A,Held,EKeys::LeftMouseButton,0,FModifierKeysState()));
            Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,B,A,Held,EKeys::Invalid,0,FModifierKeysState()),false);
            Slate.RoutePointerUpEvent(Path,FPointerEvent(0,B,B,{},EKeys::LeftMouseButton,0,FModifierKeysState()));
            const double Angle=FMath::Abs(FMath::FindDeltaAngleDegrees(Initial,PC->GetShowcaseYaw()));
            Test->TestTrue(TEXT("Two horizontal drags reveal the rear then complete a full orbit"),
                FMath::Abs(Angle-(I?0.:180.))<1. && PC->GetSelectedCarIndex()==0);
        }
        PC->ResetShowcase();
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

    static TSharedPtr<SWidget> FindWidget(TSharedRef<SWidget> W, FName Type)
    {
        if(!W->GetVisibility().IsVisible()) return nullptr;
        if(W->GetType()==Type || W->GetTag()==Type) return W;
        for(int32 I=0;I<W->GetChildren()->Num();++I)
            if(auto Found=FindWidget(W->GetChildren()->GetChildAt(I), Type)) return Found;
        return nullptr;
    }

    static void ScrollTo(const TSharedPtr<SWidget>& Node)
    {
        for (auto Parent=Node ? Node->GetParentWidget() : nullptr; Parent; Parent=Parent->GetParentWidget())
            if (Parent->GetType()==TEXT("SScrollBox"))
            {
                StaticCastSharedPtr<SScrollBox>(Parent)->ScrollDescendantIntoView(Node,false,EDescendantScrollDestination::Center);
                break;
            }
    }

    void EnterNumber(TSharedRef<SWidget> Root,FName Tag,const TCHAR* Input,FKey Finish=EKeys::Enter)
    {
        auto Field=FindWidget(Root,Tag);
        if (!Test->TestNotNull(*FString::Printf(TEXT("Editable field %s"),*Tag.ToString()),Field.Get())) return;
        ClickWidget(Field.ToSharedRef());
        auto& Slate=FSlateApplication::Get();
        auto Press=[&](FKey Key,FModifierKeysState Mods={})
        {
            const FKeyEvent Event(Key,Mods,0,false,0,0);
            Slate.ProcessKeyDownEvent(Event);
            Slate.ProcessKeyUpEvent(Event);
        };
        const FModifierKeysState Ctrl(false,false,true,false,false,false,false,false,false);
        Press(EKeys::A,Ctrl);
        for (const TCHAR* Ch=Input; *Ch; ++Ch)
            Slate.ProcessKeyCharEvent(FCharacterEvent(*Ch,FModifierKeysState(),0,false));
        Press(Finish);
    }

    static void Capture(const TCHAR* Name)
    {
        FString Dir;
        if (FParse::Value(FCommandLine::Get(), TEXT("ApexCaptureDir="), Dir))
        {
            IFileManager::Get().MakeDirectory(*Dir, true);
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, Name), true, false);
        }
    }

    int32 FavoriteStep = 0;
    double SavedFavorite = -1.;
    bool CheckFavorite(AApexPlayerController* PC)
    {
        if (FavoriteStep > 12) return false;
        if (FScreenshotRequest::IsScreenshotRequested()) return true;
        constexpr double Spot = 412345.5;
        auto* Car = PC->GetActiveCar();
        auto* Prefs = GetMutableDefault<UApexPreferences>();
        const double Distance = Car->TotalKm();
        switch (FavoriteStep++)
        {
        case 0:
        {
            FString UserDir;
            if (!FParse::Value(FCommandLine::Get(), TEXT("UserDir="), UserDir) || UserDir.IsEmpty())
            {
                Test->AddError(TEXT("Run ApexBookmarkProbe with an isolated -UserDir."));
                FavoriteStep = 13;
                return false;
            }
            SavedFavorite = Prefs->FavoriteStationCm;
            Prefs->FavoriteStationCm = ApexPath::CycleLengthCm;
            Test->TestFalse(TEXT("Invalid favorite is ignored"), PC->HasFavorite());
            PC->EnterGarage(false);
            PC->ClearFavorite();
            PC->StartDriving();
            PC->SetSmartDrive(false);
            Car->ResetAtStation(Spot + ApexPath::CycleLengthCm);
            PC->PauseDriving();
            break;
        }
        case 1:
            ClickExactLabel(TEXT("收藏这里   雪路 · 4.12 km"));
            Test->TestTrue(TEXT("Save wraps the lap but keeps sub-meter precision and pause"),
                PC->IsPaused() && PC->IsAtFavorite() && FMath::IsNearlyEqual(Prefs->FavoriteStationCm,Spot,.01));
            break;
        case 2:
            Prefs->FavoriteStationCm = -1.;
            Prefs->ReloadConfig();
            Test->TestTrue(TEXT("Favorite survives a settings reload"), PC->IsAtFavorite());
            ClickExactLabel(ApexRegions::Name(ApexRegions::Rainforest));
            break;
        case 3: PC->PauseDriving(); break;
        case 4: Capture(TEXT("favorite-pause.png")); break;
        case 5:
            ClickExactLabel(TEXT("回到收藏   雪路 · 4.12 km"));
            Test->TestTrue(TEXT("Favorite resumes on the road without adding mileage"),!PC->IsPaused()
                && PC->IsAtFavorite() && Distance==Car->TotalKm() && Car->SpeedKmh()<.01);
            break;
        case 6:
            PC->EnterGarage(false);
            PC->SelectCar(3);
            PC->SelectRegion(ApexRegions::Akina);
            Test->TestEqual(TEXT("Garage clears the personal best"),Car->BestDriftRating(),INDEX_NONE);
            break;
        case 7:
            ClickExactLabel(TEXT("收藏起点   雪路 · 4.12 km"));
            Test->TestTrue(TEXT("Garage previews the saved road with a different car"),PC->IsAtFavorite()
                && PC->GetPlayState()==EApexPlayState::Garage && Car->CurrentCarIndex()==3 && Distance==Car->TotalKm());
            break;
        case 8: Capture(TEXT("favorite-garage.png")); break;
        case 9:
            PC->SelectRegion(ApexRegions::Rainforest);
            PC->StartDriving();
            PC->PauseDriving();
            break;
        case 10:
            ClickExactLabel(TEXT("替换收藏"));
            Test->TestTrue(TEXT("Replacing the single favorite keeps the game paused"),
                PC->IsPaused() && PC->IsAtFavorite() && Prefs->FavoriteStationCm==PC->RegionEntryCm(ApexRegions::Rainforest));
            PC->EnterGarage(false);
            break;
        case 11:
            ClickExactLabel(TEXT("取消收藏"));
            Test->TestTrue(TEXT("Removal preserves the current location"),
                !PC->HasFavorite() && FMath::IsNearlyEqual(Car->RoadStation(), PC->RegionEntryCm(ApexRegions::Rainforest), .1));
            break;
        case 12:
            Prefs->FavoriteStationCm = SavedFavorite;
            Prefs->SaveConfig();
            PC->SelectRegion(ApexRegions::Akina);
            PC->ResetShowcase();
            break;
        }
        return true;
    }

    bool CheckRegions(AApexPlayerController* PC)
    {
        if (RegionStep > 5*ApexRegions::Count+2) return false;
        if (FScreenshotRequest::IsScreenshotRequested()) return true;
        AApexCar* Car=PC->GetActiveCar();
        const int32 Step=RegionStep++;
        if (Step < 0)
        {
            Test->TestEqual(TEXT("Start marker projection stays at zero"),PC->DisplayStationCm(-.5),0.);
            Test->TestEqual(TEXT("Next lap starts at zero"),PC->DisplayStationCm(ApexPath::CycleLengthCm-.5),0.);
            Test->TestEqual(TEXT("Reverse travel before start shows previous sector"),
                PC->DisplayStationCm(-100.),ApexPath::CycleLengthCm-1000.);
            PC->EnterGarage(false);
            PC->SelectCar(0);
            PC->SetCameraView(0);
            PC->SetSmartDrive(false);
            return true;
        }
        auto Select=[&](int32 Region)
        {
            const double Distance=Car->TotalKm();
            const int32 Vehicle=Car->CurrentCarIndex();
            ClickExactLabel(ApexRegions::Name(Region));
            Test->TestEqual(TEXT("Menu opens selected region"),PC->GetCurrentRegionIndex(),Region);
            Test->TestTrue(TEXT("Route entry starts stationary at its marker"),
                FMath::IsNearlyEqual(Car->RoadStation(),PC->RegionEntryCm(Region),.1) && Car->SpeedKmh()<.01);
            Test->TestTrue(TEXT("Route choice retains car and does not add to odometer"),
                Vehicle==Car->CurrentCarIndex() && Distance==Car->TotalKm());
        };
        const int32 Region=Step / 5;
        if (Region < ApexRegions::Count)
        {
            switch (Step % 5)
            {
            case 0:
                Select(Region);
                Test->TestTrue(TEXT("Preview remains in the garage"),PC->GetPlayState()==EApexPlayState::Garage);
                break;
            case 1: Capture(*FString::Printf(TEXT("region-garage-%d.png"),Region)); break;
            case 2: PC->StartDriving(); break;
            case 3:
                Test->TestEqual(TEXT("Start keeps selected region"),PC->GetCurrentRegionIndex(),Region);
                Capture(*FString::Printf(TEXT("region-road-%d.png"),Region));
                break;
            case 4:
                if (Region+1 < ApexRegions::Count) PC->EnterGarage(false);
                else PC->PauseDriving();
                break;
            }
            return true;
        }
        switch (Step - 5*ApexRegions::Count)
        {
        case 0: Capture(TEXT("region-pause.png")); return true;
        case 1:
            Select(ApexRegions::Snow);
            Test->TestTrue(TEXT("Pause menu jumps straight back into driving"),!PC->IsPaused() &&
                PC->GetPlayState()==EApexPlayState::Driving);
            return true;
        case 2:
            PC->EnterGarage(false);
            PC->SelectRegion(ApexRegions::Akina);
            PC->ResetShowcase();
            return true;
        default: return false;
        }
    }

    bool CheckWorkshop(AApexPlayerController* PC)
    {
        if (bWorkshopProbeDone) return false;
        auto Window = GEngine->GameViewport->GetWindow();
        if (!Window || FScreenshotRequest::IsScreenshotRequested()) return true;
        auto Root = Window.ToSharedRef();
        switch (WorkshopStage++)
        {
        case -1:
            PC->EnterGarage(false);
            PC->SelectCar(0);
            // Slate needs a layout pass before the garage controls are hit-testable.
            return true;
        case 0:
            ClickExactLabel(TEXT("改装"));
            Test->TestTrue(TEXT("Garage button opens the workshop"), PC->GetActiveModal() == EApexMenuModal::Workshop);
            return true;
        case 1:
        {
            auto Slider = FindWidget(Root, TEXT("SSlider"));
            if (Test->TestNotNull(TEXT("Visible workshop tuning slider"), Slider.Get()))
                ClickWidget(Slider.ToSharedRef(), .76f);
            Test->TestTrue(TEXT("Dragging torque changes preview"), PC->TuneDraft().Torque > 110.f);
            Capture(TEXT("workshop.png"));
            return true;
        }
        case 2:
            EnterNumber(Root,TEXT("TuneNumeric0"),TEXT("109"));
            Test->TestEqual(TEXT("Entered torque updates the draft"),PC->TuneDraft().Torque,109.f);
            EnterNumber(Root,TEXT("TuneNumeric0"),TEXT("999"));
            Test->TestEqual(TEXT("Excess torque clamps to the upper endpoint"),PC->TuneDraft().Torque,140.f);
            EnterNumber(Root,TEXT("TuneNumeric0"),TEXT("82"),EKeys::Escape);
            Test->TestEqual(TEXT("Escape cancels pending typing"),PC->TuneDraft().Torque,140.f);
            Test->TestTrue(TEXT("Editing stays inside workshop"),PC->GetActiveModal()==EApexMenuModal::Workshop && !PC->IsTunePromptOpen());
            ScrollTo(FindWidget(Root,TEXT("TuneNumeric2")));
            return true;
        case 3:
            EnterNumber(Root,TEXT("TuneNumeric2"),TEXT("0"));
            Test->TestEqual(TEXT("Can enter zero pedal brake force"),PC->TuneDraft().Brake,0.f);
            ScrollTo(FindWidget(Root,TEXT("PaintNumeric0")));
            return true;
        case 4:
            EnterNumber(Root,TEXT("PaintNumeric0"),TEXT("71"));
            Test->TestTrue(TEXT("Entered red channel updates paint"),PC->TunePaint().ToFColorSRGB().R==71);
            ScrollTo(FindWidget(Root,TEXT("PaintFinishNumeric")));
            return true;
        case 5:
            EnterNumber(Root,TEXT("PaintFinishNumeric"),TEXT("65"));
            Test->TestTrue(TEXT("Entered finish updates the matte value"),FMath::IsNearlyEqual(PC->TuneFinish(),.65f,.001f));
            ScrollTo(FindWidget(Root,TEXT("SApexGraffitiPad")));
            return true;
        case 6:
        {
            const auto Pad = FindWidget(Root, TEXT("SApexGraffitiPad"));
            if (!Test->TestNotNull(TEXT("Visible hood drawing pad"), Pad.Get())) return true;
            const int32 Before = PC->TuneDraft().Strokes.Num();
            auto& Slate = FSlateApplication::Get();
            const FGeometry& Geo = Pad->GetTickSpaceGeometry();
            const auto At = [&](float X, float Y) { return FVector2D(Geo.LocalToAbsolute(Geo.GetLocalSize()*FVector2f(X,Y))); };
            const FVector2D A = At(.20f,.62f), B = At(.50f,.35f), C = At(.80f,.62f);
            auto Path = Slate.LocateWindowUnderMouse(A, {Root}, true);
            if (!Test->TestTrue(TEXT("Drawing pad is hit-testable"), Path.IsValid())) return true;
            TSet<FKey> Held{EKeys::LeftMouseButton};
            Slate.RoutePointerDownEvent(Path,FPointerEvent(0,A,A,Held,EKeys::LeftMouseButton,0,FModifierKeysState()));
            Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,B,A,Held,EKeys::Invalid,0,FModifierKeysState()),false);
            Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,C,B,Held,EKeys::Invalid,0,FModifierKeysState()),false);
            Slate.RoutePointerUpEvent(Path,FPointerEvent(0,C,C,{},EKeys::LeftMouseButton,0,FModifierKeysState()));
            Test->TestTrue(TEXT("Mouse gesture commits one multi-point stroke"),
                PC->TuneDraft().Strokes.Num() == Before + 1 && PC->TuneDraft().Strokes.Last().Points.Num() >= 3);
            Capture(TEXT("workshop-graffiti.png"));
            return true;
        }
        case 7: ClickExactLabel(TEXT("退出改装")); return true;
        case 8:
            Test->TestTrue(TEXT("Exit opens the save prompt"), PC->IsTunePromptOpen());
            Capture(TEXT("workshop-save.png"));
            return true;
        case 9: ClickExactLabel(TEXT("取消")); return true;
        case 10:
            Test->TestTrue(TEXT("Cancel keeps edits open"), !PC->IsTunePromptOpen() && PC->GetActiveModal()==EApexMenuModal::Workshop);
            ClickExactLabel(TEXT("退出改装")); return true;
        case 11: ClickExactLabel(TEXT("放弃")); return true;
        case 12:
            Test->TestTrue(TEXT("Discard returns to car selection"), PC->GetActiveModal()==EApexMenuModal::None);
            PC->SelectCar(3);
            return true;
        case 13:
            Test->TestTrue(TEXT("Porsche 911 Carrera 4S selectable from the garage"), PC->GetSelectedCarIndex()==3);
            ClickExactLabel(TEXT("改装"));
            Test->TestTrue(TEXT("Workshop opens for the Porsche 911 Carrera 4S"), PC->GetActiveModal()==EApexMenuModal::Workshop);
            return true;
        case 14:
            PC->SetTuneValue(EApexTuneParam::Torque, 118.f);
            PC->SetTuneFinish(.55f);
            Test->TestTrue(TEXT("Latest car tuning and paint finish update the workshop preview"),
                FMath::IsNearlyEqual(PC->TuneDraft().Torque, 118.f, .001f) &&
                FMath::IsNearlyEqual(PC->TuneFinish(), .55f, .001f));
            Capture(TEXT("workshop-carrera4s.png"));
            return true;
        case 15:
            ClickExactLabel(TEXT("退出改装"));
            return true;
        case 16:
            Test->TestTrue(TEXT("Latest car workshop exit opens the save prompt"), PC->IsTunePromptOpen());
            ClickExactLabel(TEXT("放弃"));
            return true;
        case 17:
            Test->TestTrue(TEXT("Latest car workshop discard returns to the garage"),
                PC->GetActiveModal()==EApexMenuModal::None && PC->GetSelectedCarIndex()==3);
            bWorkshopProbeDone = true;
            return false;
        default:
            bWorkshopProbeDone = true;
            return false;
        }
    }

    bool CheckSettings(AApexPlayerController* PC)
    {
        const auto* Prefs=GetDefault<UApexPreferences>();
        switch(SettingsStage++)
        {
        case 0:
            Capture(TEXT("settings-video.png"));return true;
        case 1:
        {
            auto* Camera=PC->GetActiveCar()->FindComponentByClass<UCameraComponent>();
            const auto& Post=Camera->PostProcessSettings;
            const int32 Actual=Scalability::GetQualityLevels().GetSingleQualityLevel();
            Test->TestEqual(TEXT("Selected preset matches active scalability groups and render scale"),
                PC->GetQualityLevel(),Actual>=1 && Actual<=3 ? Actual : -1);
            Test->TestTrue(TEXT("Loaded reflection mode matches the available backend"),
                Post.ReflectionMethod==(PC->GetRayTracingMode()>0 ? EReflectionMethod::Lumen : EReflectionMethod::ScreenSpace));
            if(PC->CanRayTrace())
            {
                ClickExactLabel(TEXT("仅反射"));
                Test->TestTrue(TEXT("Reflection-only uses hit lighting without GI"),
                    Post.ReflectionMethod==EReflectionMethod::Lumen && Post.DynamicGlobalIlluminationMethod==EDynamicGlobalIlluminationMethod::None
                    && Post.LumenRayLightingMode==ELumenRayLightingModeOverride::HitLightingForReflections);
                ClickExactLabel(TEXT("完整"));
                Test->TestTrue(TEXT("Full lighting adds indirect illumination"),
                    Post.ReflectionMethod==EReflectionMethod::Lumen && Post.DynamicGlobalIlluminationMethod==EDynamicGlobalIlluminationMethod::Lumen);
                const auto* Saved=GConfig->FindConfigFile(GGameUserSettingsIni);
                if(Test->TestNotNull(TEXT("Saved game user settings"),Saved))
                {
                    auto* Reloaded=NewObject<UApexPreferences>();
                    Reloaded->LoadRayTracingPreference(*Saved);
                    Test->TestTrue(TEXT("Explicit full lighting survives preference readback"),
                        Reloaded->bRayReflections && Reloaded->bRayLighting);
                }
                PC->SetRayTracingMode(0);
            }
            Test->TestTrue(TEXT("Disabling RT retains screen-space reflections"),
                Post.ReflectionMethod==EReflectionMethod::ScreenSpace && Post.DynamicGlobalIlluminationMethod==EDynamicGlobalIlluminationMethod::None);
            PC->SetSunShadows(false);
            Test->TestTrue(TEXT("Sun shadows toggle separately from reflections"),!Prefs->bSunShadows && PC->GetRayTracingMode()==0);
            ClickExactLabel(TEXT("音频"));return true;
        }
        case 2:
            if(auto Slider=FindWidget(GEngine->GameViewport->GetWindow().ToSharedRef(), TEXT("SSlider"))) ClickWidget(Slider.ToSharedRef(),.36f);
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
    int32 WorkshopStage=-1, SettingsStage=0, RegionStep=-1;
    bool bWorkshopProbeDone = false;
    bool bGarageHovered = false, bGuideCaptured = false;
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
    FConfigFile Profile;
    auto* Loaded=NewObject<UApexPreferences>();
    const FString Section=UApexPreferences::StaticClass()->GetPathName();
    Loaded->LoadRayTracingPreference(Profile);
    TestTrue(TEXT("Fresh profiles prefer full lighting"),Loaded->bRayReflections && Loaded->bRayLighting);
    Profile.SetBool(*Section,TEXT("bRayReflections"),true);
    Loaded->LoadRayTracingPreference(Profile);
    TestTrue(TEXT("Legacy opt-in keeps reflections only"),Loaded->bRayReflections && !Loaded->bRayLighting);
    Profile.SetBool(*Section,TEXT("bRayReflections"),false);
    Loaded->LoadRayTracingPreference(Profile);
    TestTrue(TEXT("Legacy opt-out stays off"),!Loaded->bRayReflections && !Loaded->bRayLighting);
    Profile.SetBool(*Section,TEXT("bRayReflections"),true);
    Profile.SetBool(*Section,TEXT("bRayLighting"),true);
    Loaded->LoadRayTracingPreference(Profile);
    TestTrue(TEXT("Explicit full lighting overrides legacy defaults"),Loaded->bRayReflections && Loaded->bRayLighting);

    int32 ExpectedMode;
    if(FParse::Value(FCommandLine::Get(),TEXT("ApexExpectedRT="),ExpectedMode))
    {
        const auto* Saved=GetDefault<UApexPreferences>();
        TestEqual(TEXT("Persisted lighting preference"),Saved->bRayReflections ? (Saved->bRayLighting ? 2 : 1) : 0,ExpectedMode);
        for(const auto& Context : GEngine->GetWorldContexts())
            if(Context.World() && Context.World()->IsGameWorld())
                if(auto* PC=Cast<AApexPlayerController>(Context.World()->GetFirstPlayerController()))
                {
                    TestEqual(TEXT("Active lighting respects backend support"),PC->GetRayTracingMode(),PC->CanRayTrace() ? ExpectedMode : 0);
                    return true;
                }
        AddError(TEXT("No active Apex player for lighting readback"));
        return false;
    }
    if(!FParse::Param(FCommandLine::Get(),TEXT("ApexSettingsReadback"))) return true;
    const auto* Prefs=GetDefault<UApexPreferences>();
    TestTrue(TEXT("Volume, lighting and binding survive process restart"),Prefs->Mix.Master>.29f &&
        Prefs->Mix.Master<.42f && !Prefs->bSunShadows && Prefs->KeyFor("Throttle")==EKeys::I);
    for(const auto& Context : GEngine->GetWorldContexts())
        if(Context.World() && Context.World()->IsGameWorld())
        {
            auto* PC=Context.World()->GetFirstPlayerController();
            if(auto* ApexPC=Cast<AApexPlayerController>(PC))
                TestTrue(TEXT("Saved opt-out or unavailable hardware uses screen space"),
                    ApexPC->GetRayTracingMode()==0 && (!ApexPC->CanRayTrace() || !Prefs->bRayReflections));
            TestTrue(TEXT("Saved primary binding reaches the new player's input map"),PC && PC->PlayerInput &&
                PC->PlayerInput->AxisMappings.Contains(FInputAxisKeyMapping("Throttle",EKeys::I)) &&
                !PC->PlayerInput->AxisMappings.Contains(FInputAxisKeyMapping("Throttle",EKeys::W)));
        }
    return true;
}
#endif
