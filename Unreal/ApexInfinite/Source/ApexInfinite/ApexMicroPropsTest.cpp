#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexMicroProps.h"
#include "ApexPlayerController.h"
#include "ApexRoad.h"
#include "ApexRoadPath.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "HAL/PlatformTime.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace
{
struct FMicroShot
{
    const TCHAR* File;
    double StationCm;
    FVector CamPos;
    FVector Target;
    float Fov;
};

class FMicroShotCommand : public IAutomationLatentCommand
{
public:
    FMicroShotCommand(FAutomationTestBase* InTest, AApexPlayerController* InPC, AApexRoad* InRoad,
        const FMicroShot& InShot, const FString& InDir)
        : PC(InPC), Road(InRoad), Test(InTest), Shot(InShot), Dir(InDir) {}

    bool Update() override
    {
        if (!PC.IsValid() || !PC->GetActiveCar())
        {
            Test->AddError(TEXT("Lost the driving viewport before capturing ") + FString(Shot.File));
            return true;
        }
        const double Now = FPlatformTime::Seconds();
        if (!bViewSet)
        {
            // Move the car to the scene station so the streamed landmarks /
            // nearest-cycle static sites are present while the shot renders.
            PC->GetActiveCar()->ResetAtStation(Shot.StationCm);
            if (Road.IsValid()) Road->Stream(Shot.StationCm);
            for (TActorIterator<AApexMicroProps> It(PC->GetWorld()); It; ++It)
            {
                It->RefreshNow();
                break;
            }
            UWorld* World = PC->GetWorld();
            const FRotator Look = (Shot.Target - Shot.CamPos).Rotation();
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Camera = World->SpawnActor<ACameraActor>(Shot.CamPos, Look, Params);
            if (!Camera || !Camera->GetCameraComponent())
            {
                Test->AddError(TEXT("Could not spawn micro-prop capture camera"));
                return true;
            }
            Camera->GetCameraComponent()->SetFieldOfView(Shot.Fov);
            PC->SetViewTargetWithBlend(Camera, 0.0f);
            bViewSet = true;
            ReadyAt = FPlatformTime::Seconds() + 0.9;
            Deadline = ReadyAt + 30.0;
            return false;
        }
        if (Now > Deadline)
        {
            Test->AddError(TEXT("Timed out waiting for micro-prop screenshot ") + FString(Shot.File));
            if (Camera) { PC->SetViewTargetWithBlend(PC->GetPawn(), 0.0f); Camera->Destroy(); Camera = nullptr; }
            return true;
        }
        if (Now < ReadyAt || FScreenshotRequest::IsScreenshotRequested()) return false;
#if WITH_EDITOR
        if (FAssetCompilingManager::Get().GetNumRemainingAssets() > 0)
        {
            ReadyAt = Now + .35;
            return false;
        }
#endif
        if (PendingFile.IsEmpty())
        {
            PendingFile = FPaths::Combine(Dir, FGuid::NewGuid().ToString() + TEXT(".png"));
            FScreenshotRequest::RequestScreenshot(PendingFile, false, false);
            return false;
        }
        const FString Output = FPaths::Combine(Dir, FString(Shot.File));
        IFileManager& Files = IFileManager::Get();
        if (Files.FileSize(*PendingFile) <= 0 || !Files.Move(*Output, *PendingFile, true))
            Test->AddError(TEXT("Could not write micro-prop screenshot ") + Output);
        else
            Test->AddInfo(TEXT("Micro-prop screenshot: ") + Output);
        PC->SetViewTargetWithBlend(PC->GetPawn(), 0.0f);
        if (Camera) { Camera->Destroy(); Camera = nullptr; }
        return true;
    }

private:
    TWeakObjectPtr<AApexPlayerController> PC;
    TWeakObjectPtr<AApexRoad> Road;
    FAutomationTestBase* Test;
    FMicroShot Shot;
    FString Dir, PendingFile;
    TObjectPtr<ACameraActor> Camera = nullptr;
    double ReadyAt = 0.0, Deadline = 0.0;
    bool bViewSet = false;
};

struct FExpect
{
    const TCHAR* Name;
    int32 Count;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexMicroPropsTest, "ApexInfinite.MicroProps",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexMicroPropsTest::RunTest(const FString&)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC = World ? Cast<AApexPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Car = PC ? PC->GetActiveCar() : nullptr;
    if (!TestNotNull(TEXT("Game viewport with active driving pawn"), Car)) return false;
    TActorIterator<AApexRoad> Roads(World);
    if (!TestTrue(TEXT("Game world has a road"), bool(Roads))) return false;
    AApexRoad* Road = *Roads;
    AApexMicroProps* Props = nullptr;
    for (TActorIterator<AApexMicroProps> It(World); It; ++It)
    {
        Props = *It;
        break;
    }
    if (!TestNotNull(TEXT("Micro-props actor spawned by world subsystem"), Props)) return false;

    const EApexPlayState SavedState = PC->GetPlayState();
    const double SavedStation = Car->RoadStation();
    const int32 SavedCamera = Car->CurrentCameraIndex();
    const bool bSavedAssist = Car->IsAssisted();
    if (SavedState == EApexPlayState::Garage) PC->StartDriving();
    PC->SetSmartDrive(false);

    // 1) All 28 verified kit GLBs are staged as UE assets.
    const TCHAR* Staged[] = {
        TEXT("Bench"), TEXT("BuntingLine"), TEXT("Chozuya"), TEXT("CowSkull"),
        TEXT("CulvertHead"), TEXT("Delineator"), TEXT("DrainGrate"), TEXT("DryStoneWall"),
        TEXT("EmaRack"), TEXT("FencePostWire"), TEXT("FirewoodPile"), TEXT("KmMarker"),
        TEXT("LanternString"), TEXT("OfferingBox"), TEXT("OilDrum"), TEXT("PicnicTable"),
        TEXT("RopeBarrier"), TEXT("RouteMapBoard"), TEXT("Shimenawa"), TEXT("ShrineSign"),
        TEXT("ShrineSteps"), TEXT("SignpostCluster"), TEXT("StoneLantern"), TEXT("StoneLanternPair"),
        TEXT("TimberRetainingWall"), TEXT("Tumbleweed"), TEXT("TyreStack"), TEXT("ViewingBinoculars")
    };
    for (const TCHAR* Name : Staged)
        TestTrue(FString::Printf(TEXT("Source prop staged as UE asset: %s"), Name), Props->IsPropStaged(Name));

    // 2) Unused variants (duplicates of built-in landmark dressing or missing
    //    dedicated texture atlases) are staged but never placed.
    const TCHAR* Unused[] = {
        TEXT("StoneLantern"), TEXT("StoneLanternPair"), TEXT("Shimenawa"), TEXT("OfferingBox"),
        TEXT("KmMarker"), TEXT("CulvertHead"), TEXT("SignpostCluster")
    };
    for (const TCHAR* Name : Unused)
    {
        TestTrue(FString::Printf(TEXT("Unused variant staged: %s"), Name), Props->IsPropStaged(Name));
        TArray<FTransform> Transforms;
        TestFalse(FString::Printf(TEXT("Unused variant not placed: %s"), Name), Props->GetInstances(Name, Transforms));
    }

    int32 ClearanceFailures = 0, InvalidTransforms = 0, GroundFailures = 0;

    auto CheckScene = [&](const TCHAR* SceneName, double FocusCm, const FExpect* Expects, int32 NumExpects)
    {
        Car->ResetAtStation(FocusCm);
        Road->Stream(FocusCm);
        Props->RefreshNow();
        AddInfo(FString::Printf(TEXT("Scene %s (focus %.0f m) summary: %s"),
            SceneName, FocusCm / 100.0, *Props->GetPlacementSummary()));
        for (int32 E = 0; E < NumExpects; ++E)
        {
            const FString Name(Expects[E].Name);
            TArray<FTransform> Transforms;
            const bool bAvailable = Props->GetInstances(Name, Transforms);
            TestTrue(FString::Printf(TEXT("%s: prop available %s"), SceneName, *Name), bAvailable);
            TestEqual(FString::Printf(TEXT("%s: %s instance count"), SceneName, *Name), Transforms.Num(), Expects[E].Count);
            const bool bHanging = Name.Equals(TEXT("LanternString")) || Name.Equals(TEXT("BuntingLine"));
            const bool bSteps = Name.Equals(TEXT("ShrineSteps"));
            const double MinClear = Name.Equals(TEXT("Delineator")) ? 630.0
                : Name.Equals(TEXT("DrainGrate")) ? 560.0 : 1050.0;
            for (const FTransform& T : Transforms)
            {
                const FVector P = T.GetLocation();
                FApexRoadNearest Hit;
                if (ApexPath::NearestRoad(P, FocusCm, Hit))
                {
                    if (Hit.Distance < MinClear) ++ClearanceFailures;
                    if (!bHanging && !bSteps)
                    {
                        const double GroundZ = Road->WheelGroundZ(P, Hit.Station);
                        if (P.Z > GroundZ + 5.0 || P.Z < GroundZ - 220.0) ++GroundFailures;
                    }
                    AddInfo(FString::Printf(
                        TEXT("Placement [%s] %s: station=%.1f m lateral=%.2f m pos=(%.0f,%.0f,%.0f) yaw=%.1f distRoad=%.2f m"),
                        SceneName, *Name, Hit.Station / 100.0, Hit.Lateral / 100.0,
                        P.X, P.Y, P.Z, T.Rotator().Yaw, Hit.Distance / 100.0));
                }
                else
                {
                    ++ClearanceFailures;
                    AddError(FString::Printf(TEXT("No road near %s placement at (%.0f,%.0f,%.0f)"), *Name, P.X, P.Y, P.Z));
                }
                if (P.ContainsNaN() || T.GetScale3D().GetAbsMin() < 0.5) ++InvalidTransforms;
            }
        }
    };

    // Group A: shrine / torii approach.
    {
        const FExpect A[] = {
            { TEXT("ShrineSign"), 1 }, { TEXT("Chozuya"), 1 },
            { TEXT("EmaRack"), 1 }, { TEXT("ShrineSteps"), 1 }
        };
        CheckScene(TEXT("GroupA_Shrine"), 110000.0, A, UE_ARRAY_COUNT(A));
    }
    // Group B: Aone Pass hairpin.
    {
        const FExpect B[] = {
            { TEXT("Delineator"), 4 }, { TEXT("DrainGrate"), 2 }, { TEXT("TyreStack"), 3 },
            { TEXT("TimberRetainingWall"), 2 }, { TEXT("DryStoneWall"), 2 }
        };
        CheckScene(TEXT("GroupB_Hairpin"), 132000.0, B, UE_ARRAY_COUNT(B));
    }
    // Group C: summit rest area below the ForestLodge.
    {
        const FExpect C[] = {
            { TEXT("RouteMapBoard"), 1 }, { TEXT("Bench"), 1 }, { TEXT("PicnicTable"), 1 },
            { TEXT("FirewoodPile"), 1 }, { TEXT("RopeBarrier"), 2 }, { TEXT("ViewingBinoculars"), 1 },
            { TEXT("LanternString"), 1 }, { TEXT("BuntingLine"), 1 }
        };
        CheckScene(TEXT("GroupC_RestArea"), 159800.0, C, UE_ARRAY_COUNT(C));
    }
    // Group D: Red Mesa desert outpost.
    {
        const FExpect D[] = {
            { TEXT("FencePostWire"), 4 }, { TEXT("CowSkull"), 1 },
            { TEXT("Tumbleweed"), 3 }, { TEXT("OilDrum"), 3 }
        };
        CheckScene(TEXT("GroupD_Desert"), 525000.0, D, UE_ARRAY_COUNT(D));
    }
    TestEqual(TEXT("All placed micro-props clear the road/shoulder clearance limits"), ClearanceFailures, 0);
    TestEqual(TEXT("Ground props sit on rendered terrain without floating"), GroundFailures, 0);
    TestEqual(TEXT("Micro-prop transforms are finite"), InvalidTransforms, 0);

    // 3) 9 km loop repetition: every group repeats translated by one cycle.
    struct FRepeat
    {
        const TCHAR* Name;
        double FocusCm;
    };
    const FRepeat Repeats[] = {
        { TEXT("ShrineSign"), 100000.0 }, { TEXT("ShrineSteps"), 110800.0 },
        { TEXT("Delineator"), 132000.0 }, { TEXT("RouteMapBoard"), 159800.0 },
        { TEXT("LanternString"), 159800.0 }, { TEXT("FencePostWire"), 525000.0 }
    };
    const FVector Shift = ApexPath::PointAt(ApexPath::CycleLengthCm) - ApexPath::PointAt(0.0);
    for (const FRepeat& Repeat : Repeats)
    {
        const FString Name(Repeat.Name);
        const bool bHanging = Name.Equals(TEXT("LanternString")) || Name.Equals(TEXT("BuntingLine"));
        const bool bSteps = Name.Equals(TEXT("ShrineSteps"));
        const double MinClear = Name.Equals(TEXT("Delineator")) ? 630.0
            : Name.Equals(TEXT("DrainGrate")) ? 560.0 : 1050.0;
        Car->ResetAtStation(Repeat.FocusCm);
        Road->Stream(Repeat.FocusCm);
        Props->RefreshNow();
        TArray<FTransform> First;
        Props->GetInstances(Repeat.Name, First);
        const double NextS = Repeat.FocusCm + ApexPath::CycleLengthCm;
        Car->ResetAtStation(NextS);
        Road->Stream(NextS);
        Props->RefreshNow();
        TArray<FTransform> Next;
        Props->GetInstances(Repeat.Name, Next);
        TestEqual(FString::Printf(TEXT("%s count repeats next lap"), Repeat.Name), Next.Num(), First.Num());
        TestTrue(FString::Printf(TEXT("%s placed on first lap"), Repeat.Name), First.Num() > 0);
        if (First.Num() > 0 && Next.Num() == First.Num())
        {
            double MaxXY = 0.0, MaxZ = 0.0, MaxYaw = 0.0;
            int32 NextGroundFailures = 0;
            double NextMinGroundDelta = 0.0, NextMaxGroundDelta = 0.0;
            for (int32 I = 0; I < First.Num(); ++I)
            {
                const FVector Delta = Next[I].GetLocation() - First[I].GetLocation();
                MaxXY = FMath::Max(MaxXY, FVector::Dist2D(Delta, Shift));
                MaxZ = FMath::Max(MaxZ, FMath::Abs(Delta.Z));
                MaxYaw = FMath::Max(MaxYaw, FMath::Abs(FMath::FindDeltaAngleDegrees(
                    First[I].Rotator().Yaw, Next[I].Rotator().Yaw)));
                if (!bHanging && !bSteps)
                {
                    FApexRoadNearest Hit;
                    const FVector P = Next[I].GetLocation();
                    if (ApexPath::NearestRoad(P, NextS, Hit))
                    {
                        if (Hit.Distance < MinClear) ++NextGroundFailures;
                        const double GroundZ = Road->WheelGroundZ(P, Hit.Station);
                        const double GroundDelta = P.Z - GroundZ;
                        NextMinGroundDelta = I == 0 ? GroundDelta : FMath::Min(NextMinGroundDelta, GroundDelta);
                        NextMaxGroundDelta = I == 0 ? GroundDelta : FMath::Max(NextMaxGroundDelta, GroundDelta);
                        if (P.Z > GroundZ + 5.0 || P.Z < GroundZ - 220.0) ++NextGroundFailures;
                    }
                    else ++NextGroundFailures;
                }
            }
            AddInfo(FString::Printf(TEXT("Repeat %s: first=(%.0f,%.0f,%.1f) next=(%.0f,%.0f,%.1f) shift=(%.1f,%.1f) dXY=%.2f dZ=%.2f dYaw=%.3f nextGroundFails=%d groundDelta=[%.1f,%.1f]"),
                Repeat.Name, First[0].GetLocation().X, First[0].GetLocation().Y, First[0].GetLocation().Z,
                Next[0].GetLocation().X, Next[0].GetLocation().Y, Next[0].GetLocation().Z,
                Shift.X, Shift.Y, MaxXY, MaxZ, MaxYaw, NextGroundFailures, NextMinGroundDelta, NextMaxGroundDelta));
            // XY placement, orientation and scale repeat every 9 km; Z follows
            // the actual local terrain/landmark each lap.
            TestTrue(FString::Printf(TEXT("%s repeats XY placement and yaw next lap (dXY=%.2f dYaw=%.3f)"), Repeat.Name, MaxXY, MaxYaw),
                MaxXY < 5.0 && MaxYaw < 0.5);
            TestEqual(FString::Printf(TEXT("%s stays on the ground next lap"), Repeat.Name), NextGroundFailures, 0);
        }
    }

    FString Dir;
    if (FParse::Value(FCommandLine::Get(), TEXT("ApexCaptureDir="), Dir) && !Dir.IsEmpty())
    {
        IFileManager::Get().MakeDirectory(*Dir, true);
        Car->SetCameraView(0);

        TArray<FMicroShot> Shots;

        // Group A: torii sign scene + head-on sign face + shrine forecourt shots.
        Car->ResetAtStation(100000.0);
        Road->Stream(100000.0);
        Props->RefreshNow();
        {
            TArray<FTransform> SignT;
            Props->GetInstances(TEXT("ShrineSign"), SignT);
            const FVector SignTarget = SignT.Num() > 0 ? SignT[0].GetLocation() + FVector(0, 0, 90)
                : AApexRoad::RoadPointAt(100080.0, -1090.0);
            const FVector CamSign = AApexRoad::RoadPointAt(99320.0, -430.0) + FVector(0, 0, 190.0);
            Shots.Add({ TEXT("microprops-torii.png"), 100000.0, CamSign, SignTarget, 52.f });
            if (SignT.Num() > 0)
            {
                const double Yaw = SignT[0].Rotator().Yaw;
                const FVector Front(-FMath::Sin(FMath::DegreesToRadians(Yaw)), FMath::Cos(FMath::DegreesToRadians(Yaw)), 0.0);
                const FVector Pos = SignT[0].GetLocation();
                Shots.Add({ TEXT("microprops-sign-close.png"), 100000.0,
                    Pos + Front * 300.0 + FVector(0, 0, 85.0), Pos + FVector(0, 0, 92.0), 42.f });
            }
        }
        Car->ResetAtStation(110800.0);
        Road->Stream(110800.0);
        Props->RefreshNow();
        {
            TArray<FTransform> StepsT;
            Props->GetInstances(TEXT("ShrineSteps"), StepsT);
            const FVector StepsFocus = StepsT.Num() > 0 ? StepsT[0].GetLocation() + FVector(0, 0, 60)
                : AApexRoad::RoadPointAt(111200.0, 1380.0);
            const FVector CamShrine = AApexRoad::RoadPointAt(110400.0, 180.0) + FVector(0, 0, 235.0);
            const FVector CamClose = AApexRoad::RoadPointAt(110930.0, 720.0) + FVector(0, 0, 175.0);
            const FVector ShrineLook = AApexRoad::RoadPointAt(111140.0, 1560.0) + FVector(0, 0, 135.0);
            Shots.Add({ TEXT("microprops-shrine.png"), 110800.0, CamShrine, ShrineLook, 55.f });
            Shots.Add({ TEXT("microprops-shrine-close.png"), 110800.0, CamClose, StepsFocus, 52.f });
        }

        // Group B: hairpin approach (dry-stone bays, delineators, grates) + run-off (tyres, timber walls).
        Car->ResetAtStation(132000.0);
        Road->Stream(132000.0);
        Props->RefreshNow();
        {
            const FVector CamHairpin = AApexRoad::RoadPointAt(127500.0, -180.0) + FVector(0, 0, 265.0);
            const FVector LookHairpin = AApexRoad::RoadPointAt(131800.0, 480.0) + FVector(0, 0, 90.0);
            const FVector CamHairpinClose = AApexRoad::RoadPointAt(132950.0, 150.0) + FVector(0, 0, 220.0);
            const FVector LookHairpinClose = AApexRoad::RoadPointAt(133850.0, 1050.0) + FVector(0, 0, 95.0);
            const FVector CamDryWall = AApexRoad::RoadPointAt(129150.0, -500.0) + FVector(0, 0, 170.0);
            const FVector LookDryWall = AApexRoad::RoadPointAt(129900.0, -1140.0) + FVector(0, 0, 70.0);
            const FVector CamGrate = AApexRoad::RoadPointAt(131850.0, 250.0) + FVector(0, 0, 160.0);
            const FVector LookGrate = AApexRoad::RoadPointAt(132200.0, 592.0) + FVector(0, 0, 15.0);
            Shots.Add({ TEXT("microprops-hairpin.png"), 132000.0, CamHairpin, LookHairpin, 64.f });
            Shots.Add({ TEXT("microprops-hairpin-close.png"), 132000.0, CamHairpinClose, LookHairpinClose, 55.f });
            Shots.Add({ TEXT("microprops-hairpin-wall.png"), 132000.0, CamDryWall, LookDryWall, 55.f });
            Shots.Add({ TEXT("microprops-hairpin-grate.png"), 132000.0, CamGrate, LookGrate, 45.f });
        }

        // Group C: summit rest-area lawn, route map board face-on, lodge porch hanging lines.
        Car->ResetAtStation(159800.0);
        Road->Stream(159800.0);
        Props->RefreshNow();
        {
            const FVector CamRest = AApexRoad::RoadPointAt(158500.0, 280.0) + FVector(0, 0, 205.0);
            const FVector LookRest = AApexRoad::RoadPointAt(159600.0, 1460.0) + FVector(0, 0, 110.0);
            const FVector CamLodge = AApexRoad::RoadPointAt(158850.0, 480.0) + FVector(0, 0, 235.0);
            const FVector LookLodge = AApexRoad::RoadPointAt(160500.0, 1580.0) + FVector(0, 0, 160.0);
            Shots.Add({ TEXT("microprops-restarea.png"), 159800.0, CamRest, LookRest, 60.f });
            Shots.Add({ TEXT("microprops-restarea-lodge.png"), 159800.0, CamLodge, LookLodge, 58.f });
            TArray<FTransform> MapT;
            Props->GetInstances(TEXT("RouteMapBoard"), MapT);
            if (MapT.Num() > 0)
            {
                const double Yaw = MapT[0].Rotator().Yaw;
                const FVector Front(-FMath::Sin(FMath::DegreesToRadians(Yaw)), FMath::Cos(FMath::DegreesToRadians(Yaw)), 0.0);
                const FVector Pos = MapT[0].GetLocation();
                Shots.Add({ TEXT("microprops-map-close.png"), 159800.0,
                    Pos + Front * 390.0 + FVector(0, 0, 118.0), Pos + FVector(0, 0, 116.0), 44.f });
            }
        }

        // Group D: desert fence / cow skull / tumbleweed, and oil-drum outpost cluster.
        Car->ResetAtStation(525000.0);
        Road->Stream(525000.0);
        Props->RefreshNow();
        {
            const FVector CamFence = AApexRoad::RoadPointAt(523600.0, -150.0) + FVector(0, 0, 185.0);
            const FVector LookFence = AApexRoad::RoadPointAt(524350.0, -1220.0) + FVector(0, 0, 35.0);
            const FVector CamOutpost = AApexRoad::RoadPointAt(528300.0, 100.0) + FVector(0, 0, 215.0);
            const FVector LookOutpost = AApexRoad::RoadPointAt(529500.0, 1270.0) + FVector(0, 0, 65.0);
            Shots.Add({ TEXT("microprops-desert-fence.png"), 525000.0, CamFence, LookFence, 55.f });
            Shots.Add({ TEXT("microprops-desert-outpost.png"), 525000.0, CamOutpost, LookOutpost, 55.f });
        }

        // Lap-repeat verification shot: rest area at the same relative station
        // one 9 km cycle later.
        {
            const double NextCycle = ApexPath::CycleLengthCm;
            const FVector CamRestNext = AApexRoad::RoadPointAt(158500.0 + NextCycle, 280.0) + FVector(0, 0, 205.0);
            const FVector LookRestNext = AApexRoad::RoadPointAt(159600.0 + NextCycle, 1460.0) + FVector(0, 0, 110.0);
            Shots.Add({ TEXT("microprops-cycle1-restarea.png"), 159800.0 + NextCycle, CamRestNext, LookRestNext, 60.f });
        }

        for (const FMicroShot& Shot : Shots)
            ADD_LATENT_AUTOMATION_COMMAND(FMicroShotCommand(this, PC, Road, Shot, Dir));
    }
    // Restore the original session after the optional screenshot commands.
    // Taking a second snapshot here would record the test drive as player state.
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, PCWeak = TWeakObjectPtr<AApexPlayerController>(PC),
        RoadWeak = TWeakObjectPtr<AApexRoad>(Road), PropsWeak = TWeakObjectPtr<AApexMicroProps>(Props),
        SavedState, SavedStation, SavedCamera, bSavedAssist]()
    {
        if (AApexPlayerController* P = PCWeak.Get())
        {
            if (AApexCar* C = P->GetActiveCar())
            {
                C->SetCameraView(SavedCamera);
                C->SetAssisted(bSavedAssist);
                C->ResetAtStation(SavedStation);
            }
            if (AApexRoad* R = RoadWeak.Get()) R->Stream(SavedStation);
            if (AApexMicroProps* M = PropsWeak.Get()) M->RefreshNow();
            if (SavedState == EApexPlayState::Garage) P->EnterGarage(false);
            TestTrue(TEXT("Micro-props test restores the original play state"), P->GetPlayState() == SavedState);
        }
        return true;
    }));
    return true;
}
#endif
