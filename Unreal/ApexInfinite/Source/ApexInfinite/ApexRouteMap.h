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

enum class ETurnShape : uint8 { Straight, Sweep, Tight, Hairpin };

struct FTurn
{
    int32 Direction = 0; // positive road curvature turns right
    int32 Metres = 0;
    ETurnShape Shape = ETurnShape::Straight;

    bool IsNear(double Kmh) const
    {
        // Three seconds to prepare for a tight turn, with the old 60 m
        // minimum at low speed. Sweeps don't demand an early warning.
        return Direction!=0 && Metres<=FMath::Max(60., Kmh/3.6*(Shape==ETurnShape::Sweep ? 1.5 : 3.));
    }

    const TCHAR* Name() const
    {
        switch (Shape)
        {
        case ETurnShape::Hairpin: return Direction<0 ? TEXT("左发卡") : TEXT("右发卡");
        case ETurnShape::Tight: return Direction<0 ? TEXT("左急弯") : TEXT("右急弯");
        case ETurnShape::Sweep: return Direction<0 ? TEXT("左缓弯") : TEXT("右缓弯");
        default: return TEXT("直行");
        }
    }
};

// The transition ramps of tight turns are 9-10 m long. Sample on both
// sides of the current point to keep its classification through the exit.
inline FTurn Classify(double S, int32 Direction, int32 Metres)
{
    const double Peak=FMath::Max3(Direction*AApexRoad::CurvatureAt(S-1200.),
        Direction*AApexRoad::CurvatureAt(S),Direction*AApexRoad::CurvatureAt(S+1200.));
    // The 180-degree switchbacks have 22-23 m radii, other jw 27-33 m.
    const ETurnShape Shape=Peak>=1./2500. ? ETurnShape::Hairpin :
        Peak>=1./4500. ? ETurnShape::Tight : ETurnShape::Sweep;
    return {Direction, Metres, Shape};
}

// Measure along the centreline. Adjacent arms of a hairpin can be closer in
// world space than the next turn. Sample on a fixed grid to avoid jitter.
inline FTurn UpcomingTurn(double StationCm)
{
    constexpr double Threshold = .000025; // radius 400 m
    constexpr double Step = 400.;
    double Previous = StationCm;
    double K = AApexRoad::CurvatureAt(Previous);
    if (FMath::Abs(K) >= Threshold) return Classify(Previous,K > 0. ? 1 : -1,0);
    for (double S = (FMath::FloorToDouble(StationCm / Step)+1.)*Step; S <= StationCm+45000.; S += Step)
    {
        const double Next = AApexRoad::CurvatureAt(S);
        if (FMath::Abs(Next) >= Threshold)
        {
            const int32 Sign = Next > 0. ? 1 : -1;
            const double Entry = FMath::Lerp(Previous,S,(Sign*Threshold-K)/(Next-K));
            return Classify(Entry,Sign,FMath::Max(1,FMath::RoundToInt32((Entry-StationCm)*.01)));
        }
        Previous = S;
        K = Next;
    }
    return {};
}

// Shared strokes in a 30 x 30 local space for the glass and the minimap.
// The arrowhead always follows the exit tangent.
template<typename Stroke>
void TurnGlyph(const FTurn& Turn, Stroke&& Line)
{
    using V=FVector2D;
    const double D=Turn.Direction;
    V Tip,Exit;
    if (Turn.Shape==ETurnShape::Hairpin)
    {
        V P(-9.*D,12.);
        for(int32 I=0;I<=8;++I)
        {
            const double A=UE_DOUBLE_PI*I/8.;
            const V Q(-9.*D*FMath::Cos(A),-3.-9.*FMath::Sin(A));
            Line(P,Q);
            P=Q;
        }
        Tip=V(9.*D,10.);
        Exit=V(0.,1.);
        Line(P,Tip);
    }
    else if (Turn.Shape==ETurnShape::Tight)
    {
        Tip=V(12.*D,-6.);
        Exit=V(D,0.);
        Line(V(-9.*D,12.),V(-9.*D,-6.));
        Line(V(-9.*D,-6.),Tip);
    }
    else
    {
        Tip=V(8.*D,-11.);
        const V Knee(-5.*D,2.);
        Exit=(Tip-Knee).GetSafeNormal();
        Line(V(-5.*D,12.),Knee);
        Line(Knee,Tip);
    }
    for (double Side : {-1.,1.})
        Line(Tip,Tip-Exit*7.+V(-Exit.Y,Exit.X)*(Side*6.));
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
