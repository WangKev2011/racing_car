#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexPlayerController.h"
#include "ApexRegions.h"
#include "ApexRoad.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
// Measure sideslip from actual movement, independent of the pilot's target
// angle or any visual wheel animation. The angle wraps when crossing north.
double PilotSlip(const AApexCar& Car, const FVector& Previous)
{
    const FVector Travel = Car.GetActorLocation() - Previous;
    return Travel.SizeSquared2D() > 1. ?
        FMath::FindDeltaAngleDegrees(Travel.Rotation().Yaw, Car.GetActorRotation().Yaw) : 0.;
}

struct FPilotPeak
{
    double Value = 0., Station = 0.;
    void Observe(double Sample, double StationCm)
    {
        if (Sample > Value) { Value = Sample; Station = StationCm * .01; }
    }
};

// Optional rendered probe. Exercise a real F key event and the HUD hit boxes
// on live frames, separate from the accelerated deterministic lap below.
class FApexPilotProbe : public IAutomationLatentCommand
{
public:
    FApexPilotProbe(FAutomationTestBase* InTest, AApexPlayerController* InPC, const FString& InDir)
        : Test(InTest), PC(InPC), Dir(InDir) {}

    bool Update() override
    {
        AApexCar* Car = PC.IsValid() ? PC->GetActiveCar() : nullptr;
        if (!Car || !GEngine->GameViewport || !GEngine->GameViewport->Viewport || !PC->GetHUD())
        {
            Test->AddError(TEXT("Sport pilot probe lost the game viewport"));
            return true;
        }
        const double Now = FPlatformTime::Seconds();
        if (Now > Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Pilot probe stage %d timed out at %.1f m"), Stage, Car->RoadStation()*.01));
            return Finish();
        }
        if (Now < WaitUntil || FScreenshotRequest::IsScreenshotRequested()) return false;
        if (!Pending.IsEmpty())
        {
            if (!IFileManager::Get().Move(*Output, *Pending, true))
                Test->AddError(TEXT("Missing pilot screenshot ") + Output);
            Pending.Reset();
        }
        switch (Stage)
        {
        case 0:
            SavedCar = Car->CurrentCarIndex();
            SavedCamera = Car->CurrentCameraIndex();
            SavedStation = Car->RoadStation();
            PC->SelectCar(0);
            PC->SetSmartDrive(false);
            PC->StartDriving();
            PC->SetCameraView(0);
            Car->ResetAtStation(144300.);
            WaitUntil = Now + .8;
            break;
        case 1:
            Key(IE_Pressed);
            break;
        case 2:
            Key(IE_Released);
            WaitUntil = Now + 2.;
            break;
        case 3:
            Test->TestTrue(TEXT("One F press gives cruise and a clickable cursor"),
                Car->IsAssisted() && !Car->IsSportPilot() && PC->bShowMouseCursor && PC->bEnableClickEvents);
            Capture(TEXT("pilot-cruise.png"));
            break;
        case 4:
        {
            int32 W = 0, H = 0;
            PC->GetViewportSize(W, H);
            const float Scale = FMath::Clamp(H / 820.f, .65f, 1.35f);
            const bool Hit = PC->GetHUD()->UpdateAndDispatchHitBoxClickEvents(FVector2D(W-118.*Scale, H-52.*Scale), IE_Pressed);
            if (!Test->TestTrue(TEXT("Clicking the chase-view AI label selects sport"), Hit && Car->IsSportPilot()))
                return Finish();
            break;
        }
        case 5:
            if (Car->DriftFeedback() < .55f) return false;
            Test->AddInfo(FString::Printf(TEXT("Sport shot at %.1f m, %.1f km/h"), Car->RoadStation()*.01, Car->SpeedKmh()));
            Capture(TEXT("pilot-drift.png"));
            break;
        case 6:
            PC->SetCameraView(1);
            WaitUntil = Now + 1.;
            break;
        case 7:
            // Frame the instrument label on the short straight between the
            // hairpins, where a countersteering spoke won't hide the text.
            if (Car->RoadStation() < 177800.) return false;
            Test->TestTrue(TEXT("Cockpit retains sport mode"), Car->CurrentCameraIndex() == 1 && Car->IsSportPilot());
            Capture(TEXT("pilot-cockpit.png"));
            break;
        case 8:
        {
            FVector Label;
            FVector2D Screen;
            const bool Hit = Car->PilotLabelWorldPosition(Label) && PC->ProjectWorldLocationToScreen(Label, Screen, true)
                && PC->GetHUD()->UpdateAndDispatchHitBoxClickEvents(Screen, IE_Pressed);
            Test->TestTrue(TEXT("Clicking the instrument AI label returns to cruise"), Hit && Car->IsAssisted() && !Car->IsSportPilot());
            Key(IE_Pressed);
            break;
        }
        case 9:
            Key(IE_Released);
            WaitUntil = Now + .1;
            break;
        case 10:
            Test->TestTrue(TEXT("One F press releases control and hides the pilot cursor"),
                !Car->IsAssisted() && !Car->IsSportPilot() && !PC->bShowMouseCursor);
            Car->ResetAtStation(144300.);
            PC->SetCameraView(0);
            Tap(EKeys::Gamepad_FaceButton_Left);
            break;
        case 11:
            Test->TestTrue(TEXT("Controller starts cruise"),Car->IsAssisted() && !Car->IsSportPilot());
            Tap(EKeys::G);
            break;
        case 12:
            Test->TestTrue(TEXT("G selects sport without a mouse"),Car->IsSportPilot());
            Tap(EKeys::Gamepad_DPad_Up);
            break;
        case 13:
            Test->TestTrue(TEXT("Controller returns to cruise"),Car->IsAssisted() && !Car->IsSportPilot());
            Tap(EKeys::H);
            WaitUntil=Now+.65;
            break;
        case 14:
        {
            Test->TestTrue(TEXT("Scenic view hides cursor and disables hit targets"),
                PC->IsScenicView() && !PC->bShowMouseCursor && !PC->bEnableClickEvents);
            int32 W=0,H=0;
            PC->GetViewportSize(W,H);
            const float Scale=FMath::Clamp(H/820.f,.65f,1.35f);
            PC->GetHUD()->UpdateAndDispatchHitBoxClickEvents(FVector2D(W-118.*Scale,H-52.*Scale),IE_Pressed);
            Test->TestTrue(TEXT("Hidden AI target cannot change modes"),Car->IsAssisted() && !Car->IsSportPilot());
            Capture(TEXT("scenic-pass.png"));
            break;
        }
        case 15:
            Tap(EKeys::Gamepad_FaceButton_Top);
            WaitUntil=Now+.5;
            break;
        case 16:
            Test->TestTrue(TEXT("Controller camera change keeps scenic view"),Car->CurrentCameraIndex()==1 && PC->IsScenicView());
            Capture(TEXT("scenic-cockpit.png"));
            break;
        case 17:
            Tap(EKeys::Gamepad_DPad_Down);
            break;
        case 18:
            Test->TestTrue(TEXT("Controller restores assisted HUD"),!PC->IsScenicView() && PC->bShowMouseCursor);
            Tap(EKeys::H);
            break;
        case 19:
            Test->TestTrue(TEXT("H can hide again"),PC->IsScenicView());
            Tap(EKeys::F);
            break;
        default:
            Test->TestTrue(TEXT("Manual takeover restores the HUD"),!PC->IsScenicView() && !Car->IsAssisted());
            return Finish();
        }
        ++Stage;
        return false;
    }

private:
    void Tap(FKey Button)
    {
        Key(IE_Pressed, Button);
        Key(IE_Released, Button);
    }
    void Key(EInputEvent Event,FKey Button=EKeys::F)
    {
        PC->InputKey(FInputKeyEventArgs(GEngine->GameViewport->Viewport, FInputDeviceId::CreateFromInternalId(0),
            Button, Event, Event == IE_Pressed ? 1.f : 0.f, Button.IsGamepadKey(), FPlatformTime::Cycles64()));
    }
    void Capture(const TCHAR* Name)
    {
        Output = FPaths::Combine(Dir, Name);
        Pending = FPaths::Combine(Dir, FGuid::NewGuid().ToString() + TEXT(".png"));
        FScreenshotRequest::RequestScreenshot(Pending, true, false);
    }
    bool Finish()
    {
        PC->SetSmartDrive(false);
        PC->GetActiveCar()->ResetAtStation(SavedStation);
        PC->SetCameraView(SavedCamera);
        PC->EnterGarage(false);
        PC->SelectCar(SavedCar);
        return true;
    }
    FAutomationTestBase* Test;
    TWeakObjectPtr<AApexPlayerController> PC;
    FString Dir, Pending, Output;
    int32 Stage = 0, SavedCar = 0, SavedCamera = 0;
    double SavedStation = 0., WaitUntil = 0., Deadline = FPlatformTime::Seconds() + 90.;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexSportPilotTest, "ApexInfinite.SportPilot",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexSportPilotTest::RunTest(const FString&)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC = World ? Cast<AApexPlayerController>(World->GetFirstPlayerController()) : nullptr;
    AApexCar* Car = PC ? PC->GetActiveCar() : nullptr;
    if (!TestNotNull(TEXT("Possessed car"), Car) || !TestNotNull(TEXT("Road"), Car->Road.Get())) return false;
    const int32 OriginalCar = Car->CurrentCarIndex();
    const double OriginalStation = Car->RoadStation();
    PC->SelectCar(0);
    PC->StartDriving();
    PC->SetSmartDrive(false);
    Car->SetHandlingTuning(FApexTuneProfile{});
    Car->ResetAtStation(0.);
    Car->Road->Stream(0.);
    Car->ToggleSportPilot();
    TestTrue(TEXT("Manual driving ignores the pilot button"), !Car->IsAssisted() && !Car->IsSportPilot());
    Car->ToggleAssist();
    TestTrue(TEXT("Single F action starts ordinary cruise"), Car->IsAssisted() && !Car->IsSportPilot());
    Car->ToggleSportPilot();
    TestTrue(TEXT("Pilot button enables high-speed driving"), Car->IsAssisted() && Car->IsSportPilot());

    constexpr double Dt = 1./90.;
    FPilotPeak Speed, Slip, Offset, SlipRate, SpeedLoss;
    double Distance = 0., LastSlip = 0., Time = 0., MinRoom = DBL_MAX, Tightest = 0.;
    double ApexLeft = 0., ApexRight = 0., LeftSeconds = 0., RightSeconds = 0.;
    double RegionSlip[ApexRegions::Count] = {};
    const int32 Score = Car->DriftScore();
    const int32 Best = Car->BestDriftRating();
    for (int32 I = 0; I < 36000 && Car->RoadStation() < ApexPath::CycleLengthCm; ++I)
    {
        const FVector Previous = Car->GetActorLocation();
        const double LastSpeed = Car->SpeedKmh();
        const double LastStation = Car->RoadStation();
        Car->Step(Dt);
        Time += Dt;
        const double S = Car->RoadStation();
        if (!Car->IsSportPilot() || !FMath::IsFinite(S) || S < LastStation-.1 || S > LastStation+170.)
        {
            AddError(FString::Printf(TEXT("Sport pilot lost progress at %.2f -> %.2f m"), LastStation*.01, S*.01));
            break;
        }
        if (I % 90 == 0) Car->Road->Stream(S);
        const FVector P = Car->GetActorLocation();
        Distance += FVector::Dist2D(Previous, P);
        const FApexRoadFrame Frame = ApexPath::FrameAt(S);
        const double Lateral = FVector::DotProduct(P-Frame.Center, Frame.Right);
        const double Angle = PilotSlip(*Car, Previous);
        const double K = ApexPath::Curvature(S);
        const int32 Region = ApexRegions::Index(S);
        RegionSlip[Region] = FMath::Max(RegionSlip[Region], FMath::Abs(Angle));
        Speed.Observe(Car->SpeedKmh(), S);
        SpeedLoss.Observe(LastSpeed-Car->SpeedKmh(), S);
        Offset.Observe(FMath::Abs(Lateral), S);
        Slip.Observe(FMath::Abs(Angle), S);
        SlipRate.Observe(FMath::Abs(Angle-LastSlip)/Dt, S);
        LastSlip = Angle;
        // Both axles, including the outside tire on the narrower rainforest track.
        const double Along = FVector::DotProduct(Car->GetActorForwardVector(), Frame.Right);
        const double Across = FMath::Abs(FVector::DotProduct(Car->GetActorRightVector(), Frame.Right));
        const double Room = Car->TrackHalfWidthCm() - FMath::Max(
            FMath::Abs(Lateral+Car->FrontAxleX()*Along)+Car->FrontHalfTrack()*Across,
            FMath::Abs(Lateral+Car->RearAxleX()*Along)+Car->RearHalfTrack()*Across);
        if (Room < MinRoom) { MinRoom = Room; Tightest = S*.01; }
        if (K < -.00026)
        {
            ApexLeft = FMath::Max(ApexLeft, -Lateral);
            if (Angle < -20.) LeftSeconds += Dt;
        }
        if (K > .00026)
        {
            ApexRight = FMath::Max(ApexRight, Lateral);
            if (Angle > 20.) RightSeconds += Dt;
        }
    }
    const double Mean = Distance*.036/Time;
    AddInfo(FString::Printf(TEXT("Sport lap %.1f m in %.2f s, mean %.1f km/h, peak %.1f at %.1f m, max loss %.2f km/h per step at %.1f m"),
        Car->RoadStation()*.01, Time, Mean, Speed.Value, Speed.Station, SpeedLoss.Value, SpeedLoss.Station));
    AddInfo(FString::Printf(TEXT("Sport line max offset %.1f cm at %.1f m, min wheel margin %.1f cm at %.1f m, left/right cuts %.1f / %.1f cm"),
        Offset.Value, Offset.Station, MinRoom, Tightest, ApexLeft, ApexRight));
    AddInfo(FString::Printf(TEXT("Sport drift peak %.1f deg at %.1f m, peak slip rate %.1f deg/s at %.1f m, left/right over 20 deg %.2f / %.2f s, region peaks %.1f / %.1f / %.1f / %.1f deg"),
        Slip.Value, Slip.Station, SlipRate.Value, SlipRate.Station, LeftSeconds, RightSeconds,
        RegionSlip[0], RegionSlip[1], RegionSlip[2], RegionSlip[3]));
    TestTrue(TEXT("Completes a lap faster than cruise at factory speed limits"),
        Car->RoadStation() >= ApexPath::CycleLengthCm && Mean >= 130. && Speed.Value >= 210. && Speed.Value <= 380.1);
    TestTrue(TEXT("Keeps four tires on the carriageway without impact speed losses"), MinRoom >= 0. && SpeedLoss.Value < 2.);
    TestTrue(TEXT("Cuts inside both left and right apexes"), ApexLeft > 50. && ApexRight > 50.);
    TestTrue(TEXT("Sustained drifts both directions without snapping"), LeftSeconds > .5 && RightSeconds > .5 && SlipRate.Value < 105.);
    for (double Peak : RegionSlip) TestTrue(TEXT("Automatic drifting in every region"), Peak > 6.);
    TestEqual(TEXT("No drift farming on autopilot"), Car->DriftScore(), Score);
    TestEqual(TEXT("Autopilot never sets a personal best"), Car->BestDriftRating(), Best);

    // Deliberate braking in either mode should win over the pilot and any
    // lingering throttle. The original manual reverse action stays available.
    for (const bool bSport : {false,true})
    {
        Car->ResetAtStation(144300.);
        Car->Road->Stream(Car->RoadStation());
        Car->SetAssisted(true);
        if (bSport) Car->ToggleSportPilot();
        Car->SetBrake(.08f);
        for (int32 I=0; I<90; ++I) Car->Step(Dt);
        TestTrue(TEXT("Brake axis noise keeps pilot active"), Car->IsAssisted() && Car->IsSportPilot()==bSport);
        const double Entry = Car->SpeedKmh();
        Car->SetThrottle(1.f);
        Car->SetBrake(.35f);
        Car->Step(Dt);
        TestTrue(TEXT("Foot brake takes control immediately at the commanded pressure"),
            !Car->IsAssisted() && !Car->IsSportPilot() && Car->EffectiveGas==0.f &&
            FMath::IsNearlyEqual(Car->EffectiveBrake,.35f) && Car->SpeedKmh()<Entry);
        Car->SetThrottle(0.f);
        Car->SetBrake(1.f);
        Car->SetAssisted(true);
        TestFalse(TEXT("Cruise cannot override a held brake"),Car->IsAssisted());
        double MaxLoss=0.;
        for (int32 I=0; I<26; ++I)
        {
            const double Previous=Car->SpeedKmh();
            Car->Step(Dt);
            MaxLoss=FMath::Max(MaxLoss,Previous-Car->SpeedKmh());
        }
        TestTrue(TEXT("No speed discontinuity on brake takeover"), MaxLoss<.8);
        const double After = Car->SpeedKmh();
        for (int32 I=0; I<135; ++I) Car->Step(Dt);
        AddInfo(FString::Printf(TEXT("Brake takeover from %s: %.1f to %.1f km/h in 0.30 s, held %.1f km/h, gear %d, max loss %.3f km/h per step"),
            bSport ? TEXT("sport") : TEXT("cruise"),Entry,After,Car->SpeedKmh(),Car->Gear(),MaxLoss));
        TestTrue(TEXT("Holding the takeover brake stops without selecting reverse"),
            After<Entry && Car->SpeedKmh()<.01 && Car->Gear()>0);
        Car->SetBrake(0.f);
        Car->Step(Dt);
        Car->SetBrake(1.f);
        Car->Step(Dt);
        TestTrue(TEXT("A fresh manual brake press engages reverse after stopping"),Car->Gear()<0 && Car->SpeedKmh()>0.);
        Car->SetBrake(0.f);
    }

    // Change modes during a real slide on the approach to the first hairpin.
    for (int32 Exit = 0; Exit < 4; ++Exit)
    {
        Car->SetHandbrake(0.f);
        Car->SetAssisted(false);
        Car->ResetAtStation(144300.);
        Car->Road->Stream(Car->RoadStation());
        Car->ToggleAssist();
        TestTrue(TEXT("Re-enabling AI always starts in cruise"), Car->IsAssisted() && !Car->IsSportPilot());
        Car->ToggleSportPilot();
        for (int32 I = 0; I < 1800 && FMath::Abs(Car->DriftAngle) < 20.; ++I) Car->Step(Dt);
        if (!TestTrue(TEXT("Entered a hairpin slide before handing over"), FMath::Abs(Car->DriftAngle) >= 20.)) break;
        const double Entry = Car->DriftAngle;
        const double Station = Car->RoadStation();
        if (Exit == 0) Car->ToggleSportPilot();
        else if (Exit == 1) Car->ToggleAssist();
        else if (Exit == 2) Car->SetHandbrake(1.f);
        else Car->SetBrake(1.f);
        TestTrue(TEXT("Takeover leaves only the requested assist mode"), !Car->IsSportPilot() && Car->IsAssisted() == (Exit == 0));
        double PreviousSlip = Entry, MaxRate = 0., Settle = 0.;
        // After manual takeover there is deliberately no steering input.
        // Sample the transition before the unguided car can reach a barrier.
        const int32 SampleCount = Exit == 0 ? 270 : 30;
        for (int32 I = 0; I < SampleCount; ++I)
        {
            const FVector Previous = Car->GetActorLocation();
            Car->Step(Dt);
            const double Current = PilotSlip(*Car, Previous);
            MaxRate = FMath::Max(MaxRate, FMath::Abs(Current-PreviousSlip)/Dt);
            if (Settle == 0. && FMath::Abs(Current) < 2.) Settle = (I+1)*Dt;
            PreviousSlip = Current;
        }
        const FString Recovery = Settle > 0. ? FString::Printf(TEXT("below 2 deg after %.2f s"), Settle) :
            FString::Printf(TEXT("still unwinding after %.2f s"), SampleCount*Dt);
        AddInfo(FString::Printf(TEXT("Sport to %s at %.1f m, entry %.1f deg, final %.1f deg, peak %.1f deg/s, %s"),
            Exit == 0 ? TEXT("cruise") : Exit == 1 ? TEXT("manual") : Exit == 2 ? TEXT("handbrake") : TEXT("foot brake"),
            Station*.01, Entry, PreviousSlip, MaxRate, *Recovery));
        TestTrue(TEXT("Takeover progressively reduces sideslip without a snap"),
            MaxRate < 105. && FMath::Abs(PreviousSlip) < FMath::Abs(Entry));
        if (Exit == 0)
        {
            TestTrue(TEXT("Cruise smoothly unwinds the drift and recentres"),
                Settle > .2 && Settle < 2. && FMath::Abs(PreviousSlip) < 3. &&
                FVector::Dist2D(Car->GetActorLocation(), ApexPath::CenterAt(Car->RoadStation())) < 180.);
        }
        TestTrue(TEXT("No drift credit on takeover"), Car->DriftScore() == Score && Car->DriftAward() == 0);
        Car->SetBrake(0.f);
    }
    // A held direction and a handbrake press take over an existing fast
    // sweep. Do not apply the old pilot slip twice when a new drift begins.
    Car->SetHandbrake(0.f);
    Car->ResetAtStation(46500.);
    Car->Road->Stream(Car->RoadStation());
    Car->SetAssisted(true);
    Car->ToggleSportPilot();
    for (int32 I=0; I<1000 && Car->DriftAngle<9.; ++I) Car->Step(Dt);
    TestTrue(TEXT("Loaded right sweep before manual handbrake takeover"),Car->DriftAngle>=9.);
    Car->SetRight(1.f);
    Car->SetHandbrake(1.f);
    double MaxSlipJump=0.;
    for (int32 I=0; I<27; ++I)
    {
        const double Before=Car->DriftAngle;
        Car->Step(Dt);
        MaxSlipJump=FMath::Max(MaxSlipJump,FMath::Abs(Car->DriftAngle-Before));
    }
    AddInfo(FString::Printf(TEXT("Sport steering takeover max slip change %.3f deg per step"),MaxSlipJump));
    TestTrue(TEXT("A manual slide takes the tail over continuously"),!Car->IsAssisted() && MaxSlipJump<1.5);
    Car->SetRight(0.f);
    Car->SetHandbrake(0.f);
    PC->SetSmartDrive(false);
    Car->ResetAtStation(OriginalStation);
    Car->Road->Stream(OriginalStation);
    PC->EnterGarage(false);
    PC->SelectCar(OriginalCar);
    if (FParse::Param(FCommandLine::Get(), TEXT("ApexPilotProbe")))
    {
        FString Dir;
        if (!FParse::Value(FCommandLine::Get(), TEXT("ApexCaptureDir="), Dir))
            Dir = FPaths::Combine(FPaths::ScreenShotDir(), TEXT("PilotProbe"));
        if (!TestTrue(TEXT("Pilot capture directory"), IFileManager::Get().MakeDirectory(*Dir, true))) return false;
        ADD_LATENT_AUTOMATION_COMMAND(FApexPilotProbe(this, PC, Dir));
    }
    return true;
}
#endif
