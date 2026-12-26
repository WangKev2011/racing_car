#include "ApexMicroProps.h"
#include "ApexCar.h"
#include "ApexRoad.h"
#include "ApexRoadPath.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"

namespace
{
// All 28 assets staged by Content/Python/build_microprops_assets.py.
const TCHAR* StagedProps[] = {
    TEXT("Bench"), TEXT("BuntingLine"), TEXT("Chozuya"), TEXT("CowSkull"),
    TEXT("CulvertHead"), TEXT("Delineator"), TEXT("DrainGrate"), TEXT("DryStoneWall"),
    TEXT("EmaRack"), TEXT("FencePostWire"), TEXT("FirewoodPile"), TEXT("KmMarker"),
    TEXT("LanternString"), TEXT("OfferingBox"), TEXT("OilDrum"), TEXT("PicnicTable"),
    TEXT("RopeBarrier"), TEXT("RouteMapBoard"), TEXT("Shimenawa"), TEXT("ShrineSign"),
    TEXT("ShrineSteps"), TEXT("SignpostCluster"), TEXT("StoneLantern"), TEXT("StoneLanternPair"),
    TEXT("TimberRetainingWall"), TEXT("Tumbleweed"), TEXT("TyreStack"), TEXT("ViewingBinoculars")
};

// Placed variants across groups A-D (21 of 28); every other staged variant is
// intentionally left unused and reported by the test.
const TCHAR* PlacedProps[] = {
    TEXT("ShrineSign"), TEXT("Chozuya"), TEXT("EmaRack"), TEXT("ShrineSteps"),
    TEXT("Delineator"), TEXT("DrainGrate"), TEXT("TyreStack"), TEXT("TimberRetainingWall"), TEXT("DryStoneWall"),
    TEXT("RouteMapBoard"), TEXT("Bench"), TEXT("PicnicTable"), TEXT("FirewoodPile"),
    TEXT("RopeBarrier"), TEXT("ViewingBinoculars"), TEXT("LanternString"), TEXT("BuntingLine"),
    TEXT("FencePostWire"), TEXT("CowSkull"), TEXT("Tumbleweed"), TEXT("OilDrum")
};

constexpr double ToriiStationCm = 100560.0;  // LmTorii site station (1005.6 m)
constexpr double ShrineStationCm = 111200.0; // LmShrine site station (1112.0 m)
constexpr double ShrineLateralCm = 1820.0;   // LmShrine site lateral (+18.2 m, right side)

struct FLocalPlacement
{
    FVector2D LocalM;     // landmark-local X (road forward) / Y (road right), unscaled world metres
    float YawOffsetDeg;   // extra yaw relative to landmark frame
    float Scale;
    float EmbedCm;        // sunk below sampled ground for ground-props
    float HalfX;          // footprint half extents in prop-local metres (ground sampling)
    float HalfY;
};

// Shrine approach: notice board left of the road, 4.8 m before the gate, outside
// the rail corridor and clear of the torii feet, facing oncoming traffic.
const FLocalPlacement ToriiSignPlacement = { FVector2D(-4.8, -10.9), 82.f, 1.0f, 4.f, 0.64f, 0.20f };
// The hillside drops ~1.1 m from the forecourt edge to the approach; scaling the
// five-step flight to 1.37 makes its top landing meet the platform and its bottom
// step embed into the slope at local Y -6.80 m.
const FLocalPlacement ShrineStepsPlacement = { FVector2D(0.0, -4.94), 180.f, 1.37f, 0.f, 2.14f, 1.97f };
const FLocalPlacement ChozuyaPlacement = { FVector2D(3.3, -4.9), 180.f, 1.0f, 3.f, 0.72f, 0.45f };
const FLocalPlacement EmaRackPlacement = { FVector2D(5.8, -1.4), 180.f, 1.0f, 3.f, 1.00f, 0.32f };

// Road-frame sites for groups B (hairpin), C (summit rest area) and D (desert
// outpost). Lateral is metres right of the road centreline; YawOffset is
// relative to the road heading and the prop's readable/front face is local +Y.
struct FStaticSite
{
    const TCHAR* Prop;
    double StationM;
    double LateralM;
    float YawOffsetDeg;
    float Scale;
    float EmbedCm;
    float HalfX;
    float HalfY;
    float MinClearCm;
};

const FStaticSite StaticSites[] = {
    // ---- Group B: Aone Pass hairpin approach / run-off (stations ~1.29-1.37 km) ----
    // Mid-gap detailed delineators between the existing 20 m white posts, on the
    // right shoulder just outside the asphalt (5.8 m) and inside the rail (7 m).
    { TEXT("Delineator"), 1310.0, 6.45, 90.f, 1.0f, 3.f, 0.075f, 0.09f, 630.f },
    { TEXT("Delineator"), 1330.0, 6.45, 90.f, 1.0f, 3.f, 0.075f, 0.09f, 630.f },
    { TEXT("Delineator"), 1350.0, 6.45, 90.f, 1.0f, 3.f, 0.075f, 0.09f, 630.f },
    { TEXT("Delineator"), 1370.0, 6.45, 90.f, 1.0f, 3.f, 0.075f, 0.09f, 630.f },
    // Flush kerb drain grates at the hairpin approach / apex edge.
    { TEXT("DrainGrate"), 1322.0, 5.92, 0.f, 1.0f, 11.f, 0.50f, 0.25f, 560.f },
    { TEXT("DrainGrate"), 1348.0, 5.92, 0.f, 1.0f, 11.f, 0.50f, 0.25f, 560.f },
    // Tyre-stack cluster at the hairpin run-off beside the marshal post.
    { TEXT("TyreStack"), 1335.5, 12.6, 0.f, 1.0f, 2.f, 0.35f, 0.35f, 1050.f },
    { TEXT("TyreStack"), 1336.4, 13.3, 35.f, 1.0f, 2.f, 0.35f, 0.35f, 1050.f },
    { TEXT("TyreStack"), 1337.2, 12.4, 70.f, 1.0f, 2.f, 0.35f, 0.35f, 1050.f },
    // Two 4 m tileable retaining-wall bays on the cut side of the bend.
    { TEXT("TimberRetainingWall"), 1343.0, 11.8, 180.f, 1.0f, 18.f, 2.0f, 0.14f, 1050.f },
    { TEXT("TimberRetainingWall"), 1347.0, 11.8, 180.f, 1.0f, 18.f, 2.0f, 0.14f, 1050.f },
    // Two 4 m dry-stone bays as field boundary on the outer verge before the board.
    { TEXT("DryStoneWall"), 1297.0, -11.4, 0.f, 1.0f, 18.f, 2.0f, 0.33f, 1050.f },
    { TEXT("DryStoneWall"), 1301.0, -11.4, 0.f, 1.0f, 18.f, 2.0f, 0.33f, 1050.f },

    // ---- Group C: summit rest-area lawn below LmForestLodge (station 1608 m) ----
    { TEXT("RouteMapBoard"), 1591.6, 15.3, 90.f, 1.0f, 5.f, 1.13f, 0.32f, 1050.f },
    { TEXT("Bench"), 1594.6, 15.2, 180.f, 1.0f, 3.f, 0.90f, 0.32f, 1050.f },
    { TEXT("PicnicTable"), 1597.2, 14.9, 15.f, 1.0f, 3.f, 0.90f, 0.81f, 1050.f },
    { TEXT("FirewoodPile"), 1599.8, 15.1, 180.f, 1.0f, 4.f, 0.88f, 0.25f, 1050.f },
    { TEXT("RopeBarrier"), 1595.0, 13.7, 0.f, 1.0f, 10.f, 1.57f, 0.09f, 1050.f },
    { TEXT("RopeBarrier"), 1598.0, 13.7, 0.f, 1.0f, 10.f, 1.57f, 0.09f, 1050.f },
    { TEXT("ViewingBinoculars"), 1589.4, 15.7, 0.f, 1.0f, 3.f, 0.30f, 0.30f, 1050.f },

    // ---- Group D: Red Mesa desert outpost west verge (stations ~5.24-5.30 km) ----
    // Four 2 m barbed-wire fence bays along the left desert verge.
    { TEXT("FencePostWire"), 5240.0, -11.6, 0.f, 1.0f, 6.f, 1.03f, 0.075f, 1050.f },
    { TEXT("FencePostWire"), 5242.0, -11.6, 0.f, 1.0f, 6.f, 1.03f, 0.075f, 1050.f },
    { TEXT("FencePostWire"), 5244.0, -11.6, 0.f, 1.0f, 6.f, 1.03f, 0.075f, 1050.f },
    { TEXT("FencePostWire"), 5246.0, -11.6, 0.f, 1.0f, 6.f, 1.03f, 0.075f, 1050.f },
    { TEXT("CowSkull"), 5243.5, -12.5, 40.f, 1.0f, 2.f, 0.34f, 0.23f, 1050.f },
    { TEXT("Tumbleweed"), 5238.2, -10.9, 25.f, 1.0f, 2.f, 0.28f, 0.30f, 1050.f },
    { TEXT("Tumbleweed"), 5248.5, -10.8, 110.f, 1.0f, 2.f, 0.28f, 0.30f, 1050.f },
    { TEXT("Tumbleweed"), 5292.0, 13.0, 200.f, 1.0f, 2.f, 0.28f, 0.30f, 1050.f },
    // Oil-drum cluster on the road-side apron of the desert motel / outpost.
    { TEXT("OilDrum"), 5293.0, 12.1, 0.f, 1.0f, 3.f, 0.29f, 0.29f, 1050.f },
    { TEXT("OilDrum"), 5294.4, 13.8, 40.f, 1.0f, 3.f, 0.29f, 0.29f, 1050.f },
    { TEXT("OilDrum"), 5296.0, 12.3, 90.f, 1.0f, 3.f, 0.29f, 0.29f, 1050.f },
};

// Hanging props anchored to the summit ForestLodge front porch / eave; local
// offsets are metres in the landmark frame and ZOffsetCm is relative to the
// landmark origin, used because hang_top props have no ground contact.
struct FAnchoredSite
{
    const TCHAR* Prop;
    const TCHAR* AnchorKind;
    double BaseStationM;
    double BaseLateralM;
    double LocalXM;
    double LocalYM;
    float ZOffsetCm;
    float YawOffsetDeg;
    float Scale;
    float MinClearCm;
};

const FAnchoredSite AnchoredSites[] = {
    // Lantern string under the front upper eave on the right bay (matching the
    // bunting line on the left bay), clear of the porch roof so it reads from the road.
    { TEXT("LanternString"), TEXT("LmForestLodge"), 1608.0, 19.8, 3.00, -3.90, 485.f, 0.f, 0.85f, 1050.f },
    // Festive bunting line under the front upper eave between two timber posts.
    { TEXT("BuntingLine"), TEXT("LmForestLodge"), 1608.0, 19.8, -1.80, -3.95, 498.f, 0.f, 0.90f, 1050.f },
};

bool SameTransforms(const TArray<FTransform>& A, const TArray<FTransform>& B)
{
    if (A.Num() != B.Num()) return false;
    for (int32 I = 0; I < A.Num(); ++I)
    {
        if (!A[I].GetLocation().Equals(B[I].GetLocation(), 0.05) ||
            !A[I].GetRotation().Equals(B[I].GetRotation(), 0.0005) ||
            !A[I].GetScale3D().Equals(B[I].GetScale3D(), 0.0005)) return false;
    }
    return true;
}

FVector LandmarkAxis(double YawRad, double LocalXM, double LocalYM, const FVector& Origin)
{
    const FVector Forward(FMath::Cos(YawRad), FMath::Sin(YawRad), 0.0);
    const FVector Right(-FMath::Sin(YawRad), FMath::Cos(YawRad), 0.0);
    return Origin + Forward * (LocalXM * 100.0) + Right * (LocalYM * 100.0);
}

double EstimateCycleOffsetCm(double BaseStationCm, double BaseLateralCm, const FVector& LandmarkLocation)
{
    const double Cycle = ApexPath::CycleLengthCm;
    const FVector Base = AApexRoad::RoadPointAt(BaseStationCm, BaseLateralCm);
    const FVector Shift = AApexRoad::RoadPointAt(BaseStationCm + Cycle, BaseLateralCm) - Base;
    const double ShiftSizeSq = Shift.SizeSquared2D();
    int32 Centre = 0;
    if (ShiftSizeSq > 1.0)
    {
        Centre = FMath::RoundToInt(FVector::DotProduct(LandmarkLocation - Base, Shift) / ShiftSizeSq);
    }
    int32 Best = Centre;
    double BestDistance = TNumericLimits<double>::Max();
    // Check the estimate and its neighbours against the actual road point so a
    // looping route stays exact for any number of completed 9 km cycles.
    for (int32 K = Centre - 1; K <= Centre + 1; ++K)
    {
        const double S = BaseStationCm + double(K) * Cycle;
        const FVector C = AApexRoad::RoadPointAt(S, BaseLateralCm);
        const double D = FVector::DistSquared2D(C, LandmarkLocation);
        if (D < BestDistance)
        {
            BestDistance = D;
            Best = K;
        }
    }
    return double(Best) * Cycle;
}

double GroundAtFootprint(const AApexRoad* Road, const FVector2D& XY, double YawDeg,
    double HalfXcm, double HalfYcm, double HintS, double& OutCenter, double& OutMax)
{
    const double YawRad = FMath::DegreesToRadians(YawDeg);
    const FVector Forward(FMath::Cos(YawRad), FMath::Sin(YawRad), 0.0);
    const FVector Right(-FMath::Sin(YawRad), FMath::Cos(YawRad), 0.0);
    const FVector2D Offsets[] = {
        FVector2D(0.0, 0.0), FVector2D(-HalfXcm, -HalfYcm), FVector2D(HalfXcm, -HalfYcm),
        FVector2D(-HalfXcm, HalfYcm), FVector2D(HalfXcm, HalfYcm)
    };
    double MinZ = TNumericLimits<double>::Max();
    double MaxZ = -TNumericLimits<double>::Max();
    double CentreZ = 0.0;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Offsets); ++I)
    {
        const FVector P(XY.X + Forward.X * Offsets[I].X + Right.X * Offsets[I].Y,
                        XY.Y + Forward.Y * Offsets[I].X + Right.Y * Offsets[I].Y, 0.0);
        const double Z = Road->WheelGroundZ(P, HintS);
        if (I == 0) CentreZ = Z;
        MinZ = FMath::Min(MinZ, Z);
        MaxZ = FMath::Max(MaxZ, Z);
    }
    OutCenter = CentreZ;
    OutMax = MaxZ;
    return MinZ;
}

FTransform MakePropTransform(const AApexRoad* Road, const FTransform& Landmark, double BaseStationCm,
    double BaseLateralCm, const FLocalPlacement& P, bool bAlignShrinePlatformTop)
{
    const double LandmarkYaw = Landmark.Rotator().Yaw;
    const FVector Origin = Landmark.GetLocation();
    const double CycleOffset = EstimateCycleOffsetCm(BaseStationCm, BaseLateralCm, Origin);
    const double HintS = BaseStationCm + CycleOffset;
    const FVector XY = LandmarkAxis(FMath::DegreesToRadians(LandmarkYaw), P.LocalM.X, P.LocalM.Y, Origin);
    const double Yaw = LandmarkYaw + P.YawOffsetDeg;
    double Z = Origin.Z;
    double ScaleZ = P.Scale;
    if (bAlignShrinePlatformTop)
    {
        // Bottom edge rests on the approach slope; stretch only Z so the top
        // landing always meets the gravel forecourt (asset platform top 0.22 m)
        // even on loop cycles whose landmark base sits slightly differently.
        const double BottomY = P.LocalM.Y - 1.356 * P.Scale; // prop local +Y is the bottom edge
        double BottomGround = TNumericLimits<double>::Max();
        const double YawRad = FMath::DegreesToRadians(LandmarkYaw);
        for (int32 I = -1; I <= 1; ++I)
        {
            const FVector Q = LandmarkAxis(YawRad, P.LocalM.X + I * 0.75 * P.Scale, BottomY, Origin);
            BottomGround = FMath::Min(BottomGround, Road->WheelGroundZ(Q, HintS));
        }
        const double PlatformTop = Origin.Z + 0.22 * Landmark.GetScale3D().Z * 100.0;
        Z = BottomGround - 0.5;
        const double HeightCm = PlatformTop + 2.0 - Z;
        ScaleZ = FMath::Clamp(HeightCm / 100.9, 0.85, 1.75);
    }
    else
    {
        double CenterZ = 0.0, MaxZ = 0.0;
        const double MinZ = GroundAtFootprint(Road, FVector2D(XY.X, XY.Y), Yaw,
            P.HalfX * P.Scale * 100.0, P.HalfY * P.Scale * 100.0, HintS, CenterZ, MaxZ);
        Z = MinZ - P.EmbedCm;
    }
    return FTransform(FRotator(0.0, Yaw, 0.0), FVector(XY.X, XY.Y, Z), FVector(P.Scale, P.Scale, ScaleZ));
}

FTransform MakeStaticTransform(const AApexRoad* Road, const FStaticSite& Site, double FocusStationCm)
{
    const double Cycle = ApexPath::CycleLengthCm;
    const double BaseS = Site.StationM * 100.0;
    const double Offset = FMath::RoundToDouble((FocusStationCm - BaseS) / Cycle) * Cycle;
    const double S = BaseS + Offset;
    const double Yaw = AApexRoad::HeadingAt(S) + Site.YawOffsetDeg;
    const FVector P = AApexRoad::RoadPointAt(S, Site.LateralM * 100.0);
    double CenterZ = 0.0, MaxZ = 0.0;
    GroundAtFootprint(Road, FVector2D(P.X, P.Y), Yaw,
        Site.HalfX * Site.Scale * 100.0, Site.HalfY * Site.Scale * 100.0, S, CenterZ, MaxZ);
    // Ground on the centre sample: ridge-edge / bank corners can drop several
    // metres away from the centre and a min-corner sample would bury the prop.
    return FTransform(FRotator(0.0, Yaw, 0.0), FVector(P.X, P.Y, CenterZ - Site.EmbedCm), FVector(Site.Scale));
}

bool FindAnchoredLandmark(const AApexRoad* Road, const FAnchoredSite& Site, double FocusStationCm,
    FTransform& OutTransform)
{
    const double Cycle = ApexPath::CycleLengthCm;
    const double BaseS = Site.BaseStationM * 100.0;
    const double Offset = FMath::RoundToDouble((FocusStationCm - BaseS) / Cycle) * Cycle;
    const FVector Expected = AApexRoad::RoadPointAt(BaseS + Offset, Site.BaseLateralM * 100.0);
    TArray<FTransform> Anchors;
    Road->GetLandmarkInstances(Site.AnchorKind, Anchors);
    double BestDistSq = FMath::Square(350.0);
    int32 Best = INDEX_NONE;
    for (int32 I = 0; I < Anchors.Num(); ++I)
    {
        const double D = FVector::DistSquared2D(Anchors[I].GetLocation(), Expected);
        if (D < BestDistSq)
        {
            BestDistSq = D;
            Best = I;
        }
    }
    if (Best == INDEX_NONE) return false;
    OutTransform = Anchors[Best];
    return true;
}
}

AApexMicroProps::AApexMicroProps()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = SceneRoot;
}

void AApexMicroProps::BeginPlay()
{
    Super::BeginPlay();
    InitializeProps();
    UpdateInstances(true);
}

void AApexMicroProps::InitializeProps()
{
    if (PropComponents.Num() > 0) return;
    PropComponents.Reserve(UE_ARRAY_COUNT(PlacedProps));
    for (int32 I = 0; I < UE_ARRAY_COUNT(PlacedProps); ++I)
    {
        const FName ComponentName(*FString::Printf(TEXT("Micro_%s"), PlacedProps[I]));
        UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this, ComponentName);
        Component->SetupAttachment(RootComponent);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetCastShadow(true);
        Component->SetGenerateOverlapEvents(false);
        Component->SetCanEverAffectNavigation(false);
        Component->SetCullDistances(45000, 65000);
        const FString MeshPath = FString::Printf(TEXT("/Game/World/MicroProps/Meshes/SM_Micro_%s.SM_Micro_%s"),
            PlacedProps[I], PlacedProps[I]);
        if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *MeshPath))
        {
            Component->SetStaticMesh(Mesh);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("ApexMicroProps: missing mesh %s"), *MeshPath);
        }
        AddInstanceComponent(Component);
        Component->RegisterComponent();
        PropComponents.Add(Component);
    }
}

void AApexMicroProps::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateInstances(false);
}

void AApexMicroProps::RefreshNow()
{
    UpdateInstances(true);
}

void AApexMicroProps::UpdateInstances(bool bForce)
{
    UWorld* World = GetWorld();
    if (!World) return;
    AApexRoad* Road = nullptr;
    for (TActorIterator<AApexRoad> It(World); It; ++It)
    {
        Road = *It;
        break;
    }
    if (!Road)
    {
        CachedRoad = nullptr;
        return;
    }
    double FocusStationCm = 0.0;
    if (APlayerController* PC = World->GetFirstPlayerController())
    {
        if (AApexCar* Car = Cast<AApexCar>(PC->GetPawn()))
        {
            FocusStationCm = Car->RoadStation();
        }
    }
    const int32 StaticCell = FMath::FloorToInt(FocusStationCm / 20000.0);
    const int32 Season = Road->Season;
    TArray<FTransform> Torii, Shrine;
    Road->GetLandmarkInstances(TEXT("LmTorii"), Torii);
    Road->GetLandmarkInstances(TEXT("LmShrine"), Shrine);
    if (!bForce && bHasPlacement && CachedRoad.Get() == Road && CachedSeason == Season &&
        CachedStaticCell == StaticCell && SameTransforms(Torii, CachedTorii) &&
        SameTransforms(Shrine, CachedShrine)) return;

    CachedRoad = Road;
    CachedTorii = Torii;
    CachedShrine = Shrine;
    CachedStaticCell = StaticCell;
    CachedSeason = Season;
    bHasPlacement = true;

    TArray<TArray<FTransform>> Bins;
    Bins.SetNum(UE_ARRAY_COUNT(PlacedProps));
    auto AddInstance = [&Bins](const TCHAR* Key, const FTransform& T)
    {
        for (int32 I = 0; I < UE_ARRAY_COUNT(PlacedProps); ++I)
        {
            if (FString(PlacedProps[I]).Equals(Key, ESearchCase::IgnoreCase))
            {
                Bins[I].Add(T);
                return;
            }
        }
    };

    // Group A: shrine / torii approach derived from existing landmark instances.
    for (const FTransform& T : Torii)
    {
        AddInstance(TEXT("ShrineSign"), MakePropTransform(Road, T, ToriiStationCm, 0.0, ToriiSignPlacement, false));
    }
    for (const FTransform& T : Shrine)
    {
        AddInstance(TEXT("ShrineSteps"), MakePropTransform(Road, T, ShrineStationCm, ShrineLateralCm, ShrineStepsPlacement, true));
        AddInstance(TEXT("Chozuya"), MakePropTransform(Road, T, ShrineStationCm, ShrineLateralCm, ChozuyaPlacement, false));
        AddInstance(TEXT("EmaRack"), MakePropTransform(Road, T, ShrineStationCm, ShrineLateralCm, EmaRackPlacement, false));
    }
    // Groups B/C/D: road-frame sites placed for the cycle nearest the car.
    for (const FStaticSite& Site : StaticSites)
    {
        AddInstance(Site.Prop, MakeStaticTransform(Road, Site, FocusStationCm));
    }
    // Hanging rest-area lines anchored to the summit ForestLodge.
    for (const FAnchoredSite& Site : AnchoredSites)
    {
        FTransform Anchor;
        if (!FindAnchoredLandmark(Road, Site, FocusStationCm, Anchor)) continue;
        const double Yaw = Anchor.Rotator().Yaw + Site.YawOffsetDeg;
        FVector Pos = LandmarkAxis(FMath::DegreesToRadians(Yaw), Site.LocalXM, Site.LocalYM, Anchor.GetLocation());
        Pos.Z = Anchor.GetLocation().Z + Site.ZOffsetCm;
        AddInstance(Site.Prop, FTransform(FRotator(0.0, Yaw, 0.0), Pos, FVector(Site.Scale)));
    }

    for (int32 I = 0; I < PropComponents.Num() && I < Bins.Num(); ++I)
    {
        UInstancedStaticMeshComponent* Component = PropComponents[I];
        if (!Component) continue;
        Component->ClearInstances();
        if (Component->GetStaticMesh() && Bins[I].Num() > 0)
        {
            Component->AddInstances(Bins[I], false, false, false);
        }
    }
    if (!bLoggedFirstPlacement && GetPlacedInstanceCount() > 0)
    {
        bLoggedFirstPlacement = true;
        UE_LOG(LogTemp, Display, TEXT("ApexMicroProps first placement: %s (torii=%d shrine=%d)"),
            *GetPlacementSummary(), Torii.Num(), Shrine.Num());
    }
}

bool AApexMicroProps::GetInstances(const FString& PropName, TArray<FTransform>& OutTransforms) const
{
    OutTransforms.Reset();
    const FString Key = PropName.StartsWith(TEXT("SM_Micro_")) ? PropName.Mid(9) : PropName;
    for (int32 I = 0; I < PropComponents.Num() && I < UE_ARRAY_COUNT(PlacedProps); ++I)
    {
        if (!FString(PlacedProps[I]).Equals(Key, ESearchCase::IgnoreCase)) continue;
        const UInstancedStaticMeshComponent* Component = PropComponents[I];
        if (!Component) return false;
        for (int32 K = 0; K < Component->GetInstanceCount(); ++K)
        {
            FTransform T;
            if (Component->GetInstanceTransform(K, T, true)) OutTransforms.Add(T);
        }
        return true;
    }
    return false;
}

bool AApexMicroProps::IsPropStaged(const FString& PropName) const
{
    const FString Key = PropName.StartsWith(TEXT("SM_Micro_")) ? PropName.Mid(9) : PropName;
    for (const TCHAR* Name : StagedProps)
    {
        if (FString(Name).Equals(Key, ESearchCase::IgnoreCase))
        {
            for (const TCHAR* Placed : PlacedProps)
                if (FString(Placed).Equals(Key, ESearchCase::IgnoreCase)) return true;
            // Staged-only assets are imported into /Game/World/MicroProps/Meshes.
            const FString MeshPath = FString::Printf(TEXT("/Game/World/MicroProps/Meshes/SM_Micro_%s.SM_Micro_%s"), *Key, *Key);
            return LoadObject<UStaticMesh>(nullptr, *MeshPath) != nullptr;
        }
    }
    return false;
}

int32 AApexMicroProps::GetPlacedInstanceCount() const
{
    int32 Count = 0;
    for (const UInstancedStaticMeshComponent* Component : PropComponents)
    {
        if (Component) Count += Component->GetInstanceCount();
    }
    return Count;
}

FString AApexMicroProps::GetPlacementSummary() const
{
    TArray<FString> Parts;
    for (int32 I = 0; I < PropComponents.Num() && I < UE_ARRAY_COUNT(PlacedProps); ++I)
    {
        Parts.Add(FString::Printf(TEXT("%s=%d"), PlacedProps[I],
            PropComponents[I] ? PropComponents[I]->GetInstanceCount() : 0));
    }
    return FString::Join(Parts, TEXT(", "));
}

void UApexMicroPropsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!InWorld.IsGameWorld() || PropsActor) return;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    PropsActor = InWorld.SpawnActor<AApexMicroProps>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
}
