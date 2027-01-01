#include "ApexLightingDemo.h"
#include "ApexPlayerController.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "ApexCar.h"
#include "ApexPreferences.h"
#include "AudioMixerBlueprintLibrary.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void TickLightingDemo(AApexPlayerController& PC)
{
    static FString Directory;
    static const bool bCapture = FParse::Value(FCommandLine::Get(), TEXT("ApexDemoDir="), Directory);
    if (!bCapture) return;

    constexpr int32 WarmupFrames = 120;
    constexpr int32 ShotFrames = 300;
    static int32 Frame = -WarmupFrames;
    if (Frame == -WarmupFrames)
    {
        int32 Shot = 0;
        FParse::Value(FCommandLine::Get(), TEXT("ApexDemoShot="), Shot);
        struct FShot { double Station; float Hour; int32 Camera; };
        static constexpr FShot Shots[] = {
            {70000., 8.0f, 0}, {391000., 12.0f, 1}, {710000., 16.75f, 0}
        };
        const auto& Setup = Shots[FMath::Clamp(Shot, 0, UE_ARRAY_COUNT(Shots) - 1)];
        IFileManager::Get().MakeDirectory(*Directory, true);
        auto& Lighting = GetMutableDefault<UApexPreferences>()->Lighting;
        Lighting.bManualTime = true;
        Lighting.TimeOfDay = Setup.Hour;
        PC.ApplyLightingSettings();
        PC.SelectCar(0);
        PC.SelectPaint(3);
        PC.StartDriving();
        PC.GetActiveCar()->ResetAtStation(Setup.Station);
        PC.SetSmartDrive(true);
        PC.SetCameraView(Setup.Camera);
    }
    if (Frame == 0)
    {
        UAudioMixerBlueprintLibrary::StartRecordingOutput(&PC, 10.f);
        UE_LOG(LogTemp, Display, TEXT("Lighting demo start: %.1f m, %.1f km/h"),
            PC.GetActiveCar()->RoadStation() * .01, PC.GetActiveCar()->SpeedKmh());
    }
    if (Frame >= 0 && Frame < ShotFrames)
    {
        const auto File = FPaths::Combine(Directory, FString::Printf(TEXT("frame-%04d.png"), Frame));
        FScreenshotRequest::RequestScreenshot(File, true, false);
    }
    if (Frame == ShotFrames)
    {
        UAudioMixerBlueprintLibrary::StopRecordingOutputToAnyPath(&PC, EAudioRecordingExportType::WavFile,
            TEXT("drive"), Directory);
        UE_LOG(LogTemp, Display, TEXT("Lighting demo end: %.1f m, %.1f km/h"),
            PC.GetActiveCar()->RoadStation() * .01, PC.GetActiveCar()->SpeedKmh());
    }
    // Allow the audio writer to finish before closing the standalone process.
    if (Frame > ShotFrames + 30 && IFileManager::Get().FileSize(*FPaths::Combine(Directory, TEXT("drive.wav"))) > 44)
        FPlatformMisc::RequestExit(false);
    else if (Frame == ShotFrames + 1800)
    {
        UE_LOG(LogTemp, Error, TEXT("Lighting demo audio export timed out in %s"), *Directory);
        FPlatformMisc::RequestExitWithStatus(false, 1);
    }
    ++Frame;
}
#endif
