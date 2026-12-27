#pragma once

#include "CoreMinimal.h"

// Pure inline math, shading, and procedural geometry helpers for tire wakes,
// wheel spray, ballistic debris, and hood snow/petal accumulation.
// Zero external dependencies and zero per-frame heap allocations when writing
// into pre-sized procedural mesh buffers.
namespace ApexFX
{
inline float Hash01(uint32 Seed)
{
    Seed ^= Seed >> 16;
    Seed *= 0x7feb352du;
    Seed ^= Seed >> 15;
    Seed *= 0x846ca68bu;
    Seed ^= Seed >> 16;
    return float(Seed & 0x00ffffffu) * (1.f / 16777216.f);
}

inline float ValueNoise1D(float X)
{
    const int32 I = FMath::FloorToInt(X);
    const float F = X - float(I);
    const float U = F * F * (3.f - 2.f * F);
    const float A = Hash01(uint32(I) * 747796405u + 2891336453u);
    const float B = Hash01(uint32(I + 1) * 747796405u + 2891336453u);
    return FMath::Lerp(A, B, U);
}

inline float Fbm1D(float X)
{
    return ValueNoise1D(X) * 0.65f + ValueNoise1D(X * 2.17f + 13.7f) * 0.35f;
}

// M_TireMist feeds vertex color directly into linear emissive RGB.
inline FColor ToTranslucentColor(const FLinearColor& Color, float Alpha)
{
    FLinearColor C = Color;
    C.A = FMath::Clamp(Alpha, 0.f, 1.f);
    return C.ToFColor(false);
}

// Convert linear color to linear-encoded FColor for lit opaque M_ApexPaint
// (matches ApexLiveryComponent::Paint linear vertex color convention).
inline FColor ToLitColor(const FLinearColor& Color)
{
    FLinearColor C = Color;
    C.A = 1.f;
    return C.ToFColor(false);
}

inline FColor ShadeTranslucent(const FLinearColor& Shadow, const FLinearColor& Lit, float LightFactor, float Alpha)
{
    const float K = FMath::Clamp(LightFactor, 0.f, 1.f);
    return ToTranslucentColor(FMath::Lerp(Shadow, Lit, K), Alpha);
}

// Append one front-facing triangle for UE's left-handed coordinate system
// (front face has Cross(C - A, B - A) aligned with DesiredNormal).
inline void AppendLitTriangle(
    TArray<FVector>& Verts,
    TArray<FVector>& Normals,
    TArray<FVector2D>& UVs,
    TArray<FColor>& Colors,
    TArray<int32>& Indices,
    const FVector& A, const FVector& B, const FVector& C,
    const FVector& NA, const FVector& NB, const FVector& NC,
    const FColor& CA, const FColor& CB, const FColor& CC,
    const FVector& DesiredNormal)
{
    const int32 Base = Verts.Num();
    const bool bFlip = FVector::DotProduct(FVector::CrossProduct(C - A, B - A), DesiredNormal) < 0.0;
    Verts.Add(A);
    Verts.Add(bFlip ? C : B);
    Verts.Add(bFlip ? B : C);

    Normals.Add(NA);
    Normals.Add(bFlip ? NC : NB);
    Normals.Add(bFlip ? NB : NC);

    UVs.Add(FVector2D(0.5, 0.5));
    UVs.Add(FVector2D(0.5, 0.5));
    UVs.Add(FVector2D(0.5, 0.5));

    Colors.Add(CA);
    Colors.Add(bFlip ? CC : CB);
    Colors.Add(bFlip ? CB : CC);

    Indices.Add(Base);
    Indices.Add(Base + 1);
    Indices.Add(Base + 2);
}

// Append a two-sided translucent quad into M_TireMist section buffers.
// Passing V0=V1=0.5 with U0..U1 in [0.02, 0.98] produces a seamless feathered
// ribbon cross-section with zero circular polka-dot artifacts.
inline void AppendSoftQuad(
    TArray<FVector>& Verts,
    TArray<FVector2D>& UVs,
    TArray<FColor>& Colors,
    TArray<int32>& Indices,
    const FVector& P0, const FVector& P1, const FVector& P2, const FVector& P3,
    const FVector2D& UV0, const FVector2D& UV1, const FVector2D& UV2, const FVector2D& UV3,
    const FColor& C0, const FColor& C1, const FColor& C2, const FColor& C3)
{
    const int32 Base = Verts.Num();
    Verts.Add(P0);
    Verts.Add(P1);
    Verts.Add(P2);
    Verts.Add(P3);

    UVs.Add(UV0);
    UVs.Add(UV1);
    UVs.Add(UV2);
    UVs.Add(UV3);

    Colors.Add(C0);
    Colors.Add(C1);
    Colors.Add(C2);
    Colors.Add(C3);

    Indices.Add(Base);
    Indices.Add(Base + 1);
    Indices.Add(Base + 2);
    Indices.Add(Base);
    Indices.Add(Base + 2);
    Indices.Add(Base + 3);
}

// Build a sculpted 3D heart-notched sakura petal with cupped side lobes and
// rose-to-blush shading for lit M_ApexPaint.
// Frame: Center in world space, Forward/Right tangent to petal, Up normal.
inline void AppendCurledPetal(
    TArray<FVector>& Verts,
    TArray<FVector>& Normals,
    TArray<FVector2D>& UVs,
    TArray<FColor>& Colors,
    TArray<int32>& Indices,
    const FVector& Center,
    const FVector& Forward,
    const FVector& Right,
    const FVector& Up,
    double Length,
    double Width,
    double CurlHeight,
    const FLinearColor& BaseRose,
    const FLinearColor& MidBlush,
    const FLinearColor& TipLight)
{
    // Rounded lobes, a shallow cleft, and a folded edge. Keep the outline
    // asymmetric so adjacent petals do not look like copies of the same card.
    static constexpr double Outline[][2] = {
        {-.50,0.}, {-.38,-.21}, {-.21,-.37}, {.04,-.48}, {.21,-.47}, {.35,-.42},
        {.46,-.33}, {.49,-.22}, {.465,-.13}, {.34,-.01}, {.48,.13}, {.51,.22},
        {.48,.32}, {.38,.415}, {.24,.47}, {.06,.48}, {-.15,.40}, {-.35,.24}
    };
    const FVector Mid = Center - Up * (.10 * CurlHeight);
    const FColor Blush = ToLitColor(MidBlush);
    FVector Prev = Center, PrevN = Up;
    FColor PrevC = Blush;
    for (int32 K = 0; K <= int32(UE_ARRAY_COUNT(Outline)); ++K)
    {
        const auto& XY = Outline[K % UE_ARRAY_COUNT(Outline)];
        const double X = XY[0], Y = XY[1];
        const FVector Rim = Center + Forward * (X * Length) + Right * (Y * Width)
            + Up * (CurlHeight * (1.85 * Y * Y + 1.4 * FMath::Square(FMath::Max(0., X)) + 0.13 * Y));
        const FVector N = (Up - Right * (Y * .95) - Forward * (.58 * X)).GetSafeNormal();
        const FColor C = ToLitColor(FMath::Lerp(BaseRose, TipLight, float(.5 + .95 * X)));
        if (K > 0)
            AppendLitTriangle(Verts, Normals, UVs, Colors, Indices, Mid, Prev, Rim,
                Up, PrevN, N, Blush, PrevC, C, Up);
        Prev = Rim;
        PrevN = N;
        PrevC = C;
    }
}

// Build an irregular multifaceted 3D snow clump / wind-sculpted drift crest for lit M_ApexPaint.
inline void AppendSnowClump(
    TArray<FVector>& Verts,
    TArray<FVector>& Normals,
    TArray<FVector2D>& UVs,
    TArray<FColor>& Colors,
    TArray<int32>& Indices,
    const FVector& Center,
    const FVector& Forward,
    const FVector& Right,
    const FVector& Up,
    double RadiusX,
    double RadiusY,
    double Height,
    uint32 Seed)
{
    constexpr int32 Sides = 9;
    FVector Ring[Sides];
    FVector RingN[Sides];
    FColor RingC[Sides];

    const FLinearColor CrestLit(0.84f, 0.90f, 0.96f, 1.f);
    const FLinearColor FlankCool(0.52f, 0.64f, 0.77f, 1.f);
    const FLinearColor FlankBright(0.74f, 0.83f, 0.92f, 1.f);

    const FVector Apex = Center
        + Forward * (RadiusX * (Hash01(Seed + 11u) - 0.5) * 0.30)
        + Right * (RadiusY * (Hash01(Seed + 23u) - 0.5) * 0.30)
        + Up * Height;

    for (int32 K = 0; K < Sides; ++K)
    {
        const double Angle = (double(K) / Sides) * UE_TWO_PI + (Hash01(Seed + uint32(K) * 19u) - 0.5) * 0.42;
        const double Radial = 0.72 + 0.52 * Hash01(Seed + uint32(K) * 37u + 5u);
        double S = 0.0, C = 0.0;
        FMath::SinCos(&S, &C, Angle);
        const FVector Out = Forward * (C * RadiusX * Radial) + Right * (S * RadiusY * Radial);
        Ring[K] = Center + Out;
        RingN[K] = (Up * 0.72 + Out.GetSafeNormal() * 0.52).GetSafeNormal();
        const float Shade = 0.35f + 0.65f * float(FMath::Clamp(0.5 + 0.5 * C, 0.0, 1.0));
        RingC[K] = ToLitColor(FMath::Lerp(FlankCool, FlankBright, Shade));
    }

    // Share the rim between adjacent faces. This is the most common
    // geometry on a snow-covered hood, updated as the suspension moves.
    const int32 Base = Verts.Num();
    Verts.Add(Apex);
    Normals.Add(Up);
    Colors.Add(ToLitColor(CrestLit));
    UVs.Add(FVector2D(.5, .5));
    for (int32 K = 0; K < Sides; ++K)
    {
        Verts.Add(Ring[K]);
        Normals.Add(RingN[K]);
        Colors.Add(RingC[K]);
        UVs.Add(FVector2D(.5, .5));
        Indices.Add(Base);
        Indices.Add(Base + 1 + (K + 1) % Sides);
        Indices.Add(Base + 1 + K);
    }
}
}
