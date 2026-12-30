#pragma once

#include "ApexCar.h"
#include "ApexRoad.h"

namespace ApexRouteMap
{
// Liang-Barsky 2D line segment clipping against an axis-aligned rectangle.
inline bool ClipSegment(FVector2f& A, FVector2f& B, float MinX, float MinY, float MaxX, float MaxY)
{
    const float Dx = B.X - A.X;
    const float Dy = B.Y - A.Y;
    float T0 = 0.f;
    float T1 = 1.f;

    auto Clip = [&](float P, float Q) -> bool
    {
        if (FMath::IsNearlyZero(P)) return Q >= 0.f;
        const float R = Q / P;
        if (P < 0.f)
        {
            if (R > T1) return false;
            if (R > T0) T0 = R;
        }
        else
        {
            if (R < T0) return false;
            if (R < T1) T1 = R;
        }
        return true;
    };

    if (!Clip(-Dx, A.X - MinX)) return false;
    if (!Clip(Dx, MaxX - A.X)) return false;
    if (!Clip(-Dy, A.Y - MinY)) return false;
    if (!Clip(Dy, MaxY - A.Y)) return false;

    const FVector2f OrigA = A;
    A = FVector2f(OrigA.X + T0 * Dx, OrigA.Y + T0 * Dy);
    B = FVector2f(OrigA.X + T1 * Dx, OrigA.Y + T1 * Dy);
    return true;
}

struct FTurn
{
    int32 Direction = 0; // positive road curvature turns right
    int32 Metres = 0;
};

// Measure along the centreline. Adjacent arms of a hairpin can be closer in
// world space than the next turn. Sample on a fixed grid to avoid jitter.
inline FTurn UpcomingTurn(double StationCm)
{
    constexpr double Threshold = .000025; // radius 400 m
    constexpr double Step = 400.;
    double Previous = StationCm;
    double K = AApexRoad::CurvatureAt(Previous);
    if (FMath::Abs(K) >= Threshold) return {K > 0. ? 1 : -1, 0};
    for (double S = (FMath::FloorToDouble(StationCm / Step)+1.)*Step; S <= StationCm+45000.; S += Step)
    {
        const double Next = AApexRoad::CurvatureAt(S);
        if (FMath::Abs(Next) >= Threshold)
        {
            const int32 Sign = Next > 0. ? 1 : -1;
            const double Entry = FMath::Lerp(Previous,S,(Sign*Threshold-K)/(Next-K));
            return {Sign, FMath::Max(1,FMath::RoundToInt32((Entry-StationCm)*.01))};
        }
        Previous = S;
        K = Next;
    }
    return {};
}

// Both screens follow the driver's heading, including lateral travel off the centerline.
template<typename Visitor>
void Trace(const AApexCar& Car, FVector2f Origin, FVector2f PixelsPerCm,
    FVector2f ClipMin, FVector2f ClipMax, double BackCm, double AheadCm, int32 Samples, Visitor&& Visit)
{
    const FVector Location = Car.GetActorLocation();
    FVector2D Forward(Car.GetActorForwardVector());
    if (!Forward.Normalize()) Forward = FVector2D(1., 0.);
    const FVector2D Right(-Forward.Y, Forward.X);
    const double Base = Car.RoadStation();
    FVector2f Previous = FVector2f::ZeroVector;
    double PreviousStation = 0.;
    for (int32 I = 0; I <= Samples; ++I)
    {
        const double Station = Base + FMath::Lerp(-BackCm, AheadCm, double(I) / Samples);
        const FVector2D Offset(AApexRoad::RoadPointAt(Station) - Location);
        const FVector2f Point = Origin + FVector2f(float(Offset | Right) * PixelsPerCm.X,
            -float(Offset | Forward) * PixelsPerCm.Y);
        if (I > 0)
        {
            FVector2f A = Previous, B = Point;
            if (ClipSegment(A, B, ClipMin.X, ClipMin.Y, ClipMax.X, ClipMax.Y))
                Visit(A, B, PreviousStation, float(I-1) / Samples);
        }
        Previous = Point;
        PreviousStation = Station;
    }
}
}
