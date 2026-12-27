#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexPlayerController.h"
#include "ApexRoad.h"
#include "ApexRoadPath.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace
{
struct FRoadsideSite
{
    const TCHAR* Name;
    double StationCm, LateralCm, SearchRadiusCm, MinHeightCm;
};

constexpr FRoadsideSite RoadsideSites[] = {
    {TEXT("Right arrow"), 3200., 950., 310., 250.},
    {TEXT("Chapel"), 13000., 2350., 1450., 2000.},
    {TEXT("Viewpoint sign"), 28800., -1000., 310., 250.},
};

struct FRoadsideMesh
{
    FBox Bounds{ForceInit};
    int32 Triangles = 0;
    double RadiusCm = 0.;
};

// Sites share the road tile's paint section with the lane markings. Search a
// disk around each lot that excludes the markings, then keep whole triangles.
FRoadsideMesh ReadRoadsideMesh(AApexRoad* Road, const FVector& Origin, double SearchRadius)
{
    FRoadsideMesh Mesh;
    constexpr int32 PaintSection = 2;
    TInlineComponentArray<UProceduralMeshComponent*> Components(Road);
    for (auto* Component : Components)
    {
        if (!Component->IsRegistered() || !Component->ShouldRender()) continue;
        const auto* Section = Component->GetProcMeshSection(PaintSection);
        if (!Section || !Section->bSectionVisible) continue;
        const auto& Vertices = Section->ProcVertexBuffer;
        const auto& Indices = Section->ProcIndexBuffer;
        const FTransform& Transform = Component->GetComponentTransform();
        for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
        {
            FVector P[3];
            for (int32 J = 0; J < 3; ++J)
                P[J] = Transform.TransformPosition(Vertices[Indices[I + J]].Position);
            if (FVector::DistSquared2D((P[0] + P[1] + P[2]) / 3., Origin) > FMath::Square(SearchRadius)) continue;
            if (FVector::CrossProduct(P[1] - P[0], P[2] - P[0]).IsNearlyZero()) continue;
            ++Mesh.Triangles;
            for (const FVector& Point : P)
            {
                Mesh.Bounds += Point;
                Mesh.RadiusCm = FMath::Max(Mesh.RadiusCm, FVector::Dist2D(Origin, Point));
            }
        }
    }
    return Mesh;
}

// Chapel landmarks stream as instanced static-mesh components with PBR
// materials and LODs. Collect the instances near the lot and measure their
// transformed mesh bounds and LOD0 triangle count.
FRoadsideMesh ReadChapelMesh(AApexRoad* Road, const FVector& Origin, double SearchRadius)
{
    FRoadsideMesh Mesh;
    TArray<FTransform> Transforms;
    const UStaticMesh* StaticMesh = nullptr;
    Road->GetChapelInstances(Transforms, StaticMesh);
    if (!StaticMesh) return Mesh;
    const FBox LocalBounds = StaticMesh->GetBoundingBox();
    const int32 Triangles = StaticMesh->GetNumTriangles(0);
    auto CornerOf = [](const FBox& Box, int32 Corner)
    {
        return FVector((Corner & 1) ? Box.Max.X : Box.Min.X, (Corner & 2) ? Box.Max.Y : Box.Min.Y,
            (Corner & 4) ? Box.Max.Z : Box.Min.Z);
    };
    for (const FTransform& Transform : Transforms)
    {
        FVector Corners[8];
        for (int32 Corner = 0; Corner < 8; ++Corner)
        {
            Corners[Corner] = Transform.TransformPosition(CornerOf(LocalBounds, Corner));
        }
        FBox WorldBounds(ForceInit);
        for (const FVector& Corner : Corners) WorldBounds += Corner;
        if (FVector::DistSquared2D(WorldBounds.GetCenter(), Origin) > FMath::Square(SearchRadius)) continue;
        Mesh.Triangles += Triangles;
        Mesh.Bounds += WorldBounds;
        // True horizontal footprint radius from the rotated corner positions
        // (a world-axis-aligned box would overstate the clearance footprint).
        for (const FVector& Corner : Corners) Mesh.RadiusCm = FMath::Max(Mesh.RadiusCm, FVector::Dist2D(Origin, Corner));
    }
    return Mesh;
}

// Capture an ordinary chase-camera frame after the camera blend and streaming
// have settled. Publish only a fresh capture, even when reusing a QA directory.
class FRoadsideScreenshot : public IAutomationLatentCommand
{
public:
    FRoadsideScreenshot(FAutomationTestBase* InTest, AApexPlayerController* InPC, double InApproach,
        const FRoadsideMesh& Mesh, const FString& Output, double InLookYawOffset = 0.0)
        : Test(InTest), PC(InPC), Approach(InApproach), Bounds(Mesh.Bounds), Filename(Output),
          LookYawOffset(InLookYawOffset) {}

    bool Update() override
    {
        if (!PC.IsValid() || !PC->GetActiveCar())
        {
            Test->AddError(TEXT("Lost the driving viewport before capturing ") + Filename);
            return true;
        }
        const double Now = FPlatformTime::Seconds();
        if (ReadyAt == 0.)
        {
            PC->GetActiveCar()->ResetAtStation(Approach);
            if (LookYawOffset != 0.0)
            {
                // Glance toward the landmark for a close-up capture.
                FRotator Rot = PC->GetActiveCar()->GetActorRotation();
                Rot.Yaw += LookYawOffset;
                Rot.Pitch = 0.0;
                Rot.Roll = 0.0;
                PC->GetActiveCar()->SetActorRotation(Rot);
            }
            ReadyAt = Now + 1.;
            Deadline = Now + 120.;
            return false;
        }
        if (Now > Deadline)
        {
            Test->AddError(TEXT("Timed out waiting for roadside screenshot ") + Filename);
            return true;
        }
        if (Now < ReadyAt || FScreenshotRequest::IsScreenshotRequested()) return false;
        if (PendingFile.IsEmpty())
        {
#if WITH_EDITOR
            if (FAssetCompilingManager::Get().GetNumRemainingAssets() > 0) return false;
#endif
            if (Bounds.IsValid)
            {
                FVector2D Pixel;
                int32 Width, Height;
                PC->GetViewportSize(Width, Height);
                Test->TestTrue(TEXT("Landmark center is inside the driving view for ") + Filename,
                    PC->ProjectWorldLocationToScreen(Bounds.GetCenter(), Pixel) &&
                    Pixel.X > 0 && Pixel.X < Width && Pixel.Y > 0 && Pixel.Y < Height);
            }
            PendingFile = FPaths::Combine(FPaths::GetPath(Filename), FGuid::NewGuid().ToString() + TEXT(".png"));
            FScreenshotRequest::RequestScreenshot(PendingFile, false, false);
            return false;
        }
        IFileManager& Files = IFileManager::Get();
        if (Files.FileSize(*PendingFile) <= 0 || !Files.Move(*Filename, *PendingFile, true))
            Test->AddError(TEXT("Could not write roadside screenshot ") + Filename);
        else
            Test->AddInfo(TEXT("Roadside screenshot: ") + Filename);
        return true;
    }
private:
    FAutomationTestBase* Test;
    TWeakObjectPtr<AApexPlayerController> PC;
    double Approach;
    FBox Bounds;
    FString Filename, PendingFile;
    double LookYawOffset = 0.0;
    double ReadyAt = 0., Deadline = 0.;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexRoadsideTest, "ApexInfinite.Roadside",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FApexRoadsideTest::RunTest(const FString&)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* PC = World ? Cast<AApexPlayerController>(World->GetFirstPlayerController()) : nullptr;
    auto* Car = PC ? PC->GetActiveCar() : nullptr;
    if (!TestNotNull(TEXT("Game viewport with an active driving pawn"), Car)) return false;
    TActorIterator<AApexRoad> Roads(World);
    if (!TestTrue(TEXT("Game world has a road"), bool(Roads))) return false;
    AApexRoad* Road = *Roads;

    // The left W-beam is mirrored. Reusing the right beam's winding leaves the
    // visible surface facing inside the steel, which goes black under ray tracing.
    Road->Stream(120000.);
    int32 RailFaces[2] = {}, InvalidFaces = 0;
    constexpr int32 RailSection = 4;
    for (auto* Component : TInlineComponentArray<UProceduralMeshComponent*>(Road))
    {
        const auto* Section = Component->GetProcMeshSection(RailSection);
        if (!Section || !Section->bSectionVisible) continue;
        const auto& V = Section->ProcVertexBuffer;
        const auto& Indices = Section->ProcIndexBuffer;
        for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
        {
            const auto& A = V[Indices[I]];
            const FVector B = V[Indices[I+1]].Position, C = V[Indices[I+2]].Position;
            const FVector Face = FVector::CrossProduct(C-A.Position, B-A.Position).GetSafeNormal();
            ++RailFaces[A.Tangent.bFlipTangentY ? 1 : 0];
            if (FVector::DotProduct(Face, A.Normal) < .95 ||
                FMath::Abs(FVector::DotProduct(A.Tangent.TangentX, A.Normal)) > .001)
                ++InvalidFaces;
        }
    }
    AddInfo(FString::Printf(TEXT("Guardrail triangles left=%d right=%d invalid=%d"),RailFaces[0],RailFaces[1],InvalidFaces));
    TestTrue(TEXT("Both sides of the mountain road have rail geometry"), RailFaces[0] > 0 && RailFaces[1] > 0);
    TestEqual(TEXT("All beam faces agree with the lighting normals and tangents"),InvalidFaces,0);

    FString Dir;
    if (!FParse::Value(FCommandLine::Get(), TEXT("ApexCaptureDir="), Dir) || Dir.IsEmpty())
        Dir = FPaths::Combine(FPaths::ScreenShotDir(), TEXT("Roadside"));
    Dir = FPaths::ConvertRelativePathToFull(Dir);
    if (!TestTrue(TEXT("Writable screenshot directory: ") + Dir, IFileManager::Get().MakeDirectory(*Dir, true))) return false;

    FRoadsideMesh FirstLap[UE_ARRAY_COUNT(RoadsideSites)];
    for (int32 Lap = 0; Lap <= 1; ++Lap)
    {
        const double Offset = Lap * ApexPath::CycleLengthCm;
        Road->Stream(Offset);
        for (int32 I = 0; I < UE_ARRAY_COUNT(RoadsideSites); ++I)
        {
            const auto& Site = RoadsideSites[I];
            const double Station = Offset + Site.StationCm;
            const FVector Origin = ApexPath::PointAt(Station, Site.LateralCm);
            const FRoadsideMesh Mesh = FCString::Strcmp(Site.Name, TEXT("Chapel")) == 0
                ? ReadChapelMesh(Road, Origin, Site.SearchRadiusCm)
                : ReadRoadsideMesh(Road, Origin, Site.SearchRadiusCm);
            const FString Label = FString::Printf(TEXT("%s at %.0f m"), Site.Name, Station * .01);
            if (!TestTrue(Label + TEXT(" has visible indexed triangles"), Mesh.Triangles > 0)) continue;
            TestTrue(Label + TEXT(" has the expected vertical extent"), Mesh.Bounds.GetSize().Z >= Site.MinHeightCm);
            // The disk enclosing all three vertices also encloses every triangle interior.
            FApexRoadNearest Nearest;
            TestTrue(Label + TEXT(" footprint clears the nearest road and guardrail"),
                ApexPath::NearestRoad(Origin, Station, Nearest) && Nearest.Distance - Mesh.RadiusCm > ApexPath::RailLateralCm);
            if (Lap == 0)
                FirstLap[I] = Mesh;
            else if (FirstLap[I].Triangles > 0)
            {
                const auto& First = FirstLap[I];
                TestEqual(Label + TEXT(" repeats its triangle count"), Mesh.Triangles, First.Triangles);
                // Z follows the local terrain grid, including the bottom of the chapel foundation.
                const FVector Shift = Origin - ApexPath::PointAt(Site.StationCm, Site.LateralCm);
                TestTrue(Label + TEXT(" repeats its horizontal footprint within 1 cm"),
                    FVector::Dist2D(Mesh.Bounds.Min - Shift, First.Bounds.Min) < 1. &&
                    FVector::Dist2D(Mesh.Bounds.Max - Shift, First.Bounds.Max) < 1.);
            }
        }
    }

    constexpr double DescentSign = 201000.;
    Road->Stream(DescentSign);
    const FRoadsideMesh Descent = ReadRoadsideMesh(Road,ApexPath::PointAt(DescentSign,950.),310.);
    TestTrue(TEXT("Descent sign precedes the right bend"),Descent.Triangles>0 &&
        ApexPath::HeadingDeg(DescentSign + 7000.) > ApexPath::HeadingDeg(DescentSign) + 10.);
    const double SavedStation = Car->RoadStation();
    const int32 SavedCamera = Car->CurrentCameraIndex();
    const bool bSavedAssist = Car->IsAssisted();
    const EApexPlayState SavedState = PC->GetPlayState();
    PC->StartDriving();
    Car->SetAssisted(false);
    Car->SetCameraView(0);
    Car->ResetAtStation(1000.);
    Road->Stream(1000.);
    ADD_LATENT_AUTOMATION_COMMAND(FRoadsideScreenshot(this, PC, 1000., FirstLap[0], FPaths::Combine(Dir, TEXT("roadside-sign.png"))));
    ADD_LATENT_AUTOMATION_COMMAND(FRoadsideScreenshot(this, PC, 9200., FirstLap[1], FPaths::Combine(Dir, TEXT("roadside-chapel.png"))));
    ADD_LATENT_AUTOMATION_COMMAND(FRoadsideScreenshot(this, PC, 12400., FirstLap[1], FPaths::Combine(Dir, TEXT("roadside-chapel-close.png")), 58.0));
    ADD_LATENT_AUTOMATION_COMMAND(FRoadsideScreenshot(this, PC, DescentSign-2700., Descent, FPaths::Combine(Dir, TEXT("roadside-descent.png"))));
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Driver = TWeakObjectPtr<AApexPlayerController>(PC), SavedStation, SavedCamera, bSavedAssist, SavedState]()
    {
        if (Driver.IsValid())
        {
            if (auto* Pawn = Driver->GetActiveCar())
            {
                Pawn->ResetAtStation(SavedStation);
                Pawn->SetCameraView(SavedCamera);
                Pawn->SetAssisted(bSavedAssist);
            }
            if (SavedState == EApexPlayState::Garage) Driver->EnterGarage(false);
            if (SavedState == EApexPlayState::Paused) Driver->PauseDriving();
        }
        return true;
    }));
    return true;
}
#endif
