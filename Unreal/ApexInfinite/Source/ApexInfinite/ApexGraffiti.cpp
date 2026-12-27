#include "ApexGraffiti.h"

#include "ApexPlayerController.h"
#include "ApexTuning.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SInvalidationPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
using ApexTune::MaxStrokes;
using ApexTune::MaxPointsPerStroke;
constexpr float InkWidth = 3.f;

const FSlateBrush* InkBrush()
{
    return FCoreStyle::Get().GetBrush("WhiteBrush");
}

void PaintStroke(const FApexStroke& Stroke, const FGeometry& Geometry, FSlateWindowElementList& Elements,
    int32 Layer, const FLinearColor& Tint)
{
    const int32 Count = FMath::Min(Stroke.Points.Num(), MaxPointsPerStroke);
    if (!Count) return;
    const FVector2f Size(Geometry.GetLocalSize());
    const FLinearColor Color = FLinearColor(Stroke.Color) * Tint;
    if (Count == 1)
    {
        const FVector2f Extent(InkWidth, InkWidth);
        const FVector2f Origin = FVector2f(Stroke.Points[0]) * Size - Extent * .5f;
        FSlateDrawElement::MakeBox(Elements, Layer,
            Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Origin)), InkBrush(),
            ESlateDrawEffect::None, Color);
        return;
    }
    TArray<FVector2f> Points;
    Points.Reserve(Count);
    for (int32 I = 0; I < Count; ++I) Points.Add(FVector2f(Stroke.Points[I]) * Size);
    FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points),
        ESlateDrawEffect::None, Color, true, InkWidth);
}

// Only saved ink is cached. Pointer motion paints above this layer.
class SApexSavedInk : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SApexSavedInk) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&)
    {
        SetCanTick(false);
        SetVisibility(EVisibility::HitTestInvisible);
    }

    bool Sync(const AApexPlayerController* PC)
    {
        const TConstArrayView<FApexStroke> Live = PC ? MakeConstArrayView(PC->TuneDraft().Strokes) : TConstArrayView<FApexStroke>();
        const int32 Count = FMath::Min(Live.Num(), MaxStrokes);
        if (Count == Strokes.Num())
        {
            int32 I = 0;
            for (; I < Count; ++I)
            {
                const FApexStroke& Current = Live[I];
                if (Current.Color != Strokes[I].Color || Current.Points != Strokes[I].Points) break;
            }
            if (I == Count) return false;
        }

        Strokes.Reset(Count);
        if (Count > 0) Strokes.Append(Live.GetData(), Count);
        Invalidate(EInvalidateWidgetReason::Paint);
        return true;
    }

    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(260, 270); }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool) const override
    {
        for (const FApexStroke& Stroke : Strokes)
            PaintStroke(Stroke, Geometry, Elements, ++Layer, Style.GetColorAndOpacityTint());
        return Layer;
    }

private:
    TArray<FApexStroke> Strokes;
};

class SApexGraffitiPad : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SApexGraffitiPad) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AApexPlayerController>, Controller)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Controller = Args._Controller;
        SetVisibility(EVisibility::Visible);
        SetClipping(EWidgetClipping::ClipToBounds);
        ChildSlot
        [
            SNew(SBorder).Padding(0).Visibility(EVisibility::HitTestInvisible)
            .BorderImage(InkBrush()).BorderBackgroundColor(FLinearColor(.28f, .30f, .33f))
            [
                SNew(SInvalidationPanel)
                [
                    SAssignNew(SavedInk, SApexSavedInk)
                ]
            ]
        ];
        SavedInk->Sync(Controller.Get());
    }

    FColor BrushColor = FColor::White;

    bool CanRemoveInk() const
    {
        const auto* PC = Controller.Get();
        return User == INDEX_NONE && PC && !PC->TuneDraft().Strokes.IsEmpty();
    }

    FReply RemoveInk(bool bClear)
    {
        if (CanRemoveInk())
        {
            auto* PC = Controller.Get();
            if (bClear) PC->ClearTuneStrokes();
            else PC->UndoTuneStroke();
            SavedInk->Sync(PC);
        }
        return FReply::Handled();
    }

    virtual void Tick(const FGeometry& Geometry, double Now, float Dt) override
    {
        SCompoundWidget::Tick(Geometry, Now, Dt);
        // Profiles can be loaded or reset in place, including replacements of equal length.
        // Slate ticks visible widgets. An unchanged draft leaves the saved ink draw cache intact.
        if (Now >= NextDraftCheck)
        {
            NextDraftCheck = Now + .15;
            SyncDraft();
        }
    }

    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
    {
        Layer = SCompoundWidget::OnPaint(Args, Geometry, Cull, Elements, Layer, Style, bEnabled);
        if (!Pending.Points.IsEmpty())
            PaintStroke(Pending, Geometry, Elements, ++Layer, Style.GetColorAndOpacityTint());
        return Layer;
    }

    virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override
    {
        return E.GetEffectingButton() == EKeys::LeftMouseButton ? Begin(G, E) : FReply::Unhandled();
    }
    virtual FReply OnMouseButtonDoubleClick(const FGeometry& G, const FPointerEvent& E) override
    {
        return OnMouseButtonDown(G, E);
    }
    virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override
    {
        if (!Owns(E)) return FReply::Unhandled();
        if (!E.IsMouseButtonDown(EKeys::LeftMouseButton)) return Finish();
        Sample(G, E, false);
        return FReply::Handled();
    }
    virtual FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override
    {
        return E.GetEffectingButton() == EKeys::LeftMouseButton ? End(G, E) : FReply::Unhandled();
    }
    virtual FReply OnTouchStarted(const FGeometry& G, const FPointerEvent& E) override { return Begin(G, E); }
    virtual FReply OnTouchMoved(const FGeometry& G, const FPointerEvent& E) override
    {
        if (Owns(E)) Sample(G, E, false);
        return FReply::Handled();
    }
    virtual FReply OnTouchEnded(const FGeometry& G, const FPointerEvent& E) override { return End(G, E); }

    virtual void OnMouseCaptureLost(const FCaptureLostEvent& E) override
    {
        if (User == E.UserIndex && Pointer == E.PointerIndex) ResetGesture();
        SCompoundWidget::OnMouseCaptureLost(E);
    }

private:
    TWeakObjectPtr<AApexPlayerController> Controller;
    TSharedPtr<SApexSavedInk> SavedInk;
    FApexStroke Pending;
    int32 User = INDEX_NONE, Pointer = INDEX_NONE;
    bool bTouch = false, bReachedEdge = false;
    double SampleSpacing = 2.0;
    double NextDraftCheck = 0.0;

    bool Owns(const FPointerEvent& E) const
    {
        return User == int32(E.GetUserIndex()) && Pointer == int32(E.GetPointerIndex()) && bTouch == E.IsTouchEvent();
    }

    void SyncDraft()
    {
        if (SavedInk->Sync(Controller.Get()) && !Pending.Points.IsEmpty())
        {
            // A different draft arrived mid-gesture. Consume its eventual release without writing into that draft.
            Pending.Points.Reset();
            Invalidate(EInvalidateWidgetReason::Paint);
        }
    }

    static FVector2D PadUV(const FGeometry& G, const FPointerEvent& E)
    {
        return FVector2D(G.AbsoluteToLocal(E.GetScreenSpacePosition())) / FVector2D(G.GetLocalSize());
    }

    FReply Begin(const FGeometry& G, const FPointerEvent& E)
    {
        if (User != INDEX_NONE) return FReply::Handled();
        auto* PC = Controller.Get();
        if (!PC || PC->TuneDraft().Strokes.Num() >= MaxStrokes) return FReply::Handled();
        const FVector2D Size(G.GetLocalSize());
        if (Size.X <= 0 || Size.Y <= 0 || !G.IsUnderLocation(E.GetScreenSpacePosition())) return FReply::Unhandled();

        SyncDraft();
        User = int32(E.GetUserIndex());
        Pointer = int32(E.GetPointerIndex());
        bTouch = E.IsTouchEvent();
        bReachedEdge = false;
        SampleSpacing = 2.0;
        Pending.Color = BrushColor;
        const FVector2D UV = PadUV(G, E);
        Pending.Points.Add(FVector2D(FMath::Clamp(UV.X, 0., 1.), FMath::Clamp(UV.Y, 0., 1.)));
        Invalidate(EInvalidateWidgetReason::Paint);
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }

    void Sample(const FGeometry& G, const FPointerEvent& E, bool bFinal)
    {
        const FVector2D Size(G.GetLocalSize());
        if (Pending.Points.IsEmpty() || bReachedEdge || Size.X <= 0 || Size.Y <= 0) return;
        const FVector2D From = Pending.Points.Last();
        FVector2D UV = PadUV(G, E);
        const FVector2D Delta = UV - From;
        // Stop at the first crossed edge and hold capture until lift. Re-entry cannot draw a chord.
        double T = 1.0;
        if (UV.X < 0.) T = -From.X / Delta.X;
        else if (UV.X > 1.) T = (1. - From.X) / Delta.X;
        if (UV.Y < 0.) T = FMath::Min(T, -From.Y / Delta.Y);
        else if (UV.Y > 1.) T = FMath::Min(T, (1. - From.Y) / Delta.Y);
        bReachedEdge = T < 1.;
        UV = From + Delta * T;
        UV.X = FMath::Clamp(UV.X, 0., 1.);
        UV.Y = FMath::Clamp(UV.Y, 0., 1.);
        if (UV == From || (!bFinal && !bReachedEdge && ((UV - From) * Size).SizeSquared() < FMath::Square(SampleSpacing))) return;

        // Retain the beginning and recent turns of long drags without splitting the gesture.
        if (Pending.Points.Num() == MaxPointsPerStroke)
        {
            const int32 Half = MaxPointsPerStroke / 2;
            for (int32 I = 1; I < Half; ++I) Pending.Points[I] = Pending.Points[2 * I];
            Pending.Points[Half] = From;
            Pending.Points.SetNum(Half + 1, EAllowShrinking::No);
            SampleSpacing *= 2.0;
        }
        Pending.Points.Add(UV);
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    FReply End(const FGeometry& G, const FPointerEvent& E)
    {
        if (!Owns(E)) return E.IsTouchEvent() ? FReply::Handled() : FReply::Unhandled();
        Sample(G, E, true);
        return Finish();
    }

    FReply Finish()
    {
        SyncDraft();
        auto* PC = Controller.Get();
        if (PC && !Pending.Points.IsEmpty() && PC->TuneDraft().Strokes.Num() < MaxStrokes)
        {
            PC->AddTuneStroke(Pending);
            SavedInk->Sync(PC);
        }
        ResetGesture();
        return FReply::Handled().ReleaseMouseCapture();
    }

    void ResetGesture()
    {
        User = Pointer = INDEX_NONE;
        Pending.Points.Reset();
        Invalidate(EInvalidateWidgetReason::Paint);
    }
};
}

void SApexGraffiti::Construct(const FArguments& InArgs)
{
    const TSharedRef<SApexGraffitiPad> Pad = SNew(SApexGraffitiPad).Controller(InArgs._Controller);
    const TSharedRef<SHorizontalBox> Tools = SNew(SHorizontalBox);
    struct FSwatch { FColor Color; const TCHAR* Name; };
    const FSwatch Palette[] = {
        {FColor::White, TEXT("白色")}, {FColor::Black, TEXT("黑色")}, {FColor(238, 65, 78), TEXT("朱红")},
        {FColor(255, 204, 45), TEXT("金黄")}, {FColor(28, 216, 207), TEXT("青绿")}, {FColor(65, 118, 255), TEXT("钴蓝")}
    };
    for (const FSwatch& Swatch : Palette)
    {
        const FColor Color = Swatch.Color;
        // Leave room for both text actions on a narrow workshop panel.
        Tools->AddSlot().FillWidth(1.f).Padding(0, 0, 3, 0)
        [
            SNew(SButton).ContentPadding(FMargin(1.f, 6.f)).ToolTipText(FText::FromString(Swatch.Name))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .ButtonColorAndOpacity_Lambda([Pad, Color]
            {
                return Pad->BrushColor == Color ? FLinearColor(1.f, .58f, .15f) : FLinearColor(.24f, .26f, .29f);
            })
            .OnClicked_Lambda([Pad, Color] { Pad->BrushColor = Color; return FReply::Handled(); })
            [ SNew(SColorBlock).Color(FLinearColor(Color)).Size(FVector2D(18, 18)).Visibility(EVisibility::HitTestInvisible) ]
        ];
    }
    auto AddAction = [&](const TCHAR* Label, bool bClear)
    {
        Tools->AddSlot().AutoWidth().Padding(3, 0)
        [
            SNew(SButton).Text(FText::FromString(Label)).IsEnabled_Lambda([Pad] { return Pad->CanRemoveInk(); })
            .OnClicked_Lambda([Pad, bClear] { return Pad->RemoveInk(bClear); })
        ];
    };
    AddAction(TEXT("撤销"), false);
    AddAction(TEXT("清空"), true);

    ChildSlot
    [
        SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)
            [ SNew(STextBlock).Text(FText::FromString(TEXT("↑ 车头　·　右侧为车身右侧 →"))) ]
            + SHorizontalBox::Slot().AutoWidth()
            [
                SNew(STextBlock).Text(FText::FromString(TEXT("笔数已满")))
                .Visibility_Lambda([Controller = InArgs._Controller]
                {
                    const auto* PC = Controller.Get();
                    return PC && PC->TuneDraft().Strokes.Num() >= MaxStrokes ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
                })
            ]
        ]
        + SVerticalBox::Slot().FillHeight(1.f)[ Pad ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Tools ]
    ];
}
