#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexHUD.h"
#include "ApexPlayerController.h"
#include "ApexRoad.h"
#include "ApexRoadPath.h"
#include "ApexRegions.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace
{
struct FWorldShot
{
    const TCHAR* File;
    double StationCm;
    int32 CameraView;
    double LookYawOffset;
    int32 ExpectedRegion = INDEX_NONE;
    double OverviewLateralCm = 0.;
    double OverviewHeightCm = 9100.;
    bool bSummit = false;
};

// Keep the run in station order to reuse streamed tiles. The six labelled
// entries use the normal chase camera with no artificial viewing angle.
const FWorldShot WorldShots[] = {
    {TEXT("region-01-akina-0000.png"), 0., 0, 0., ApexRegions::Akina},
    {TEXT("akina-maples.png"), 47000., 0, 0.},
    {TEXT("akina-mountain-house.png"), 53300., 0, -30.},
    {TEXT("akina-house-close.png"), 55300., 0, -60.},
    {TEXT("akina-gantry.png"), 61000., 0, 4.},
    {TEXT("akina-water-tower.png"), 70000., 0, 22.},
    {TEXT("akina-water-tower-close.png"), 73350., 0, 60.},
    {TEXT("akina-tollgate.png"), 77900., 0, 6.},
    {TEXT("akina-torii.png"), 98500., 0, 0.},
    {TEXT("akina-shrine.png"), 109400., 0, 14.},
    {TEXT("akina-roadsign.png"), 112300., 0, -18.},
    {TEXT("akina-sign-close.png"), 113050., 0, -50.},
    {TEXT("akina-hairpin.png"), 128400., 0, -4.},
    {TEXT("akina-marshal-booth.png"), 155900., 0, -34.},
    {TEXT("akina-booth-close.png"), 156500., 0, -66.},
    {TEXT("akina-summit-lodge.png"), 142100., 0, 26.},
    {TEXT("akina-boathouse.png"), 248200., 0, 12.},
    {TEXT("transition-akina-snow.png"), 260000., 0, 0.},
    {TEXT("region-02-snow-2850.png"), 285000., 0, 0., ApexRegions::Snow},
    {TEXT("snow-windpump.png"), 344200., 0, 8.},
    {TEXT("snow-mountain-house.png"), 353300., 0, 28.},
    {TEXT("snow-lodge.png"), 386000., 0, 8.},
    {TEXT("snow-marshal-booth.png"), 409500., 0, 32.},
    {TEXT("snow-grandstand.png"), 413100., 0, 30.},
    {TEXT("snow-grandstand-close.png"), 414600., 0, 58.},
    {TEXT("snow-castle.png"), 420000., 0, 30.},
    {TEXT("snow-hairpin.png"), 429000., 0, 9.},
    {TEXT("transition-snow-desert.png"), 470000., 0, 0.},
    {TEXT("desert-arch.png"), 498400., 0, 0.},
    {TEXT("desert-outpost.png"), 521000., 0, 16.},
    {TEXT("region-03-desert-5240.png"), 524000., 0, 0., ApexRegions::Desert},
    {TEXT("desert-oasis.png"), 555600., 0, -20.},
    {TEXT("desert-slope.png"), 576200., 0, 12.},
    {TEXT("desert-arch-6006.png"), 598400., 0, 0.},
    {TEXT("desert-oasis-6420.png"), 638800., 0, 14.},
    {TEXT("desert-windpump-6505.png"), 647500., 0, 20.},
    {TEXT("desert-windpump-6640.png"), 661000., 0, -20.},
    {TEXT("transition-desert-rainforest.png"), 680000., 0, 0.},
    {TEXT("region-04-rainforest-6980.png"), 698000., 0, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-grandstand.png"), 730100., 0, -28.},
    {TEXT("rainforest-hairpin.png"), 732000., 0, -6.},
    {TEXT("rainforest-castle.png"), 771600., 0, 44.},
    {TEXT("region-04-rainforest-8500.png"), 850000., 0, 0., ApexRegions::Rainforest},
    {TEXT("transition-rainforest-akina.png"), 887500., 0, 0.},
    {TEXT("region-01-lap-9000.png"), ApexPath::CycleLengthCm, 0, 0., ApexRegions::Akina},
};

// -ApexSceneryProbe selects this short tour. Pair the normal road and driver
// views at the same station without rotating the car away from the centreline.
const FWorldShot SceneryProbeShots[] = {
    {TEXT("akina-sakura-0450.png"), 45000., 0, 0., ApexRegions::Akina},
    {TEXT("akina-sakura-0570.png"), 57000., 0, 0., ApexRegions::Akina},
    {TEXT("akina-sakura-0570-cockpit.png"), 57000., 1, 0., ApexRegions::Akina},
    {TEXT("akina-sakura-0630.png"), 63000., 0, 0., ApexRegions::Akina},
    {TEXT("akina-poles-0810.png"), 81000., 0, -16., ApexRegions::Akina},
    {TEXT("akina-fuji-1390.png"), 139000., 0, 0., ApexRegions::Akina},
    {TEXT("rainforest-wetland-6980.png"), 698000., 0, 26., ApexRegions::Rainforest},
        {TEXT("rainforest-pool-6986.png"), 698600., 0, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-pool-7079.png"), 707900., 1, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-7020-road.png"), 702000., 0, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-7020-cockpit.png"), 702000., 1, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-7240-road.png"), 724000., 0, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-7240-cockpit.png"), 724000., 1, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-7490-road.png"), 749000., 0, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-7490-cockpit.png"), 749000., 1, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-8430-road.png"), 843000., 0, 0., ApexRegions::Rainforest},
    {TEXT("rainforest-8430-cockpit.png"), 843000., 1, 0., ApexRegions::Rainforest},
};

// -ApexRidgeProbe includes an overview of the whole climb and descent.
// The overview cameras look inward from the valley side, downhill from the cut.
const FWorldShot RidgeProbeShots[] = {
    {TEXT("ridge-0000-road.png"),      0., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-0045-road.png"),   4500., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-0045-cockpit.png"),4500., 1, 0., ApexRegions::Akina},
    {TEXT("ridge-0185-road.png"),  18500., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-0300-road.png"),  30000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-0300-overview.png"),30000., 0, 0., ApexRegions::Akina, 3800.},
    {TEXT("ridge-0430-road.png"),  43000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-0620-road.png"),  62000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-0810-road.png"),  81000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-1020-road.png"), 102000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-1020-cockpit.png"),102000., 1, 0., ApexRegions::Akina},
    {TEXT("ridge-1100-road.png"), 110000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-massif.png"), 110000., 0, 0., ApexRegions::Akina, 29000., 75400., true},
    {TEXT("ridge-1280-road.png"), 128000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-1390-road.png"), 139000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-1510-road.png"), 151000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-1665-road.png"), 166500., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-1750-road.png"), 175000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-1865-overview.png"),186500., 0, 0., ApexRegions::Akina, -3800.},
    {TEXT("ridge-2070-road.png"), 207000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-2070-cockpit.png"),207000., 1, 0., ApexRegions::Akina},
    {TEXT("ridge-2250-road.png"), 225000., 0, 0., ApexRegions::Akina},
    {TEXT("ridge-2250-overview.png"),225000., 0, 0., ApexRegions::Akina, 3800.},
    {TEXT("ridge-2500-road.png"), 250000., 0, 0., ApexRegions::Akina},
};

// Overlapping overhead views cover the flat stage, including the lap seam.
const FWorldShot ForestSurvey[] = {
    {TEXT("forest-6700.png"), 670000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-6900.png"), 690000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-7100.png"), 710000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-7300.png"), 730000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-7500.png"), 750000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-7700.png"), 770000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-7900.png"), 790000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-8100.png"), 810000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-8300.png"), 830000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-8500.png"), 850000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-8700.png"), 870000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-8900.png"), 890000., 0, 0., INDEX_NONE, 5., 30000.},
    {TEXT("forest-9100.png"), 910000., 0, 0., INDEX_NONE, 5., 30000.},
};

class FWorldShotCommand : public IAutomationLatentCommand
{
public:
    FWorldShotCommand(FAutomationTestBase* InTest, AApexPlayerController* InPC, AApexRoad* InRoad, const FWorldShot& InShot, const FString& InDir, bool bInRidge)
        : PC(InPC), Road(InRoad), Test(InTest), Shot(InShot), Dir(InDir), bRidge(bInRidge) {}

    bool Update() override
    {
        if (!PC.IsValid() || !PC->GetActiveCar())
        {
            Test->AddError(TEXT("Lost the driving viewport before capturing ") + FString(Shot.File));
            ReleaseOverview();
            return true;
        }
        const double Now = FPlatformTime::Seconds();
        if (ReadyAt == 0.)
        {
            PC->GetActiveCar()->SetCameraView(Shot.CameraView);
            PC->GetActiveCar()->ResetAtStation(Shot.StationCm);
            if (Road.IsValid()) Road->Stream(Shot.StationCm);
            if (Shot.LookYawOffset != 0.0)
            {
                FRotator Rot = PC->GetActiveCar()->GetActorRotation();
                Rot.Yaw += Shot.LookYawOffset;
                Rot.Pitch = 0.0;
                Rot.Roll = 0.0;
                PC->GetActiveCar()->SetActorRotation(Rot);
            }
            if (Shot.OverviewLateralCm != 0.)
            {
                const FApexRoadFrame Frame = ApexPath::FrameAt(Shot.StationCm);
                const FVector Forward(Frame.Right.Y, -Frame.Right.X, 0.);
                const FVector Aim = Shot.bSummit ? FVector(ApexPath::AkinaSummitCm, 7500.) : Frame.Center;
                const FVector Eye = Shot.bSummit ? Aim + FVector(0., Shot.OverviewLateralCm, Shot.OverviewHeightCm)
                    : Frame.Point(Shot.OverviewLateralCm, Shot.OverviewHeightCm) - Forward * 2400.;
                Overview = PC->GetWorld()->SpawnActor<ACameraActor>(Eye, (Aim - Eye).Rotation());
                if (!Test->TestNotNull(TEXT("Ridge overview camera"), Overview.Get())) return true;
                Overview->GetCameraComponent()->SetFieldOfView(82.f);
                // A survey camera sits above the forced-perspective horizon
                // meshes. Omit those foreground occluders only for this view.
                if (Shot.bSummit && Road.IsValid())
                    for (UStaticMeshComponent* Peak : Road->SnowPeaks)
                        if (Peak && !PC->HiddenPrimitiveComponents.Contains(Peak))
                        {
                            PC->HiddenPrimitiveComponents.Add(Peak);
                            Horizon.Add(Peak);
                        }
                PC->SetViewTarget(Overview.Get());
            }
            ReadyAt = FPlatformTime::Seconds() + (bRidge ? .85 : Shot.ExpectedRegion != INDEX_NONE ? 2.0 : 1.15);
            Deadline = ReadyAt + 120.0;
            return false;
        }
        if (Now > Deadline)
        {
            Test->AddError(TEXT("Timed out waiting for world screenshot ") + FString(Shot.File));
            ReleaseOverview();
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
            // Keep enough rendered frames after tile swaps or shader stalls for
            // the new view target and temporal lighting to settle.
            if (bRidge && ++SettledFrames < 6) return false;
            if (bRidge)
            {
                AActor* Expected = Shot.OverviewLateralCm != 0. ? static_cast<AActor*>(Overview.Get()) : PC->GetActiveCar();
                Test->TestTrue(FString::Printf(TEXT("Live driving view %s"), Shot.File),
                    Expected && PC->GetViewTarget() == Expected && PC->GetPlayState() == EApexPlayState::Driving &&
                    PC->GetCurrentCameraIndex() == Shot.CameraView &&
                    FMath::Abs(PC->GetActiveCar()->RoadStation() - Shot.StationCm) < 50.);
            }
            if (Shot.ExpectedRegion != INDEX_NONE)
            {
                Test->TestEqual(FString::Printf(TEXT("Displayed region at %.0f m"), Shot.StationCm / 100.),
                    PC->GetCurrentRegionIndex(), Shot.ExpectedRegion);
            }
            const bool bCockpit = Shot.CameraView == 1;
            if (bCockpit)
            {
                const AApexHUD* HUD = Cast<AApexHUD>(PC->GetHUD());
                Test->TestTrue(FString::Printf(TEXT("Driving cockpit with HUD at %.0f m"), Shot.StationCm / 100.),
                    PC->GetPlayState() == EApexPlayState::Driving && PC->GetViewTarget() == PC->GetActiveCar() &&
                    PC->GetCurrentCameraIndex() == Shot.CameraView && HUD && HUD->bShowHUD);
            }
            PendingFile = FPaths::Combine(Dir, FGuid::NewGuid().ToString() + TEXT(".png"));
            FScreenshotRequest::RequestScreenshot(PendingFile, bCockpit, false);
            return false;
        }
        const FString Output = FPaths::Combine(Dir, FString(Shot.File));
        IFileManager& Files = IFileManager::Get();
        if (Files.FileSize(*PendingFile) <= 0 || !Files.Move(*Output, *PendingFile, true))
            Test->AddError(TEXT("Could not write world screenshot ") + Output);
        else
            Test->AddInfo(TEXT("World screenshot: ") + Output);
        ReleaseOverview();
        return true;
    }

private:
    void ReleaseOverview()
    {
        if (PC.IsValid())
            for (const auto& Peak : Horizon) PC->HiddenPrimitiveComponents.Remove(Peak);
        Horizon.Reset();
        if (!Overview.IsValid()) return;
        if (PC.IsValid() && PC->GetActiveCar()) PC->SetViewTarget(PC->GetActiveCar());
        Overview->Destroy();
        Overview.Reset();
    }

    TWeakObjectPtr<AApexPlayerController> PC;
    TWeakObjectPtr<AApexRoad> Road;
    TWeakObjectPtr<ACameraActor> Overview;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Horizon;
    FAutomationTestBase* Test;
    FWorldShot Shot;
    FString Dir, PendingFile;
    bool bRidge;
    int32 SettledFrames = 0;
    double ReadyAt = 0., Deadline = 0.;
};

struct FKindExpectation
{
    const TCHAR* Name;
    int32 MinCount;
};
const FKindExpectation KindExpectations[] = {
    {TEXT("LmTorii"), 1}, {TEXT("LmShrine"), 1}, {TEXT("LmTougeStop"), 1}, {TEXT("LmCastleRuin"), 2},
    {TEXT("LmForestLodge"), 2}, {TEXT("LmMarshalPost"), 16}, {TEXT("LmGasStation"), 1}, {TEXT("LmRockArch"), 2},
    {TEXT("LmWindpump"), 6}, {TEXT("LmMirror"), 16}, {TEXT("LmHairpinBoard"), 16},
    {TEXT("LmUtilityPole"), 37}, {TEXT("LmOasis"), 2}, {TEXT("LmBoathouse"), 1}, {TEXT("LmMotel"), 1},
    {TEXT("LmWaterTower"), 2}, {TEXT("LmMountainHouse"), 2}, {TEXT("LmGantry"), 1},
    {TEXT("LmRoadSign"), 6}, {TEXT("LmMarshalBooth"), 3}, {TEXT("LmGrandstand"), 2},
    {TEXT("LmCatchFence"), 10},
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexWorldTourTest, "ApexInfinite.WorldTour",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)
bool FApexWorldTourTest::RunTest(const FString&)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC = World ? Cast<AApexPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Car = PC ? PC->GetActiveCar() : nullptr;
    if (!TestNotNull(TEXT("Game viewport with an active driving pawn"), Car)) return false;
    TActorIterator<AApexRoad> Roads(World);
    if (!TestTrue(TEXT("Game world has a road"), bool(Roads))) return false;
    AApexRoad* Road = *Roads;

    // ---- Inventory and clearance across the whole 9 km loop -----------------
    TMap<FString, TSet<FString>> UniqueByKind;
    TArray<FString> KindOrder;
    int32 SideClearanceFailures = 0, InvalidTransforms = 0;
    for (int32 Cell = 0; Cell < 45; ++Cell)
    {
        const double S = double(Cell) * 20000.0 + 10000.0;
        Road->Stream(S);
        TArray<FTransform> RemovedMesas;
        Road->GetLandmarkInstances(TEXT("SM_ApexMesa"), RemovedMesas);
        TestEqual(TEXT("Desert slope is clear of freestanding mesa props"), RemovedMesas.Num(), 0);
        for (const FKindExpectation& Expect : KindExpectations)
        {
            TArray<FTransform> Transforms;
            Road->GetLandmarkInstances(Expect.Name, Transforms);
            TSet<FString>& Unique = UniqueByKind.FindOrAdd(Expect.Name);
            if (!KindOrder.Contains(Expect.Name)) KindOrder.Add(Expect.Name);
            for (const FTransform& T : Transforms)
            {
                const FVector P = T.GetLocation();
                const int32 QX = FMath::RoundToInt(P.X / 50.0);
                const int32 QY = FMath::RoundToInt(P.Y / 50.0);
                Unique.Add(FString::Printf(TEXT("%d_%d"), QX, QY));
                const FString Kind(Expect.Name);
                const bool bRoadSpanning = Kind == TEXT("LmTorii") || Kind == TEXT("LmRockArch") ||
                    Kind == TEXT("LmBoathouse") || Kind == TEXT("LmGantry");
                if (!bRoadSpanning)
                {
                    FApexRoadNearest Hit;
                    if (ApexPath::NearestRoad(P, S, Hit) && Hit.Distance < 650.0) ++SideClearanceFailures;
                }
                if (T.ContainsNaN() || T.GetScale3D().GetAbsMin() <= 0.01) ++InvalidTransforms;
            }
        }
    }
    int32 MissingKinds = 0;
    for (const FKindExpectation& Expect : KindExpectations)
    {
        const TSet<FString>* Unique = UniqueByKind.Find(Expect.Name);
        const int32 Count = Unique ? Unique->Num() : 0;
        AddInfo(FString::Printf(TEXT("Landmark %s: %d instances"), Expect.Name, Count));
        if (Count < Expect.MinCount)
        {
            ++MissingKinds;
            AddError(FString::Printf(TEXT("Expected at least %d %s landmarks on the loop, found %d"), Expect.MinCount, Expect.Name, Count));
        }
    }
    TestEqual(TEXT("Every side landmark clears the carriageway and rail corridor"), SideClearanceFailures, 0);
    TestEqual(TEXT("Landmark transforms are finite and non-degenerate"), InvalidTransforms, 0);
    TestTrue(TEXT("Landmark instancing is populated"), Road->GetLandmarkInstanceCount() > 0);
    TestEqual(TEXT("All landmark kinds present"), MissingKinds, 0);

    // Individual placement checks prevent a repeated kind at a different
    // station from hiding a misplaced desert prop in the rainforest.
    struct FRelocatedSite
    {
        const TCHAR* Kind;
        double StationM, LateralM;
    };
    const FRelocatedSite RelocatedSites[] = {
        {TEXT("LmRockArch"), 6006., 0.},
        {TEXT("LmOasis"), 6420., 33.},
        {TEXT("LmWindpump"), 6505., 20.},
        {TEXT("LmWindpump"), 6640., -18.5},
    };
    for (const FRelocatedSite& Site : RelocatedSites)
    {
        const double S = Site.StationM * 100.;
        Road->Stream(S);
        TArray<FTransform> Sites;
        Road->GetLandmarkInstances(Site.Kind, Sites);
        const FVector Expected = ApexPath::FrameAt(S).Point(Site.LateralM * 100.);
        TestTrue(FString::Printf(TEXT("%s at %.0f m stays in the desert"), Site.Kind, Site.StationM),
            ApexRegions::Index(S) == ApexRegions::Desert && Sites.ContainsByPredicate([&Expected](const FTransform& T)
            {
                return FVector::Dist2D(T.GetLocation(), Expected) < 2.;
            }));
    }

    // ---- 9 km loop repetition: same landmarks one cycle later ----------------
    Road->Stream(110000.0);
    TArray<FTransform> FirstTorii;
    Road->GetLandmarkInstances(TEXT("LmTorii"), FirstTorii);
    Road->Stream(110000.0 + ApexPath::CycleLengthCm);
    TArray<FTransform> NextTorii;
    Road->GetLandmarkInstances(TEXT("LmTorii"), NextTorii);
    TestEqual(TEXT("Torii count repeats next lap"), NextTorii.Num(), FirstTorii.Num());
    if (FirstTorii.Num() > 0 && NextTorii.Num() > 0)
    {
        const FVector Shift = ApexPath::PointAt(ApexPath::CycleLengthCm) - ApexPath::PointAt(0.0);
        const FVector Delta = NextTorii[0].GetLocation() - FirstTorii[0].GetLocation();
        TestTrue(TEXT("Torii repeats with the loop translation"), FVector::Dist2D(Delta, Shift) < 2.0 && FMath::Abs(Delta.Z) < 1.0);
    }

    Road->Stream(Car->RoadStation());

    // ---- Screenshot tour ------------------------------------------------------
    const bool bSceneryProbe = FParse::Param(FCommandLine::Get(), TEXT("ApexSceneryProbe"));
    const bool bForest=FParse::Param(FCommandLine::Get(), TEXT("ApexForestSurvey"));
    const bool bRidgeProbe = bForest || FParse::Param(FCommandLine::Get(), TEXT("ApexRidgeProbe"));
    FString Dir;
    FParse::Value(FCommandLine::Get(), TEXT("ApexCaptureDir="), Dir);
    if ((bRidgeProbe || bSceneryProbe) && Dir.IsEmpty())
        Dir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(),
            bRidgeProbe ? TEXT("Screenshots/RidgeProbe") : TEXT("Screenshots/SceneryProbe")));
    if (!Dir.IsEmpty())
    {
        IFileManager::Get().MakeDirectory(*Dir, true);
        const EApexPlayState SavedState = PC->GetPlayState();
        const double SavedStation = Car->RoadStation();
        const int32 SavedCamera = Car->CurrentCameraIndex();
        const bool bSavedAssist = Car->IsAssisted();
        if (SavedState == EApexPlayState::Garage) PC->StartDriving();
        if (bRidgeProbe && SavedState == EApexPlayState::Paused) PC->ResumeDriving();
        if (bRidgeProbe) PC->SetViewTarget(Car);
        PC->SetSmartDrive(false);
        Car->SetAssisted(false);
        const bool bRegionsOnly = FParse::Param(FCommandLine::Get(), TEXT("ApexRegionShotsOnly"));
        const auto Shots = bForest ? MakeArrayView(ForestSurvey) : bRidgeProbe ? MakeArrayView(RidgeProbeShots)
            : bSceneryProbe ? MakeArrayView(SceneryProbeShots) : MakeArrayView(WorldShots);
        for (const FWorldShot& Shot : Shots)
        {
            if (bRegionsOnly && Shot.ExpectedRegion == INDEX_NONE) continue;
            ADD_LATENT_AUTOMATION_COMMAND(FWorldShotCommand(this, PC, Road, Shot, Dir, bRidgeProbe));
        }
        ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([PCWeak = TWeakObjectPtr<AApexPlayerController>(PC), RoadWeak = TWeakObjectPtr<AApexRoad>(Road),
            SavedState, SavedStation, SavedCamera, bSavedAssist, bRidgeProbe]()
        {
            if (AApexPlayerController* P = PCWeak.Get())
            {
                if (AApexCar* C = P->GetActiveCar())
                {
                    C->SetCameraView(SavedCamera);
                    C->SetAssisted(bSavedAssist);
                    C->ResetAtStation(SavedStation);
                    if (AApexRoad* R = RoadWeak.Get()) R->Stream(SavedStation);
                }
                if (SavedState == EApexPlayState::Garage) P->EnterGarage(false);
                if (bRidgeProbe && SavedState == EApexPlayState::Paused) P->PauseDriving();
            }
            return true;
        }));
    }
    return true;
}
#endif
