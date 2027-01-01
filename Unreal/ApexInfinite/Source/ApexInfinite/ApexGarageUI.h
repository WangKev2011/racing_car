#pragma once

#include "CoreMinimal.h"
#include "ApexTuning.h"
#include "Widgets/SCompoundWidget.h"

class AApexPlayerController;
class SButton;
class SVerticalBox;
enum class EApexMenuModal : uint8;
struct FButtonStyle;
struct FSlateBrush;

class SApexMenuOverlay : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SApexMenuOverlay) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AApexPlayerController>, Controller)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);

    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
    virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& Event) override;
    virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

    // Inspection helpers for automated UI verification (ApexUITest.cpp).
    static TSharedPtr<SApexMenuOverlay> GetActiveInstance();
    int32 GetVisibleSwatchCount() const;
    bool GetSwatchCenterDelta(int32 SwatchIndex, FVector2f& OutDeltaPx) const;
    bool GetCarHighlightCenterDelta(int32 CarIndex, FVector2f& OutDeltaPx) const;
    bool GetPausePanelBounds(FVector2f& OutLocalPos, FVector2f& OutSize) const;
    bool ArePauseControlsReady() const;
    bool IsCarHighlightValid() const { return CarGlideHighlight.IsValid(); }
    float GetCarGlidePosition() const { return CarGlidePos.X; }

private:
    void InitStyles();
    TSharedRef<SWidget> BuildGarageLayer();
    TSharedRef<SWidget> BuildCarSelector();
    TSharedRef<SWidget> BuildRegionSelector(bool bPauseRail);
    TSharedRef<SWidget> BuildPaintSwatches();
    TSharedRef<SWidget> BuildHoverKeyGuide();
    TSharedRef<SWidget> BuildPauseLayer();
    TSharedRef<SWidget> BuildTuneSliders();
    TSharedRef<SWidget> BuildTuneEditor(bool bWorkshop);
    TSharedRef<SWidget> BuildTuneSlots();
    TSharedRef<SWidget> BuildPaintEditor();
    TSharedRef<SWidget> BuildTunePrompt();
    TSharedRef<SButton> TuneButton(const TCHAR* Label, TFunction<void(AApexPlayerController&)> Action, bool bPrimary = false);
    TSharedPtr<SWidget> PromptCancelButton;
    EApexMenuModal LastFocusModal{};
    bool bLastPromptOpen = false;
    TSharedRef<SWidget> BuildHelpModal();
    TSharedRef<SWidget> BuildSettingsModal();
    TSharedRef<SWidget> BuildAudioSliders();
    TSharedRef<SWidget> BuildBindingRows();
    int32 SettingsPage=0;
    TSharedRef<SWidget> BuildLightingPage();
    int32 LightingSubPage=0;
    FName ListeningFor=NAME_None;
    FString BindingMessage;
    TSharedRef<SWidget> MakeModal(EApexMenuModal Modal, float Width, const TCHAR* Title,
        const TCHAR* CloseLabel, TSharedRef<SVerticalBox> Rows);
    TSharedRef<SButton> MakeMuteButton(bool bPauseRail);
    TSharedRef<SWidget> BuildPauseTelemetry();
    void AddPauseActions(SVerticalBox& Rail);
    TSharedRef<SWidget> MakeSettingRow(const FString& Label, TSharedRef<SWidget> Controls);
    TSharedRef<SWidget> MakeTogglePill(const FString& Label, TFunction<bool()> IsActive, TFunction<void()> OnClick);

    static TWeakPtr<SApexMenuOverlay> ActiveOverlay;

    TWeakObjectPtr<AApexPlayerController> Controller;

    // Liquid glass continuous gliding vehicle selector state
    bool bGlideInitialized = false;
    FVector2f CarGlidePos = FVector2f::ZeroVector;
    FVector2f CarGlideVel = FVector2f::ZeroVector;

    // Compact hover key guide with automatic dismissal
    bool bHoverGuideOpen = false;
    bool bHoverAutoDismissed = false;
    float HoverGraceTimer = 0.f;
    float HoverStayTimer = 0.f;
    float HoverGuideAlpha = 0.f;

    TSharedPtr<SWidget> CarTrackOverlay;
    TSharedPtr<SWidget> CarTabWidgets[ApexTune::CarCount];
    TSharedPtr<SWidget> CarGlideHighlight;
    TSharedPtr<SWidget> SwatchSlotWidgets[6];
    TSharedPtr<SWidget> SwatchRingWidgets[6];
    TSharedPtr<SWidget> SwatchDotWidgets[6];
    TSharedPtr<SWidget> GarageHelpButton;
    TSharedPtr<SWidget> HoverGuideBox;

    // Pause rail and mouse-accessible action widgets
    TSharedPtr<SWidget> PauseLayerRoot;
    TSharedPtr<SWidget> PauseRailPanel;
    TSharedPtr<SWidget> PauseContinueButton;
    TSharedPtr<SWidget> PauseGarageButton;
    TSharedPtr<SWidget> PauseSettingsButton;
    TSharedPtr<SWidget> PauseHelpButton;
    TSharedPtr<SWidget> PauseMuteButton;

    // Owned Slate brushes and button styles kept alive for the widget lifetime.
    TSharedPtr<FSlateBrush> GlassCardBrush;
    TSharedPtr<FSlateBrush> DockBrush;
    TSharedPtr<FSlateBrush> TrackBrush;
    TSharedPtr<FSlateBrush> LiquidHighlightBrush;
    TSharedPtr<FSlateBrush> LiquidSpecBrush;
    TSharedPtr<FSlateBrush> ScrimBrush;
    TSharedPtr<FSlateBrush> PauseVignetteBrush;
    TSharedPtr<FSlateBrush> PauseRailBrush;
    TSharedPtr<FSlateBrush> PauseRailEdgeBrush;
    TSharedPtr<FSlateBrush> PauseTelemetryBrush;
    TSharedPtr<FSlateBrush> AccentBarBrush;
    TSharedPtr<FSlateBrush> SwatchCircleBrush;
    TSharedPtr<FSlateBrush> SwatchRingActiveBrush;
    TSharedPtr<FSlateBrush> SwatchRingIdleBrush;
    TSharedPtr<FSlateBrush> KeyCapBrush;
    TSharedPtr<FSlateBrush> KeyCapDarkBrush;
    TSharedPtr<FSlateBrush> DividerBrush;

    TSharedPtr<FButtonStyle> PillButtonStyle;
    TSharedPtr<FButtonStyle> ActivePillButtonStyle;
    TSharedPtr<FButtonStyle> MutedPillButtonStyle;
    TSharedPtr<FButtonStyle> PrimaryCtaStyle;
    TSharedPtr<FButtonStyle> PausePrimaryRowStyle;
    TSharedPtr<FButtonStyle> PauseSecondaryRowStyle;
    TSharedPtr<FButtonStyle> PauseUtilityRowStyle;
    TSharedPtr<FButtonStyle> PauseMutedRowStyle;
    TSharedPtr<FButtonStyle> SwatchButtonStyle;
};
