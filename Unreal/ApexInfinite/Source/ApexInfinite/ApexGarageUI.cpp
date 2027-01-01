#include "ApexGarageUI.h"
#include "ApexRegions.h"
#include "ApexPreferences.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Types/NavigationMetaData.h"
#include "ApexCar.h"
#include "ApexPlayerController.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Rendering/SlateRenderTransform.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
FSlateFontInfo FontBold(int32 Size) { return FCoreStyle::GetDefaultFontStyle("Bold", Size); }
FSlateFontInfo FontRegular(int32 Size) { return FCoreStyle::GetDefaultFontStyle("Regular", Size); }

// Sits behind the garage controls. Pointer capture keeps a drag alive when
// crossing the selector dock and automatically cancels on focus loss.
class SApexOrbitSurface final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SApexOrbitSurface) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AApexPlayerController>, Controller)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Controller=Args._Controller;
        SetCursor(EMouseCursor::GrabHand);
        ChildSlot[SNew(SSpacer)];
    }
    virtual FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent& E) override
    {
        if(E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
        SetCursor(EMouseCursor::GrabHandClosed);
        return FReply::Handled().CaptureMouse(AsShared());
    }
    virtual FReply OnMouseMove(const FGeometry& G,const FPointerEvent& E) override
    {
        if(!HasMouseCapture()) return FReply::Unhandled();
        const FVector2D Delta=G.AbsoluteToLocal(E.GetScreenSpacePosition())-G.AbsoluteToLocal(E.GetLastScreenSpacePosition());
        const FVector2D Size=G.GetLocalSize();
        if(Controller.IsValid() && Size.X>0. && Size.Y>0. && !Delta.IsNearlyZero())
            Controller->DragShowcase(Delta.X/Size.X,Delta.Y/Size.Y);
        return FReply::Handled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent& E) override
    {
        if(E.GetEffectingButton()!=EKeys::LeftMouseButton || !HasMouseCapture()) return FReply::Unhandled();
        return FReply::Handled().ReleaseMouseCapture();
    }
    virtual void OnMouseCaptureLost(const FCaptureLostEvent& E) override
    {
        SetCursor(EMouseCursor::GrabHand);
        SCompoundWidget::OnMouseCaptureLost(E);
    }
    virtual FReply OnMouseButtonDoubleClick(const FGeometry&,const FPointerEvent& E) override
    {
        if(E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
        if(Controller.IsValid()) Controller->ResetShowcase();
        return FReply::Handled();
    }
private:
    TWeakObjectPtr<AApexPlayerController> Controller;
};

bool IsEditingMenuText(const FKeyEvent& Event)
{
    // SEditableTextBox forwards focus to its inner SEditableText.
    static const FName EditableTextType(TEXT("SEditableText"));
    const auto Focused = FSlateApplication::Get().GetUserFocusedWidget(Event.GetUserIndex());
    return Focused && Focused->GetType() == EditableTextType;
}

const FLinearColor ColTextMain(0.96f, 0.97f, 0.99f, 1.f);
const FLinearColor ColTextSub(0.72f, 0.77f, 0.84f, 0.92f);
const FLinearColor ColTextMuted(0.54f, 0.60f, 0.68f, 0.86f);
const FLinearColor ColAccent(1.0f, 0.56f, 0.14f, 1.f);
const FLinearColor ColDarkInk(0.05f, 0.06f, 0.08f, 1.f);

constexpr float CarTabW = 150.f;
constexpr float CarTabH = 38.f;
constexpr float CarTabGap = 4.f;
constexpr int32 CarTabCount = ApexTune::CarCount;
constexpr int32 CarColumns = 4;
FVector2f CarCell(int32 Index)
{
    return FVector2f(float(Index % CarColumns),float(Index / CarColumns));
}

constexpr float SwatchSlotSize = 30.f;
constexpr float SwatchDotSize = 20.f;
constexpr float SwatchSlotGap = 6.f;

TSharedRef<STextBlock> MakeLabel(const FString& Text, const FSlateFontInfo& Font, FLinearColor Color)
{
    return SNew(STextBlock).Text(FText::FromString(Text)).Font(Font).ColorAndOpacity(Color);
}

// An unset dimension lets the box stretch along that axis.
TSharedRef<SBox> MakeBar(const FSlateBrush* Brush, FOptionalSize Width, FOptionalSize Height)
{
    return SNew(SBox).WidthOverride(Width).HeightOverride(Height)
        [ SNew(SBorder).BorderImage(Brush) ];
}

TSharedRef<SHorizontalBox> MakeAccentHeading(const FSlateBrush* Brush, float BarWidth, TSharedRef<SWidget> Title)
{
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 10.f, 0.f)
        [ MakeBar(Brush, BarWidth, 3.f) ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ Title ];
}

template <typename ActionType>
FOnClicked ControllerClick(TWeakObjectPtr<AApexPlayerController> Controller, ActionType Action)
{
    return FOnClicked::CreateLambda([Controller, Action]
    {
        if (AApexPlayerController* PC = Controller.Get())
        {
            Action(*PC);
        }
        return FReply::Handled();
    });
}

TSharedRef<SButton> MakeTextButton(const FButtonStyle* Style, const TCHAR* Label, FOnClicked Click,
    int32 FontSize = 11, FLinearColor Color = ColTextMain)
{
    return SNew(SButton).ButtonStyle(Style).OnClicked(Click)
        [ MakeLabel(Label, FontBold(FontSize), Color) ];
}

FOnClicked ModalClick(TWeakObjectPtr<AApexPlayerController> Controller, EApexMenuModal Modal)
{
    return ControllerClick(Controller, [Modal](AApexPlayerController& PC) { PC.SetActiveModal(Modal); });
}
}

TSharedRef<SButton> SApexMenuOverlay::TuneButton(const TCHAR* Label,
    TFunction<void(AApexPlayerController&)> Action, bool bPrimary)
{
    return MakeTextButton(bPrimary ? PrimaryCtaStyle.Get() : PillButtonStyle.Get(), Label,
        ControllerClick(Controller, MoveTemp(Action)), 11, bPrimary ? ColDarkInk : ColTextMain);
}

TWeakPtr<SApexMenuOverlay> SApexMenuOverlay::ActiveOverlay;

TSharedPtr<SApexMenuOverlay> SApexMenuOverlay::GetActiveInstance()
{
    return ActiveOverlay.Pin();
}

int32 SApexMenuOverlay::GetVisibleSwatchCount() const
{
    int32 Count = 0;
    for (int32 i = 0; i < 6; ++i)
    {
        if (SwatchSlotWidgets[i].IsValid() && SwatchSlotWidgets[i]->GetVisibility().IsVisible() && SwatchDotWidgets[i].IsValid())
        {
            const FVector2f Size(SwatchDotWidgets[i]->GetTickSpaceGeometry().GetAbsoluteSize());
            if (Size.X > 1.f && Size.Y > 1.f)
            {
                ++Count;
            }
        }
    }
    return Count;
}

bool SApexMenuOverlay::GetSwatchCenterDelta(int32 SwatchIndex, FVector2f& OutDeltaPx) const
{
    if (SwatchIndex < 0 || SwatchIndex >= 6) return false;
    if (!SwatchSlotWidgets[SwatchIndex].IsValid() || !SwatchSlotWidgets[SwatchIndex]->GetVisibility().IsVisible()) return false;
    if (!SwatchRingWidgets[SwatchIndex].IsValid() || !SwatchDotWidgets[SwatchIndex].IsValid()) return false;

    const FGeometry& RingGeo = SwatchRingWidgets[SwatchIndex]->GetTickSpaceGeometry();
    const FGeometry& DotGeo = SwatchDotWidgets[SwatchIndex]->GetTickSpaceGeometry();
    const FVector2f RingSize(RingGeo.GetAbsoluteSize());
    const FVector2f DotSize(DotGeo.GetAbsoluteSize());
    if (RingSize.X < 1.f || RingSize.Y < 1.f || DotSize.X < 1.f || DotSize.Y < 1.f) return false;

    const FVector2f RingCenter(RingGeo.GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
    const FVector2f DotCenter(DotGeo.GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
    OutDeltaPx = RingCenter - DotCenter;
    return true;
}

bool SApexMenuOverlay::GetCarHighlightCenterDelta(int32 CarIndex, FVector2f& OutDeltaPx) const
{
    if (CarIndex < 0 || CarIndex >= CarTabCount) return false;
    if (!CarGlideHighlight.IsValid() || !CarTabWidgets[CarIndex].IsValid()) return false;

    const FGeometry& HighlightGeo = CarGlideHighlight->GetTickSpaceGeometry();
    const FGeometry& TabGeo = CarTabWidgets[CarIndex]->GetTickSpaceGeometry();
    const FVector2f HighlightSize(HighlightGeo.GetAbsoluteSize());
    const FVector2f TabSize(TabGeo.GetAbsoluteSize());
    if (HighlightSize.X < 1.f || HighlightSize.Y < 1.f || TabSize.X < 1.f || TabSize.Y < 1.f) return false;

    const FVector2f HighlightCenter(HighlightGeo.GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
    const FVector2f TabCenter(TabGeo.GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
    OutDeltaPx = HighlightCenter - TabCenter;
    return true;
}

bool SApexMenuOverlay::GetPausePanelBounds(FVector2f& OutLocalPos, FVector2f& OutSize) const
{
    if (!PauseLayerRoot.IsValid() || !PauseLayerRoot->GetVisibility().IsVisible()) return false;
    if (!PauseRailPanel.IsValid() || !PauseRailPanel->GetVisibility().IsVisible()) return false;
    const FGeometry& RootGeo = GetTickSpaceGeometry();
    const FGeometry& PanelGeo = PauseRailPanel->GetTickSpaceGeometry();
    const FVector2f AbsSize(PanelGeo.GetAbsoluteSize());
    if (AbsSize.X < 1.f || AbsSize.Y < 1.f) return false;

    OutLocalPos = FVector2f(RootGeo.AbsoluteToLocal(PanelGeo.GetAbsolutePosition()));
    OutSize = FVector2f(PanelGeo.GetLocalSize());
    return true;
}

bool SApexMenuOverlay::ArePauseControlsReady() const
{
    if (!PauseLayerRoot.IsValid() || !PauseLayerRoot->GetVisibility().IsVisible()) return false;
    const TSharedPtr<SWidget> Buttons[] = {
        PauseContinueButton,
        PauseGarageButton,
        PauseSettingsButton,
        PauseHelpButton,
        PauseMuteButton,
    };
    for (const TSharedPtr<SWidget>& Btn : Buttons)
    {
        if (!Btn.IsValid() || !Btn->GetVisibility().IsVisible()) return false;
        const FVector2f Size(Btn->GetTickSpaceGeometry().GetAbsoluteSize());
        if (Size.X < 36.f || Size.Y < 24.f) return false;
    }
    return true;
}

namespace
{
struct FButtonColors
{
    FLinearColor Fill;
    FLinearColor Outline;
    float OutlineWidth;
};

TSharedRef<FButtonStyle> MakeRoundedButtonStyle(float Radius, FMargin Padding, FMargin PressedPadding,
    FButtonColors Normal, FButtonColors Hovered, FButtonColors Pressed)
{
    const auto Brush = [Radius](FButtonColors Colors)
    {
        return FSlateRoundedBoxBrush(Colors.Fill, Radius, Colors.Outline, Colors.OutlineWidth);
    };
    const auto Style = MakeShared<FButtonStyle>();
    Style->SetNormal(Brush(Normal)).SetHovered(Brush(Hovered)).SetPressed(Brush(Pressed));
    Style->SetNormalPadding(Padding).SetPressedPadding(PressedPadding);
    return Style;
}
}

void SApexMenuOverlay::InitStyles()
{
    GlassCardBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(0.024f, 0.032f, 0.048f, 0.88f), 14.f,
        FLinearColor(1.f, 1.f, 1.f, 0.16f), 1.1f);

    // Liquid glass floating garage dock with crisp specular rim
    DockBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(0.035f, 0.046f, 0.070f, 0.66f), 28.f,
        FLinearColor(1.f, 1.f, 1.f, 0.24f), 1.3f);

    // Recessed frosted capsule track behind the gliding liquid glass car highlight
    TrackBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(0.012f, 0.016f, 0.028f, 0.54f), 20.f,
        FLinearColor(1.f, 1.f, 1.f, 0.11f), 1.0f);

    // Gliding liquid glass capsule highlight (luminous frosted fill + specular rim)
    LiquidHighlightBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(1.f, 1.f, 1.f, 0.20f), 16.f,
        FLinearColor(1.f, 0.92f, 0.80f, 0.72f), 1.5f);

    // Subtle top specular sheen bar inside the liquid glass capsule
    LiquidSpecBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(1.f, 1.f, 1.f, 0.28f), 2.f);

    ScrimBrush = MakeShared<FSlateColorBrush>(FLinearColor(0.012f, 0.016f, 0.026f, 0.56f));

    // Refined asymmetric Pause architectural sidebar materials
    PauseVignetteBrush = MakeShared<FSlateColorBrush>(FLinearColor(0.008f, 0.012f, 0.020f, 0.28f));
    PauseRailBrush = MakeShared<FSlateColorBrush>(FLinearColor(0.018f, 0.024f, 0.036f, 0.90f));
    PauseRailEdgeBrush = MakeShared<FSlateColorBrush>(FLinearColor(1.f, 1.f, 1.f, 0.16f));
    PauseTelemetryBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(1.f, 1.f, 1.f, 0.045f), 8.f,
        FLinearColor(1.f, 1.f, 1.f, 0.10f), 1.f);

    AccentBarBrush = MakeShared<FSlateRoundedBoxBrush>(ColAccent, 2.f);
    DividerBrush = MakeShared<FSlateColorBrush>(FLinearColor(1.f, 1.f, 1.f, 0.11f));

    SwatchCircleBrush = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::White, SwatchDotSize * 0.5f);
    SwatchRingActiveBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(1.f, 1.f, 1.f, 0.12f), SwatchSlotSize * 0.5f,
        FLinearColor(1.f, 1.f, 1.f, 0.96f), 2.2f);
    SwatchRingIdleBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(0.f, 0.f, 0.f, 0.f), SwatchSlotSize * 0.5f,
        FLinearColor(1.f, 1.f, 1.f, 0.18f), 1.f);

    KeyCapBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(0.09f, 0.12f, 0.17f, 0.92f), 5.f,
        FLinearColor(1.f, 1.f, 1.f, 0.20f), 1.f);
    KeyCapDarkBrush = MakeShared<FSlateRoundedBoxBrush>(
        FLinearColor(0.05f, 0.06f, 0.09f, 0.16f), 4.f,
        FLinearColor(0.05f, 0.06f, 0.09f, 0.30f), 1.f);

    PillButtonStyle = MakeRoundedButtonStyle(18.f, FMargin(14.f, 8.f), FMargin(14.f, 9.f, 14.f, 7.f),
        { { 0.045f, 0.058f, 0.084f, 0.68f }, { 1.f, 1.f, 1.f, 0.18f }, 1.1f },
        { { 0.11f, 0.14f, 0.20f, 0.86f }, { 1.f, 1.f, 1.f, 0.40f }, 1.2f },
        { { 0.07f, 0.09f, 0.13f, 0.94f }, { 1.f, 0.58f, 0.16f, 0.70f }, 1.2f });

    ActivePillButtonStyle = MakeRoundedButtonStyle(18.f, FMargin(14.f, 8.f), FMargin(14.f, 9.f, 14.f, 7.f),
        { { 1.f, 1.f, 1.f, 0.20f }, { 1.f, 0.88f, 0.72f, 0.78f }, 1.4f },
        { { 1.f, 1.f, 1.f, 0.28f }, { 1.f, 0.92f, 0.80f, 0.92f }, 1.5f },
        { { 1.f, 1.f, 1.f, 0.24f }, { 1.f, 0.78f, 0.52f, 0.95f }, 1.4f });

    MutedPillButtonStyle = MakeRoundedButtonStyle(18.f, FMargin(14.f, 8.f), FMargin(14.f, 9.f, 14.f, 7.f),
        { { 0.68f, 0.12f, 0.14f, 0.40f }, { 0.98f, 0.34f, 0.34f, 0.85f }, 1.4f },
        { { 0.76f, 0.16f, 0.18f, 0.50f }, { 1.f, 0.42f, 0.42f, 0.95f }, 1.4f },
        { { 0.58f, 0.10f, 0.12f, 0.54f }, { 0.98f, 0.34f, 0.34f, 0.95f }, 1.4f });

    PrimaryCtaStyle = MakeRoundedButtonStyle(20.f, FMargin(24.f, 10.f), FMargin(24.f, 11.f, 24.f, 9.f),
        { { 0.97f, 0.98f, 1.0f, 0.95f }, { 1.f, 1.f, 1.f, 1.f }, 1.f },
        { { 1.0f, 0.74f, 0.30f, 1.0f }, { 1.f, 0.86f, 0.56f, 1.f }, 1.2f },
        { { 0.94f, 0.52f, 0.12f, 1.0f }, { 1.f, 0.70f, 0.34f, 1.f }, 1.2f });

    // Refined sharp-cornered editorial Pause action rows (clearly distinct from old centered gray pills)
    PausePrimaryRowStyle = MakeRoundedButtonStyle(8.f, FMargin(0.f), FMargin(0.f),
        { { 0.96f, 0.97f, 0.99f, 0.97f }, { 1.f, 1.f, 1.f, 1.f }, 1.f },
        { { 1.0f, 0.78f, 0.36f, 1.0f }, { 1.f, 0.88f, 0.62f, 1.f }, 1.2f },
        { { 0.95f, 0.56f, 0.16f, 1.0f }, { 1.f, 0.72f, 0.36f, 1.f }, 1.2f });

    PauseSecondaryRowStyle = MakeRoundedButtonStyle(8.f, FMargin(0.f), FMargin(0.f),
        { { 1.f, 1.f, 1.f, 0.055f }, { 1.f, 1.f, 1.f, 0.18f }, 1.1f },
        { { 1.f, 1.f, 1.f, 0.12f }, { 1.f, 0.62f, 0.18f, 0.72f }, 1.3f },
        { { 1.f, 0.56f, 0.14f, 0.20f }, { 1.f, 0.62f, 0.18f, 0.92f }, 1.3f });

    PauseUtilityRowStyle = MakeRoundedButtonStyle(7.f, FMargin(10.f, 10.f), FMargin(10.f, 11.f, 10.f, 9.f),
        { { 1.f, 1.f, 1.f, 0.035f }, { 1.f, 1.f, 1.f, 0.12f }, 1.f },
        { { 1.f, 1.f, 1.f, 0.10f }, { 1.f, 1.f, 1.f, 0.34f }, 1.1f },
        { { 1.f, 0.56f, 0.14f, 0.18f }, { 1.f, 0.58f, 0.16f, 0.65f }, 1.1f });

    PauseMutedRowStyle = MakeRoundedButtonStyle(7.f, FMargin(10.f, 10.f), FMargin(10.f, 11.f, 10.f, 9.f),
        { { 0.72f, 0.14f, 0.14f, 0.34f }, { 0.98f, 0.36f, 0.32f, 0.78f }, 1.2f },
        { { 0.80f, 0.18f, 0.18f, 0.44f }, { 1.f, 0.44f, 0.40f, 0.92f }, 1.2f },
        { { 0.62f, 0.12f, 0.12f, 0.48f }, { 0.98f, 0.36f, 0.32f, 0.92f }, 1.2f });

    SwatchButtonStyle = MakeShared<FButtonStyle>();
    SwatchButtonStyle->SetNormal(FSlateNoResource());
    SwatchButtonStyle->SetHovered(FSlateNoResource());
    SwatchButtonStyle->SetPressed(FSlateNoResource());
    SwatchButtonStyle->SetNormalPadding(FMargin(0.f));
    SwatchButtonStyle->SetPressedPadding(FMargin(0.f));
}

void SApexMenuOverlay::Construct(const FArguments& InArgs)
{
    Controller = InArgs._Controller;
    InitStyles();

    SetVisibility(TAttribute<EVisibility>::CreateLambda([this]()
    {
        if (const AApexPlayerController* PC = Controller.Get())
        {
            return (PC->GetPlayState() == EApexPlayState::Driving)
                ? EVisibility::Collapsed
                : EVisibility::SelfHitTestInvisible;
        }
        return EVisibility::Collapsed;
    }));

    ChildSlot
    [
        SNew(SOverlay)
        + SOverlay::Slot() [ BuildGarageLayer() ]
        + SOverlay::Slot() [ BuildHoverKeyGuide() ]
        + SOverlay::Slot() [ BuildPauseLayer() ]
        + SOverlay::Slot() [ BuildHelpModal() ]
        + SOverlay::Slot() [ BuildSettingsModal() ]
        + SOverlay::Slot() [ BuildTuneEditor(true) ]
        + SOverlay::Slot() [ BuildTuneEditor(false) ]
        + SOverlay::Slot() [ BuildTunePrompt() ]
    ];

    // Keep keyboard and gamepad navigation inside the visible menu.
    const auto Navigation = MakeShared<FNavigationMetaData>();
    for (const auto Direction : { EUINavigation::Next, EUINavigation::Previous, EUINavigation::Left,
        EUINavigation::Right, EUINavigation::Up, EUINavigation::Down })
    {
        Navigation->SetNavigationWrap(Direction);
    }
    AddMetadata(Navigation);
    ActiveOverlay = StaticCastSharedRef<SApexMenuOverlay>(AsShared());
}

void SApexMenuOverlay::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
    SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

    const AApexPlayerController* PC = Controller.Get();
    if (!PC) return;

    const EApexMenuModal Modal = PC->GetActiveModal();
    const bool bPrompt = PC->IsTunePromptOpen();
    if (Modal != LastFocusModal || bPrompt != bLastPromptOpen)
    {
        LastFocusModal = Modal;
        bLastPromptOpen = bPrompt;
        if (PC->GetPlayState() != EApexPlayState::Driving)
        {
            TSharedRef<SWidget> Target = bPrompt ? PromptCancelButton.ToSharedRef() : AsShared();
            FSlateApplication::Get().SetKeyboardFocus(Target, EFocusCause::SetDirectly);
        }
    }

    const float Dt = FMath::Clamp(InDeltaTime, 0.f, 0.05f);
    if(PC->GetActiveModal()!=EApexMenuModal::Settings)
    {
        ListeningFor=NAME_None;
        BindingMessage.Reset();
    }
    const int32 TargetCar = FMath::Clamp(PC->GetSelectedCarIndex(), 0, CarTabCount - 1);

    if (!bGlideInitialized)
    {
        bGlideInitialized = true;
        CarGlidePos = CarCell(TargetCar);
        CarGlideVel = FVector2f::ZeroVector;
    }
    else
    {
        // Critically-damped spring glide for the liquid glass vehicle selector capsule
        const FVector2f CarDiff = CarCell(TargetCar) - CarGlidePos;
        const FVector2f CarAccel = CarDiff * 240.f - CarGlideVel * 26.f;
        CarGlideVel += CarAccel * Dt;
        CarGlidePos += CarGlideVel * Dt;
        if (CarDiff.Size() < 0.002f && CarGlideVel.Size() < 0.01f)
        {
            CarGlidePos = CarCell(TargetCar);
            CarGlideVel = FVector2f::ZeroVector;
        }
    }

    if (CarGlideHighlight.IsValid())
    {
        // Each row has fixed-size cells. Work in local Slate units at any DPI.
        const FVector2f Offset(CarGlidePos.X * (CarTabW + CarTabGap), CarGlidePos.Y * (CarTabH + CarTabGap));
        const float Speed = CarGlideVel.Size();
        const float StretchX = 1.f + FMath::Min(0.18f, Speed * 0.022f);
        const float StretchY = 1.f - FMath::Min(0.06f, Speed * 0.007f);
        CarGlideHighlight->SetRenderTransform(
            TOptional<FSlateRenderTransform>(FSlateRenderTransform(FScale2f(StretchX, StretchY), Offset)));
    }

    // Compact hover key guide with automatic dismissal (grace timer on leave + max dwell auto-dismiss)
    const bool bCanHover = (PC->GetPlayState() == EApexPlayState::Garage) && (PC->GetActiveModal() == EApexMenuModal::None);
    const bool bOverHelpBtn = GarageHelpButton.IsValid() && GarageHelpButton->IsHovered();
    const bool bOverGuide = HoverGuideBox.IsValid() && HoverGuideBox->IsHovered();
    const bool bPointerOnHelp = bCanHover && (bOverHelpBtn || bOverGuide);

    if (!bCanHover)
    {
        bHoverGuideOpen = false;
        bHoverAutoDismissed = false;
        HoverGraceTimer = 0.f;
        HoverStayTimer = 0.f;
    }
    else if (bPointerOnHelp)
    {
        HoverGraceTimer = 0.f;
        if (!bHoverAutoDismissed)
        {
            bHoverGuideOpen = true;
            HoverStayTimer += Dt;
            if (HoverStayTimer >= 7.5f)
            {
                bHoverGuideOpen = false;
                bHoverAutoDismissed = true;
            }
        }
    }
    else
    {
        bHoverAutoDismissed = false;
        HoverStayTimer = 0.f;
        if (bHoverGuideOpen)
        {
            HoverGraceTimer += Dt;
            if (HoverGraceTimer >= 0.35f)
            {
                bHoverGuideOpen = false;
                HoverGraceTimer = 0.f;
            }
        }
    }

    const float TargetAlpha = bHoverGuideOpen ? 1.f : 0.f;
    HoverGuideAlpha = FMath::FInterpTo(HoverGuideAlpha, TargetAlpha, Dt, 10.f);
    if (HoverGuideAlpha < 0.005f) HoverGuideAlpha = 0.f;
    if (HoverGuideBox.IsValid())
    {
        HoverGuideBox->SetRenderOpacity(HoverGuideAlpha);
    }
}

FReply SApexMenuOverlay::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
    // The field already handled text editing and navigation. Consume leftover
    // keys here so a rebound pause or mute shortcut cannot reach the game.
    if (IsEditingMenuText(InKeyEvent)) return FReply::Handled();
    AApexPlayerController* PC = Controller.Get();
    if (!PC) return FReply::Unhandled();

    const FKey Key = InKeyEvent.GetKey();
    const auto* Prefs=GetDefault<UApexPreferences>();
    if (Key==Prefs->KeyFor("ToggleMute"))
    {
        PC->ToggleMute();
        return FReply::Handled();
    }
    const EApexMenuModal Modal = PC->GetActiveModal();
    if (PC->IsTunePromptOpen() || Modal == EApexMenuModal::Workshop || Modal == EApexMenuModal::PreDrive)
    {
        if (!PC->IsTunePromptOpen() && Modal == EApexMenuModal::PreDrive && HasKeyboardFocus()
            && Key == EKeys::Enter && !InKeyEvent.IsRepeat())
        {
            PC->ConfirmDrive();
        }
        const FReply Navigation = SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
        return Navigation.IsEventHandled() ? Navigation : FReply::Handled();
    }
    if (Key == EKeys::Escape || Key==Prefs->KeyFor("PauseMenu"))
    {
        PC->HandlePauseOrBack();
        return FReply::Handled();
    }
    if (Key == EKeys::Virtual_Gamepad_Accept.GetVirtualKey()
        && PC->GetPlayState() == EApexPlayState::Garage
        && PC->GetActiveModal() == EApexMenuModal::None)
    {
        if (!InKeyEvent.IsRepeat()) PC->RequestDrive();
        return FReply::Handled();
    }
    return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

FReply SApexMenuOverlay::OnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Event)
{
    if (IsEditingMenuText(Event)) return FReply::Unhandled();
    auto* PC=Controller.Get();
    if (PC)
    {
        const FKey Key = Event.GetKey();
        const bool bAccept = Key == EKeys::Enter || Key == EKeys::Virtual_Gamepad_Accept.GetVirtualKey();
        const bool bBack = Key == EKeys::Escape || Key == EKeys::Virtual_Gamepad_Back.GetVirtualKey()
            || Key == GetDefault<UApexPreferences>()->KeyFor("PauseMenu");
        const bool bEditor = PC->GetActiveModal() == EApexMenuModal::Workshop || PC->GetActiveModal() == EApexMenuModal::PreDrive;
        if ((PC->IsTunePromptOpen() || bEditor) && bBack)
        {
            if (Event.IsRepeat()) return FReply::Handled();
            if (PC->IsTunePromptOpen()) PC->ResolveTunePrompt(2);
            else PC->CloseTuneEditor();
            return FReply::Handled().SetUserFocus(SharedThis(this));
        }
        const bool bGarage = PC->GetPlayState() == EApexPlayState::Garage
            && PC->GetActiveModal() == EApexMenuModal::None && !PC->IsTunePromptOpen();
        if (bGarage && !Event.IsControlDown() && !Event.IsAltDown() && !Event.IsCommandDown())
        {
            int32 Step = 0;
            if (Key == EKeys::A || Key == EKeys::Left) Step = -1;
            else if (Key == EKeys::D || Key == EKeys::Right) Step = 1;
            else if (Key == EKeys::W || Key == EKeys::Up) Step = -CarColumns;
            else if (Key == EKeys::S || Key == EKeys::Down) Step = CarColumns;
            if (Step != 0)
            {
                if (!Event.IsRepeat())
                {
                    const int32 Next = (PC->GetSelectedCarIndex() + Step + CarTabCount) % CarTabCount;
                    PC->SelectCar(Next);
                }
                return FReply::Handled().SetUserFocus(SharedThis(this));
            }
        }
        if (Key == EKeys::Enter && bGarage)
        {
            if (!Event.IsRepeat()) PC->RequestDrive();
            return FReply::Handled().SetUserFocus(SharedThis(this));
        }
        if (bAccept && (bEditor || PC->IsTunePromptOpen())
            && (PC->GetActiveModal() != LastFocusModal || PC->IsTunePromptOpen() != bLastPromptOpen))
        {
            // A click changed panels before the next focus update.
            return FReply::Handled();
        }
        if (Event.IsRepeat() && (bAccept || (bBack && ListeningFor.IsNone()))) return FReply::Handled();
    }
    if(!PC || PC->GetActiveModal()!=EApexMenuModal::Settings || ListeningFor.IsNone())
        return SCompoundWidget::OnPreviewKeyDown(Geometry,Event);
    if(Event.IsRepeat()) return FReply::Handled();
    if(Event.GetKey()==EKeys::Escape && ListeningFor!=TEXT("PauseMenu"))
    {
        ListeningFor=NAME_None;
        BindingMessage.Reset();
        return FReply::Handled();
    }
    auto* Prefs=GetMutableDefault<UApexPreferences>();
    if(Prefs->AssignKey(ListeningFor,Event.GetKey(),BindingMessage))
    {
        ListeningFor=NAME_None;
        BindingMessage.Reset();
        PC->ApplyKeyBindings();
        Prefs->SaveConfig();
    }
    return FReply::Handled();
}

TSharedRef<SWidget> SApexMenuOverlay::BuildCarSelector()
{
    TSharedRef<SVerticalBox> CarRows = SNew(SVerticalBox);
    TSharedPtr<SHorizontalBox> CarButtonsRow;
    for (int32 Idx = 0; Idx < CarTabCount; ++Idx)
    {
        if (Idx % CarColumns == 0)
        {
            CarRows->AddSlot().AutoHeight().Padding(0.f, Idx ? CarTabGap : 0.f, 0.f, 0.f)
            [ SAssignNew(CarButtonsRow, SHorizontalBox) ];
        }
        CarButtonsRow->AddSlot().AutoWidth()
        .Padding(Idx % CarColumns == 0 ? 0.f : CarTabGap, 0.f, 0.f, 0.f)
        [
            SAssignNew(CarTabWidgets[Idx], SBox)
            .WidthOverride(CarTabW)
            .HeightOverride(CarTabH)
            [
                SNew(SButton)
                .ButtonStyle(SwatchButtonStyle.Get())
                .ContentPadding(FMargin(0.f))
                .HAlign(HAlign_Center)
                .VAlign(VAlign_Center)
                .OnClicked(ControllerClick(Controller, [Idx](AApexPlayerController& PC) { PC.SelectCar(Idx); }))
                [
                    SNew(STextBlock)
                    .Text_Lambda([this, Idx]()
                    {
                        const AApexPlayerController* PC = Controller.Get();
                        if (!PC || !PC->GetCatalog().IsValidIndex(Idx)) return FText::GetEmpty();
                        const FApexCarInfo& Car = PC->GetCatalog()[Idx];
                        return FText::Format(FText::FromString(TEXT("{0}\n{1}")), Car.Brand, Car.Model);
                    })
                    .WrapTextAt(CarTabW - 8.f)
                    .Justification(ETextJustify::Center)
                    .Font(FontBold(9))
                    .ColorAndOpacity_Lambda([this, Idx]() -> FSlateColor
                    {
                        const float Dist = (CarGlidePos - CarCell(Idx)).Size();
                        const float Weight = 1.f - FMath::Clamp(Dist, 0.f, 1.f);
                        return FSlateColor(FMath::Lerp(ColTextSub, ColTextMain, Weight));
                    })
                ]
            ]
        ];
    }

    return SNew(SBorder)
        .BorderImage(TrackBrush.Get())
        .Padding(FMargin(3.f))
        [
            SAssignNew(CarTrackOverlay, SOverlay)
            // Gliding Liquid Glass highlight capsule
            + SOverlay::Slot()
            .HAlign(HAlign_Left)
            .VAlign(VAlign_Top)
            [
                SAssignNew(CarGlideHighlight, SBox)
                .WidthOverride(CarTabW)
                .HeightOverride(CarTabH)
                .RenderTransformPivot(FVector2D(0.5, 0.5))
                [
                    SNew(SBorder)
                    .BorderImage(LiquidHighlightBrush.Get())
                    .Padding(FMargin(14.f, 3.f, 14.f, 0.f))
                    .HAlign(HAlign_Fill)
                    .VAlign(VAlign_Top)
                    [
                        MakeBar(LiquidSpecBrush.Get(), FOptionalSize(), 2.f)
                    ]
                ]
            ]
            // Clickable car labels on top of gliding glass highlight
            + SOverlay::Slot()
            .HAlign(HAlign_Left)
            .VAlign(VAlign_Center)
            [
                CarRows
            ]
        ];

}

TSharedRef<SWidget> SApexMenuOverlay::BuildPaintSwatches()
{
    // The ring and paint dot share the same centered overlay at every DPI scale.
    TSharedRef<SHorizontalBox> SwatchButtonsRow = SNew(SHorizontalBox);
    for (int32 SwatchIdx = 0; SwatchIdx < 6; ++SwatchIdx)
    {
        SwatchButtonsRow->AddSlot()
        .AutoWidth()
        .VAlign(VAlign_Center)
        .Padding(SwatchIdx == 0 ? FMargin(0.f) : FMargin(SwatchSlotGap, 0.f, 0.f, 0.f))
        [
            SAssignNew(SwatchSlotWidgets[SwatchIdx], SBox)
            .WidthOverride(SwatchSlotSize)
            .HeightOverride(SwatchSlotSize)
            .Visibility_Lambda([this, SwatchIdx]()
            {
                if (const AApexPlayerController* PC = Controller.Get())
                {
                    return PC->GetActiveCarInfo().Paints.IsValidIndex(SwatchIdx)
                        ? EVisibility::Visible
                        : EVisibility::Collapsed;
                }
                return EVisibility::Collapsed;
            })
            [
                SNew(SButton)
                .ButtonStyle(SwatchButtonStyle.Get())
                .ContentPadding(FMargin(0.f))
                .HAlign(HAlign_Center)
                .VAlign(VAlign_Center)
                .ToolTipText_Lambda([this, SwatchIdx]()
                {
                    if (const AApexPlayerController* PC = Controller.Get())
                    {
                        const FApexCarInfo& Info = PC->GetActiveCarInfo();
                        if (Info.Paints.IsValidIndex(SwatchIdx))
                        {
                            return Info.Paints[SwatchIdx].Name;
                        }
                    }
                    return FText::GetEmpty();
                })
                .OnClicked(ControllerClick(Controller, [SwatchIdx](AApexPlayerController& PC) { PC.SelectPaint(SwatchIdx); }))
                [
                    SNew(SOverlay)
                    // Concentric selection ring (selected outline vs subtle idle outline)
                    + SOverlay::Slot()
                    .HAlign(HAlign_Center)
                    .VAlign(VAlign_Center)
                    [
                        SAssignNew(SwatchRingWidgets[SwatchIdx], SBox)
                        .WidthOverride(SwatchSlotSize)
                        .HeightOverride(SwatchSlotSize)
                        [
                            SNew(SBorder)
                            .Padding(0.f)
                            .BorderImage_Lambda([this, SwatchIdx]() -> const FSlateBrush*
                            {
                                if (const AApexPlayerController* PC = Controller.Get())
                                {
                                    const bool bSelected = PC->GetSelectedPaintIndex(PC->GetSelectedCarIndex()) == SwatchIdx;
                                    return bSelected ? SwatchRingActiveBrush.Get() : SwatchRingIdleBrush.Get();
                                }
                                return SwatchRingIdleBrush.Get();
                            })
                        ]
                    ]
                    // Concentric circular paint dot
                    + SOverlay::Slot()
                    .HAlign(HAlign_Center)
                    .VAlign(VAlign_Center)
                    [
                        SAssignNew(SwatchDotWidgets[SwatchIdx], SBox)
                        .WidthOverride(SwatchDotSize)
                        .HeightOverride(SwatchDotSize)
                        [
                            SNew(SBorder)
                            .Padding(0.f)
                            .BorderImage(SwatchCircleBrush.Get())
                            .BorderBackgroundColor_Lambda([this, SwatchIdx]() -> FSlateColor
                            {
                                if (const AApexPlayerController* PC = Controller.Get())
                                {
                                    const FApexCarInfo& Info = PC->GetActiveCarInfo();
                                    if (Info.Paints.IsValidIndex(SwatchIdx))
                                    {
                                        return FSlateColor(Info.Paints[SwatchIdx].DisplayColor);
                                    }
                                }
                                return FSlateColor(FLinearColor::White);
                            })
                        ]
                    ]
                ]
            ]
        ];
    }
    return SwatchButtonsRow;
}

TSharedRef<SButton> SApexMenuOverlay::MakeMuteButton(bool bPauseRail)
{
    const FButtonStyle* Idle = bPauseRail ? PauseUtilityRowStyle.Get() : PillButtonStyle.Get();
    const FButtonStyle* Muted = bPauseRail ? PauseMutedRowStyle.Get() : MutedPillButtonStyle.Get();
    return SNew(SButton).ButtonStyle(SwatchButtonStyle.Get()).ContentPadding(FMargin(0.f))
        .OnClicked(ControllerClick(Controller, [](AApexPlayerController& PC) { PC.ToggleMute(); }))
        [
            SNew(SBorder).Padding(bPauseRail ? FMargin(10.f) : FMargin(14.f, 8.f))
            .HAlign(bPauseRail ? HAlign_Center : HAlign_Fill)
            .VAlign(bPauseRail ? VAlign_Center : VAlign_Fill)
            .BorderImage_Lambda([this, Idle, Muted]() -> const FSlateBrush*
            {
                const AApexPlayerController* PC = Controller.Get();
                return (PC && PC->IsAudioMuted()) ? &Muted->Normal : &Idle->Normal;
            })
            [
                SNew(STextBlock).Font(FontBold(11)).ColorAndOpacity(ColTextMain)
                .Text_Lambda([this]
                {
                    const AApexPlayerController* PC = Controller.Get();
                    return FText::FromString((PC && PC->IsAudioMuted()) ? TEXT("已静音") : TEXT("静音"));
                })
            ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildRegionSelector(bool bPauseRail)
{
    const auto Row = SNew(SHorizontalBox);
    for (int32 I = 0; I < ApexRegions::Count; ++I)
    {
        const auto IsCurrent = [this, I]
        {
            return Controller.IsValid() && Controller->GetCurrentRegionIndex() == I;
        };
        const FString Distance = FString::Printf(TEXT("%.2f km"), AApexPlayerController::RegionEntryCm(I) * .00001);
        Row->AddSlot().FillWidth(1.f).Padding(I ? 4.f : 0.f, 0.f, 0.f, 0.f)
        [
            SNew(SButton).ButtonStyle(PauseSecondaryRowStyle.Get())
            .HAlign(HAlign_Fill).VAlign(VAlign_Fill)
            .OnClicked(ControllerClick(Controller, [I](AApexPlayerController& PC) { PC.SelectRegion(I); }))
            [
                SNew(SBorder).HAlign(HAlign_Center).VAlign(VAlign_Center)
                .BorderImage_Lambda([this, IsCurrent]() -> const FSlateBrush*
                {
                    return IsCurrent() ? &PausePrimaryRowStyle->Normal : &SwatchButtonStyle->Normal;
                })
                .Padding(FMargin(2.f, 6.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                    [
                        SNew(STextBlock).Font(FontBold(bPauseRail ? 10 : 11))
                        .Text(FText::FromString(ApexRegions::Name(I)))
                        .ColorAndOpacity_Lambda([IsCurrent] { return FSlateColor(IsCurrent() ? ColDarkInk : ColTextMain); })
                    ]
                    + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 2.f, 0.f, 0.f)
                    [
                        SNew(STextBlock).Font(FontRegular(9)).Text(FText::FromString(Distance))
                        .ColorAndOpacity_Lambda([IsCurrent] { return FSlateColor(IsCurrent() ? ColDarkInk : ColTextSub); })
                    ]
                ]
            ]
        ];
    }
    return Row;
}

TSharedRef<SWidget> SApexMenuOverlay::BuildGarageLayer()
{
    const auto Brand = SNew(STextBlock).Font(FontBold(12)).ColorAndOpacity(ColAccent)
        .ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f))
        .Text_Lambda([this]
        {
            const AApexPlayerController* PC = Controller.Get();
            return PC ? PC->GetActiveCarInfo().Brand : FText::FromString(TEXT("BUGATTI"));
        });
    const auto Help = MakeTextButton(PillButtonStyle.Get(), TEXT("帮助"), FOnClicked::CreateLambda([this]
    {
        bHoverGuideOpen = false;
        HoverGuideAlpha = 0.f;
        if (AApexPlayerController* PC = Controller.Get()) PC->SetActiveModal(EApexMenuModal::Help);
        return FReply::Handled();
    }));
    GarageHelpButton = Help;

    const auto DockDivider = [this] { return MakeBar(DividerBrush.Get(), 1.f, FOptionalSize()); };

    return SNew(SOverlay)
        .Visibility_Lambda([this]()
        {
            const AApexPlayerController* PC = Controller.Get();
            return (PC && PC->GetPlayState() == EApexPlayState::Garage && PC->GetActiveModal() == EApexMenuModal::None
                && !PC->IsTunePromptOpen())
                ? EVisibility::SelfHitTestInvisible
                : EVisibility::Collapsed;
        })

        + SOverlay::Slot() [ SNew(SApexOrbitSurface).Controller(Controller) ]
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(44.f, 36.f, 0.f, 0.f)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [ MakeAccentHeading(AccentBarBrush.Get(), 24.f, Brand) ]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)
            [
                SNew(STextBlock)
                .Text_Lambda([this]()
                {
                    const AApexPlayerController* PC = Controller.Get();
                    return PC ? PC->GetActiveCarInfo().Model : FText::FromString(TEXT("DIVO"));
                })
                .Font(FontBold(38))
                .ColorAndOpacity(ColTextMain)
                .ShadowOffset(FVector2D(0.f, 2.f))
                .ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.72f))
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
            [ SNew(STextBlock).Text(FText::FromString(TEXT("拖拽环视 360°   ·   双击复位")))
                .Font(FontBold(11)).ColorAndOpacity(ColTextMain)
                .ShadowOffset(FVector2D(1.,1.)).ShadowColorAndOpacity(FLinearColor::Black) ]
        ]

        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 34.f, 40.f, 0.f)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
            [ MakeMuteButton(false) ]
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
            [ TuneButton(TEXT("改装"), [](AApexPlayerController& PC) { PC.OpenWorkshop(); }) ]
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
            [ MakeTextButton(PillButtonStyle.Get(), TEXT("设置"), ModalClick(Controller, EApexMenuModal::Settings)) ]
            + SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
            [ Help ]
            + SHorizontalBox::Slot().AutoWidth()
            [
                MakeTextButton(PillButtonStyle.Get(), TEXT("退出"),
                    ControllerClick(Controller, [](AApexPlayerController& PC) { PC.QuitGame(); }), 11, ColTextSub)
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 84.f, 40.f, 0.f)
        [
            SNew(SBorder).BorderImage(GlassCardBrush.Get()).Padding(8.f)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f, 14.f, 0.f)
                [ MakeLabel(TEXT("出发地"), FontBold(11), ColAccent) ]
                + SHorizontalBox::Slot().AutoWidth()
                [ SNew(SBox).WidthOverride(332.f) [ BuildRegionSelector(false) ] ]
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24.f, 0.f, 24.f, 34.f)
        [
            SNew(SBorder).BorderImage(DockBrush.Get()).Padding(FMargin(14.f, 10.f))
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ BuildCarSelector() ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(14.f, 5.f)
                [ DockDivider() ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ BuildPaintSwatches() ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(14.f, 5.f)
                [ DockDivider() ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    MakeTextButton(PrimaryCtaStyle.Get(), TEXT("开始驾驶  >"),
                        ControllerClick(Controller, [](AApexPlayerController& PC) { PC.RequestDrive(); }), 13, ColDarkInk)
                ]
            ]
        ];
}

namespace
{
struct FKeyHint
{
    const TCHAR* Actions;
    const TCHAR* ShortDescription;
    const TCHAR* Description;
};

const FKeyHint DrivingHints[] = {
    { TEXT("Throttle / Brake"), TEXT("油门 / 刹车倒车"), TEXT("向前加速 / 刹停后继续按住倒车") },
    { TEXT("SteerLeft / SteerRight"), TEXT("转向"), TEXT("转向，松开后只轻轻回正") },
    { TEXT("SteerLeft + SteerRight"), TEXT("摆直前轮"), TEXT("摆直前轮并保持航向") },
    { TEXT("Handbrake"), TEXT("后轮手刹"), TEXT("转向时轻点短漂，持续按住可连续摆尾") },
    { TEXT("Boost"), TEXT("高速油门"), TEXT("按住高速行驶") },
};

const FKeyHint MenuHints[] = {
    { TEXT("Camera"), TEXT("切换视角"), TEXT("切换驾驶视角") },
    { TEXT("NextCar"), TEXT("切换车型"), TEXT("切换车型") },
    { TEXT("AutoDrive / ResetCar"), TEXT("智驾 / 复位"), TEXT("智能驾驶（点 AI 切换高速漂移） / 复位") },
    { TEXT("ToggleMute"), nullptr, TEXT("静音切换") },
    { TEXT("PauseMenu"), TEXT("暂停菜单"), TEXT("暂停 / 菜单") },
};

FText BindingHint(const FString& Actions)
{
    const FString Separator=Actions.Contains(TEXT(" + "))?TEXT(" + "):TEXT(" / ");
    TArray<FString> Names;
    Actions.ParseIntoArray(Names,*Separator);
    for(auto& Name : Names) Name=GetDefault<UApexPreferences>()->KeyLabel(FName(*Name));
    return FText::FromString(FString::Join(Names,*Separator));
}

void AddKeyRows(SVerticalBox& Rows, TConstArrayView<FKeyHint> Hints, const FSlateBrush* Brush, bool bCompact)
{
    const float Y = bCompact ? 2.5f : 4.f;
    for (const FKeyHint& Hint : Hints)
    {
        if (bCompact && !Hint.ShortDescription) continue;
        Rows.AddSlot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, Y, bCompact ? 8.f : 14.f, Y)
            [
                SNew(SBox).MinDesiredWidth(bCompact ? 52.f : 156.f)
                [
                    SNew(SBorder).BorderImage(Brush).HAlign(HAlign_Center)
                    .Padding(bCompact ? FMargin(6.f, 2.f) : FMargin(10.f, 5.f))
                    [
                        SNew(STextBlock).Font(FontBold(bCompact ? 9 : 10)).ColorAndOpacity(ColAccent)
                        .Text_Lambda([Actions = FString(Hint.Actions)] { return BindingHint(Actions); })
                    ]
                ]
            ]
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0.f, Y)
            [ MakeLabel(bCompact ? Hint.ShortDescription : Hint.Description, FontRegular(bCompact ? 9 : 11), ColTextMain) ]
        ];
    }
}
}

TSharedRef<SWidget> SApexMenuOverlay::BuildHoverKeyGuide()
{
    const auto Left = SNew(SVerticalBox);
    const auto Right = SNew(SVerticalBox);
    AddKeyRows(*Left, DrivingHints, KeyCapBrush.Get(), true);
    AddKeyRows(*Right, MenuHints, KeyCapBrush.Get(), true);

    return SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 76.f, 40.f, 0.f)
        [
            SAssignNew(HoverGuideBox, SBox).WidthOverride(336.f)
            .Visibility_Lambda([this]
            {
                const auto* PC = Controller.Get();
                return PC && PC->GetPlayState() == EApexPlayState::Garage && PC->GetActiveModal() == EApexMenuModal::None
                    && !PC->IsTunePromptOpen() && HoverGuideAlpha > 0.01f ? EVisibility::Visible : EVisibility::Collapsed;
            })
            [
                SNew(SBorder).BorderImage(GlassCardBrush.Get()).Padding(FMargin(16.f, 12.f))
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 10.f, 0.f) [ Left ]
                    + SHorizontalBox::Slot().FillWidth(1.f) [ Right ]
                ]
            ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildPauseTelemetry()
{
    const auto CarText = [this](auto GetText, int32 Size, FLinearColor Color)
    {
        return SNew(STextBlock).Font(FontBold(Size)).ColorAndOpacity(Color)
            .Text_Lambda([this, GetText]
            {
                const AApexPlayerController* PC = Controller.Get();
                return PC ? GetText(PC->GetActiveCarInfo()) : FText::GetEmpty();
            });
    };
    const auto Speed = [this]
    {
        const AApexPlayerController* PC = Controller.Get();
        const AApexCar* Car = PC ? PC->GetActiveCar() : nullptr;
        return Car ? FText::FromString(FString::Printf(TEXT("%d KM/H"), FMath::RoundToInt32(Car->SpeedKmh())))
                   : FText::FromString(TEXT("0 KM/H"));
    };
    const auto Gear = [this]
    {
        const AApexPlayerController* PC = Controller.Get();
        const AApexCar* Car = PC ? PC->GetActiveCar() : nullptr;
        if (!Car) return FText::GetEmpty();
        return FText::FromString(FString::Printf(TEXT("%s  /  %s"), *Car->GearLabel(),
            ApexRegions::Name(PC->GetCurrentRegionIndex())));
    };
    return SNew(SBorder).BorderImage(PauseTelemetryBrush.Get()).Padding(FMargin(14.f, 11.f))
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [ CarText([](const FApexCarInfo& Info) { return Info.Brand; }, 8, ColTextMuted) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
                [ CarText([](const FApexCarInfo& Info) { return Info.Model; }, 12, ColTextMain) ]
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
                [ SNew(STextBlock).Font(FontBold(13)).ColorAndOpacity(ColAccent).Text_Lambda(Speed) ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 2.f, 0.f, 0.f)
                [ SNew(STextBlock).Font(FontRegular(9)).ColorAndOpacity(ColTextSub).Text_Lambda(Gear) ]
            ]
        ];
}

void SApexMenuOverlay::AddPauseActions(SVerticalBox& Rail)
{
    const auto AddAction = [&](TSharedPtr<SWidget>& Button, const FButtonStyle* Style,
        float Height, float BottomGap, FMargin Padding, EVerticalAlignment Align,
        FOnClicked Click, TSharedRef<SWidget> Content)
    {
        Rail.AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, BottomGap)
        [
            SNew(SBox).HeightOverride(Height)
            [
                SAssignNew(Button, SButton).ButtonStyle(Style).ContentPadding(Padding)
                .HAlign(HAlign_Fill).VAlign(Align).OnClicked(Click)
                [ Content ]
            ]
        ];
    };
    AddAction(PauseContinueButton, PausePrimaryRowStyle.Get(), 50.f, 12.f, FMargin(0.f), VAlign_Fill,
        ControllerClick(Controller, [](AApexPlayerController& PC) { PC.ResumeDriving(); }),
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Fill).Padding(4.f, 6.f, 14.f, 6.f)
        [ MakeBar(AccentBarBrush.Get(), 4.f, FOptionalSize()) ]
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
        [ MakeLabel(TEXT("继续驾驶"), FontBold(14), ColDarkInk) ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 14.f, 0.f)
        [
            SNew(SBorder).BorderImage(KeyCapDarkBrush.Get()).Padding(FMargin(7.f, 3.f))
            [
                SNew(STextBlock).Font(FontBold(8)).ColorAndOpacity(ColDarkInk)
                .Text_Lambda([] { return FText::FromString(GetDefault<UApexPreferences>()->KeyLabel("PauseMenu")); })
            ]
        ]);
    AddAction(PauseGarageButton, PauseSecondaryRowStyle.Get(), 48.f, 24.f, FMargin(18.f, 0.f, 16.f, 0.f), VAlign_Center,
        ControllerClick(Controller, [](AApexPlayerController& PC) { PC.ReturnToGarage(); }),
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
        [ MakeLabel(TEXT("返回车库"), FontBold(13), ColTextMain) ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ MakeLabel(TEXT(">"), FontBold(13), ColTextSub) ]);
}

TSharedRef<SWidget> SApexMenuOverlay::BuildPauseLayer()
{
    const auto Rail = SNew(SVerticalBox);
    Rail->AddSlot().AutoHeight()
        [ MakeAccentHeading(AccentBarBrush.Get(), 22.f, MakeLabel(TEXT("无尽驾驶"), FontBold(10), ColAccent)) ];
    Rail->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 20.f)
        [ MakeLabel(TEXT("已暂停"), FontBold(28), ColTextMain) ];
    Rail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
        [ BuildPauseTelemetry() ];
    Rail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
        [ MakeLabel(TEXT("切换路段并继续驾驶"), FontBold(10), ColAccent) ];
    Rail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
        [ BuildRegionSelector(true) ];
    AddPauseActions(*Rail);
    Rail->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 18.f)
        [ MakeBar(DividerBrush.Get(), FOptionalSize(), 1.f) ];

    const auto UtilityButton = [this](TSharedPtr<SWidget>& Button, const TCHAR* Label, EApexMenuModal Modal)
    {
        return SAssignNew(Button, SButton).ButtonStyle(PauseUtilityRowStyle.Get())
            .HAlign(HAlign_Center).VAlign(VAlign_Center).OnClicked(ModalClick(Controller, Modal))
            [ MakeLabel(Label, FontBold(11), ColTextMain) ];
    };
    PauseMuteButton = MakeMuteButton(true);
    Rail->AddSlot().AutoHeight()
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
        [ UtilityButton(PauseSettingsButton, TEXT("设置"), EApexMenuModal::Settings) ]
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(3.f, 0.f)
        [ UtilityButton(PauseHelpButton, TEXT("帮助"), EApexMenuModal::Help) ]
        + SHorizontalBox::Slot().FillWidth(1.f).Padding(6.f, 0.f, 0.f, 0.f)
        [ PauseMuteButton.ToSharedRef() ]
    ];
    Rail->AddSlot().FillHeight(1.f) [ SNew(SSpacer) ];
    Rail->AddSlot().AutoHeight()
    [
        SNew(STextBlock).Font(FontRegular(9)).ColorAndOpacity(ColTextMuted)
        .Text_Lambda([]
        {
            return FText::FromString(GetDefault<UApexPreferences>()->KeyLabel("PauseMenu") + TEXT("  继续驾驶"));
        })
    ];

    const auto Menu = SAssignNew(PauseRailPanel, SBox).WidthOverride(374.f)
        .MinDesiredHeight_Lambda([this] { return FOptionalSize(GetTickSpaceGeometry().GetLocalSize().Y); })
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)
            [ SNew(SBorder).BorderImage(PauseRailBrush.Get()).Padding(FMargin(36.f, 44.f, 34.f, 32.f)) [ Rail ] ]
            + SHorizontalBox::Slot().AutoWidth()
            [ MakeBar(PauseRailEdgeBrush.Get(), 1.f, FOptionalSize()) ]
        ];
    const auto Tuning = SNew(SBox).WidthOverride(332.f)
        [
            SNew(SBorder).BorderImage(GlassCardBrush.Get()).Padding(FMargin(20.f, 16.f))
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
                [ MakeLabel(TEXT("驾驶调校"), FontBold(16), ColTextMain) ]
                + SVerticalBox::Slot().AutoHeight() [ BuildTuneSliders() ]
            ]
        ];
    return SAssignNew(PauseLayerRoot, SBorder).BorderImage(PauseVignetteBrush.Get()).Padding(0.f)
        .Visibility_Lambda([this]
        {
            const AApexPlayerController* PC = Controller.Get();
            return (PC && PC->GetPlayState() == EApexPlayState::Paused && PC->GetActiveModal() == EApexMenuModal::None
                && !PC->IsTunePromptOpen())
                ? EVisibility::Visible : EVisibility::Collapsed;
        })
        [
            SNew(SScrollBox)
            + SScrollBox::Slot()
            [
                SNew(SWrapBox).UseAllottedSize(true)
                + SWrapBox::Slot().FillLineWhenSizeLessThan(374.f) [ Menu ]
                + SWrapBox::Slot().FillLineWhenSizeLessThan(350.f).VAlign(VAlign_Top).Padding(12.f) [ Tuning ]
            ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::MakeModal(EApexMenuModal Modal, float Width, const TCHAR* Title,
    const TCHAR* CloseLabel, TSharedRef<SVerticalBox> Rows)
{
    Rows->InsertSlot(0).AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
        [ MakeLabel(Title, FontBold(18), ColTextMain) ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ MakeTextButton(PillButtonStyle.Get(), CloseLabel, ModalClick(Controller, EApexMenuModal::None)) ]
    ];
    Rows->InsertSlot(1).AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
        [ MakeBar(DividerBrush.Get(), FOptionalSize(), 1.f) ];

    return SNew(SBorder).BorderImage(ScrimBrush.Get()).HAlign(HAlign_Center).VAlign(VAlign_Center)
        .OnMouseButtonDown_Lambda([](const FGeometry&, const FPointerEvent&) { return FReply::Handled(); })
        .Visibility_Lambda([this, Modal]
        {
            const AApexPlayerController* PC = Controller.Get();
            return (PC && PC->GetActiveModal() == Modal && !PC->IsTunePromptOpen()) ? EVisibility::Visible : EVisibility::Collapsed;
        })
        [
            SNew(SBox).WidthOverride(Width)
            [ SNew(SBorder).BorderImage(GlassCardBrush.Get()).Padding(FMargin(30.f, 26.f)) [ Rows ] ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildHelpModal()
{
    const auto Rows = SNew(SVerticalBox);
    AddKeyRows(*Rows, DrivingHints, KeyCapBrush.Get(), false);
    AddKeyRows(*Rows, MenuHints, KeyCapBrush.Get(), false);
    Rows->AddSlot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
        [ MakeLabel(TEXT("在车库或暂停菜单选择路段。连续驾驶时，景色随里程变化。"), FontRegular(10), ColTextSub) ];
    return MakeModal(EApexMenuModal::Help, 520.f, TEXT("操作说明"), TEXT("关闭"), Rows);
}

TSharedRef<SWidget> SApexMenuOverlay::BuildSettingsModal()
{
    const auto ChoiceRow = [this](const auto& Names, int32 FirstValue, float Gap, auto Read, auto Write)
    {
        const auto Row = SNew(SHorizontalBox);
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
        {
            const int32 Value = FirstValue + Index;
            Row->AddSlot().AutoWidth().Padding(Index == 0 ? 0.f : Gap, 0.f, 0.f, 0.f)
            [
                MakeTogglePill(Names[Index], [this, Read, Value]
                {
                    const AApexPlayerController* PC = Controller.Get();
                    return PC && static_cast<int32>(Read(*PC)) == Value;
                }, [this, Write, Value]
                {
                    if (AApexPlayerController* PC = Controller.Get()) Write(*PC, Value);
                })
            ];
        }
        return Row;
    };
    const TCHAR* CameraNames[] = { TEXT("追尾"), TEXT("座舱"), TEXT("引擎盖"), TEXT("航拍") };
    const TCHAR* QualityNames[] = { TEXT("均衡"), TEXT("高画质"), TEXT("极致") };
    const TCHAR* AssistNames[] = { TEXT("关闭"), TEXT("开启") };
    const TCHAR* AudioNames[] = { TEXT("开启"), TEXT("静音") };

    const auto CamRow = ChoiceRow(CameraNames, 0, 5.f,
        [](const AApexPlayerController& PC) { return PC.GetCurrentCameraIndex(); },
        [](AApexPlayerController& PC, int32 Value) { PC.SetCameraView(Value); });
    const auto QualityRow = ChoiceRow(QualityNames, 1, 6.f,
        [](const AApexPlayerController& PC) { return PC.GetQualityLevel(); },
        [](AApexPlayerController& PC, int32 Value) { PC.SetQualityLevel(Value); });
    QualityRow->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6,0,0,0)
        [SNew(STextBlock).Font(FontRegular(10)).Text(FText::FromString(TEXT("自定义")))
            .Visibility_Lambda([this]{return Controller.IsValid() && Controller->GetQualityLevel()<0
                ? EVisibility::Visible : EVisibility::Collapsed;})];
    const auto AssistRow = ChoiceRow(AssistNames, 0, 6.f,
        [](const AApexPlayerController& PC) { return PC.IsSmartDriveEnabled(); },
        [](AApexPlayerController& PC, int32 Value) { PC.SetSmartDrive(Value != 0); });
    const auto AudioRow = ChoiceRow(AudioNames, 0, 6.f,
        [](const AApexPlayerController& PC) { return PC.IsAudioMuted(); },
        [](AApexPlayerController& PC, int32 Value)
        {
            if (PC.IsAudioMuted() != (Value != 0)) PC.ToggleMute();
        });

    auto Tabs=SNew(SHorizontalBox);
    auto Pages=SNew(SVerticalBox);
    const TCHAR* Labels[]={TEXT("画面"),TEXT("音频"),TEXT("控制"),TEXT("驾驶"),TEXT("光照")};
    for(int32 I=0;I<UE_ARRAY_COUNT(Labels);++I)
        Tabs->AddSlot().AutoWidth().Padding(0,0,8,0)
            [MakeTogglePill(Labels[I],[this,I]{ return SettingsPage==I; },[this,I]{
                SettingsPage=I; ListeningFor=NAME_None; BindingMessage.Reset(); })];
    auto AddPage=[&](int32 I,TSharedRef<SWidget> Page){
        Pages->AddSlot().AutoHeight()[SNew(SBox).Visibility_Lambda([this,I]{
            return SettingsPage==I?EVisibility::Visible:EVisibility::Collapsed; })[Page]];
    };
    auto Switch=[this](TFunction<bool()> IsOn,TFunction<void(bool)> Change){
        return SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth()[MakeTogglePill(TEXT("关"),[IsOn]{return !IsOn();},[Change]{Change(false);})]
            +SHorizontalBox::Slot().AutoWidth().Padding(6,0,0,0)[MakeTogglePill(TEXT("开"),IsOn,[Change]{Change(true);})];
    };
    auto Shadows=Switch([]{return GetDefault<UApexPreferences>()->bSunShadows;},
        [this](bool On){if(auto* PC=Controller.Get()) PC->SetSunShadows(On);});
    const TCHAR* RayNames[] = { TEXT("关闭"), TEXT("仅反射"), TEXT("完整") };
    const auto Rays=ChoiceRow(RayNames,0,6.f,
        [](const AApexPlayerController& PC){return PC.GetRayTracingMode();},
        [](AApexPlayerController& PC,int32 Mode){PC.SetRayTracingMode(Mode);});
    AddPage(0,SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("画质预设"),QualityRow)]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("动态阴影"),Shadows)]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("硬件光追"),SNew(SBox)
            .IsEnabled_Lambda([this]{return Controller.IsValid() && Controller->CanRayTrace();})[Rays])]
        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(FontRegular(10)).ColorAndOpacity(ColTextSub)
            .AutoWrapText(true)
            .Text_Lambda([this]{
                if (!Controller.IsValid() || !Controller->CanRayTrace())
                    return FText::FromString(TEXT("当前设备或图形模式不支持硬件光追，已使用屏幕空间反射。"));
                switch (Controller->GetRayTracingMode())
                {
                case 2: return FText::FromString(Controller->CanTraceSunShadows()
                    ? TEXT("光追反射和间接光照。开启动态阴影后，阳光会投下柔和的光追阴影。")
                    : TEXT("光追反射和间接光照。当前图形模式不支持光追阴影，动态阴影使用阴影贴图。"));
                case 1: return FText::FromString(TEXT("车漆能映出屏幕外的景物，适合高速驾驶。"));
                case 0: return FText::FromString(TEXT("硬件光追已关闭。可在光照页调整屏幕空间效果。"));
                default: return FText::FromString(TEXT("正在使用光照页的自定义组合。"));
                }
            })]);
    AddPage(1,SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[BuildAudioSliders()]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("声音输出"),AudioRow)]);
    AddPage(2,BuildBindingRows());
    AddPage(3,SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("视角"),CamRow)]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("智驾"),AssistRow)]);
    AddPage(4,BuildLightingPage());

    const auto Rows = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f) [ Tabs ]
        + SVerticalBox::Slot().AutoHeight() [ Pages ];
    return MakeModal(EApexMenuModal::Settings, 550.f, TEXT("设置"), TEXT("完成"), Rows);
}

TSharedRef<SWidget> SApexMenuOverlay::BuildAudioSliders()
{
    auto Rows=SNew(SVerticalBox);
    struct FBus { const TCHAR* Label; float FApexMix::*Gain; };
    const FBus Buses[]={{TEXT("总音量"),&FApexMix::Master},{TEXT("引擎与排气"),&FApexMix::Motor},
        {TEXT("轮胎摩擦"),&FApexMix::Tires},{TEXT("风声"),&FApexMix::Wind},{TEXT("砂石路噪"),&FApexMix::Road}};
    for(const auto& Bus : Buses)
    {
        const auto Gain=Bus.Gain;
        auto Value=[Gain]{return GetDefault<UApexPreferences>()->Mix.*Gain;};
        auto Save=[]{GetMutableDefault<UApexPreferences>()->SaveConfig();};
        Rows->AddSlot().AutoHeight()[MakeSettingRow(Bus.Label,SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(216.f)
                [SNew(SSlider).Value_Lambda(Value).StepSize(.01f).SliderHandleColor(ColAccent)
                    .OnValueChanged_Lambda([this,Gain](float V){
                        GetMutableDefault<UApexPreferences>()->Mix.*Gain=FMath::Clamp(V,0.f,1.f);
                        if(Gain==&FApexMix::Master && Controller.IsValid()) Controller->ApplyMasterVolume();
                    }).OnMouseCaptureEnd_Lambda(Save).OnControllerCaptureEnd_Lambda(Save)]]
            +SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(48.f).HAlign(HAlign_Right)
                [SNew(STextBlock).Font(FontBold(10)).ColorAndOpacity(ColTextMain).Text_Lambda([Value]{
                    return FText::FromString(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(Value()*100))); })]])];
    }
    return Rows;
}

TSharedRef<SWidget> SApexMenuOverlay::BuildBindingRows()
{
    auto Rows=SNew(SScrollBox);
    for(const auto& Binding : UApexPreferences::Bindings())
    {
        const FName Name=Binding.Name;
        Rows->AddSlot()[MakeSettingRow(Binding.Label,SNew(SBox).WidthOverride(133.f)
            [SNew(SButton).ButtonStyle(PillButtonStyle.Get()).HAlign(HAlign_Center)
                .OnClicked_Lambda([this,Name]{
                    ListeningFor=ListeningFor==Name?NAME_None:Name;
                    BindingMessage.Reset();
                    return FReply::Handled().SetUserFocus(SharedThis(this));
                })[SNew(STextBlock).Font(FontBold(10)).ColorAndOpacity(ColTextMain)
                    .Text_Lambda([this,Name]{return FText::FromString(ListeningFor==Name ?
                        TEXT("请按新键…"):GetDefault<UApexPreferences>()->KeyLabel(Name));})]])];
    }
    return SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[SNew(SBox).MaxDesiredHeight(270.f)[Rows]]
        +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Font(FontRegular(10))
                .ColorAndOpacity(ColTextSub).AutoWrapText(true).Text_Lambda([this]{return FText::FromString(
                    BindingMessage.IsEmpty()?TEXT("点击键名后按新键，再次点击可取消。"):BindingMessage);})]
            +SHorizontalBox::Slot().AutoWidth()[MakeTogglePill(TEXT("恢复默认按键"),[]{return false;},[this]{
                auto* Prefs=GetMutableDefault<UApexPreferences>(); Prefs->KeyOverrides.Reset();
                if(Controller.IsValid()) Controller->ApplyKeyBindings();
                Prefs->SaveConfig(); ListeningFor=NAME_None; BindingMessage.Reset();
            })]];
}

TSharedRef<SWidget> SApexMenuOverlay::MakeSettingRow(const FString& Label, TSharedRef<SWidget> Controls)
{
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 7.f, 16.f, 7.f)
        [ SNew(SBox).WidthOverride(92.f) [ MakeLabel(Label, FontBold(11), ColTextSub) ] ]
        + SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.f, 7.f)
        [ Controls ];
}

TSharedRef<SWidget> SApexMenuOverlay::MakeTogglePill(const FString& Label, TFunction<bool()> IsActive, TFunction<void()> OnClick)
{
    return SNew(SButton)
        .ButtonStyle(SwatchButtonStyle.Get())
        .ContentPadding(FMargin(0.f))
        .OnClicked_Lambda([OnClick]()
        {
            OnClick();
            return FReply::Handled();
        })
        [
            SNew(SBorder)
            .Padding(FMargin(13.f, 8.f))
            .BorderImage_Lambda([this, IsActive]() -> const FSlateBrush*
            {
                return IsActive() ? &ActivePillButtonStyle->Normal : &PillButtonStyle->Normal;
            })
            [
                SNew(STextBlock)
                .Text(FText::FromString(Label))
                .Font(FontBold(10))
                .ColorAndOpacity_Lambda([IsActive]() -> FSlateColor
                {
                    return IsActive() ? FSlateColor(ColTextMain) : FSlateColor(ColTextSub);
                })
            ]
        ];
}
TSharedRef<SWidget> SApexMenuOverlay::BuildLightingPage()
{
    using L = FApexLightingPreferences;
    auto Apply=[this]{ if(AApexPlayerController* PC=Controller.Get()) PC->ApplyLightingSettings(); };
    auto Save=[this]{ if(AApexPlayerController* PC=Controller.Get()) PC->SaveLightingSettings(); };

    auto Float=[this,Apply,Save](const TCHAR* Label, float L::*Field, float Min, float Max, float Step, int32 Decimals)
    {
        auto Value=[Field]{ return GetDefault<UApexPreferences>()->Lighting.*Field; };
        auto Set=[Apply,Field,Min,Max](float V){
            GetMutableDefault<UApexPreferences>()->Lighting.*Field=FMath::Clamp(V,Min,Max); Apply(); };
        return MakeSettingRow(Label, SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ SNew(SBox).WidthOverride(216.f)
                    [ SNew(SSlider).Value_Lambda(Value).MinValue(Min).MaxValue(Max).StepSize(Step)
                        .SliderHandleColor(ColAccent).OnValueChanged_Lambda(Set)
                        .OnMouseCaptureEnd_Lambda(Save).OnControllerCaptureEnd_Lambda(Save) ] ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f,0.f,0.f,0.f)
                [ SNew(SBox).WidthOverride(56.f).HAlign(HAlign_Right)
                    [ SNew(STextBlock).Font(FontBold(10)).ColorAndOpacity(ColTextMain)
                        .Text_Lambda([Value,Decimals]{ return FText::FromString(FString::Printf(TEXT("%.*f"),Decimals,Value())); }) ] ]);
    };
    auto Int=[this,Apply,Save](const TCHAR* Label, int32 L::*Field, int32 Min, int32 Max)
    {
        auto Value=[Field]{ return float(GetDefault<UApexPreferences>()->Lighting.*Field); };
        auto Set=[Apply,Field,Min,Max](float V){
            GetMutableDefault<UApexPreferences>()->Lighting.*Field=FMath::Clamp(FMath::RoundToInt(V),Min,Max); Apply(); };
        return MakeSettingRow(Label, SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ SNew(SBox).WidthOverride(216.f)
                    [ SNew(SSlider).Value_Lambda(Value).MinValue(float(Min)).MaxValue(float(Max)).StepSize(1.f)
                        .SliderHandleColor(ColAccent).OnValueChanged_Lambda(Set)
                        .OnMouseCaptureEnd_Lambda(Save).OnControllerCaptureEnd_Lambda(Save) ] ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f,0.f,0.f,0.f)
                [ SNew(SBox).WidthOverride(56.f).HAlign(HAlign_Right)
                    [ SNew(STextBlock).Font(FontBold(10)).ColorAndOpacity(ColTextMain)
                        .Text_Lambda([Value]{ return FText::FromString(FString::Printf(TEXT("%d"),FMath::RoundToInt(Value()))); }) ] ]);
    };
    auto Color=[this,Apply,Save](const TCHAR* Label, FLinearColor L::*Field, float Max, float Step, int32 Decimals)
    {
        auto Row=SNew(SHorizontalBox);
        const TCHAR* ChannelNames[3]={TEXT("R"),TEXT("G"),TEXT("B")};
        for(int32 C=0;C<3;++C)
        {
            auto Get=[Field,C]{ const FLinearColor Col=GetDefault<UApexPreferences>()->Lighting.*Field;
                return C==0?Col.R:C==1?Col.G:Col.B; };
            auto Set=[Apply,Field,Max,C](float V){ FLinearColor& Col=GetMutableDefault<UApexPreferences>()->Lighting.*Field;
                float* Parts[3]={&Col.R,&Col.G,&Col.B}; *Parts[C]=FMath::Clamp(V,0.f,Max); Apply(); };
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(C==0?0.f:5.f,0.f,0.f,0.f)
                [ SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                        [ SNew(STextBlock).Font(FontBold(9)).ColorAndOpacity(ColTextSub).Text(FText::FromString(ChannelNames[C])) ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f,0.f,0.f,0.f)
                        [ SNew(SBox).WidthOverride(52.f)
                            [ SNew(SSlider).Value_Lambda(Get).MinValue(0.f).MaxValue(Max).StepSize(Step)
                                .SliderHandleColor(ColAccent).OnValueChanged_Lambda(Set)
                                .OnMouseCaptureEnd_Lambda(Save).OnControllerCaptureEnd_Lambda(Save) ] ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2.f,0.f,0.f,0.f)
                        [ SNew(SBox).WidthOverride(34.f).HAlign(HAlign_Right)
                            [ SNew(STextBlock).Font(FontBold(9)).ColorAndOpacity(ColTextMain)
                                .Text_Lambda([Get,Decimals]{ return FText::FromString(FString::Printf(TEXT("%.*f"),Decimals,Get())); }) ] ] ];
        }
        return MakeSettingRow(Label, Row);
    };
    auto Bool=[this,Apply,Save](const TCHAR* Label, bool L::*Field)
    {
        auto IsOn=[Field]{ return GetDefault<UApexPreferences>()->Lighting.*Field; };
        auto Change=[Apply,Save,Field](bool bOn){
            GetMutableDefault<UApexPreferences>()->Lighting.*Field=bOn; Apply(); Save(); };
        return MakeSettingRow(Label, SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth()[MakeTogglePill(TEXT("关"),[IsOn]{ return !IsOn(); },[Change]{ Change(false); })]
            + SHorizontalBox::Slot().AutoWidth().Padding(6.f,0.f,0.f,0.f)[MakeTogglePill(TEXT("开"),IsOn,[Change]{ Change(true); })]);
    };
    auto Choice=[this,Apply,Save](const TArray<FString>& Names, int32 L::*Field)
    {
        auto Row=SNew(SHorizontalBox);
        for(int32 Index=0;Index<Names.Num();++Index)
            Row->AddSlot().AutoWidth().Padding(Index==0?0.f:5.f,0.f,0.f,0.f)
                [ MakeTogglePill(Names[Index],[Field,Index]{ return GetDefault<UApexPreferences>()->Lighting.*Field==Index; },
                    [Apply,Save,Field,Index]{ GetMutableDefault<UApexPreferences>()->Lighting.*Field=Index; Apply(); Save(); }) ];
        return Row;
    };
    auto Hint=[this](const TCHAR* Text)
    {
        return SNew(STextBlock).Font(FontRegular(10)).ColorAndOpacity(ColTextSub).AutoWrapText(true).Text(FText::FromString(Text));
    };

    auto SubTabs=SNew(SHorizontalBox);
    const TCHAR* SubLabels[]={TEXT("天空"),TEXT("大气"),TEXT("云"),TEXT("雾"),TEXT("后期"),TEXT("水面"),TEXT("渲染")};
    for(int32 I=0;I<UE_ARRAY_COUNT(SubLabels);++I)
        SubTabs->AddSlot().AutoWidth().Padding(0.f,0.f,5.f,0.f)
            [ MakeTogglePill(SubLabels[I],[this,I]{ return LightingSubPage==I; },[this,I]{ LightingSubPage=I; }) ];
    auto Body=SNew(SVerticalBox);
    auto SubPage=[this,&Body](int32 Index)
    {
        auto Rows=SNew(SVerticalBox);
        Body->AddSlot().AutoHeight()
            [ SNew(SBox).Visibility_Lambda([this,Index]{
                return LightingSubPage==Index?EVisibility::Visible:EVisibility::Collapsed; })[Rows] ];
        return Rows;
    };

    // 0 - sky, sun and sky light
    {
        auto P=SubPage(0);
        P->AddSlot().AutoHeight()[Bool(TEXT("手动时间"),&L::bManualTime)];
        P->AddSlot().AutoHeight()[MakeSettingRow(TEXT("时间"), SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [ SNew(SBox).WidthOverride(216.f)
                    [ SNew(SSlider).Value_Lambda([]{ return GetDefault<UApexPreferences>()->Lighting.TimeOfDay; })
                        .MinValue(0.f).MaxValue(24.f).StepSize(0.25f).SliderHandleColor(ColAccent)
                        .OnValueChanged_Lambda([Apply](float V){ GetMutableDefault<UApexPreferences>()->Lighting.TimeOfDay=FMath::Clamp(V,0.f,24.f); Apply(); })
                        .OnMouseCaptureEnd_Lambda(Save).OnControllerCaptureEnd_Lambda(Save) ] ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.f,0.f,0.f,0.f)
                [ SNew(SBox).WidthOverride(56.f).HAlign(HAlign_Right)
                    [ SNew(STextBlock).Font(FontBold(10)).ColorAndOpacity(ColTextMain)
                        .Text_Lambda([]{ const int32 M=FMath::RoundToInt(GetDefault<UApexPreferences>()->Lighting.TimeOfDay*60.f); return FText::FromString(FString::Printf(TEXT("%02d:%02d"),(M/60)%24,M%60)); }) ] ])];
        P->AddSlot().AutoHeight()[SNew(SBox).Padding(0.f,2.f,0.f,4.f)[Hint(TEXT("手动拖动，不会自动流逝；仅“物理天空 + 体积云”模式生效。"))]];
        P->AddSlot().AutoHeight()[Bool(TEXT("体积云层"),&L::bVolumetricClouds)];
        P->AddSlot().AutoHeight()[Float(TEXT("太阳强度"),&L::SunIntensityScale,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Color(TEXT("太阳色偏"),&L::SunTint,2.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("太阳方位偏移"),&L::SunAzimuthOffset,-180.f,180.f,1.f,0)];
        P->AddSlot().AutoHeight()[Float(TEXT("太阳高度偏移"),&L::SunElevationOffset,-45.f,45.f,.5f,1)];
        P->AddSlot().AutoHeight()[Float(TEXT("太阳视直径"),&L::SunSourceAngle,.1f,5.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("天光强度"),&L::SkyLightIntensityScale,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Color(TEXT("天光染色"),&L::SkyLightTint,2.f,.01f,2)];
        P->AddSlot().AutoHeight()[Bool(TEXT("天光实时捕获"),&L::bSkyLightRealTimeCapture)];
        P->AddSlot().AutoHeight()[Float(TEXT("接触阴影长度 cm"),&L::ContactShadowLength,0.f,100.f,1.f,0)];
        P->AddSlot().AutoHeight()[Float(TEXT("接触阴影强度"),&L::ContactShadowIntensity,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[SNew(SBox).Padding(0.f,6.f,0.f,0.f)[Hint(TEXT("天空模式在“渲染”页切换：物理天空 + 体积云（默认），或保底方案物理天空 + HDRI 天球。"))]];
    }
    // 1 - atmosphere
    {
        auto P=SubPage(1);
        P->AddSlot().AutoHeight()[Float(TEXT("瑞利散射强度"),&L::RayleighScatteringScale,0.f,.2f,.001f,3)];
        P->AddSlot().AutoHeight()[Float(TEXT("瑞利标高衰减"),&L::RayleighExponentialDistribution,1.f,20.f,.1f,1)];
        P->AddSlot().AutoHeight()[Float(TEXT("米氏散射强度"),&L::MieScatteringScale,0.f,.02f,.0001f,4)];
        P->AddSlot().AutoHeight()[Float(TEXT("米氏吸收强度"),&L::MieAbsorptionScale,0.f,.01f,.0001f,4)];
        P->AddSlot().AutoHeight()[Float(TEXT("米氏各向异性"),&L::MieAnisotropy,-.5f,.99f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("米氏标高衰减"),&L::MieExponentialDistribution,.5f,10.f,.1f,1)];
        P->AddSlot().AutoHeight()[Float(TEXT("其他吸收强度"),&L::OtherAbsorptionScale,0.f,.01f,.0001f,4)];
        P->AddSlot().AutoHeight()[Float(TEXT("多重散射倍率"),&L::MultiScatteringFactor,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Color(TEXT("天空亮度因子"),&L::SkyLuminanceTint,2.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("空气透视距离"),&L::AerialPerspectiveViewDistanceScale,0.f,5.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("高度雾贡献"),&L::HeightFogContribution,0.f,4.f,.01f,2)];
    }
    // 2 - volumetric clouds
    {
        auto P=SubPage(2);
        P->AddSlot().AutoHeight()[Float(TEXT("云量覆盖"),&L::CloudCoverage,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("云密度"),&L::CloudDensity,0.f,.05f,.0005f,4)];
        P->AddSlot().AutoHeight()[Float(TEXT("云层底部高度 km"),&L::CloudLayerBottomAltitude,1.f,15.f,.1f,1)];
        P->AddSlot().AutoHeight()[Float(TEXT("云层厚度 km"),&L::CloudLayerHeight,1.f,30.f,.1f,1)];
        P->AddSlot().AutoHeight()[Float(TEXT("风向角 度"),&L::CloudWindDirection,0.f,360.f,1.f,0)];
        P->AddSlot().AutoHeight()[Float(TEXT("风速"),&L::CloudWindSpeed,0.f,5.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("云细节强度"),&L::CloudDetailStrength,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("多次散射贡献"),&L::CloudScatterContribution,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("云相位混合"),&L::CloudPhaseBlend,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Color(TEXT("云反照率颜色"),&L::CloudAlbedo,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("云影强度"),&L::CloudShadowStrength,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("云采样倍率"),&L::CloudSampleScale,.2f,3.f,.01f,2)];
    }
    // 3 - fog
    {
        auto P=SubPage(3);
        P->AddSlot().AutoHeight()[Bool(TEXT("体积雾"),&L::bVolumetricFog)];
        P->AddSlot().AutoHeight()[Float(TEXT("雾密度倍率"),&L::FogDensityScale,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("雾高度衰减倍率"),&L::FogHeightFalloffScale,.05f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("雾起始距离倍率"),&L::FogStartDistanceScale,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("雾最大不透明度"),&L::FogMaxOpacity,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Color(TEXT("雾内散射染色"),&L::FogInscatteringTint,2.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("方向散射指数"),&L::DirectionalInscatteringExponent,1.f,32.f,.1f,1)];
        P->AddSlot().AutoHeight()[Float(TEXT("方向散射起始距离"),&L::DirectionalInscatteringStartDistance,0.f,20000.f,50.f,0)];
        P->AddSlot().AutoHeight()[Float(TEXT("体积雾散射分布"),&L::VolumetricFogScatteringDistribution,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("体积雾消光倍率"),&L::VolumetricFogExtinctionScale,0.f,5.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("体积雾距离"),&L::VolumetricFogDistance,1000.f,40000.f,50.f,0)];
    }
    // 4 - post process
    {
        auto P=SubPage(4);
        P->AddSlot().AutoHeight()[Float(TEXT("曝光补偿"),&L::ExposureBias,-4.f,4.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("白平衡色温偏移"),&L::WhiteTempOffset,-3000.f,3000.f,10.f,0)];
        P->AddSlot().AutoHeight()[Float(TEXT("白平衡色调偏移"),&L::WhiteTintOffset,-.5f,.5f,.005f,3)];
        P->AddSlot().AutoHeight()[Float(TEXT("泛光强度倍率"),&L::BloomIntensityScale,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("泛光阈值"),&L::BloomThreshold,-1.f,5.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("饱和度倍率"),&L::SaturationScale,0.f,2.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("暗角强度"),&L::VignetteIntensity,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("环境光遮蔽强度"),&L::AmbientOcclusionIntensity,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("环境光遮蔽半径"),&L::AmbientOcclusionRadius,1.f,300.f,1.f,0)];
        P->AddSlot().AutoHeight()[Float(TEXT("锐化"),&L::Sharpness,0.f,1.f,.01f,2)];
    }
    // 5 - water
    {
        auto P=SubPage(5);
        P->AddSlot().AutoHeight()[Color(TEXT("水体颜色"),&L::WaterColor,.5f,.002f,3)];
        P->AddSlot().AutoHeight()[Float(TEXT("水体不透明度"),&L::WaterOpacity,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("浅水过渡距离 cm"),&L::DepthFadeDistance,1.f,1000.f,1.f,0)];
        P->AddSlot().AutoHeight()[Float(TEXT("水面粗糙度"),&L::WaterRoughness,0.f,.5f,.005f,3)];
        P->AddSlot().AutoHeight()[Float(TEXT("水面高光"),&L::WaterSpecular,0.f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("折射率 IOR"),&L::WaterIOR,1.f,2.f,.001f,3)];
        P->AddSlot().AutoHeight()[Float(TEXT("折射强度"),&L::RefractionStrength,0.f,2.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("菲涅尔指数"),&L::WaterFresnelPower,.5f,10.f,.1f,1)];
        P->AddSlot().AutoHeight()[Float(TEXT("波浪强度"),&L::WaveStrength,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("波浪尺度"),&L::WaveScale,.1f,4.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("波浪速度"),&L::WaveSpeed,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("细波强度"),&L::RippleStrength,0.f,3.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("细波尺度"),&L::RippleScale,.1f,4.f,.01f,2)];
    }
    // 6 - rendering backends and shadows
    {
        auto P=SubPage(6);
        P->AddSlot().AutoHeight()[MakeSettingRow(TEXT("天空模式"), Choice({TEXT("物理天空 + 体积云"),TEXT("物理天空 + HDRI 保底")},&L::SkyMode))];
        P->AddSlot().AutoHeight()[MakeSettingRow(TEXT("全局光照"), Choice({TEXT("关闭"),TEXT("SSGI (SM5)"),TEXT("Lumen")},&L::GiMethod))];
        P->AddSlot().AutoHeight()[Int(TEXT("SSGI 质量 1-4"),&L::GiQuality,1,4)];
        P->AddSlot().AutoHeight()[MakeSettingRow(TEXT("反射"), Choice({TEXT("SSR 屏幕空间"),TEXT("Lumen 光追"),TEXT("关闭")},&L::ReflectionMethod))];
        P->AddSlot().AutoHeight()[Float(TEXT("SSR 强度"),&L::SsrIntensity,0.f,100.f,.5f,0)];
        P->AddSlot().AutoHeight()[Int(TEXT("SSR 质量 1-4"),&L::SsrQuality,1,4)];
        P->AddSlot().AutoHeight()[Float(TEXT("SSR 最大粗糙度"),&L::SsrMaxRoughness,.01f,1.f,.01f,2)];
        P->AddSlot().AutoHeight()[Float(TEXT("阴影距离"),&L::ShadowDistance,1000.f,40000.f,100.f,0)];
        P->AddSlot().AutoHeight()[Int(TEXT("阴影级联数"),&L::ShadowCascades,1,4)];
        P->AddSlot().AutoHeight()[SNew(SBox).Padding(0.f,6.f,.0f,0.f)[Hint(TEXT("SSGI 与 SSR 需要 SM5 且非前向渲染；Lumen 需要 SM6 或 Vulkan/Metal SM5，不支持时自动回退。"))]];
    }

    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[SubTabs]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f,8.f,0.f,0.f)
            [ SNew(SBox).MaxDesiredHeight(300.f)[ SNew(SScrollBox) + SScrollBox::Slot()[Body] ] ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f,8.f,0.f,0.f)
            [ SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                    [ Hint(TEXT("改动实时生效并自动保存。")) ]
                + SHorizontalBox::Slot().AutoWidth()
                    [ SNew(SButton).ButtonStyle(SwatchButtonStyle.Get()).ContentPadding(FMargin(0.f))
                        .OnClicked_Lambda([this]{
                            if(AApexPlayerController* PC=Controller.Get()) PC->ResetLightingDefaults();
                            return FReply::Handled(); })
                        [ SNew(SBorder).Padding(FMargin(13.f,8.f)).BorderImage(&PillButtonStyle->Normal)
                            [ SNew(STextBlock).Font(FontBold(10)).ColorAndOpacity(ColTextMain).Text(FText::FromString(TEXT("恢复全部光照默认"))) ] ] ] ];
}
