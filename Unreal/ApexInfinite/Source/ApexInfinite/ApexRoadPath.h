#pragma once
#include "CoreMinimal.h"

/** One rendered guardrail beam segment in base-cycle station coordinates. */
struct FApexRailSegment
{
    double StartS = 0.0;
    double EndS = 0.0;
    int32 Side = 1; // +1 right, -1 left
};

/** Sampled centerline and analytic right vector shared by points on one cross-section. */
struct FApexRoadFrame
{
    FVector Center;
    FVector Right;

    FVector Point(double LateralCm, double HeightCm = 0.0) const
    {
        return FVector(Center.X + Right.X * LateralCm, Center.Y + Right.Y * LateralCm, Center.Z + HeightCm);
    }
};

/** Result of a nearest-road query in world XY (used for terrain carving and props). */
struct FApexRoadNearest
{
    double Station = 0.0;
    double Distance = 0.0; // XY distance, cm
    double Lateral = 0.0;  // signed lateral offset, cm (+right)
    double RoadZ = 0.0;    // road surface Z at Station
    FVector Center = FVector::ZeroVector;
};

/**
 * Arc-length road trajectory for the 9 km native route.
 * Station S is unbounded (cm); each 900000 cm cycle repeats pose/elevation and
 * translates by the cycle displacement. Heading is continuous UE yaw degrees
 * (forward = (cos H, sin H, 0)); lateral +Lat follows right = (-sin H, cos H, 0).
 */
namespace ApexPath
{
    constexpr double ZoneLengthCm = 100000.0;
    constexpr double CycleLengthCm = 900000.0;
    // Summit in the first lap's XY frame. Each lap translates as a unit.
    inline const FVector2D AkinaSummitCm(42200., -15300.);
    constexpr double RailLateralCm = 700.0;
    constexpr double RailHeightCm = 62.0;

    void EnsureInit();

    double NormalizeStation(double S);
    double ElevationAt(double S);

    /** World point on the road surface at station S and lateral offset LatCm (+right). */
    FVector PointAt(double S, double LatCm = 0.0);
    FApexRoadFrame FrameAt(double S);
    FVector CenterAt(double S);
    FVector RightAt(double S);

    /** Continuous heading yaw in radians / degrees. */
    double HeadingRad(double S);
    double HeadingDeg(double S);

    /** Signed curvature dHeading/dS in radians per cm (+ turns toward +Lat/right). */
    double Curvature(double S);

    /** Branch-safe nearest station near HintS (uses HintS to stay on the local branch). */
    double StationAt(const FVector& World, double HintS);

    /** Nearest road branch in XY around HintS's cycle (used for terrain clearance). */
    bool NearestRoad(const FVector& World, double HintS, FApexRoadNearest& Out);

    /** Nearest road branch over the whole base cycle for world-space terrain sampling.
     *  Fills minimum road Z among branches within NearRadius+NearMargin and whether one exists. */
    bool QueryTerrainRoad(const FVector& World, double HintS, double NearRadius, double NearMargin,
        FApexRoadNearest& OutNearest, double& OutMinNearRoadZ, bool& bOutHasNear);

    const TArray<FApexRailSegment>& RailSegments();
    /** Stations where warning chevrons are painted (approaches to tight turns). */
    const TArray<double>& ChevronStations();
    FVector RailPointWorld(double WorldS, int32 Side, double HeightCm = RailHeightCm);
    /** Visit overlapping spans in base-segment order, with their world cycle offset. */
    void VisitRailSegments(double StartS, double EndS, TFunctionRef<void(const FApexRailSegment&, double)> Visit);
    /** Append all rendered rail segment endpoints whose spans overlap [WorldStartS, WorldEndS]. */
    void AppendRailSegments(double WorldStartS, double WorldEndS, TArray<TPair<FVector, FVector>>& Out);
}
