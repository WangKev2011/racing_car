#include "ApexPlayerController.h"
#include "ApexCar.h"

void AApexPlayerController::LoadCarTunes()
{
    for (int32 Car = 0; Car < UE_ARRAY_COUNT(CarTunes); ++Car)
    {
        auto& Setup = CarTunes[Car];
        for (int32 Slot = 0; Slot < UE_ARRAY_COUNT(Setup.Slots); ++Slot)
        {
            FApexTuneProfile Profile;
            if (ApexTune::Load(Car, Slot, Profile)) Setup.Slots[Slot] = MoveTemp(Profile);
        }
        const int32 Active = ApexTune::ActiveSlot(Car);
        if (Active >= 0 && Active < UE_ARRAY_COUNT(Setup.Slots) && Setup.Slots[Active].IsSet())
        {
            Setup.Slot = Active;
            Setup.Session = Setup.Slots[Active].GetValue();
        }
    }
}

bool AApexPlayerController::IsTuneEditor() const
{
    return ActiveModal == EApexMenuModal::Workshop || ActiveModal == EApexMenuModal::PreDrive;
}

bool AApexPlayerController::CanEditTune() const
{
    return !IsTunePromptOpen() && (IsTuneEditor() ||
        (PlayState == EApexPlayState::Paused && ActiveModal == EApexMenuModal::None));
}

const FApexTuneProfile& AApexPlayerController::TuneDraft() const
{
    return IsTuneEditor() ? Preview : CarTunes[SelectedCarIndex].Session;
}

FApexTuneProfile& AApexPlayerController::EditableTune()
{
    return IsTuneEditor() ? Preview : CarTunes[SelectedCarIndex].Session;
}

FLinearColor AApexPlayerController::TunePaint() const
{
    const auto& Profile = TuneDraft();
    return Profile.bCustomPaint ? Profile.Paint : Catalog[SelectedCarIndex].Paints[0].LinearColor;
}

float AApexPlayerController::TuneFinish() const
{
    return TuneDraft().Finish;
}

void AApexPlayerController::BeginTuneEditor(EApexMenuModal Modal)
{
    if (PlayState != EApexPlayState::Garage || ActiveModal != EApexMenuModal::None) return;
    const auto& Setup = CarTunes[SelectedCarIndex];
    Preview = Setup.Session;
    PreviousSlot = Setup.Slot;
    bPreviewDirty = false;
    TuneStatus.Reset();
    TunePrompt = ETunePrompt::None;
    ActiveModal = Modal;
    ApplyUIInputMode();
}

void AApexPlayerController::RequestDrive() { BeginTuneEditor(EApexMenuModal::PreDrive); }
void AApexPlayerController::OpenWorkshop() { BeginTuneEditor(EApexMenuModal::Workshop); }

void AApexPlayerController::ConfirmDrive()
{
    if (ActiveModal != EApexMenuModal::PreDrive || IsTunePromptOpen()) return;
    CarTunes[SelectedCarIndex].Session = MoveTemp(Preview);
    bPreviewDirty = false;
    StartDriving();
}

void AApexPlayerController::ApplyCurrentTune()
{
    if (AApexCar* Car = GetActiveCar()) Car->ApplyTuning(TuneDraft());
}

void AApexPlayerController::MarkTuneChanged()
{
    bPreviewDirty = IsTuneEditor();
    TuneStatus.Reset();
}

void AApexPlayerController::SetTuneValue(EApexTuneParam Param, float Value)
{
    if (!CanEditTune() || Param >= EApexTuneParam::Count || !FMath::IsFinite(Value)) return;
    auto& Profile = EditableTune();
    const float Previous = Profile.Value(Param);
    Profile.SetValue(Param, Value);
    if (Profile.Value(Param) == Previous) return;
    if (AApexCar* Car = GetActiveCar()) Car->SetHandlingTuning(Profile);
    MarkTuneChanged();
}

void AApexPlayerController::SetTunePaint(FLinearColor Color)
{
    if (!CanEditTune() || ActiveModal != EApexMenuModal::Workshop) return;
    auto& Profile = EditableTune();
    Profile.Paint = Color.GetClamped();
    Profile.Paint.A = 1.f;
    Profile.bCustomPaint = true;
    if (AApexCar* Car = GetActiveCar()) Car->SetPaintColor(Profile.Paint);
    MarkTuneChanged();
}

void AApexPlayerController::SetTuneFinish(float Value)
{
    if (!CanEditTune() || !FMath::IsFinite(Value)) return;
    auto& Profile = EditableTune();
    const float Clamped = FMath::Clamp(Value, 0.f, 1.f);
    if (Profile.Finish == Clamped) return;
    Profile.Finish = Clamped;
    if (AApexCar* Car = GetActiveCar()) Car->SetPaintFinish(Clamped);
    MarkTuneChanged();
}

void AApexPlayerController::AddTuneStroke(const FApexStroke& Stroke)
{
    if (!CanEditTune() || ActiveModal != EApexMenuModal::Workshop || Stroke.Points.IsEmpty()) return;
    if (Stroke.Points.Num() > ApexTune::MaxPointsPerStroke) return;
    for (const auto& Point : Stroke.Points)
        if (Point.ContainsNaN() || Point.X < 0 || Point.X > 1 || Point.Y < 0 || Point.Y > 1) return;
    if (Preview.Strokes.Num() >= ApexTune::MaxStrokes)
    {
        TuneStatus = TEXT("已画满 96 笔，可撤销一笔后继续。");
        return;
    }
    Preview.Strokes.Add(Stroke);
    ApplyCurrentTune();
    MarkTuneChanged();
}

void AApexPlayerController::UndoTuneStroke()
{
    if (!CanEditTune() || ActiveModal != EApexMenuModal::Workshop || Preview.Strokes.IsEmpty()) return;
    Preview.Strokes.Pop(EAllowShrinking::No);
    ApplyCurrentTune();
    MarkTuneChanged();
}

void AApexPlayerController::ClearTuneStrokes()
{
    if (!CanEditTune() || ActiveModal != EApexMenuModal::Workshop || Preview.Strokes.IsEmpty()) return;
    Preview.Strokes.Reset();
    ApplyCurrentTune();
    MarkTuneChanged();
}

void AApexPlayerController::RestoreFactoryTune()
{
    if (!CanEditTune()) return;
    if (ActiveModal == EApexMenuModal::Workshop) EditableTune() = FApexTuneProfile{};
    else
    {
        for (int32 I = 0; I < int32(EApexTuneParam::Count); ++I)
        {
            const auto Param = static_cast<EApexTuneParam>(I);
            EditableTune().SetValue(Param, ApexTune::Spec(Param).Recommended);
        }
    }
    ApplyCurrentTune();
    MarkTuneChanged();
}

int32 AApexPlayerController::TuneSlot() const { return CarTunes[SelectedCarIndex].Slot; }

bool AApexPlayerController::TuneSlotFilled(int32 Slot) const
{
    const auto& Slots = CarTunes[SelectedCarIndex].Slots;
    return Slot >= 0 && Slot < UE_ARRAY_COUNT(Slots) && Slots[Slot].IsSet();
}

void AApexPlayerController::PreviewSlot(int32 Slot)
{
    auto& Setup = CarTunes[SelectedCarIndex];
    Setup.Slot = Slot;
    if (Setup.Slots[Slot].IsSet())
    {
        Preview = Setup.Slots[Slot].GetValue();
        ApplyCurrentTune();
        bPreviewDirty = false;
    }
    TuneStatus = Setup.Slots[Slot].IsSet() ? FString::Printf(TEXT("正在预览槽位 %d"), Slot + 1) :
        FString::Printf(TEXT("已选择空槽位 %d，保存即可存入当前方案。"), Slot + 1);
}

void AApexPlayerController::PickTuneSlot(int32 Slot)
{
    if (!IsTuneEditor() || IsTunePromptOpen() ||
        Slot < 0 || Slot >= UE_ARRAY_COUNT(CarTunes[0].Slots) || Slot == TuneSlot()) return;
    if (bPreviewDirty && TuneSlotFilled(Slot))
    {
        TunePrompt = ETunePrompt::SwitchSlot;
        PendingSlot = Slot;
        TuneStatus = FString::Printf(TEXT("切换前要将当前修改保存到槽位 %d 吗？"), TuneSlot() + 1);
        return;
    }
    PreviewSlot(Slot);
}

bool AApexPlayerController::SaveTuneSlot()
{
    if (!IsTuneEditor()) return false;
    auto& Setup = CarTunes[SelectedCarIndex];
    if (!ApexTune::Save(SelectedCarIndex, Setup.Slot, Preview))
    {
        TuneStatus = TEXT("保存失败，请检查本地存储后重试。");
        return false;
    }
    Setup.Slots[Setup.Slot] = Preview;
    if (!ApexTune::SetActiveSlot(SelectedCarIndex, Setup.Slot))
    {
        TuneStatus = TEXT("方案已写入槽位，但未能记住当前选择，请重试。");
        return false;
    }
    Setup.Session = Preview;
    PreviousSlot = Setup.Slot;
    bPreviewDirty = false;
    TuneStatus = FString::Printf(TEXT("已保存到槽位 %d"), Setup.Slot + 1);
    return true;
}

bool AApexPlayerController::IsTunePromptOpen() const { return TunePrompt != ETunePrompt::None; }

void AApexPlayerController::CloseTuneEditor()
{
    if (!IsTuneEditor() || IsTunePromptOpen()) return;
    if (ActiveModal == EApexMenuModal::Workshop || bPreviewDirty)
    {
        TunePrompt = ETunePrompt::Exit;
        TuneStatus = FString::Printf(TEXT("退出前要将当前方案保存到槽位 %d 吗？"), TuneSlot() + 1);
    }
    else FinishTuneEditor();
}

void AApexPlayerController::FinishTuneEditor()
{
    CarTunes[SelectedCarIndex].Slot = PreviousSlot;
    ActiveModal = EApexMenuModal::None;
    bPreviewDirty = false;
    Preview = FApexTuneProfile{};
    TuneStatus.Reset();
    ApplyCurrentTune();
    ApplyUIInputMode();
}

void AApexPlayerController::ResolveTunePrompt(int32 Choice)
{
    if (!IsTunePromptOpen() || Choice < 0 || Choice > 2) return;
    if (Choice == 0 && !SaveTuneSlot()) return;
    const ETunePrompt Action = TunePrompt;
    TunePrompt = ETunePrompt::None;
    TuneStatus.Reset();
    if (Choice == 2) return;
    if (Action == ETunePrompt::SwitchSlot) PreviewSlot(PendingSlot);
    else FinishTuneEditor();
}
