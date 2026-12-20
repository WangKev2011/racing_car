#include "ApexGarageUI.h"
#include "ApexSeasons.h"
#include "ApexPreferences.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SScrollBox.h"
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

const FLinearColor ColTextMain(0.96f, 0.97f, 0.99f, 1.f);
const FLinearColor ColTextSub(0.72f, 0.77f, 0.84f, 0.92f);
const FLinearColor ColTextMuted(0.54f, 0.60f, 0.68f, 0.86f);
const FLinearColor ColAccent(1.0f, 0.56f, 0.14f, 1.f);
const FLinearColor ColDarkInk(0.05f, 0.06f, 0.08f, 1.f);

constexpr float CarTabW = 86.f;
constexpr float CarTabH = 34.f;
constexpr float CarTabGap = 4.f;

constexpr float SwatchSlotSize = 30.f;
constexpr float SwatchDotSize = 20.f;
constexpr float SwatchSlotGap = 6.f;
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
    if (CarIndex < 0 || CarIndex >= 3) return false;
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

    PillButtonStyle = MakeShared<FButtonStyle>();
    PillButtonStyle->SetNormal(FSlateRoundedBoxBrush(
        FLinearColor(0.045f, 0.058f, 0.084f, 0.68f), 18.f,
        FLinearColor(1.f, 1.f, 1.f, 0.18f), 1.1f));
    PillButtonStyle->SetHovered(FSlateRoundedBoxBrush(
        FLinearColor(0.11f, 0.14f, 0.20f, 0.86f), 18.f,
        FLinearColor(1.f, 1.f, 1.f, 0.40f), 1.2f));
    PillButtonStyle->SetPressed(FSlateRoundedBoxBrush(
        FLinearColor(0.07f, 0.09f, 0.13f, 0.94f), 18.f,
        FLinearColor(1.f, 0.58f, 0.16f, 0.70f), 1.2f));
    PillButtonStyle->SetNormalPadding(FMargin(14.f, 8.f));
    PillButtonStyle->SetPressedPadding(FMargin(14.f, 9.f, 14.f, 7.f));

    ActivePillButtonStyle = MakeShared<FButtonStyle>();
    ActivePillButtonStyle->SetNormal(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 1.f, 1.f, 0.20f), 18.f,
        FLinearColor(1.f, 0.88f, 0.72f, 0.78f), 1.4f));
    ActivePillButtonStyle->SetHovered(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 1.f, 1.f, 0.28f), 18.f,
        FLinearColor(1.f, 0.92f, 0.80f, 0.92f), 1.5f));
    ActivePillButtonStyle->SetPressed(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 1.f, 1.f, 0.24f), 18.f,
        FLinearColor(1.f, 0.78f, 0.52f, 0.95f), 1.4f));
    ActivePillButtonStyle->SetNormalPadding(FMargin(14.f, 8.f));
    ActivePillButtonStyle->SetPressedPadding(FMargin(14.f, 9.f, 14.f, 7.f));

    MutedPillButtonStyle = MakeShared<FButtonStyle>();
    MutedPillButtonStyle->SetNormal(FSlateRoundedBoxBrush(
        FLinearColor(0.68f, 0.12f, 0.14f, 0.40f), 18.f,
        FLinearColor(0.98f, 0.34f, 0.34f, 0.85f), 1.4f));
    MutedPillButtonStyle->SetHovered(FSlateRoundedBoxBrush(
        FLinearColor(0.76f, 0.16f, 0.18f, 0.50f), 18.f,
        FLinearColor(1.f, 0.42f, 0.42f, 0.95f), 1.4f));
    MutedPillButtonStyle->SetPressed(FSlateRoundedBoxBrush(
        FLinearColor(0.58f, 0.10f, 0.12f, 0.54f), 18.f,
        FLinearColor(0.98f, 0.34f, 0.34f, 0.95f), 1.4f));
    MutedPillButtonStyle->SetNormalPadding(FMargin(14.f, 8.f));
    MutedPillButtonStyle->SetPressedPadding(FMargin(14.f, 9.f, 14.f, 7.f));

    PrimaryCtaStyle = MakeShared<FButtonStyle>();
    PrimaryCtaStyle->SetNormal(FSlateRoundedBoxBrush(
        FLinearColor(0.97f, 0.98f, 1.0f, 0.95f), 20.f,
        FLinearColor(1.f, 1.f, 1.f, 1.f), 1.f));
    PrimaryCtaStyle->SetHovered(FSlateRoundedBoxBrush(
        FLinearColor(1.0f, 0.74f, 0.30f, 1.0f), 20.f,
        FLinearColor(1.f, 0.86f, 0.56f, 1.f), 1.2f));
    PrimaryCtaStyle->SetPressed(FSlateRoundedBoxBrush(
        FLinearColor(0.94f, 0.52f, 0.12f, 1.0f), 20.f,
        FLinearColor(1.f, 0.70f, 0.34f, 1.f), 1.2f));
    PrimaryCtaStyle->SetNormalPadding(FMargin(24.f, 10.f));
    PrimaryCtaStyle->SetPressedPadding(FMargin(24.f, 11.f, 24.f, 9.f));

    // Refined sharp-cornered editorial Pause action rows (clearly distinct from old centered gray pills)
    PausePrimaryRowStyle = MakeShared<FButtonStyle>();
    PausePrimaryRowStyle->SetNormal(FSlateRoundedBoxBrush(
        FLinearColor(0.96f, 0.97f, 0.99f, 0.97f), 8.f,
        FLinearColor(1.f, 1.f, 1.f, 1.f), 1.f));
    PausePrimaryRowStyle->SetHovered(FSlateRoundedBoxBrush(
        FLinearColor(1.0f, 0.78f, 0.36f, 1.0f), 8.f,
        FLinearColor(1.f, 0.88f, 0.62f, 1.f), 1.2f));
    PausePrimaryRowStyle->SetPressed(FSlateRoundedBoxBrush(
        FLinearColor(0.95f, 0.56f, 0.16f, 1.0f), 8.f,
        FLinearColor(1.f, 0.72f, 0.36f, 1.f), 1.2f));
    PausePrimaryRowStyle->SetNormalPadding(FMargin(0.f));
    PausePrimaryRowStyle->SetPressedPadding(FMargin(0.f));

    PauseSecondaryRowStyle = MakeShared<FButtonStyle>();
    PauseSecondaryRowStyle->SetNormal(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 1.f, 1.f, 0.055f), 8.f,
        FLinearColor(1.f, 1.f, 1.f, 0.18f), 1.1f));
    PauseSecondaryRowStyle->SetHovered(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 1.f, 1.f, 0.12f), 8.f,
        FLinearColor(1.f, 0.62f, 0.18f, 0.72f), 1.3f));
    PauseSecondaryRowStyle->SetPressed(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 0.56f, 0.14f, 0.20f), 8.f,
        FLinearColor(1.f, 0.62f, 0.18f, 0.92f), 1.3f));
    PauseSecondaryRowStyle->SetNormalPadding(FMargin(0.f));
    PauseSecondaryRowStyle->SetPressedPadding(FMargin(0.f));

    PauseUtilityRowStyle = MakeShared<FButtonStyle>();
    PauseUtilityRowStyle->SetNormal(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 1.f, 1.f, 0.035f), 7.f,
        FLinearColor(1.f, 1.f, 1.f, 0.12f), 1.f));
    PauseUtilityRowStyle->SetHovered(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 1.f, 1.f, 0.10f), 7.f,
        FLinearColor(1.f, 1.f, 1.f, 0.34f), 1.1f));
    PauseUtilityRowStyle->SetPressed(FSlateRoundedBoxBrush(
        FLinearColor(1.f, 0.56f, 0.14f, 0.18f), 7.f,
        FLinearColor(1.f, 0.58f, 0.16f, 0.65f), 1.1f));
    PauseUtilityRowStyle->SetNormalPadding(FMargin(10.f, 10.f));
    PauseUtilityRowStyle->SetPressedPadding(FMargin(10.f, 11.f, 10.f, 9.f));

    PauseMutedRowStyle = MakeShared<FButtonStyle>();
    PauseMutedRowStyle->SetNormal(FSlateRoundedBoxBrush(
        FLinearColor(0.72f, 0.14f, 0.14f, 0.34f), 7.f,
        FLinearColor(0.98f, 0.36f, 0.32f, 0.78f), 1.2f));
    PauseMutedRowStyle->SetHovered(FSlateRoundedBoxBrush(
        FLinearColor(0.80f, 0.18f, 0.18f, 0.44f), 7.f,
        FLinearColor(1.f, 0.44f, 0.40f, 0.92f), 1.2f));
    PauseMutedRowStyle->SetPressed(FSlateRoundedBoxBrush(
        FLinearColor(0.62f, 0.12f, 0.12f, 0.48f), 7.f,
        FLinearColor(0.98f, 0.36f, 0.32f, 0.92f), 1.2f));
    PauseMutedRowStyle->SetNormalPadding(FMargin(10.f, 10.f));
    PauseMutedRowStyle->SetPressedPadding(FMargin(10.f, 11.f, 10.f, 9.f));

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
        + SOverlay::Slot()
        [
            BuildGarageLayer()
        ]
        + SOverlay::Slot()
        [
            BuildHoverKeyGuide()
        ]
        + SOverlay::Slot()
        [
            BuildPauseLayer()
        ]
        + SOverlay::Slot()
        [
            BuildHelpModal()
        ]
        + SOverlay::Slot()
        [
            BuildSettingsModal()
        ]
    ];

    ActiveOverlay = StaticCastSharedRef<SApexMenuOverlay>(AsShared());
}

void SApexMenuOverlay::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
    SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

    const AApexPlayerController* PC = Controller.Get();
    if (!PC) return;

    const float Dt = FMath::Clamp(InDeltaTime, 0.f, 0.05f);
    if(PC->GetActiveModal()!=EApexMenuModal::Settings)
    {
        ListeningFor=NAME_None;
        BindingMessage.Reset();
    }
    const int32 TargetCar = FMath::Clamp(PC->GetSelectedCarIndex(), 0, 2);

    if (!bGlideInitialized)
    {
        bGlideInitialized = true;
        CarGlidePos = float(TargetCar);
        CarGlideVel = 0.f;
    }
    else
    {
        // Critically-damped spring glide for the liquid glass vehicle selector capsule
        const float CarDiff = float(TargetCar) - CarGlidePos;
        const float CarAccel = CarDiff * 240.f - CarGlideVel * 26.f;
        CarGlideVel += CarAccel * Dt;
        CarGlidePos += CarGlideVel * Dt;
        if (FMath::Abs(CarDiff) < 0.002f && FMath::Abs(CarGlideVel) < 0.01f)
        {
            CarGlidePos = float(TargetCar);
            CarGlideVel = 0.f;
        }
    }

    if (CarGlideHighlight.IsValid())
    {
        // Anchor gliding vehicle highlight to real measured slot layout when available.
        float GlideX = CarGlidePos * (CarTabW + CarTabGap);
        if (CarTrackOverlay.IsValid() && CarTabWidgets[0].IsValid() && CarTabWidgets[2].IsValid())
        {
            const FGeometry& TrackGeo = CarTrackOverlay->GetTickSpaceGeometry();
            const FGeometry& FirstGeo = CarTabWidgets[0]->GetTickSpaceGeometry();
            const FGeometry& LastGeo = CarTabWidgets[2]->GetTickSpaceGeometry();
            if (FirstGeo.GetAbsoluteSize().X > 1.f && LastGeo.GetAbsoluteSize().X > 1.f)
            {
                const float X0 = float(TrackGeo.AbsoluteToLocal(FirstGeo.GetAbsolutePosition()).X);
                const float X2 = float(TrackGeo.AbsoluteToLocal(LastGeo.GetAbsolutePosition()).X);
                GlideX = X0 + (X2 - X0) * (CarGlidePos * 0.5f);
            }
        }

        const float Speed = FMath::Abs(CarGlideVel);
        const float StretchX = 1.f + FMath::Min(0.18f, Speed * 0.022f);
        const float StretchY = 1.f - FMath::Min(0.06f, Speed * 0.007f);
        CarGlideHighlight->SetRenderTransform(
            TOptional<FSlateRenderTransform>(FSlateRenderTransform(FScale2f(StretchX, StretchY), FVector2f(GlideX, 0.f))));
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
    AApexPlayerController* PC = Controller.Get();
    if (!PC) return FReply::Unhandled();

    const FKey Key = InKeyEvent.GetKey();
    const auto* Prefs=GetDefault<UApexPreferences>();
    if (Key == EKeys::Escape || Key==Prefs->KeyFor("PauseMenu"))
    {
        PC->HandlePauseOrBack();
        return FReply::Handled();
    }
    if ((Key == EKeys::Enter || Key == EKeys::Virtual_Gamepad_Accept.GetVirtualKey())
        && PC->GetPlayState() == EApexPlayState::Garage
        && PC->GetActiveModal() == EApexMenuModal::None)
    {
        PC->StartDriving();
        return FReply::Handled();
    }
    if (Key==Prefs->KeyFor("ToggleMute"))
    {
        PC->ToggleMute();
        return FReply::Handled();
    }
    return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

FReply SApexMenuOverlay::OnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Event)
{
    auto* PC=Controller.Get();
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

TSharedRef<SWidget> SApexMenuOverlay::BuildGarageLayer()
{
    // Liquid Glass Car Selector Track (3 fixed-width tabs + continuous gliding capsule)
    TSharedRef<SHorizontalBox> CarButtonsRow = SNew(SHorizontalBox);
    static const TCHAR* ShortNames[] = {
        TEXT("\u5170\u535A\u57FA\u5C3C"), // 兰博基尼
        TEXT("\u5E15\u52A0\u5C3C"),       // 帕加尼
        TEXT("\u5E03\u52A0\u8FEA"),       // 布加迪
    };
    for (int32 Idx = 0; Idx < 3; ++Idx)
    {
        CarButtonsRow->AddSlot()
        .AutoWidth()
        .Padding(Idx == 0 ? FMargin(0.f) : FMargin(CarTabGap, 0.f, 0.f, 0.f))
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
                .OnClicked_Lambda([this, Idx]()
                {
                    if (AApexPlayerController* PC = Controller.Get())
                    {
                        PC->SelectCar(Idx);
                    }
                    return FReply::Handled();
                })
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(ShortNames[Idx]))
                    .Font(FontBold(11))
                    .ColorAndOpacity_Lambda([this, Idx]() -> FSlateColor
                    {
                        const float Dist = FMath::Abs(CarGlidePos - float(Idx));
                        const float Weight = 1.f - FMath::Clamp(Dist, 0.f, 1.f);
                        return FSlateColor(FMath::Lerp(ColTextSub, ColTextMain, Weight));
                    })
                ]
            ]
        ];
    }

    TSharedRef<SWidget> LiquidCarSelector = SNew(SBorder)
        .BorderImage(TrackBrush.Get())
        .Padding(FMargin(3.f))
        [
            SAssignNew(CarTrackOverlay, SOverlay)
            // Gliding Liquid Glass highlight capsule
            + SOverlay::Slot()
            .HAlign(HAlign_Left)
            .VAlign(VAlign_Center)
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
                        SNew(SBox)
                        .HeightOverride(2.f)
                        [
                            SNew(SBorder).BorderImage(LiquidSpecBrush.Get())
                        ]
                    ]
                ]
            ]
            // Clickable car labels on top of gliding glass highlight
            + SOverlay::Slot()
            .HAlign(HAlign_Left)
            .VAlign(VAlign_Center)
            [
                CarButtonsRow
            ]
        ];

    // Intrinsically centered per-button paint swatches:
    // Each swatch uses zero button content padding and stacks its concentric outer ring
    // and inner color dot inside a shared 30x30 HAlign_Center/VAlign_Center SOverlay so
    // ring and dot centers are strictly identical across every swatch and DPI scale.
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
                .OnClicked_Lambda([this, SwatchIdx]()
                {
                    if (AApexPlayerController* PC = Controller.Get())
                    {
                        PC->SelectPaint(SwatchIdx);
                    }
                    return FReply::Handled();
                })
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

    return SNew(SOverlay)
        .Visibility_Lambda([this]()
        {
            const AApexPlayerController* PC = Controller.Get();
            return (PC && PC->GetPlayState() == EApexPlayState::Garage)
                ? EVisibility::SelfHitTestInvisible
                : EVisibility::Collapsed;
        })

        // Clean Top-Left Brand + Model only
        + SOverlay::Slot()
        .HAlign(HAlign_Left)
        .VAlign(VAlign_Top)
        .Padding(FMargin(44.f, 36.f, 0.f, 0.f))
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot()
            .AutoHeight()
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Center)
                .Padding(0.f, 0.f, 10.f, 0.f)
                [
                    SNew(SBox)
                    .WidthOverride(24.f)
                    .HeightOverride(3.f)
                    [
                        SNew(SBorder).BorderImage(AccentBarBrush.Get())
                    ]
                ]
                + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Center)
                [
                    SNew(STextBlock)
                    .Text_Lambda([this]()
                    {
                        const AApexPlayerController* PC = Controller.Get();
                        return PC ? PC->GetActiveCarInfo().Brand : FText::FromString(TEXT("LAMBORGHINI"));
                    })
                    .Font(FontBold(12))
                    .ColorAndOpacity(ColAccent)
                    .ShadowOffset(FVector2D(1.f, 1.f))
                    .ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.7f))
                ]
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(0.f, 4.f, 0.f, 0.f)
            [
                SNew(STextBlock)
                .Text_Lambda([this]()
                {
                    const AApexPlayerController* PC = Controller.Get();
                    return PC ? PC->GetActiveCarInfo().Model : FText::FromString(TEXT("AVENTADOR SVJ"));
                })
                .Font(FontBold(38))
                .ColorAndOpacity(ColTextMain)
                .ShadowOffset(FVector2D(0.f, 2.f))
                .ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.72f))
            ]
        ]

        // Clean Top-Right Utility Pills (Mute / Settings / Help [Hover + Click] / Exit)
        + SOverlay::Slot()
        .HAlign(HAlign_Right)
        .VAlign(VAlign_Top)
        .Padding(FMargin(0.f, 34.f, 40.f, 0.f))
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot()
            .AutoWidth()
            .Padding(0.f, 0.f, 8.f, 0.f)
            [
                SNew(SButton)
                .ButtonStyle(SwatchButtonStyle.Get())
                .ContentPadding(FMargin(0.f))
                .OnClicked_Lambda([this]()
                {
                    if (AApexPlayerController* PC = Controller.Get()) PC->ToggleMute();
                    return FReply::Handled();
                })
                [
                    SNew(SBorder)
                    .Padding(FMargin(14.f, 8.f))
                    .BorderImage_Lambda([this]() -> const FSlateBrush*
                    {
                        const AApexPlayerController* PC = Controller.Get();
                        return (PC && PC->IsAudioMuted()) ? &MutedPillButtonStyle->Normal : &PillButtonStyle->Normal;
                    })
                    [
                        SNew(STextBlock)
                        .Text_Lambda([this]()
                        {
                            const AApexPlayerController* PC = Controller.Get();
                            return (PC && PC->IsAudioMuted())
                                ? FText::FromString(TEXT("\u5DF2\u9759\u97F3")) // 已静音
                                : FText::FromString(TEXT("\u9759\u97F3"));      // 静音
                        })
                        .Font(FontBold(11))
                        .ColorAndOpacity(ColTextMain)
                    ]
                ]
            ]
            + SHorizontalBox::Slot()
            .AutoWidth()
            .Padding(0.f, 0.f, 8.f, 0.f)
            [
                SNew(SButton)
                .ButtonStyle(PillButtonStyle.Get())
                .OnClicked_Lambda([this]()
                {
                    if (AApexPlayerController* PC = Controller.Get()) PC->SetActiveModal(EApexMenuModal::Settings);
                    return FReply::Handled();
                })
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(TEXT("\u8BBE\u7F6E"))) // 设置
                    .Font(FontBold(11))
                    .ColorAndOpacity(ColTextMain)
                ]
            ]
            + SHorizontalBox::Slot()
            .AutoWidth()
            .Padding(0.f, 0.f, 8.f, 0.f)
            [
                SAssignNew(GarageHelpButton, SButton)
                .ButtonStyle(PillButtonStyle.Get())
                .OnClicked_Lambda([this]()
                {
                    bHoverGuideOpen = false;
                    HoverGuideAlpha = 0.f;
                    if (AApexPlayerController* PC = Controller.Get()) PC->SetActiveModal(EApexMenuModal::Help);
                    return FReply::Handled();
                })
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(TEXT("\u5E2E\u52A9"))) // 帮助
                    .Font(FontBold(11))
                    .ColorAndOpacity(ColTextMain)
                ]
            ]
            + SHorizontalBox::Slot()
            .AutoWidth()
            [
                SNew(SButton)
                .ButtonStyle(PillButtonStyle.Get())
                .OnClicked_Lambda([this]()
                {
                    if (AApexPlayerController* PC = Controller.Get()) PC->QuitGame();
                    return FReply::Handled();
                })
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(TEXT("\u9000\u51FA"))) // 退出
                    .Font(FontBold(11))
                    .ColorAndOpacity(ColTextSub)
                ]
            ]
        ]

        // Bottom Floating Liquid Glass Dock (Sliding Vehicle Selector | Centered Swatches | Start Drive)
        + SOverlay::Slot()
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Bottom)
        .Padding(FMargin(24.f, 0.f, 24.f, 34.f))
        [
            SNew(SBorder)
            .BorderImage(DockBrush.Get())
            .Padding(FMargin(14.f, 10.f))
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Center)
                [
                    LiquidCarSelector
                ]
                + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Fill)
                .Padding(14.f, 5.f)
                [
                    SNew(SBox)
                    .WidthOverride(1.f)
                    [
                        SNew(SBorder).BorderImage(DividerBrush.Get())
                    ]
                ]
                + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Center)
                [
                    SwatchButtonsRow
                ]
                + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Fill)
                .Padding(14.f, 5.f)
                [
                    SNew(SBox)
                    .WidthOverride(1.f)
                    [
                        SNew(SBorder).BorderImage(DividerBrush.Get())
                    ]
                ]
                + SHorizontalBox::Slot()
                .AutoWidth()
                .VAlign(VAlign_Center)
                [
                    SNew(SButton)
                    .ButtonStyle(PrimaryCtaStyle.Get())
                    .OnClicked_Lambda([this]()
                    {
                        if (AApexPlayerController* PC = Controller.Get())
                        {
                            PC->StartDriving();
                        }
                        return FReply::Handled();
                    })
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(TEXT("\u5F00\u59CB\u9A7E\u9A76  >"))) // 开始驾驶 >
                        .Font(FontBold(13))
                        .ColorAndOpacity(ColDarkInk)
                    ]
                ]
            ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildHoverKeyGuide()
{
    return SNew(SOverlay)
        + SOverlay::Slot()
        .HAlign(HAlign_Right)
        .VAlign(VAlign_Top)
        .Padding(FMargin(0.f, 76.f, 40.f, 0.f))
        [
            SAssignNew(HoverGuideBox, SBox)
            .WidthOverride(336.f)
            .Visibility_Lambda([this]()
            {
                return (HoverGuideAlpha > 0.01f) ? EVisibility::Visible : EVisibility::Collapsed;
            })
            [
                SNew(SBorder)
                .BorderImage(GlassCardBrush.Get())
                .Padding(FMargin(16.f, 12.f))
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot()
                    .FillWidth(1.f)
                    .Padding(0.f, 0.f, 10.f, 0.f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("Throttle / Brake"), TEXT("油门 / 刹车倒车")) ]
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("SteerLeft / SteerRight"), TEXT("\u8F6C\u5411")) ]
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("SteerLeft + SteerRight"), TEXT("\u6446\u76F4\u524D\u8F6E")) ]
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("Handbrake"), TEXT("后轮手刹")) ]
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("Boost"), TEXT("高速油门")) ]
                    ]
                    + SHorizontalBox::Slot()
                    .FillWidth(1.f)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("Camera"), TEXT("\u5207\u6362\u89C6\u89D2")) ]
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("NextCar"), TEXT("\u5207\u6362\u8F66\u578B")) ]
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("SeasonBack / SeasonNext"), TEXT("\u5207\u6362\u5B63\u8282")) ]
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("AutoDrive / ResetCar"), TEXT("\u667A\u9A7E / \u590D\u4F4D")) ]
                        + SVerticalBox::Slot().AutoHeight() [ MakeCompactKeyPair(TEXT("PauseMenu"), TEXT("\u6682\u505C\u83DC\u5355")) ]
                    ]
                ]
            ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildPauseLayer()
{
    // Modern asymmetric Left Architectural Rail composition:
    // Keeps the frozen vehicle & highway clearly visible across the right viewport
    // while presenting high-contrast editorial typography and purposeful amber accents.
    return SAssignNew(PauseLayerRoot, SBorder)
        .BorderImage(PauseVignetteBrush.Get())
        .Padding(0.f)
        .HAlign(HAlign_Left)
        .VAlign(VAlign_Fill)
        .Visibility_Lambda([this]()
        {
            const AApexPlayerController* PC = Controller.Get();
            return (PC && PC->GetPlayState() == EApexPlayState::Paused && PC->GetActiveModal() == EApexMenuModal::None)
                ? EVisibility::Visible
                : EVisibility::Collapsed;
        })
        [
            SAssignNew(PauseRailPanel, SBox)
            .WidthOverride(374.f)
            [
                SNew(SHorizontalBox)
                // Main left dark obsidian architectural glass rail
                + SHorizontalBox::Slot()
                .FillWidth(1.f)
                [
                    SNew(SBorder)
                    .BorderImage(PauseRailBrush.Get())
                    .Padding(FMargin(36.f, 44.f, 34.f, 32.f))
                    [
                        SNew(SVerticalBox)

                        // Header: purposeful amber micro-bar + APEX INFINITE eyebrow + 已暂停 display title
                        + SVerticalBox::Slot()
                        .AutoHeight()
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot()
                            .AutoWidth()
                            .VAlign(VAlign_Center)
                            .Padding(0.f, 0.f, 10.f, 0.f)
                            [
                                SNew(SBox)
                                .WidthOverride(22.f)
                                .HeightOverride(3.f)
                                [
                                    SNew(SBorder).BorderImage(AccentBarBrush.Get())
                                ]
                            ]
                            + SHorizontalBox::Slot()
                            .AutoWidth()
                            .VAlign(VAlign_Center)
                            [
                                SNew(STextBlock)
                                .Text(FText::FromString(TEXT("APEX INFINITE")))
                                .Font(FontBold(10))
                                .ColorAndOpacity(ColAccent)
                            ]
                        ]
                        + SVerticalBox::Slot()
                        .AutoHeight()
                        .Padding(0.f, 8.f, 0.f, 20.f)
                        [
                            SNew(STextBlock)
                            .Text(FText::FromString(TEXT("\u5DF2\u6682\u505C"))) // 已暂停
                            .Font(FontBold(28))
                            .ColorAndOpacity(ColTextMain)
                        ]

                        // Compact frozen vehicle telemetry strip (active model + live frozen speed & gear)
                        + SVerticalBox::Slot()
                        .AutoHeight()
                        .Padding(0.f, 0.f, 0.f, 28.f)
                        [
                            SNew(SBorder)
                            .BorderImage(PauseTelemetryBrush.Get())
                            .Padding(FMargin(14.f, 11.f))
                            [
                                SNew(SHorizontalBox)
                                + SHorizontalBox::Slot()
                                .FillWidth(1.f)
                                .VAlign(VAlign_Center)
                                [
                                    SNew(SVerticalBox)
                                    + SVerticalBox::Slot()
                                    .AutoHeight()
                                    [
                                        SNew(STextBlock)
                                        .Text_Lambda([this]()
                                        {
                                            const AApexPlayerController* PC = Controller.Get();
                                            return PC ? PC->GetActiveCarInfo().Brand : FText::GetEmpty();
                                        })
                                        .Font(FontBold(8))
                                        .ColorAndOpacity(ColTextMuted)
                                    ]
                                    + SVerticalBox::Slot()
                                    .AutoHeight()
                                    .Padding(0.f, 2.f, 0.f, 0.f)
                                    [
                                        SNew(STextBlock)
                                        .Text_Lambda([this]()
                                        {
                                            const AApexPlayerController* PC = Controller.Get();
                                            return PC ? PC->GetActiveCarInfo().Model : FText::GetEmpty();
                                        })
                                        .Font(FontBold(12))
                                        .ColorAndOpacity(ColTextMain)
                                    ]
                                ]
                                + SHorizontalBox::Slot()
                                .AutoWidth()
                                .VAlign(VAlign_Center)
                                [
                                    SNew(SVerticalBox)
                                    + SVerticalBox::Slot()
                                    .AutoHeight()
                                    .HAlign(HAlign_Right)
                                    [
                                        SNew(STextBlock)
                                        .Text_Lambda([this]()
                                        {
                                            if (const AApexPlayerController* PC = Controller.Get())
                                            {
                                                if (const AApexCar* Car = PC->GetActiveCar())
                                                {
                                                    return FText::FromString(FString::Printf(
                                                        TEXT("%d KM/H"), FMath::RoundToInt32(Car->SpeedKmh())));
                                                }
                                            }
                                            return FText::FromString(TEXT("0 KM/H"));
                                        })
                                        .Font(FontBold(13))
                                        .ColorAndOpacity(ColAccent)
                                    ]
                                    + SVerticalBox::Slot()
                                    .AutoHeight()
                                    .HAlign(HAlign_Right)
                                    .Padding(0.f, 2.f, 0.f, 0.f)
                                    [
                                        SNew(STextBlock)
                                        .Text_Lambda([this]()
                                        {
                                            if (const AApexPlayerController* PC = Controller.Get())
                                            {
                                                if (const AApexCar* Car = PC->GetActiveCar())
                                                {
                                                    return FText::FromString(FString::Printf(
                                                        TEXT("%s  /  %s"), *Car->GearLabel(),
                                                        ApexSeasons::Names[ApexSeasons::Clamp(Car->CurrentSeason())]));
                                                }
                                            }
                                            return FText::GetEmpty();
                                        })
                                        .Font(FontRegular(9))
                                        .ColorAndOpacity(ColTextSub)
                                    ]
                                ]
                            ]
                        ]

                        // Primary Action: 继续驾驶 (high-contrast editorial row with leading amber bar)
                        + SVerticalBox::Slot()
                        .AutoHeight()
                        .Padding(0.f, 0.f, 0.f, 12.f)
                        [
                            SNew(SBox)
                            .HeightOverride(50.f)
                            [
                                SAssignNew(PauseContinueButton, SButton)
                                .ButtonStyle(PausePrimaryRowStyle.Get())
                                .ContentPadding(FMargin(0.f))
                                .HAlign(HAlign_Fill)
                                .VAlign(VAlign_Fill)
                                .OnClicked_Lambda([this]()
                                {
                                    if (AApexPlayerController* PC = Controller.Get())
                                    {
                                        PC->ResumeDriving();
                                    }
                                    return FReply::Handled();
                                })
                                [
                                    SNew(SHorizontalBox)
                                    + SHorizontalBox::Slot()
                                    .AutoWidth()
                                    .VAlign(VAlign_Fill)
                                    .Padding(4.f, 6.f, 14.f, 6.f)
                                    [
                                        SNew(SBox)
                                        .WidthOverride(4.f)
                                        [
                                            SNew(SBorder).BorderImage(AccentBarBrush.Get())
                                        ]
                                    ]
                                    + SHorizontalBox::Slot()
                                    .FillWidth(1.f)
                                    .VAlign(VAlign_Center)
                                    [
                                        SNew(STextBlock)
                                        .Text(FText::FromString(TEXT("\u7EE7\u7EED\u9A7E\u9A76"))) // 继续驾驶
                                        .Font(FontBold(14))
                                        .ColorAndOpacity(ColDarkInk)
                                    ]
                                    + SHorizontalBox::Slot()
                                    .AutoWidth()
                                    .VAlign(VAlign_Center)
                                    .Padding(0.f, 0.f, 14.f, 0.f)
                                    [
                                        SNew(SBorder)
                                        .BorderImage(KeyCapDarkBrush.Get())
                                        .Padding(FMargin(7.f, 3.f))
                                        [
                                            SNew(STextBlock)
                                            .Text_Lambda([]{return FText::FromString(GetDefault<UApexPreferences>()->KeyLabel("PauseMenu"));})
                                            .Font(FontBold(8))
                                            .ColorAndOpacity(ColDarkInk)
                                        ]
                                    ]
                                ]
                            ]
                        ]

                        // Secondary Action: 返回车库 (architectural left-aligned row, retains active vehicle)
                        + SVerticalBox::Slot()
                        .AutoHeight()
                        .Padding(0.f, 0.f, 0.f, 24.f)
                        [
                            SNew(SBox)
                            .HeightOverride(48.f)
                            [
                                SAssignNew(PauseGarageButton, SButton)
                                .ButtonStyle(PauseSecondaryRowStyle.Get())
                                .ContentPadding(FMargin(18.f, 0.f, 16.f, 0.f))
                                .HAlign(HAlign_Fill)
                                .VAlign(VAlign_Center)
                                .OnClicked_Lambda([this]()
                                {
                                    if (AApexPlayerController* PC = Controller.Get())
                                    {
                                        PC->ReturnToGarage();
                                    }
                                    return FReply::Handled();
                                })
                                [
                                    SNew(SHorizontalBox)
                                    + SHorizontalBox::Slot()
                                    .FillWidth(1.f)
                                    .VAlign(VAlign_Center)
                                    [
                                        SNew(STextBlock)
                                        .Text(FText::FromString(TEXT("\u8FD4\u56DE\u8F66\u5E93"))) // 返回车库
                                        .Font(FontBold(13))
                                        .ColorAndOpacity(ColTextMain)
                                    ]
                                    + SHorizontalBox::Slot()
                                    .AutoWidth()
                                    .VAlign(VAlign_Center)
                                    [
                                        SNew(STextBlock)
                                        .Text(FText::FromString(TEXT(">")))
                                        .Font(FontBold(13))
                                        .ColorAndOpacity(ColTextSub)
                                    ]
                                ]
                            ]
                        ]

                        // Hairline divider
                        + SVerticalBox::Slot()
                        .AutoHeight()
                        .Padding(0.f, 0.f, 0.f, 18.f)
                        [
                            SNew(SBox)
                            .HeightOverride(1.f)
                            [
                                SNew(SBorder).BorderImage(DividerBrush.Get())
                            ]
                        ]

                        // Utility strip: 设置 | 帮助 | 静音
                        + SVerticalBox::Slot()
                        .AutoHeight()
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot()
                            .FillWidth(1.f)
                            .Padding(0.f, 0.f, 6.f, 0.f)
                            [
                                SAssignNew(PauseSettingsButton, SButton)
                                .ButtonStyle(PauseUtilityRowStyle.Get())
                                .HAlign(HAlign_Center)
                                .VAlign(VAlign_Center)
                                .OnClicked_Lambda([this]()
                                {
                                    if (AApexPlayerController* PC = Controller.Get()) PC->SetActiveModal(EApexMenuModal::Settings);
                                    return FReply::Handled();
                                })
                                [
                                    SNew(STextBlock)
                                    .Text(FText::FromString(TEXT("\u8BBE\u7F6E"))) // 设置
                                    .Font(FontBold(11))
                                    .ColorAndOpacity(ColTextMain)
                                ]
                            ]
                            + SHorizontalBox::Slot()
                            .FillWidth(1.f)
                            .Padding(3.f, 0.f)
                            [
                                SAssignNew(PauseHelpButton, SButton)
                                .ButtonStyle(PauseUtilityRowStyle.Get())
                                .HAlign(HAlign_Center)
                                .VAlign(VAlign_Center)
                                .OnClicked_Lambda([this]()
                                {
                                    if (AApexPlayerController* PC = Controller.Get()) PC->SetActiveModal(EApexMenuModal::Help);
                                    return FReply::Handled();
                                })
                                [
                                    SNew(STextBlock)
                                    .Text(FText::FromString(TEXT("\u5E2E\u52A9"))) // 帮助
                                    .Font(FontBold(11))
                                    .ColorAndOpacity(ColTextMain)
                                ]
                            ]
                            + SHorizontalBox::Slot()
                            .FillWidth(1.f)
                            .Padding(6.f, 0.f, 0.f, 0.f)
                            [
                                SAssignNew(PauseMuteButton, SButton)
                                .ButtonStyle(SwatchButtonStyle.Get())
                                .ContentPadding(FMargin(0.f))
                                .HAlign(HAlign_Fill)
                                .VAlign(VAlign_Fill)
                                .OnClicked_Lambda([this]()
                                {
                                    if (AApexPlayerController* PC = Controller.Get()) PC->ToggleMute();
                                    return FReply::Handled();
                                })
                                [
                                    SNew(SBorder)
                                    .Padding(FMargin(10.f, 10.f))
                                    .HAlign(HAlign_Center)
                                    .VAlign(VAlign_Center)
                                    .BorderImage_Lambda([this]() -> const FSlateBrush*
                                    {
                                        const AApexPlayerController* PC = Controller.Get();
                                        return (PC && PC->IsAudioMuted())
                                            ? &PauseMutedRowStyle->Normal
                                            : &PauseUtilityRowStyle->Normal;
                                    })
                                    [
                                        SNew(STextBlock)
                                        .Text_Lambda([this]()
                                        {
                                            const AApexPlayerController* PC = Controller.Get();
                                            return (PC && PC->IsAudioMuted())
                                                ? FText::FromString(TEXT("\u5DF2\u9759\u97F3")) // 已静音
                                                : FText::FromString(TEXT("\u9759\u97F3"));      // 静音
                                        })
                                        .Font(FontBold(11))
                                        .ColorAndOpacity(ColTextMain)
                                    ]
                                ]
                            ]
                        ]

                        // Flexible spacer pushing minimal footer cleanly to bottom of left rail
                        + SVerticalBox::Slot()
                        .FillHeight(1.f)
                        [
                            SNew(SSpacer)
                        ]

                        // Minimal footer hint
                        + SVerticalBox::Slot()
                        .AutoHeight()
                        [
                            SNew(STextBlock)
                            .Text_Lambda([]{return FText::FromString(GetDefault<UApexPreferences>()->KeyLabel("PauseMenu")+TEXT("  继续驾驶"));})
                            .Font(FontRegular(9))
                            .ColorAndOpacity(ColTextMuted)
                        ]
                    ]
                ]
                // Razor-sharp 1px luminous right hairline edge of sidebar rail
                + SHorizontalBox::Slot()
                .AutoWidth()
                [
                    SNew(SBox)
                    .WidthOverride(1.f)
                    [
                        SNew(SBorder).BorderImage(PauseRailEdgeBrush.Get())
                    ]
                ]
            ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildHelpModal()
{
    return SNew(SBorder)
        .BorderImage(ScrimBrush.Get())
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        .Visibility_Lambda([this]()
        {
            const AApexPlayerController* PC = Controller.Get();
            return (PC && PC->GetActiveModal() == EApexMenuModal::Help)
                ? EVisibility::Visible
                : EVisibility::Collapsed;
        })
        [
            SNew(SBox)
            .WidthOverride(520.f)
            [
                SNew(SBorder)
                .BorderImage(GlassCardBrush.Get())
                .Padding(FMargin(30.f, 26.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .Padding(0.f, 0.f, 0.f, 16.f)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot()
                        .FillWidth(1.f)
                        .VAlign(VAlign_Center)
                        [
                            SNew(STextBlock)
                            .Text(FText::FromString(TEXT("\u64CD\u4F5C\u8BF4\u660E"))) // 操作说明
                            .Font(FontBold(18))
                            .ColorAndOpacity(ColTextMain)
                        ]
                        + SHorizontalBox::Slot()
                        .AutoWidth()
                        .VAlign(VAlign_Center)
                        [
                            SNew(SButton)
                            .ButtonStyle(PillButtonStyle.Get())
                            .OnClicked_Lambda([this]()
                            {
                                if (AApexPlayerController* PC = Controller.Get()) PC->SetActiveModal(EApexMenuModal::None);
                                return FReply::Handled();
                            })
                            [
                                SNew(STextBlock)
                                .Text(FText::FromString(TEXT("\u5173\u95ED"))) // 关闭
                                .Font(FontBold(11))
                                .ColorAndOpacity(ColTextMain)
                            ]
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
                    [
                        SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(DividerBrush.Get()) ]
                    ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("Throttle / Brake"), TEXT("向前加速 / 刹停后继续按住倒车")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("SteerLeft / SteerRight"), TEXT("转向，松开后只轻轻回正")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("SteerLeft + SteerRight"), TEXT("\u6446\u76F4\u524D\u8F6E\u5E76\u4FDD\u6301\u822A\u5411")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("Handbrake"), TEXT("转向时轻点短漂，持续按住可连续摆尾")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("Boost"), TEXT("按住高速行驶")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("Camera"), TEXT("\u5207\u6362\u9A7E\u9A76\u89C6\u89D2")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("NextCar"), TEXT("\u5207\u6362\u8F66\u578B")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("SeasonBack / SeasonNext"), TEXT("\u5207\u6362\u5B63\u8282")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("AutoDrive / ResetCar"), TEXT("\u667A\u80FD\u9A7E\u9A76 / \u56DE\u5230\u8DEF\u9762")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("ToggleMute"), TEXT("\u9759\u97F3\u5207\u6362")) ]
                    + SVerticalBox::Slot().AutoHeight() [ MakeKeyRow(TEXT("PauseMenu"), TEXT("\u6682\u505C / \u83DC\u5355")) ]
                ]
            ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildSettingsModal()
{
    TSharedRef<SHorizontalBox> CamRow = SNew(SHorizontalBox);
    static const TCHAR* CamNames[] = {
        TEXT("\u8FFD\u5C3E"),       // 追尾
        TEXT("\u5EA7\u8231"),       // 座舱
        TEXT("\u5F15\u64CE\u76D6"), // 引擎盖
        TEXT("\u822A\u62CD"),       // 航拍
    };
    for (int32 i = 0; i < 4; ++i)
    {
        CamRow->AddSlot()
        .AutoWidth()
        .Padding(i == 0 ? FMargin(0.f) : FMargin(5.f, 0.f, 0.f, 0.f))
        [
            MakeTogglePill(
                CamNames[i],
                [this, i]()
                {
                    const AApexPlayerController* PC = Controller.Get();
                    return PC && PC->GetCurrentCameraIndex() == i;
                },
                [this, i]()
                {
                    if (AApexPlayerController* PC = Controller.Get()) PC->SetCameraView(i);
                })
        ];
    }

    TSharedRef<SHorizontalBox> SeasonRow = SNew(SHorizontalBox);
    for (int32 i = 0; i < ApexSeasons::Count; ++i)
    {
        SeasonRow->AddSlot()
        .AutoWidth()
        .Padding(i == 0 ? FMargin(0.f) : FMargin(6.f, 0.f, 0.f, 0.f))
        [
            MakeTogglePill(
                ApexSeasons::Names[i],
                [this, i]()
                {
                    const AApexPlayerController* PC = Controller.Get();
                    return PC && PC->GetCurrentSeasonIndex() == i;
                },
                [this, i]()
                {
                    if (AApexPlayerController* PC = Controller.Get()) PC->SetSeason(i);
                })
        ];
    }

    TSharedRef<SHorizontalBox> AssistRow = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()
        [
            MakeTogglePill(
                TEXT("\u5173\u95ED"), // 关闭
                [this]() { const AApexPlayerController* PC = Controller.Get(); return PC && !PC->IsSmartDriveEnabled(); },
                [this]() { if (AApexPlayerController* PC = Controller.Get()) PC->SetSmartDrive(false); })
        ]
        + SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
        [
            MakeTogglePill(
                TEXT("\u5F00\u542F"), // 开启
                [this]() { const AApexPlayerController* PC = Controller.Get(); return PC && PC->IsSmartDriveEnabled(); },
                [this]() { if (AApexPlayerController* PC = Controller.Get()) PC->SetSmartDrive(true); })
        ];

    TSharedRef<SHorizontalBox> QualityRow = SNew(SHorizontalBox);
    static const TCHAR* QualNames[] = {
        TEXT("\u5747\u8861"),       // 均衡
        TEXT("\u9AD8\u753B\u8D28"), // 高画质
        TEXT("\u6781\u81F4"),       // 极致
    };
    for (int32 i = 0; i < 3; ++i)
    {
        const int32 Level = i + 1;
        QualityRow->AddSlot()
        .AutoWidth()
        .Padding(i == 0 ? FMargin(0.f) : FMargin(6.f, 0.f, 0.f, 0.f))
        [
            MakeTogglePill(
                QualNames[i],
                [this, Level]()
                {
                    const AApexPlayerController* PC = Controller.Get();
                    return PC && PC->GetQualityLevel() == Level;
                },
                [this, Level]()
                {
                    if (AApexPlayerController* PC = Controller.Get()) PC->SetQualityLevel(Level);
                })
        ];
    }

    TSharedRef<SHorizontalBox> AudioRow = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()
        [
            MakeTogglePill(
                TEXT("\u5F00\u542F"), // 开启
                [this]() { const AApexPlayerController* PC = Controller.Get(); return PC && !PC->IsAudioMuted(); },
                [this]()
                {
                    if (AApexPlayerController* PC = Controller.Get())
                    {
                        if (PC->IsAudioMuted()) PC->ToggleMute();
                    }
                })
        ]
        + SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
        [
            MakeTogglePill(
                TEXT("\u9759\u97F3"), // 静音
                [this]() { const AApexPlayerController* PC = Controller.Get(); return PC && PC->IsAudioMuted(); },
                [this]()
                {
                    if (AApexPlayerController* PC = Controller.Get())
                    {
                        if (!PC->IsAudioMuted()) PC->ToggleMute();
                    }
                })
        ];

    auto Tabs=SNew(SHorizontalBox);
    auto Pages=SNew(SVerticalBox);
    const TCHAR* Labels[]={TEXT("画面"),TEXT("音频"),TEXT("控制"),TEXT("驾驶")};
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
    auto Rays=Switch([this]{return Controller.IsValid() && Controller->CanRayTrace() && GetDefault<UApexPreferences>()->bRayReflections;},
        [this](bool On){if(auto* PC=Controller.Get()) PC->SetRayReflections(On);});
    AddPage(0,SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("画质预设"),QualityRow)]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("动态阴影"),Shadows)]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("光追反射"),SNew(SBox)
            .IsEnabled_Lambda([this]{return Controller.IsValid() && Controller->CanRayTrace();})[Rays])]
        +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(FontRegular(10)).ColorAndOpacity(ColTextSub)
            .Visibility_Lambda([this]{return Controller.IsValid() && !Controller->CanRayTrace()?EVisibility::Visible:EVisibility::Collapsed;})
            .Text(FText::FromString(TEXT("当前图形设备或模式不支持硬件光追，已使用天空反射。")))]);
    AddPage(1,SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[BuildAudioSliders()]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("声音输出"),AudioRow)]);
    AddPage(2,BuildBindingRows());
    AddPage(3,SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("视角"),CamRow)]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("季节"),SeasonRow)]
        +SVerticalBox::Slot().AutoHeight()[MakeSettingRow(TEXT("智驾"),AssistRow)]);
    return SNew(SBorder)
        .BorderImage(ScrimBrush.Get())
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        .Visibility_Lambda([this]()
        {
            const AApexPlayerController* PC = Controller.Get();
            return (PC && PC->GetActiveModal() == EApexMenuModal::Settings)
                ? EVisibility::Visible
                : EVisibility::Collapsed;
        })
        [
            SNew(SBox)
            .WidthOverride(550.f)
            [
                SNew(SBorder)
                .BorderImage(GlassCardBrush.Get())
                .Padding(FMargin(30.f, 26.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .Padding(0.f, 0.f, 0.f, 16.f)
                    [
                        SNew(SHorizontalBox)
                        + SHorizontalBox::Slot()
                        .FillWidth(1.f)
                        .VAlign(VAlign_Center)
                        [
                            SNew(STextBlock)
                            .Text(FText::FromString(TEXT("\u8BBE\u7F6E"))) // 设置
                            .Font(FontBold(18))
                            .ColorAndOpacity(ColTextMain)
                        ]
                        + SHorizontalBox::Slot()
                        .AutoWidth()
                        .VAlign(VAlign_Center)
                        [
                            SNew(SButton)
                            .ButtonStyle(PillButtonStyle.Get())
                            .OnClicked_Lambda([this]()
                            {
                                if (AApexPlayerController* PC = Controller.Get()) PC->SetActiveModal(EApexMenuModal::None);
                                return FReply::Handled();
                            })
                            [
                                SNew(STextBlock)
                                .Text(FText::FromString(TEXT("\u5B8C\u6210"))) // 完成
                                .Font(FontBold(11))
                                .ColorAndOpacity(ColTextMain)
                            ]
                        ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
                    [
                        SNew(SBox).HeightOverride(1.f)[ SNew(SBorder).BorderImage(DividerBrush.Get()) ]
                    ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[Tabs]
                    + SVerticalBox::Slot().AutoHeight()[Pages]
                ]
            ]
        ];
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

static FText BindingHint(const FString& Actions)
{
    const FString Separator=Actions.Contains(TEXT(" + "))?TEXT(" + "):TEXT(" / ");
    TArray<FString> Names;
    Actions.ParseIntoArray(Names,*Separator);
    for(auto& Name : Names) Name=GetDefault<UApexPreferences>()->KeyLabel(FName(*Name));
    return FText::FromString(FString::Join(Names,*Separator));
}

TSharedRef<SWidget> SApexMenuOverlay::MakeKeyRow(const FString& KeyText, const FString& ActionText)
{
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot()
        .AutoWidth()
        .VAlign(VAlign_Center)
        .Padding(0.f, 4.f, 14.f, 4.f)
        [
            SNew(SBox)
            .MinDesiredWidth(156.f)
            [
                SNew(SBorder)
                .BorderImage(KeyCapBrush.Get())
                .Padding(FMargin(10.f, 5.f))
                .HAlign(HAlign_Center)
                [
                    SNew(STextBlock)
                    .Text_Lambda([KeyText]{return BindingHint(KeyText);})
                    .Font(FontBold(10))
                    .ColorAndOpacity(ColAccent)
                ]
            ]
        ]
        + SHorizontalBox::Slot()
        .FillWidth(1.f)
        .VAlign(VAlign_Center)
        .Padding(0.f, 4.f)
        [
            SNew(STextBlock)
            .Text(FText::FromString(ActionText))
            .Font(FontRegular(11))
            .ColorAndOpacity(ColTextMain)
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::MakeCompactKeyPair(const FString& KeyText, const FString& ActionText)
{
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot()
        .AutoWidth()
        .VAlign(VAlign_Center)
        .Padding(0.f, 2.5f, 8.f, 2.5f)
        [
            SNew(SBox)
            .MinDesiredWidth(52.f)
            [
                SNew(SBorder)
                .BorderImage(KeyCapBrush.Get())
                .Padding(FMargin(6.f, 2.f))
                .HAlign(HAlign_Center)
                [
                    SNew(STextBlock)
                    .Text_Lambda([KeyText]{return BindingHint(KeyText);})
                    .Font(FontBold(9))
                    .ColorAndOpacity(ColAccent)
                ]
            ]
        ]
        + SHorizontalBox::Slot()
        .FillWidth(1.f)
        .VAlign(VAlign_Center)
        .Padding(0.f, 2.5f)
        [
            SNew(STextBlock)
            .Text(FText::FromString(ActionText))
            .Font(FontRegular(9))
            .ColorAndOpacity(ColTextMain)
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::MakeSettingRow(const FString& Label, TSharedRef<SWidget> Controls)
{
    return SNew(SHorizontalBox)
        + SHorizontalBox::Slot()
        .AutoWidth()
        .VAlign(VAlign_Center)
        .Padding(0.f, 7.f, 16.f, 7.f)
        [
            SNew(SBox)
            .WidthOverride(92.f)
            [
                SNew(STextBlock)
                .Text(FText::FromString(Label))
                .Font(FontBold(11))
                .ColorAndOpacity(ColTextSub)
            ]
        ]
        + SHorizontalBox::Slot()
        .FillWidth(1.f)
        .HAlign(HAlign_Right)
        .VAlign(VAlign_Center)
        .Padding(0.f, 7.f)
        [
            Controls
        ];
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
