#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexPlayerController.h"
#include "UnrealClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "InputKeyEventArgs.h"

namespace
{
struct FVehicleShotView
{
    const TCHAR* Name;
    FVector Offset;
    FVector Target;
    float Fov;
};

const FVehicleShotView ShowroomViews[] = {
    { TEXT("front"), FVector(695, 0, 112), FVector(0, 0, 55), 35.f },
    { TEXT("three-quarter"), FVector(605, 510, 158), FVector(0, 0, 55), 38.f },
    { TEXT("rear"), FVector(-710, 64, 125), FVector(0, 0, 68), 36.f },
    { TEXT("side"), FVector(0, 785, 120), FVector(0, 0, 58), 39.f },
    { TEXT("wheel"), FVector(250, 400, 68), FVector(132, 92, 38), 24.f },
};


}

// Optional showroom/wheel/cockpit capture used for vehicle visual QA:
// -ExecCmds="Automation RunTests ApexInfinite.Vehicle.Shots" -ApexCaptureDir=<dir>
// Add -ApexShotCar=legacy -ApexViewProbe to inspect only its four driving views.
class FApexVehicleShotSequence : public IAutomationLatentCommand
{
public:
    FApexVehicleShotSequence(const FString& InDir, FAutomationTestBase* InTest)
        : Dir(InDir), Test(InTest), Start(FPlatformTime::Seconds()) {}

    bool Update() override
    {
        const double Now = FPlatformTime::Seconds();
        if (Now < WaitUntil || FScreenshotRequest::IsScreenshotRequested()) return false;
        AApexPlayerController* PC = nullptr;
        for (const auto& Context : GEngine->GetWorldContexts())
            if (Context.World() && Context.World()->IsGameWorld())
                PC = Cast<AApexPlayerController>(Context.World()->GetFirstPlayerController());
        if (!PC || !PC->GetActiveCar())
        {
            if (Now - Start < 12.0) return false;
            Test->AddError(TEXT("Vehicle shot capture timed out waiting for the game world"));
            return true;
        }
        AApexCar* Car = PC->GetActiveCar();
        if (!IFileManager::Get().MakeDirectory(*Dir, true))
        {
            Test->AddError(TEXT("Cannot create capture directory"));
            return true;
        }

        switch (Stage)
        {
        case 0:
        {
            PC->EnterGarage(false);
            PC->SetVehiclePreview(true);
            // Optional targeted recheck, e.g. -ApexShotCar=carrera4s.
            FString Requested;
            if (FParse::Value(FCommandLine::Get(), TEXT("ApexShotCar="), Requested))
            {
                while (CarIndex < ApexTune::CarCount && Requested != ApexTune::CarKey(CarIndex)) ++CarIndex;
                if (CarIndex >= ApexTune::CarCount)
                {
                    PC->SetVehiclePreview(false);
                    Test->AddError(TEXT("Unknown vehicle for capture: ") + Requested);
                    return true;
                }
                EndIndex = CarIndex + 1;
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("ApexViewProbe")))
            {
                PC->SetVehiclePreview(false);
                PC->SelectCar(CarIndex);
                PC->StartDriving();
                Car->ResetAtStation(0.);
                PC->SetSmartDrive(true);
                PC->SetCameraView(0);
                Stage = 11;
                WaitUntil = Now + 1.2;
                return false;
            }
            Car->SelectCar(CarIndex);
            PC->SetShowcasePoseOverride(true, ShowroomViews[0].Offset, ShowroomViews[0].Target, ShowroomViews[0].Fov);
            Stage = 1;
            WaitUntil = Now + 0.6;
            return false;
        }
        case 1:
            Car->SelectCar(CarIndex);
            PC->SetVehiclePreview(true);
            PC->SetShowcasePoseOverride(true, ShowroomViews[ViewIndex].Offset, ShowroomViews[ViewIndex].Target, ShowroomViews[ViewIndex].Fov);
            Stage = 2;
            WaitUntil = Now + (ViewIndex == 0 ? 1.6 : .65);
            return false;
        case 2:
        {
            const FString Name = FString::Printf(TEXT("vehicle-%s-%s.png"), ApexTune::CarKey(CarIndex), ShowroomViews[ViewIndex].Name);
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, Name), true, false);
            if (++ViewIndex >= UE_ARRAY_COUNT(ShowroomViews))
            {
                ViewIndex = 0;
                Stage = 3;
                WaitUntil = Now + 0.4;
                return false;
            }
            Stage = 1;
            WaitUntil = Now + 0.4;
            return false;
        }
        case 3:
            PC->SetShowcasePoseOverride(false);
            PC->SetVehiclePreview(false);
            PC->StartDriving();
            // The optional cockpit probe starts on a long straight with a bend in view.
            Car->ResetAtStation(FParse::Param(FCommandLine::Get(), TEXT("ApexNavProbe")) ? 519800. : 10000.);
            PC->SetSmartDrive(true);
            PC->SetCameraView(1);
            Stage = 4;
            WaitUntil = Now + 0.8;
            return false;
        case 4:
            if (FParse::Param(FCommandLine::Get(), TEXT("ApexNavProbe")) && Car->SpeedKmh()<105.)
            {
                if (Now < WaitUntil+14.) return false;
                Test->AddError(TEXT("Cockpit probe did not reach three-digit speed"));
            }
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, FString::Printf(TEXT("vehicle-%s-cockpit.png"), ApexTune::CarKey(CarIndex))), true, false);
            Stage = 5;
            WaitUntil = Now + 0.45;
            return false;
        case 5:
            PC->SetCameraView(0);
            SetKey(PC, EKeys::W, IE_Pressed);
            SetKey(PC, EKeys::LeftShift, IE_Pressed);
            Stage = 6;
            WaitUntil = Now + 1.9;
            return false;
        case 6:
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, FString::Printf(TEXT("vehicle-%s-in-motion.png"), ApexTune::CarKey(CarIndex))), true, false);
            Stage = 7;
            WaitUntil = Now + 0.45;
            return false;
        case 7:
            SetKey(PC, EKeys::W, IE_Released);
            SetKey(PC, EKeys::LeftShift, IE_Released);
            PC->EnterGarage(false);
            PC->SetVehiclePreview(true);
            PC->SetShowcasePoseOverride(true, ShowroomViews[1].Offset, ShowroomViews[1].Target, ShowroomViews[1].Fov);
            CarIndex++;
            Stage = CarIndex < EndIndex ? 1 : 8;
            WaitUntil = Now + 0.6;
            return false;
        case 8:
            PC->SetVehiclePreview(false);
            PC->SetShowcasePoseOverride(false);
            PC->EnterGarage(false);
            PC->SelectCar(ApexTune::CarCount-1);
            Stage = 9;
            WaitUntil = Now + 1.1;
            return false;
        case 9:
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, TEXT("garage-lineup.png")), true, false);
            Stage = 10;
            WaitUntil = Now + 0.5;
            return false;
        case 10:
            PC->SelectCar(0);
            return true;
        case 11:
        {
            static const TCHAR* Views[] = { TEXT("chase"), TEXT("cockpit"), TEXT("hood"), TEXT("aerial") };
            Test->TestEqual(TEXT("Selected vehicle is driving"), Car->CurrentCarIndex(), CarIndex);
            Test->TestEqual(TEXT("Driving camera selected"), Car->CurrentCameraIndex(), ViewIndex);
            if (CarIndex == 1 && ViewIndex == 2)
            {
                FVector Eye;
                FRotator Rotation;
                PC->GetPlayerViewPoint(Eye, Rotation);
                const FVector Local = Car->GetActorTransform().InverseTransformPosition(Eye);
                // The source V12 shell reaches 97.13 cm at the canopy crown.
                Test->TestTrue(TEXT("V12 hood view clears the canopy"), Local.Z > 97.13 && Local.X > 0.);
            }
            const FString Name = FString::Printf(TEXT("vehicle-%s-%s.png"), ApexTune::CarKey(CarIndex), Views[ViewIndex]);
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, Name), true, false);
            Stage = 12;
            WaitUntil = Now + .2;
            return false;
        }
        case 12:
            if (++ViewIndex < 4)
            {
                PC->SetCameraView(ViewIndex);
                Stage = 11;
                WaitUntil = Now + .45;
                return false;
            }
            PC->SetSmartDrive(false);
            PC->SetCameraView(0);
            PC->EnterGarage(false);
            PC->SelectCar(0);
            return true;
        default:
            PC->SetVehiclePreview(false);
            PC->SetShowcasePoseOverride(false);
            return true;
        }
    }

private:
    static void SetKey(AApexPlayerController* PC, FKey Button, EInputEvent Event)
    {
        PC->InputKey(FInputKeyEventArgs(GEngine->GameViewport->Viewport, FInputDeviceId::CreateFromInternalId(0),
            Button, Event, Event == IE_Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
    }

    FString Dir;
    FAutomationTestBase* Test;
    double Start = 0, WaitUntil = 0;
    int32 Stage = 0, CarIndex = 0, ViewIndex = 0, EndIndex = ApexTune::CarCount;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexVehicleShotsTest, "ApexInfinite.Vehicle.Shots",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FApexVehicleShotsTest::RunTest(const FString&)
{
    FString Dir;
    if (FParse::Value(FCommandLine::Get(), TEXT("ApexCaptureDir="), Dir))
    {
        IFileManager::Get().MakeDirectory(*Dir, true);
        ADD_LATENT_AUTOMATION_COMMAND(FApexVehicleShotSequence(Dir, this));
    }
    return true;
}
#endif
