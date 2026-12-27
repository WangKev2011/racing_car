#include "ApexGarageUI.h"
#include "ApexGraffiti.h"
#include "ApexPlayerController.h"
#include "ApexTuning.h"
#include "Algo/AnyOf.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Templates/UnrealTemplate.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor TuneAccent(1.f, 0.56f, 0.14f);
const FLinearColor TuneSecondary(0.72f, 0.77f, 0.84f);

TSharedRef<STextBlock> TuneText(TAttribute<FText> Text, int32 Size, FLinearColor Color = FLinearColor::White)
{
    return SNew(STextBlock).Text(MoveTemp(Text))
        .Font(FCoreStyle::GetDefaultFontStyle("Bold", Size)).ColorAndOpacity(Color);
}

FText Percent(float Value)
{
    return FText::FromString(FString::Printf(TEXT("%.1f%%"), Value));
}

// Use the slider's native hit testing and thumb travel. Only the annotation is hit-test invisible.
TSharedRef<SWidget> RecommendedTrack(TSharedRef<SSlider> Slider, const FApexTuneSpec& Spec)
{
    const float Fraction = FMath::Clamp((Spec.Recommended - Spec.Min) / (Spec.Max - Spec.Min), 0.f, 1.f);
    const FAnchors Anchor(Fraction, 0.f);
    const FSliderStyle& Style = FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");
    const float ThumbInset = Style.NormalThumbImage.ImageSize.X * 0.5f;
    const auto Recommendation = FText::Format(NSLOCTEXT("ApexTune", "Recommended", "推荐 {0}"), Percent(Spec.Recommended));
    constexpr float CaptionHeight = 20.f;
    constexpr float SliderHeight = 32.f;
    return SNew(SBox).HeightOverride(CaptionHeight + SliderHeight)
        [
            SNew(SOverlay)
            + SOverlay::Slot().VAlign(VAlign_Top).Padding(0.f, CaptionHeight, 0.f, 0.f)
            [ SNew(SBox).HeightOverride(SliderHeight) [ Slider ] ]
            + SOverlay::Slot().Padding(ThumbInset, 0.f)
            [
                SNew(SConstraintCanvas).Visibility(EVisibility::HitTestInvisible)
                + SConstraintCanvas::Slot().Anchors(Anchor).Alignment(FVector2D(0.5f, 0.5f))
                    .Offset(FMargin(0.f, CaptionHeight + SliderHeight * 0.5f, 2.f, 12.f))
                [ SNew(SBorder).Padding(0.f).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(TuneAccent) ]
                + SConstraintCanvas::Slot().Anchors(Anchor).Alignment(FVector2D(0.5f, 0.f))
                    .Offset(FMargin(0.f)).AutoSize(true)
                [ TuneText(Recommendation, 10, TuneSecondary) ]
            ]
        ];
}

struct FSliderEffects
{
    const TCHAR* Low;
    const TCHAR* High;
};

class SApexSliderRow : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SApexSliderRow) : _Tune(nullptr) {}
        SLATE_ARGUMENT(const TCHAR*, Label)
        SLATE_ARGUMENT(const FApexTuneSpec*, Tune)
        SLATE_ARGUMENT(FSliderEffects, Effects)
        SLATE_ARGUMENT(FName, InputTag)
        SLATE_ATTRIBUTE(float, Value)
        SLATE_EVENT(FOnFloatValueChanged, OnValueChanged)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        SetCanTick(false);
        const bool bPercent = Args._Tune != nullptr;
        const float Min = bPercent ? Args._Tune->Min : 0.f;
        const float Max = bPercent ? Args._Tune->Max : 255.f;
        const auto Read = Args._Value;
        const auto Write = Args._OnValueChanged;
        const auto Display = [Read, bPercent]
        {
            return bPercent ? FString::Printf(TEXT("%.1f"), Read.Get()) : FString::FromInt(FMath::RoundToInt(Read.Get()));
        };
        const auto Caption = [bPercent](float Limit, const TCHAR* Effect)
        {
            return FText::FromString(FString::Printf(TEXT("%.0f%s · %s"), Limit, bPercent ? TEXT("%") : TEXT(""), Effect));
        };
        SAssignNew(Slider, SSlider).IndentHandle(!bPercent).RequiresControllerLock(false)
            .MinValue(Min).MaxValue(Max).StepSize(1.f).SliderHandleColor(TuneAccent)
            .Value(Read).OnValueChanged(Write)
            .OnMouseCaptureBegin_Lambda([this]
            {
                // Commit the previous text field before the slider applies the pointer position.
                if (TSharedPtr<SWidget> Overlay = SApexMenuOverlay::GetActiveInstance())
                {
                    FSlateApplication::Get().SetKeyboardFocus(Overlay, EFocusCause::Mouse);
                }
            });
        TSharedRef<SWidget> Track = Slider.ToSharedRef();
        if (bPercent)
        {
            Track = RecommendedTrack(Slider.ToSharedRef(), *Args._Tune);
        }
        else
        {
            Track = SNew(SBox).HeightOverride(34.f) [ Slider.ToSharedRef() ];
        }

        const auto Input = SNew(SEditableTextBox).Tag(Args._InputTag)
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).Justification(ETextJustify::Right)
            .SelectAllTextWhenFocused(true).ClearKeyboardFocusOnCommit(false).SelectAllTextOnCommit(true)
            .Text_Lambda([Display] { return FText::FromString(Display()); })
            .OnKeyDownHandler(this, &SApexSliderRow::OnEditKeyDown)
            .OnTextCommitted_Lambda([this, Min, Max, Display, Write](const FText& Text, ETextCommit::Type)
            {
                const FString Typed = Text.ToString().TrimStartAndEnd();
                // The displayed percentage can be less precise than a dragged value.
                if (bCancelEdit || Typed == Display() || !Typed.IsNumeric() ||
                    !Algo::AnyOf(Typed, [](TCHAR C) { return FChar::IsDigit(C); })) return;
                const double Number = FCString::Atod(*Typed);
                if (FMath::IsFinite(Number))
                {
                    Write.ExecuteIfBound(static_cast<float>(FMath::Clamp(Number, double(Min), double(Max))));
                }
            });
        ChildSlot
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center) [ TuneText(FText::FromString(Args._Label), 12) ]
                + SHorizontalBox::Slot().AutoWidth() [ SNew(SBox).WidthOverride(68.f) [ Input ] ]
            ]
            + SVerticalBox::Slot().AutoHeight() [ Track ]
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Left)
                [ TuneText(Caption(Min, Args._Effects.Low), 10, TuneSecondary) ]
                + SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right)
                [ TuneText(Caption(Max, Args._Effects.High), 10, TuneSecondary) ]
            ]
        ];
    }

private:
    FReply OnEditKeyDown(const FGeometry&, const FKeyEvent& Event)
    {
        const bool bEscape = Event.GetKey() == EKeys::Escape;
        if (!bEscape && Event.GetKey() != EKeys::Enter) return FReply::Unhandled();
        // Moving focus commits once through Slate's normal focus-loss callback.
        TGuardValue<bool> Cancel(bCancelEdit, bEscape);
        if (TSharedPtr<SWidget> Overlay = SApexMenuOverlay::GetActiveInstance())
        {
            FSlateApplication::Get().SetUserFocus(Event.GetUserIndex(), Overlay);
        }
        return FReply::Handled();
    }

    TSharedPtr<SSlider> Slider;
    bool bCancelEdit = false;
};

TSharedRef<STextBlock> TuneStatus(TWeakObjectPtr<AApexPlayerController> Controller)
{
    return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
        .AutoWrapText(true).ColorAndOpacity(TuneSecondary)
        .Text_Lambda([Controller]
        {
            const auto* PC = Controller.Get();
            return PC ? FText::FromString(PC->TuneMessage()) : FText::GetEmpty();
        });
}

FReply BlockBackdrop(const FGeometry&, const FPointerEvent&)
{
    return FReply::Handled();
}
}

TSharedRef<SWidget> SApexMenuOverlay::BuildTuneSliders()
{
    static constexpr FSliderEffects Effects[] = {
        { TEXT("踩油门提速较慢"), TEXT("踩油门提速最快") },
        { TEXT("松手保持转角"), TEXT("松手完全回正") },
        { TEXT("踩脚刹仍会滑行"), TEXT("踩脚刹减速最快") },
        { TEXT("转向较缓"), TEXT("转向更灵敏") },
    };
    static_assert(UE_ARRAY_COUNT(Effects) == static_cast<int32>(EApexTuneParam::Count));
    const auto Rows = SNew(SVerticalBox);
    for (int32 Index = 0; Index < static_cast<int32>(EApexTuneParam::Count); ++Index)
    {
        const auto Param = static_cast<EApexTuneParam>(Index);
        const auto& Spec = ApexTune::Spec(Param);
        const auto Read = [this, Param, Default = Spec.Recommended]
        {
            const auto* PC = Controller.Get();
            return PC ? PC->TuneDraft().Value(Param) : Default;
        };
        Rows->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 6.f)
        [
            SNew(SApexSliderRow).Label(Spec.Label).Tune(&Spec).Effects(Effects[Index])
            .InputTag(FName(*FString::Printf(TEXT("TuneNumeric%d"), Index)))
            .Value_Lambda(Read).OnValueChanged_Lambda([this, Param](float Value)
            {
                if (auto* PC = Controller.Get()) PC->SetTuneValue(Param, Value);
            })
        ];
    }
    return Rows;
}

TSharedRef<SWidget> SApexMenuOverlay::BuildPaintEditor()
{
    const auto UsesFactoryPaint = [this]
    {
        const auto* PC = Controller.Get();
        return !PC || !PC->TuneDraft().bCustomPaint;
    };
    const auto ReadPaint = [this]
    {
        const auto* PC = Controller.Get();
        return PC ? PC->TunePaint() : FLinearColor::White;
    };
    const auto Rows = SNew(SVerticalBox);
    Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
        [ TuneText(FText::FromString(TEXT("车漆")), 16) ]
        + SHorizontalBox::Slot().AutoWidth()
        [
            SNew(SBox).WidthOverride(58.f).HeightOverride(26.f)
            [
                SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .Padding(0.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
                .BorderBackgroundColor_Lambda([ReadPaint, UsesFactoryPaint]
                {
                    return FSlateColor(UsesFactoryPaint() ? FLinearColor(.045f,.064f,.085f) : ReadPaint());
                })
                [
                    SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
                    .Text(FText::FromString(TEXT("原厂色")))
                    .Visibility_Lambda([UsesFactoryPaint]
                    {
                        return UsesFactoryPaint() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
                    })
                ]
            ]
        ]
    ];
    struct FChannel
    {
        const TCHAR* Name;
        FSliderEffects Effects;
        uint8 FColor::* Byte;
        float FLinearColor::* Linear;
    };
    const FChannel Channels[] = {
        { TEXT("红 R"), { TEXT("无红色分量"), TEXT("红色分量最强") }, &FColor::R, &FLinearColor::R },
        { TEXT("绿 G"), { TEXT("无绿色分量"), TEXT("绿色分量最强") }, &FColor::G, &FLinearColor::G },
        { TEXT("蓝 B"), { TEXT("无蓝色分量"), TEXT("蓝色分量最强") }, &FColor::B, &FLinearColor::B },
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Channels); ++Index)
    {
        const auto& Channel = Channels[Index];
        Rows->AddSlot().AutoHeight().Padding(0.f, 2.f, 0.f, 6.f)
        [
            SNew(SApexSliderRow).Label(Channel.Name).Effects(Channel.Effects)
            .InputTag(FName(*FString::Printf(TEXT("PaintNumeric%d"), Index)))
            .Value_Lambda([ReadPaint, Byte = Channel.Byte] { return static_cast<float>(ReadPaint().ToFColorSRGB().*Byte); })
            .OnValueChanged_Lambda([this, Linear = Channel.Linear, ByteField = Channel.Byte](float Value)
            {
                if (auto* PC = Controller.Get())
                {
                    // Edit in display RGB but preserve the other two linear channels exactly.
                    const uint8 Byte = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Value), 0, 255));
                    FLinearColor Paint = PC->TunePaint();
                    if (Paint.ToFColorSRGB().*ByteField == Byte) return;
                    Paint.*Linear = FLinearColor::FromSRGBColor(FColor(Byte, Byte, Byte)).R;
                    PC->SetTunePaint(Paint);
                }
            })
        ];
    }
    // Gloss clear-coat through matte finish, applied live to every body paint slot.
    static const FApexTuneSpec FinishSpec{ TEXT("漆面质感（亮面 ↔ 磨砂 %）"), 0.f, 100.f, 0.f };
    Rows->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 6.f)
    [
        SNew(SApexSliderRow).Label(TEXT("漆面质感")).Tune(&FinishSpec)
        .Effects(FSliderEffects{ TEXT("亮面清漆高光"), TEXT("磨砂哑光") })
        .InputTag(TEXT("PaintFinishNumeric"))
        .Value_Lambda([this]
        {
            const auto* PC = Controller.Get();
            return PC ? PC->TuneFinish() * 100.f : 0.f;
        })
        .OnValueChanged_Lambda([this](float Value)
        {
            if (auto* PC = Controller.Get()) PC->SetTuneFinish(Value / 100.f);
        })
    ];
    Rows->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 8.f)
        [ TuneText(FText::FromString(TEXT("自由涂鸦")), 16) ];
    Rows->AddSlot().AutoHeight() [ SNew(SApexGraffiti).Controller(Controller) ];
    return Rows;
}

TSharedRef<SWidget> SApexMenuOverlay::BuildTuneSlots()
{
    const auto Slots = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5.f, 5.f));
    for (int32 Index = 0; Index < ApexTune::SlotCount; ++Index)
    {
        Slots->AddSlot()
        [
            SNew(SButton).ButtonStyle(PillButtonStyle.Get()).ContentPadding(FMargin(4.f, 3.f))
            .OnClicked_Lambda([this, Index]
            {
                if (auto* PC = Controller.Get()) PC->PickTuneSlot(Index);
                return FReply::Handled();
            })
            [
                SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
                .Text_Lambda([this, Index]
                {
                    const auto* PC = Controller.Get();
                    const bool bFilled = PC && PC->TuneSlotFilled(Index);
                    return FText::FromString(FString::Printf(TEXT("%d · %s"), Index + 1, bFilled ? TEXT("已存") : TEXT("空")));
                })
                .ColorAndOpacity_Lambda([this, Index]
                {
                    const auto* PC = Controller.Get();
                    return FSlateColor(PC && PC->TuneSlot() == Index ? TuneAccent : TuneSecondary);
                })
            ]
        ];
    }
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
        [
            SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
            .Text_Lambda([this]
            {
                const auto* PC = Controller.Get();
                const int32 Slot = PC ? PC->TuneSlot() : INDEX_NONE;
                if (Slot == INDEX_NONE) return FText::FromString(TEXT("当前槽位：未选择"));
                if (!PC->TuneSlotFilled(Slot)) return FText::FromString(FString::Printf(TEXT("待保存到槽位 %d"), Slot + 1));
                return FText::FromString(FString::Printf(TEXT("当前槽位：%d"), Slot + 1));
            })
        ]
        + SVerticalBox::Slot().AutoHeight() [ Slots ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
        [
            SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(TuneSecondary)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
            .Text(FText::FromString(TEXT("选择空槽可将当前方案另存。")))
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildTuneEditor(bool bWorkshop)
{
    const EApexMenuModal Modal = bWorkshop ? EApexMenuModal::Workshop : EApexMenuModal::PreDrive;
    const auto Body = SNew(SScrollBox);
    Body->AddSlot().Padding(0.f, 0.f, 6.f, 18.f) [ BuildTuneSlots() ];
    Body->AddSlot().Padding(0.f, 0.f, 6.f, 8.f) [ TuneText(FText::FromString(TEXT("驾驶调校")), 16) ];
    Body->AddSlot().Padding(0.f, 0.f, 6.f, 4.f) [ BuildTuneSliders() ];
    if (bWorkshop)
    {
        Body->AddSlot().Padding(0.f, 12.f, 6.f, 12.f) [ BuildPaintEditor() ];
    }
    Body->AddSlot().HAlign(HAlign_Left).Padding(0.f, 6.f)
        [ TuneButton(TEXT("恢复出厂设置"), [](AApexPlayerController& PC) { PC.RestoreFactoryTune(); }) ];

    const auto Actions = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 4.f));
    Actions->AddSlot() [ TuneButton(TEXT("保存到槽位"), [](AApexPlayerController& PC) { PC.SaveTuneSlot(); }) ];
    if (bWorkshop)
    {
        Actions->AddSlot() [ TuneButton(TEXT("退出改装"), [](AApexPlayerController& PC) { PC.CloseTuneEditor(); }, true) ];
    }
    else
    {
        Actions->AddSlot() [ TuneButton(TEXT("返回车库"), [](AApexPlayerController& PC) { PC.CloseTuneEditor(); }) ];
        Actions->AddSlot() [ TuneButton(TEXT("进入驾驶"), [](AApexPlayerController& PC) { PC.ConfirmDrive(); }, true) ];
    }

    return SNew(SBorder).BorderImage(ScrimBrush.Get()).Padding(FMargin(12.f))
        .BorderBackgroundColor(FLinearColor(1.f, 1.f, 1.f, bWorkshop ? 0.08f : 1.f))
        .HAlign(HAlign_Right).VAlign(VAlign_Fill)
        .OnMouseButtonDown_Static(&BlockBackdrop)
        .Visibility_Lambda([this, Modal]
        {
            const auto* PC = Controller.Get();
            return PC && PC->GetActiveModal() == Modal && !PC->IsTunePromptOpen() ? EVisibility::Visible : EVisibility::Collapsed;
        })
        [
            SNew(SBox).WidthOverride(470.f)
            [
                SNew(SBorder).BorderImage(GlassCardBrush.Get()).Padding(FMargin(18.f, 14.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 14.f)
                    [ TuneText(FText::FromString(bWorkshop ? TEXT("车辆改装") : TEXT("出发前调校")), 20) ]
                    + SVerticalBox::Slot().FillHeight(1.f) [ Body ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f) [ TuneStatus(Controller) ]
                    + SVerticalBox::Slot().AutoHeight() [ Actions ]
                ]
            ]
        ];
}

TSharedRef<SWidget> SApexMenuOverlay::BuildTunePrompt()
{
    const auto Choice = [this](const TCHAR* Label, int32 Index)
    {
        return TuneButton(Label, [Index](AApexPlayerController& PC) { PC.ResolveTunePrompt(Index); });
    };
    const auto Cancel = Choice(TEXT("取消"), 2);
    PromptCancelButton = Cancel;
    return SNew(SBorder).BorderImage(ScrimBrush.Get()).Padding(12.f)
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        .OnMouseButtonDown_Static(&BlockBackdrop)
        .Visibility_Lambda([this]
        {
            const auto* PC = Controller.Get();
            return PC && PC->IsTunePromptOpen() ? EVisibility::Visible : EVisibility::Collapsed;
        })
        [
            SNew(SBox).WidthOverride(360.f)
            [
                SNew(SBorder).BorderImage(GlassCardBrush.Get()).Padding(FMargin(20.f))
                [
                    SNew(SVerticalBox)
                    + SVerticalBox::Slot().AutoHeight() [ TuneText(FText::FromString(TEXT("保存当前方案？")), 18) ]
                    + SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f) [ TuneStatus(Controller) ]
                    + SVerticalBox::Slot().AutoHeight()
                    [
                        SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.f, 4.f))
                        + SWrapBox::Slot() [ Choice(TEXT("保存"), 0) ]
                        + SWrapBox::Slot() [ Choice(TEXT("放弃"), 1) ]
                        + SWrapBox::Slot() [ Cancel ]
                    ]
                ]
            ]
        ];
}
