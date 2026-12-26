#if WITH_DEV_AUTOMATION_TESTS
#include "ApexPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexWorkshopTest, "ApexInfinite.Workshop.LocalProfiles",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexWorkshopTest::RunTest(const FString&)
{
    FString TestFolder;
    if (!FParse::Value(FCommandLine::Get(), TEXT("ApexTuneDir="), TestFolder) || TestFolder.IsEmpty())
    {
        AddInfo(TEXT("Supply a temporary -ApexTuneDir to exercise disk writes."));
        return true;
    }
    AApexPlayerController* PC = nullptr;
    for (const auto& Context : GEngine->GetWorldContexts())
        if (Context.World() && Context.World()->IsGameWorld())
            PC = Cast<AApexPlayerController>(Context.World()->GetFirstPlayerController());
    if (!TestNotNull(TEXT("Local controller"), PC)) return false;
    TestEqual(TEXT("Eight playable cars have workshop profiles"), ApexTune::CarCount, 8);
    PC->EnterGarage(false);
    for (int32 Car = 0; Car < ApexTune::CarCount; ++Car)
    {
        PC->SelectCar(Car);
        if (FParse::Param(FCommandLine::Get(), TEXT("ApexTuneReadback")))
        {
            TestEqual(TEXT("Last active slot survives restarting the game"), PC->TuneSlot(), 4);
            TestEqual(TEXT("Each car reloads its torque"), PC->TuneDraft().Torque, float(100 + Car * ApexTune::SlotCount + 4));
            TestEqual(TEXT("The active livery reloads"), PC->TuneDraft().Strokes.Num(), 1);
            TestTrue(TEXT("The active paint finish reloads"), FMath::IsNearlyEqual(PC->TuneDraft().Finish, .6f, 1e-4f));
            continue;
        }
        PC->OpenWorkshop();
        for (int32 Slot = 0; Slot < ApexTune::SlotCount; ++Slot)
        {
            PC->PickTuneSlot(Slot);
            PC->RestoreFactoryTune();
            const float Torque = float(100 + Car * ApexTune::SlotCount + Slot);
            PC->SetTuneValue(EApexTuneParam::Torque, Torque);
            PC->SetTunePaint(FLinearColor(.25f, .37f, .48f));
            PC->SetTuneFinish(.6f);
            FApexStroke Stroke;
            Stroke.Color = FColor::Yellow;
            Stroke.Points = { FVector2D(.15,.2), FVector2D(.5,.8), FVector2D(.85,.2) };
            PC->AddTuneStroke(Stroke);
            if (!TestTrue(TEXT("Save the selected car and slot"), PC->SaveTuneSlot())) return false;
            FApexTuneProfile Saved;
            TestTrue(TEXT("Stroke, paint and torque reach disk together"),
                ApexTune::Load(Car, Slot, Saved) && Saved.bCustomPaint &&
                Saved.Paint.Equals(PC->TunePaint(), .005f) && Saved.Torque == Torque &&
                FMath::IsNearlyEqual(Saved.Finish, .6f, 1e-4f) &&
                Saved.Strokes.Num() == 1 && Saved.Strokes[0].Color == Stroke.Color &&
                Saved.Strokes[0].Points.Num() == 3 && Saved.Strokes[0].Points[1].Equals(Stroke.Points[1], .001));
        }
        PC->RestoreFactoryTune();
        TestTrue(TEXT("Factory preview resets paint, drawing and controls"),
            !PC->TuneDraft().bCustomPaint && PC->TuneDraft().Strokes.IsEmpty() &&
            PC->TuneDraft().Torque == 100 && PC->TuneDraft().Finish == 0);
        PC->PickTuneSlot(1);
        TestTrue(TEXT("Switching to an occupied slot asks about edits"), PC->IsTunePromptOpen());
        PC->ResolveTunePrompt(2);
        TestEqual(TEXT("Cancel stays on the edited slot"), PC->TuneSlot(), 4);
        PC->CloseTuneEditor();
        TestTrue(TEXT("Exiting asks for save"), PC->IsTunePromptOpen());
        PC->ResolveTunePrompt(1);
        TestTrue(TEXT("Discard restores the saved appearance and settings"),
            PC->GetActiveModal() == EApexMenuModal::None && PC->TuneDraft().bCustomPaint &&
            PC->TuneDraft().Strokes.Num() == 1 && PC->TuneDraft().Torque == 100 + Car * ApexTune::SlotCount + 4);
        PC->RequestDrive();
        TestTrue(TEXT("Each launch opens pre-drive tuning"), PC->GetActiveModal() == EApexMenuModal::PreDrive);
        PC->SetTuneValue(EApexTuneParam::Brake, 115);
        PC->ConfirmDrive();
        PC->HandlePauseOrBack();
        PC->SetTuneValue(EApexTuneParam::Return, 65);
        PC->ResumeDriving();
        TestTrue(TEXT("Pre-drive and pause changes are applied to this driving session"),
            PC->GetPlayState() == EApexPlayState::Driving && PC->TuneDraft().Brake == 115 && PC->TuneDraft().Return == 65);
        PC->EnterGarage(false);
    }
    return true;
}
#endif
