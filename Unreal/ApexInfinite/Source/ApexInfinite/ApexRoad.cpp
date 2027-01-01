#include "ApexRoad.h"
#include "ApexAkinaFoliage.h"
#include "ApexRegions.h"
#include "ApexWetland.h"
#include "ApexSnowPeaks.h"
#include "ApexPassDetails.h"
#include "ApexStructureCollision.h"
#include "Algo/BinarySearch.h"
#include "Containers/StaticArray.h"
#include "ApexSeasons.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "ApexPreferences.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "ApexRoadPath.h"
#include <initializer_list>

namespace
{
constexpr double ApexPi = 3.14159265358979323846;
constexpr double CycleLenM = 9000.0;

constexpr double ChunkLenCm = 20000.0;   // streaming cell, 200 m
constexpr double PropChunkCm = 10000.0;  // deterministic prop chunk, 100 m
constexpr int32 SeedInt = 20260417;

FLinearColor Hex(uint32 H)
{
    return FLinearColor::FromSRGBColor(FColor(uint8((H >> 16) & 255), uint8((H >> 8) & 255), uint8(H & 255), 255));
}
FLinearColor LerpColor(const FLinearColor& A, const FLinearColor& B, double T)
{
    const float F = float(T);
    return FLinearColor(A.R + (B.R - A.R) * F, A.G + (B.G - A.G) * F, A.B + (B.B - A.B) * F, 1.f);
}
FLinearColor MulColor(const FLinearColor& C, double S)
{
    return FLinearColor(C.R * float(S), C.G * float(S), C.B * float(S), 1.f);
}
// Normalise a palette hue to unit luminance and soften it toward white so
// photographic foliage textures keep their natural chroma while still
// carrying the seasonal / zone colour identity through per-instance tinting.
FLinearColor TintFromHue(const FLinearColor& Source, double Variation, double Strength = 0.62)
{
    const double Lum = FMath::Max(0.02, 0.2126 * Source.R + 0.7152 * Source.G + 0.0722 * Source.B);
    auto Ch = [&](double C)
    {
        const double H = FMath::Clamp(C / Lum, 0.15, 2.6);
        return float(FMath::Clamp(1.0 + (H - 1.0) * Strength, 0.12, 2.6) * Variation);
    };
    return FLinearColor(Ch(Source.R), Ch(Source.G), Ch(Source.B), 1.f);
}
double SmoothStep(double E0, double E1, double X)
{
    if (FMath::IsNearlyEqual(E0, E1)) return X < E0 ? 0.0 : 1.0;
    double T = (X - E0) / (E1 - E0);
    T = FMath::Clamp(T, 0.0, 1.0);
    return T * T * (3.0 - 2.0 * T);
}
double PositiveMod(double X, double M)
{
    double R = FMath::Fmod(X, M);
    return R < 0.0 ? R + M : R;
}
double Clamp01(double X) { return FMath::Clamp(X, 0.0, 1.0); }

uint32 ApexHash(int32 A, int32 B, int32 C = 0)
{
    uint32 H = (uint32(A) * 0x27d4eb2dU) ^ (uint32(B) * 0x165667b1U) ^ (uint32(C) * 0x9e3779b1U);
    H ^= H >> 15;
    H *= 0x85ebca6bU;
    H ^= H >> 13;
    H *= 0xc2b2ae35U;
    H ^= H >> 16;
    return H;
}
double Hash2(int32 X, int32 Y, int32 Seed)
{
    return double(ApexHash(X, Y, Seed)) / 4294967296.0;
}
double VNoise(double X, double Y, int32 Seed)
{
    const int32 Ix = FMath::FloorToInt(X);
    const int32 Iy = FMath::FloorToInt(Y);
    const double Fx = X - Ix;
    const double Fy = Y - Iy;
    const double Ux = Fx * Fx * (3.0 - 2.0 * Fx);
    const double Uy = Fy * Fy * (3.0 - 2.0 * Fy);
    const double A = Hash2(Ix, Iy, Seed);
    const double B = Hash2(Ix + 1, Iy, Seed);
    const double C = Hash2(Ix, Iy + 1, Seed);
    const double D = Hash2(Ix + 1, Iy + 1, Seed);
    return A + (B - A) * Ux + (C - A) * Uy + (A - B - C + D) * Ux * Uy;
}
double Fbm(double X, double Y, int32 Seed, int32 Octaves)
{
    double Amp = 0.5;
    double Sum = 0.0;
    double Norm = 0.0;
    double Fx = X;
    double Fy = Y;
    int32 S = Seed;
    for (int32 I = 0; I < Octaves; ++I)
    {
        Sum += Amp * VNoise(Fx, Fy, S);
        Norm += Amp;
        Fx = Fx * 2.03 + 17.1;
        Fy = Fy * 2.03 + 9.7;
        S += 131;
        Amp *= 0.5;
    }
    return Sum / Norm;
}

struct FApexRng
{
    uint32 State;
    explicit FApexRng(uint32 InSeed) : State(InSeed ? InSeed : 1u) {}
    double Next()
    {
        State = State * 1664525u + 1013904223u;
        return double(State) / 4294967296.0;
    }
    double Range(double A, double B) { return A + (B - A) * Next(); }
};

/* ------------------------------------------------------------------ */
/*  Port of the web zone palettes (world-look.ts)                      */
/* ------------------------------------------------------------------ */
struct FLook
{
    FLinearColor SunColor;
    double SunIntensity, SunAzimuth, SunElevation;
    FLinearColor HemiSky, HemiGround;
    double HemiIntensity;
    FLinearColor FogColor;
    double FogDensity;
    FLinearColor CloudColor, CloudShade;
    FLinearColor GroundA, GroundB, GroundC, FieldColor, Rock, Snow, Shoulder;
    FLinearColor LeafA, LeafB, LeafC;
    FLinearColor ConiferA, ConiferB, ConiferC;
    FLinearColor Grass, FlowerA, FlowerB, Cactus, Bush;
    FLinearColor Haze, HazePeak;
    double SnowAmount, Relief;
};

const FLook& LookAt(int32 Index)
{
    static const FLook Looks[] = {
        // 0 spring plains (blossom)
        {Hex(0xfff1d6),3.05,34.2,47.9, Hex(0xcfe4ff),Hex(0x6f9c62),0.58, Hex(0xd8e9f6),0.0019, Hex(0xffffff),Hex(0xc6d5e8),
         Hex(0x6b913e),Hex(0x9ab458),Hex(0xb2b667),Hex(0xc5b278),Hex(0x8f8882),Hex(0xf2f6fb),Hex(0x93836f),
         Hex(0xff9cc6),Hex(0xffd0e2),Hex(0x729844), Hex(0x2f8060),Hex(0x3f9670),Hex(0x58a880),
         Hex(0x5fb84e),Hex(0xff78ae),Hex(0xffe98a),Hex(0x4f9a5c),Hex(0x52ab52), Hex(0xd6e4f2),Hex(0xbdb4d6),0.30,0.72},
        // 1 spring mountain
        {Hex(0xfff4e0),2.85,34.2,45, Hex(0xc6e0f8),Hex(0x4f8256),0.62, Hex(0xcfe6ef),0.0026, Hex(0xf8fcff),Hex(0xbfd0de),
         Hex(0x35853f),Hex(0x61ad50),Hex(0x22623a),Hex(0xa6dd82),Hex(0x8a8682),Hex(0xf2f6fb),Hex(0x857f75),
         Hex(0x6cc65e),Hex(0x3f9e52),Hex(0xb4e784), Hex(0x186a4a),Hex(0x268858),Hex(0x40a070),
         Hex(0x4fae60),Hex(0xfff0a8),Hex(0xffb6d2),Hex(0x4f9a5c),Hex(0x4fa65c), Hex(0xc4dce8),Hex(0x93aec2),0.95,1.0},
        // 2 spring lake
        {Hex(0xfff9e4),3.15,34.2,48.5, Hex(0xd0eeff),Hex(0x5f9f8c),0.60, Hex(0xd0edf0),0.0017, Hex(0xffffff),Hex(0xc4d9e6),
         Hex(0x46a75c),Hex(0x78c572),Hex(0xf286b0),Hex(0xffbcdc),Hex(0x8f9894),Hex(0xf2f7fb),Hex(0x929786),
         Hex(0x7fd274),Hex(0xffc2dc),Hex(0x4bb37e), Hex(0x2f8872),Hex(0x3f9e82),Hex(0x58b294),
         Hex(0x5cba72),Hex(0xff8cbc),Hex(0xfff2b0),Hex(0x4f9a5c),Hex(0x62b884), Hex(0xc8e4ee),Hex(0xa6c1d8),0.20,0.70},
        // 3 summer plains (wheat)
        {Hex(0xfff3cc),3.40,35.9,44, Hex(0xc8e2ff),Hex(0xa88f44),0.60, Hex(0xcde4f6),0.0019, Hex(0xffffff),Hex(0xbdd0e4),
         Hex(0xb98f26),Hex(0xd4a934),Hex(0x6aa845),Hex(0xe3b944),Hex(0x9a917e),Hex(0xf2f6fb),Hex(0xa78f60),
         Hex(0x4f9e3e),Hex(0x74bd4c),Hex(0x348a3e), Hex(0x2f7f52),Hex(0x1f6e44),Hex(0x4a9460),
         Hex(0xc9a83a),Hex(0xffd24a),Hex(0xffe38a),Hex(0x5f9c50),Hex(0x7a9a42), Hex(0xc2daf0),Hex(0xa4bcda),0.20,0.72},
        // 4 flooded rainforest, sun breaking through morning haze
        {Hex(0xffe7bb),3.56,35.9,24, Hex(0xbfdee4),Hex(0x356b58),0.72, Hex(0x98ccc6),0.0065, Hex(0xffffff),Hex(0xb6c9e0),
         Hex(0x28694b),Hex(0x589456),Hex(0x174a37),Hex(0x90be6e),Hex(0x807d7a),Hex(0xf2f7fc),Hex(0x7f7a70),
         Hex(0x2f9c50),Hex(0x5cc25c),Hex(0x1f864c), Hex(0x12603f),Hex(0x217c4f),Hex(0x38925f),
         Hex(0x49a852),Hex(0xffd24a),Hex(0xff8a5a),Hex(0x4f9a5c),Hex(0x3f9550), Hex(0xb6d4ec),Hex(0x7f9fc4),1.0,1.0},
        // 5 summer desert: warm late-afternoon golden hour over the dunes
        {Hex(0xffdcae),5.40,35.7,26, Hex(0xd4d4ee),Hex(0xd08a58),1.00, Hex(0xecc49a),0.0024, Hex(0xffe0bc),Hex(0xd09a6c),
         Hex(0xd08c58),Hex(0xe6b078),Hex(0xb2653c),Hex(0xe8b678),Hex(0xa85f3c),Hex(0xe8c2a0),Hex(0xbc8458),
         Hex(0x8a9a4a),Hex(0xb08a48),Hex(0x6f8c42), Hex(0x5a7a45),Hex(0x4a6a3a),Hex(0x708a50),
         Hex(0xbb9645),Hex(0xff7f3a),Hex(0xffb84a),Hex(0x5f9a5e),Hex(0x998a48), Hex(0xf2cd96),Hex(0xc99258),0.0,0.88},
        // 6 autumn plains (maple)
        {Hex(0xffd28e),4.20,37.5,24, Hex(0xd6d6ec),Hex(0xa87a48),0.95, Hex(0xf0d0aa),0.0024, Hex(0xffecd2),Hex(0xd9b696),
         Hex(0xab7c36),Hex(0xcf9a46),Hex(0xc45e2c),Hex(0xdea44a),Hex(0x90806e),Hex(0xf4efe8),Hex(0x99825f),
         Hex(0xff7f2c),Hex(0xd93a24),Hex(0xffb837), Hex(0x536c40),Hex(0x3f5c32),Hex(0x6f7e42),
         Hex(0xbd944a),Hex(0xff6e2e),Hex(0xffc65a),Hex(0x7f7c40),Hex(0xa36c32), Hex(0xecc8a4),Hex(0xd2a17e),0.25,0.72},
        // 7 autumn mountain
        {Hex(0xffcf91),4.65,53.,24, Hex(0xb9ccee),Hex(0x886450),.99, Hex(0xbecadf),0.0032, Hex(0xffdcbe),Hex(0xcf9f86),
         Hex(0x99522e),Hex(0xbd7c3e),Hex(0x6c3f28),Hex(0xd0944c),Hex(0x82705f),Hex(0xf0e6dc),Hex(0x876f5e),
         Hex(0xf83a1e),Hex(0xff8223),Hex(0xffb44c), Hex(0x294f40),Hex(0x385747),Hex(0x4c6847),
         Hex(0xab743c),Hex(0xff8a48),Hex(0xffc866),Hex(0x7a6c3a),Hex(0x8a5230), Hex(0xe6bc9c),Hex(0xb98468),0.80,1.0},
        // 8 autumn desert (gobi): low amber sun with violet sky and warm dust haze
        {Hex(0xffc78a),5.20,35.7,20, Hex(0xd0c8ea),Hex(0xc07e52),0.96, Hex(0xeeba8e),0.0026, Hex(0xffcf9e),Hex(0xc07a5a),
         Hex(0xd08c48),Hex(0xe6ac5e),Hex(0xb05c34),Hex(0xf0b460),Hex(0xc06a3a),Hex(0xe8b878),Hex(0xb87a48),
         Hex(0xc9923c),Hex(0xb87a32),Hex(0xdcaa48), Hex(0x7a7a40),Hex(0x6a6a38),Hex(0x8f8a48),
         Hex(0xb98a45),Hex(0xffa44a),Hex(0xffcc78),Hex(0x5f8c4c),Hex(0xa67c3e), Hex(0xe9c696),Hex(0xbe8c5a),0.0,0.88},
        // Winter daylight: warm low sun, cool skylight and patchy snow over dark rock.
        {Hex(0xffedcf),3.10,32.9,22.6, Hex(0xcadcf2),Hex(0xc2cbd2),.82, Hex(0xc0d4e0),.0024, Hex(0xf5f8fa),Hex(0xafc3d5),
         Hex(0xc0cfdb),Hex(0xe8eceb),Hex(0xa8b9c6),Hex(0xc2bcae),Hex(0x657584),Hex(0xf0f4f5),Hex(0xb7c2cb),
         Hex(0xa0b0af),Hex(0x798f91),Hex(0x667979), Hex(0x4a685e),Hex(0x657f77),Hex(0x99ada8),
         Hex(0xa99f86),Hex(0xc4c8bb),Hex(0xc8cabb),Hex(0x73867d),Hex(0x919c94), Hex(0xcddeea),Hex(0x92a9bd),1.0,1.0},
    };
    return Looks[FMath::Clamp(Index, 0, int32(UE_ARRAY_COUNT(Looks))-1)];
}

struct FZoneDef
{
    int32 Biome; // 0 plains, 1 mountain, 2 desert
    bool bLake;
    int32 UpSide;
};
const FZoneDef ZoneDefs[ApexRegions::Count] = {
    {1, true, 1},   // Akina: maples, cedars and the approach to the lake
    {1, true, -1},  // the far shore and alpine pass
    {2, false, 1},  // dunes and rock
    {0, false, 1},  // level rainforest floor
};
constexpr int32 Climate[] = {2, ApexSeasons::Winter, 1, 1};
int32 PaletteIndex(int32 Zone)
{
    static constexpr int32 Palette[] = {7,9,5,4};
    static_assert(UE_ARRAY_COUNT(Palette) == ApexRegions::Count);
    return Palette[Zone];
}

using ApexRegions::FBlend;
FBlend ComputeBlend(double StationM) { return ApexRegions::BlendAt(StationM * 100.); }

/* ------------------------------------------------------------------ */
/*  Lake and terrain sampler                                           */
/* ------------------------------------------------------------------ */
double LakeSurfaceWeight(double SM)
{
    const double Local = PositiveMod(SM, CycleLenM);
    if (Local < 2050.0 || Local > 2960.0) return 0.0;
    return SmoothStep(2150.0, 2330.0, Local) * (1.0 - SmoothStep(2800.0, 2950.0, Local));
}
double LakeMask(double SM, double LatM)
{
    if (LatM <= 18.0) return 0.0;
    const double W = LakeSurfaceWeight(SM);
    if (W <= 0.0) return 0.0;
    const double M = PositiveMod(SM, CycleLenM);
    const double Reach = FMath::Lerp(86., 250., SmoothStep(2310., 2580., M));
    return W * SmoothStep(18.0, 44.0, LatM) * (1.0 - SmoothStep(Reach*.82, Reach, LatM));
}
double MesaField(double S, double Lat, int32 SD)
{
    const double d = FMath::Abs(Lat);
    if (d < 30.0) return 0.0;
    constexpr double Cs = 190.0;
    constexpr double Cl = 170.0;
    const int32 I0 = FMath::FloorToInt(S / Cs);
    const int32 J0 = FMath::FloorToInt(Lat / Cl);
    double Best = 0.0;
    for (int32 Di = -1; Di <= 1; ++Di)
    {
        for (int32 Dj = -1; Dj <= 1; ++Dj)
        {
            const int32 I = I0 + Di;
            const int32 J = J0 + Dj;
            if (Hash2(I, J, SD + 1401) > 0.42) continue;
            const double Rs = 38.0 + 34.0 * Hash2(I, J, SD + 1402);
            const double Rd = 26.0 + 20.0 * Hash2(I, J, SD + 1403);
            const double CS = (double(I) + 0.2 + 0.6 * Hash2(I, J, SD + 1404)) * Cs;
            if (CS < 40.0) continue;
            double CL = (double(J) + 0.2 + 0.6 * Hash2(I, J, SD + 1405)) * Cl;
            const double MinAbs = Rd + 46.0;
            if (FMath::Abs(CL) < MinAbs) CL = (CL < 0.0 ? -1.0 : 1.0) * (MinAbs + 16.0 * Hash2(I, J, SD + 1406));
            if (FMath::Abs(CL) > 256.0) continue;
            const double Ds = (S - CS) / Rs;
            const double Dl = (Lat - CL) / Rd;
            const double Dist = FMath::Sqrt(Ds * Ds + Dl * Dl);
            if (Dist > 1.4) continue;
            const double EdgeNoise = (VNoise(S * 0.045 + I * 7.3, Lat * 0.045 + J * 3.1, SD + 1407) - 0.5) * 0.34;
            const double Shape = 1.0 - SmoothStep(0.72, 1.08, Dist + EdgeNoise);
            if (Shape <= 0.0) continue;
            const double Height = 14.0 + 18.0 * Hash2(I, J, SD + 1408);
            const double M = Height * Shape * SmoothStep(34.0, 64.0, d);
            if (M > Best) Best = M;
        }
    }
    return Best;
}
// Shared station/lateral positions for the dunes and the pool foundations.
constexpr double WestPoolS = 5628., WestPoolLat = -32.;
constexpr double EastPoolS = 6420., EastPoolLat = 33.;

// The mountain is on the outside of the approach, then on the right
// around the long traverse. The two switchbacks briefly reverse that side.
double AkinaCutWeight(double SM, double Side)
{
    const double M = PositiveMod(SM, CycleLenM);
    if (M >= 2600.) return 0.;
    const double West = SmoothStep(0., 26., M) * (1. - SmoothStep(308., 367., M));
    const double Back = SmoothStep(1680., 1718., M) * (1. - SmoothStep(1843., 1887., M));
    const double Shore = SmoothStep(2210., 2320., M) * (1. - SmoothStep(2490., 2600., M));
    if (Side < 0.) return West + Back + Shore;
    // Flatten the tower, tea house, shrine and lodge terraces independently.
    return SmoothStep(337., 412., M) * (1. - SmoothStep(2100., 2200., M)) * (1. - Back)
        * SmoothStep(13., 32., FMath::Abs(M - 742.))
        * SmoothStep(20., 49., FMath::Abs(M - 806.))
        * SmoothStep(18., 48., FMath::Abs(M - 1112.))
        * SmoothStep(34., 68., FMath::Abs(M - 1443.));
}

// Preserve a narrow view of the summit where the road doubles back across
// the sightline. Limit only the raised bank, never cut through a road deck.
double AkinaVistaRise(double M, double Lat, double Rise)
{
    if (Rise <= 0. || M > 1870.) return Rise;
    static const FVector Views[] = {ApexPath::CenterAt(0.), ApexPath::CenterAt(57000.),
        ApexPath::CenterAt(63000.), ApexPath::CenterAt(139000.)};
    const FVector P = ApexPath::PointAt(M * 100., Lat * 100.);
    for (const FVector& View : Views)
    {
        const FVector D = (P - View) * .01;
        if (D.X < 0. || D.X >= 370.) continue;
        const double Clear = FMath::Max(0., 1.4 + .082 * D.X - D.Z);
        if (Rise <= Clear) continue;
        const double Margin = FMath::Abs(D.Y - .23 * D.X) - D.X * .04;
        Rise = FMath::Lerp(Clear, Rise, FMath::Max(SmoothStep(0., 12., Margin), SmoothStep(310., 370., D.X)));
    }
    return Rise;
}

// The 16.5 m shoulder ribbon and the coarser world grid use the same
// profile. Leave the hard shoulder flat and push the trees above a pair
// of offset rock shelves, with a lower wooded ravine on the open side.
double AkinaBank(double M, double Lat, int32 SD)
{
    const double D = FMath::Abs(Lat);
    if (D <= 9.5 || D >= 89. || M >= 2600.) return 0.;
    const double Cut = AkinaCutWeight(M, Lat);
    const double Taper = 1. - SmoothStep(59., 89., D);
    if (Cut > 0.)
    {
        const double Rib = VNoise(M*.027, D*.038, SD+126);
        const double Facet = VNoise(M*.096, D*.081, SD+127);
        const double Toe = SmoothStep(10., 16.5, D) * (3.8 + 2.0*Facet);
        const double Bench = SmoothStep(14. + 2.*Rib, 26., D) * (5.5 + 6.5*Rib);
        const double Ridge = SmoothStep(23., 51., D) * (10. + 14.*Rib);
        return AkinaVistaRise(M, Lat, (Toe + Bench + Ridge) * Cut * Taper);
    }
    // Keep the chapel yard, windpump, marshal booth and lake shore level.
    double Valley = AkinaCutWeight(M, -Lat);
    if (Lat > 0.) Valley *= SmoothStep(23., 54., FMath::Abs(M - 130.)) * (1. - SmoothStep(663., 726., M));
    else Valley *= SmoothStep(18., 42., FMath::Abs(M - 560.)) * SmoothStep(16., 43., FMath::Abs(M - 902.)) * SmoothStep(20., 54., FMath::Abs(M - 1572.));
    if (Valley <= 0.) return 0.;
    const double Depth = 13. + 10.*VNoise(M*.011, D*.014, SD+128);
    const double Drop = 3.8*SmoothStep(9.5, 17., D) + Depth*SmoothStep(14., 48., D);
    return -Valley * Drop * Taper;
}

double ZoneRel(int32 Zone, double S, double Lat, int32 SD)
{
    const FZoneDef& Def = ZoneDefs[Zone];
    const double d = FMath::Abs(Lat);
    const double Side = Lat >= 0.0 ? 1.0 : -1.0;
    // Soft gravel shoulder tucked just below the asphalt edge; the extra drop
    // guarantees terrain never peeks through the road on tight bends.
    double h = -0.035 - 0.030 * SmoothStep(5.8, 8.4, d);
    if (d <= 8.4) return h; // All biome relief terms start beyond the shoulder.
    // Open up the lake basin and the start vista. The two hairpin sections
    // retain the steeper, carved mountain profile.
    const double Local=PositiveMod(S,CycleLenM);
    const double Basin=Def.bLake ? SmoothStep(1870.,2070.,Local)*(1.-SmoothStep(2950.,3150.,Local)) : 0.;
    // Broad base relief under the road cut, from foothills to summit.
    const double Climb = Zone == ApexRegions::Akina
        ? SmoothStep(825., 985., Local > CycleLenM * .5 ? Local - CycleLenM : Local) : 1.;
    const double Shoulder = h;
    if (Def.Biome == 0 || Climb < 1.)
    {
        const double Lead = SmoothStep(10.0, 36.0, d);
        const double Hill = SmoothStep(16.0, 80.0, d);
        const double Roll = Fbm(S * 0.0048 + 3.7, Lat * 0.0048 + 11.3, SD + 101, 2) * 2.0 - 1.0;
        const double Fine = VNoise(S * 0.022 + 1.1, Lat * 0.022 + 5.7, SD + 102) * 2.0 - 1.0;
        const double Broad = SmoothStep(40.0, 255.0, d);
        const double BroadH = Fbm(S * 0.0017 + 20.3, Lat * 0.0017 + 7.9, SD + 103, 2) - 0.38;
        h += Lead * 1.15 + Hill * (2.4 * Roll + 0.45 * Fine) + Broad * (15.0 * BroadH);
    }
    const double Valley = h;
    if (Def.Biome == 1 && Climb > 0.)
    {
        h = Shoulder;
        const double Up = Zone == ApexRegions::Akina
            ? Side * (1. - 2. * AkinaCutWeight(Local, -1.)) : Side * double(Def.UpSide);
        if (Up > 0.0)
        {
            const double T = FMath::Max(0.0, d - 8.4);
            const double Rise = 68.0 * FMath::Pow(SmoothStep(0.0, 258.0, T), 0.82);
            const double Ridge = (Fbm(S * 0.0105 + 41.2, d * 0.0105 + 8.8, SD + 111, 3) - 0.5) * 30.0 * SmoothStep(16.0, 170.0, d);
            const double Fine = (VNoise(S * 0.036 + 2.4, d * 0.036 + 6.2, SD + 112) - 0.5) * 4.2 * SmoothStep(10.0, 55.0, d);
            const double CliffMask = SmoothStep(0.42, 0.72, VNoise(S * 0.0052 + 9.1, 3.3, SD + 113));
            const double Cliff = SmoothStep(20.0, 36.0, d) * (1.0 - SmoothStep(46.0, 80.0, d)) * (8.0 + 13.0 * CliffMask) * (0.55 + 0.45 * VNoise(S * 0.03 + 1.7, d * 0.03 + 4.4, SD + 114));
            h += Rise + Ridge + Fine + Cliff;
        }
        else
        {
            const double Drop = SmoothStep(8.4, 68.0, d) * (17.0 + 11.0 * Fbm(S * 0.008 + 5.5, 1.3, SD + 121, 2));
            const double Ridge = SmoothStep(78.0, 258.0, d) * (44.0 + 46.0 * (Fbm(S * 0.0085 + 31.7, d * 0.006 + 4.4, SD + 122, 3) - 0.1));
            const double Fine = (VNoise(S * 0.03 + 7.7, d * 0.03 + 1.9, SD + 123) - 0.5) * 5.5 * SmoothStep(14.0, 80.0, d);
            h += -Drop + Ridge + Fine;
        }
    }
    else if (Def.Biome == 2)
    {
        const double DunePhase = S * 0.043 + Lat * 0.031 + 1.25 * FMath::Sin(S * 0.0085 + 0.8) + 0.75 * FMath::Sin(Lat * 0.013 + 2.1);
        const double Dune = FMath::Pow(0.5 + 0.5 * FMath::Sin(DunePhase), 1.35);
        const double AmpMod = 0.62 + 0.38 * VNoise(S * 0.006 + 5.1, Lat * 0.004 + 2.3, SD + 131);
        const double DuneH = SmoothStep(8.4, 58.0, d) * (2.6 + 8.2 * Dune) * AmpMod;
        const double Pan = SmoothStep(50.0, 250.0, d) * (Fbm(S * 0.0026 + 11.7, Lat * 0.0026 + 3.9, SD + 132, 2) - 0.42) * 13.0;
        h += DuneH + Pan + MesaField(S, Lat, SD);
        // Flatten a patch wider than the pool and blend the skirt back into the dunes.
        // Otherwise the highest corner can leave a four-metre foundation exposed.
        const double DS = Local - (Lat < 0. ? WestPoolS : EastPoolS);
        const double DL = Lat - (Lat < 0. ? WestPoolLat : EastPoolLat);
        if (FMath::Abs(DS) < 74. && FMath::Abs(DL) < 53.)
        {
            const double Inner = 1. - SmoothStep(23.,74.,FMath::Abs(DS));
            const double Pad = Inner * (1. - SmoothStep(18.,53.,FMath::Abs(DL)));
            h = FMath::Lerp(h,.12,Pad * SmoothStep(8.4,15.,d));
        }
    }
    if (Climb < 1.) h = FMath::Lerp(Valley, h, Climb);
    if (Basin > 0.)
    {
        h=FMath::Lerp(h, .85*SmoothStep(9.,30.,d),Basin);
        if(Lat>18.) h=FMath::Lerp(h,-4.2-1.3*SmoothStep(44.,110.,Lat),LakeMask(S,Lat));
    }
    if (Zone == ApexRegions::Akina) h += AkinaBank(Local, Lat, SD);
    return h;
}

double RelHeight(double SM, double LatM, int32 Season, const FBlend& B)
{
    const double Ha = ZoneRel(B.A, SM, LatM, SeedInt);
    double H = Ha;
    if (B.B != B.A && B.T > 0.0)
    {
        const double Hb = ZoneRel(B.B, SM, LatM, SeedInt);
        H = Ha + (Hb - Ha) * B.T;
    }
    // Sculpt banks outside the driving width, leaving the asphalt contact plane intact.
    if (B.Weight(ApexRegions::Snow) > 0. && FMath::Abs(LatM)>5.8 && FMath::Abs(LatM)<12.)
        H += B.Weight(ApexRegions::Snow)*
            SmoothStep(5.8,8.5,FMath::Abs(LatM))*(1.-SmoothStep(8.5,12.,FMath::Abs(LatM)))*
            (.30+.55*VNoise(SM*.08,LatM*.09,SeedInt+622));
    // Far layered mountain ranges beyond the near terrain ribbon.
    const double d = FMath::Abs(LatM);
    if (d > 300.0)
    {
        // Leave the skyline to the panoramic mountain ranges. These nearer
        // foothills supply parallax, strongest on mountain roads.
        auto FoothillRelief = [](int32 Zone) {
            const double Scale = ZoneDefs[Zone].Biome == 1 ? 0.39 : 0.19;
            return Scale * LookAt(PaletteIndex(Zone)).Relief;
        };
        const double ReliefA = FoothillRelief(B.A);
        const double ReliefB = FoothillRelief(B.B);
        const double Relief = ReliefA + (ReliefB - ReliefA) * B.T;
        const double FarW = SmoothStep(300.0, 620.0, d);
        const double R1 = Fbm(SM * 0.00125 + 7.3 + LatM * 0.00035, LatM * 0.0018 + 4.1, SeedInt + 301, 4);
        const double R2 = Fbm(SM * 0.00065 + 21.7, LatM * 0.0011 + 9.4, SeedInt + 302, 4);
        const double Peaks = FMath::Pow(FMath::Clamp(R1 * 1.45 - 0.25, 0.0, 1.0), 1.5);
        const double Huge = FMath::Pow(FMath::Clamp(R2 * 1.3 - 0.15, 0.0, 1.0), 1.2);
        H += FarW * Relief * (55.0 + 190.0 * Peaks + 170.0 * Huge);
        H += SmoothStep(700.0, 1500.0, d) * Relief * 65.0;
        H += FarW * Relief * 10.0 * FMath::Sin(SM * 0.004 + LatM * 0.012);
    }
    return H;
}

double RelHeight(double SM, double LatM, int32 Season)
{
    return RelHeight(SM, LatM, Season, ComputeBlend(SM));
}

FLinearColor ZoneTerrainColor(int32 Zone, double S, double Lat, double HRel, double NY)
{
    const FZoneDef& Def = ZoneDefs[Zone];
    const int32 Season = Climate[Zone];
    const FLook& C = LookAt(PaletteIndex(Zone));
    const int32 SD = SeedInt + Zone * 97;
    const double d = FMath::Abs(Lat);
    const double N1 = Fbm(S * 0.0065 + 3.1, Lat * 0.0065 + 7.7, SD + 201, 2);
    FLinearColor Out = LerpColor(C.GroundA, C.GroundB, SmoothStep(0.3, 0.72, N1));
    if (Season == ApexSeasons::Winter)
    {
        // Wind scours the steep faces. Dunes only collect snow in sheltered patches.
        const double Cover = Def.Biome==2 ? SmoothStep(.44,.76,N1)*.66 : .70+.29*N1;
        const FLinearColor Under = Def.Biome==2 ? Hex(0xab9173) : C.Rock;
        Out=LerpColor(Under,Out,Cover*SmoothStep(.43,.87,NY));
        return LerpColor(Out,C.Shoulder,.48*(1.-SmoothStep(2.,4.5,d)));
    }
    if (Def.Biome == 0)
    {
        const double N2 = Fbm(S * 0.0024 + 13.9, Lat * 0.0021 + 4.2, SD + 202, 2);
        const double Fine = VNoise(S * 0.055 + 1.2, Lat * 0.055 + 8.4, SD + 203);
        const double Verge = 0.3 + 0.7 * SmoothStep(10.0, 40.0, d);
        if (Season == 1)
        {
            const double Rows = 0.5 + 0.5 * FMath::Sin(Lat * 0.33 + 1.8 * FMath::Sin(S * 0.0055 + 0.4));
            Out = LerpColor(Out, C.FieldColor, 0.16 + 0.2 * Rows);
            const double GreenPatch = SmoothStep(0.62, 0.74, N2 + (Fine - 0.5) * 0.12) * 0.62;
            Out = LerpColor(Out, C.GroundC, GreenPatch);
        }
        else if (Season == 0)
        {
            const double Patch = SmoothStep(0.56, 0.70, N2 + (Fine - 0.5) * 0.22) * Verge;
            Out = LerpColor(Out, C.GroundC, Patch * 0.5);
            Out = LerpColor(Out, C.FieldColor, Patch * 0.32);
        }
        else
        {
            const double Patch = SmoothStep(0.55, 0.70, N2 + (Fine - 0.5) * 0.16) * Verge;
            Out = LerpColor(Out, C.GroundC, Patch * 0.6);
            const double Gold = SmoothStep(0.58, 0.74, Fbm(S * 0.004 + 31.3, Lat * 0.004 + 8.1, SD + 204, 2)) * Verge;
            Out = LerpColor(Out, C.FieldColor, Gold * 0.45);
        }
        const double m = VNoise(S * 0.045 + 5.2, Lat * 0.045 + 2.6, SD + 205);
        Out = MulColor(Out, 0.88 + 0.22 * m);
    }
    else if (Def.Biome == 1)
    {
        const double N2 = Fbm(S * 0.008 + 9.3, Lat * 0.008 + 2.9, SD + 206, 2);
        Out = LerpColor(Out, C.GroundC, SmoothStep(0.42, 0.66, N2) * 0.62 * SmoothStep(12.0, 42.0, d));
        const double RockF = SmoothStep(0.86, 0.64, NY);
        const double CliffBand = SmoothStep(22.0, 34.0, d) * (1.0 - SmoothStep(52.0, 86.0, d)) * SmoothStep(0.35, 0.70, VNoise(S * 0.0052 + 9.1, 3.3, SD + 213));
        const double RockMix = FMath::Min(1.0, RockF + CliffBand * 0.6);
        if (RockMix > 0.001) Out = LerpColor(Out, C.Rock, RockMix);
        const double SnowLine = 64.0 + 14.0 * VNoise(S * 0.01 + 4.4, Lat * 0.01 + 1.1, SD + 207);
        const double SnowF = SmoothStep(SnowLine, SnowLine + 14.0, HRel) * SmoothStep(0.55, 0.80, NY) * C.SnowAmount;
        if (SnowF > 0.001) Out = LerpColor(Out, C.Snow, SnowF);
        const double m = VNoise(S * 0.04 + 7.2, Lat * 0.04 + 3.6, SD + 208);
        Out = MulColor(Out, 0.88 + 0.22 * m);
    }
    else
    {
        const double N2 = Fbm(S * 0.0032 + 17.3, Lat * 0.0032 + 6.1, SD + 209, 2);
        Out = LerpColor(Out, C.GroundC, SmoothStep(0.55, 0.75, N2) * 0.55 * SmoothStep(18.0, 70.0, d));
        const double Ripple = 0.5 + 0.5 * FMath::Sin(S * 0.11 + Lat * 0.085 + 3.0 * VNoise(S * 0.012, Lat * 0.012, SD + 210));
        Out = LerpColor(Out, C.GroundB, Ripple * 0.24 * SmoothStep(9.0, 30.0, d));
        const double High = SmoothStep(9.0, 20.0, HRel);
        if (High > 0.001) Out = LerpColor(Out, C.Rock, High * (0.55 + 0.35 * SmoothStep(0.92, 0.70, NY)));
        const double m = VNoise(S * 0.05 + 2.2, Lat * 0.05 + 6.9, SD + 211);
        Out = MulColor(Out, 0.92 + 0.16 * m);
    }
    // Lush valley floor: keep low ground beside the road noticeably greener
    // and more varied than the dry ridges above it.
    if (Def.Biome != 2)
    {
        const double Valley = SmoothStep(7.0, 20.0, d) * (1.0 - SmoothStep(12.0, 34.0, HRel));
        if (Valley > 0.001)
        {
            const FLinearColor LushBase = Season == 0 ? Hex(0x4fa23b) : Season == 1 ? Hex(0x4b9436) : Hex(0x788c3c);
            const double Patch = 0.58 + 0.42 * VNoise(S * 0.03 + 3.7, Lat * 0.03 + 1.9, SD + 230);
            const double Fine = 0.82 + 0.36 * VNoise(S * 0.12 + 1.3, Lat * 0.16 + 4.1, SD + 231);
            Out = LerpColor(Out, MulColor(LushBase, Fine), FMath::Clamp(Valley * 0.52 * Patch, 0.0, 0.62));
        }
    }
    // gravel shoulder
    const double Jitter = (VNoise(S * 0.2, Lat * 0.2, SD + 212) - 0.5) * 1.2;
    const double Sh = 1.0 - SmoothStep(Zone==ApexRegions::Rainforest ? 4.4 : 5.8, Zone==ApexRegions::Rainforest ? 6.7 : 8.4, d + Jitter);
    if (Sh > 0.001)
    {
        // Damp humus meets the mud. Dry pale gravel belongs on the paved passes.
        const FLinearColor Shoulder = Zone == ApexRegions::Rainforest
            ? LerpColor(Hex(0x563b28),Hex(0x45652e),SmoothStep(4.4,6.7,d+Jitter))
            : C.Shoulder;
        Out = LerpColor(Out, Shoulder, Sh * .94);
    }
    if (Zone == ApexRegions::Akina && d > 10. && d < 55. && HRel > .5)
    {
        // Veins of dark rock are most exposed at the toe of the cut.
        const double Strata = VNoise(S*.055, HRel*.62 + Lat*.04, SD+253);
        const double Rock = SmoothStep(.5, 3., HRel) * SmoothStep(.98, .72, NY) * (.52 + .46*Strata);
        Out = LerpColor(Out, MulColor(C.Rock, .70 + .60*Strata), Rock);
    }
    // lake shore and bed
    if (Def.bLake && Lat > 18.0)
    {
        const double W = LakeMask(S, Lat);
        if (W > 0.02)
        {
            const double SandF = W * (1.0 - SmoothStep(0.4, 2.2, -HRel));
            if (SandF > 0.001) Out = LerpColor(Out, Hex(0xe4d7ae), FMath::Min(1.0, SandF) * 0.88);
            const double Under = SmoothStep(-1.0, -2.6, HRel) * W;
            if (Under > 0.001) Out = LerpColor(Out, Hex(0x1f6b7c), Under * 0.78);
        }
    }
    // horizon haze for the outer ribbon
    const double Far = SmoothStep(320.0, 1480.0, d);
    if (Far > 0.001) Out = LerpColor(Out, C.FogColor, Far * 0.29);
    // Exposed rock and snow on the high far ridges in every biome.
    if (d > 170.0 || HRel > 55.0)
    {
        const double HighRock = SmoothStep(45.0, 110.0, HRel) * (0.65 + 0.25 * (1.0 - NY));
        Out = LerpColor(Out, C.Rock, FMath::Clamp(HighRock, 0.0, 0.85));
        const double SnowLine = 115.0 + 30.0 * VNoise(S * 0.006 + 3.3, Lat * 0.006 + 7.1, SD + 220);
        const double SnowAmt = C.SnowAmount > 0.0 ? FMath::Max(C.SnowAmount, 0.30) : 0.0;
        const double SnowF = SmoothStep(SnowLine, SnowLine + 35.0, HRel) * SmoothStep(0.40, 0.75, NY) * SnowAmt;
        if (SnowF > 0.001) Out = LerpColor(Out, C.Snow, FMath::Clamp(SnowF, 0.0, 1.0));
    }
    return Out;
}

FLinearColor TerrainColor(double SM, double LatM, double HRel, double NY, const FBlend& B)
{
    FLinearColor Out = ZoneTerrainColor(B.A, SM, LatM, HRel, NY);
    if (B.B != B.A && B.T > 0.0)
    {
        Out = LerpColor(Out, ZoneTerrainColor(B.B, SM, LatM, HRel, NY), B.T);
    }
    return Out;
}

// Photographic ground layer weights (grass, forest duff, cliff rock, sand,
// snow, gravel) baked into UV1..UV3 so the terrain material can blend high
// resolution CC0 PBR textures by biome, slope, altitude, shore and shoulder.
struct FLayerW
{
    double G = 0.0, D = 0.0, R = 0.0, Sa = 0.0, Sn = 0.0, Gr = 0.0, Lt = 0.0;
    void Normalize()
    {
        const double Sum = G + D + R + Sa + Sn + Gr;
        if (Sum < 1e-5) { G = 1.0; D = R = Sa = Sn = Gr = 0.0; return; }
        const double Inv = 1.0 / Sum;
        G *= Inv; D *= Inv; R *= Inv; Sa *= Inv; Sn *= Inv; Gr *= Inv;
    }
    void MixTo(double& Target, double Weight)
    {
        const double K = FMath::Clamp(Weight, 0.0, 1.0);
        if (K <= 0.0) return;
        G *= (1.0 - K); D *= (1.0 - K); R *= (1.0 - K); Sa *= (1.0 - K); Sn *= (1.0 - K); Gr *= (1.0 - K);
        // Target aliases one of the six members just attenuated above.
        Target += K;
    }
};

FLayerW ZoneLayerWeights(int32 Zone, double S, double Lat, double HRel, double NY)
{
    const FZoneDef& Def = ZoneDefs[Zone];
    const int32 Season = Climate[Zone];
    const FLook& C = LookAt(PaletteIndex(Zone));
    const int32 SD = SeedInt + Zone * 97;
    const double d = FMath::Abs(Lat);
    const double N1 = Fbm(S * 0.0065 + 3.1, Lat * 0.0065 + 7.7, SD + 201, 2);
    FLayerW W;
    if (Season == ApexSeasons::Winter)
    {
        const double Cover = Def.Biome == 2 ? SmoothStep(.44, .76, N1) * .66 : .70 + .29 * N1;
        const double Snow = FMath::Clamp(Cover * SmoothStep(.43, .87, NY), 0.0, 1.0);
        W.Sn = Snow;
        const double Rest = 1.0 - Snow;
        if (Def.Biome == 2) { W.Sa = Rest * 0.55; W.R = Rest * 0.45; }
        else if (Def.Biome == 1) { W.G = Rest * 0.40; W.D = Rest * 0.35; W.R = Rest * 0.25; }
        else { W.G = Rest * 0.45; W.D = Rest * 0.55; }
    }
    else if (Def.Biome == 0)
    {
        const double N2 = Fbm(S * 0.0024 + 13.9, Lat * 0.0021 + 4.2, SD + 202, 2);
        const double Fine = VNoise(S * 0.055 + 1.2, Lat * 0.055 + 8.4, SD + 203);
        const double Verge = 0.3 + 0.7 * SmoothStep(10.0, 40.0, d);
        const double Patch = SmoothStep(0.55, 0.72, N2 + (Fine - 0.5) * 0.18) * Verge;
        double Duff = Patch * 0.55;
        if (Season == 1)
        {
            const double Rows = 0.5 + 0.5 * FMath::Sin(Lat * 0.33 + 1.8 * FMath::Sin(S * 0.0055 + 0.4));
            Duff += (0.16 + 0.2 * Rows) * 0.85;
        }
        const double Bare = SmoothStep(0.68, 0.82, Fbm(S * 0.011 + 5.1, Lat * 0.011 + 3.3, SD + 241, 2)) * 0.3;
        W.D = FMath::Clamp(Duff + Bare, 0.0, 0.88);
        W.G = 1.0 - W.D;
    }
    else if (Def.Biome == 1)
    {
        const double N2 = Fbm(S * 0.008 + 9.3, Lat * 0.008 + 2.9, SD + 206, 2);
        const double RockF = SmoothStep(0.86, 0.64, NY);
        const double CliffBand = SmoothStep(22.0, 34.0, d) * (1.0 - SmoothStep(52.0, 86.0, d)) * SmoothStep(0.35, 0.70, VNoise(S * 0.0052 + 9.1, 3.3, SD + 213));
        const double RockMix = FMath::Clamp(RockF + CliffBand * 0.6, 0.0, 1.0);
        const double SnowLine = 64.0 + 14.0 * VNoise(S * 0.01 + 4.4, Lat * 0.01 + 1.1, SD + 207);
        const double SnowF = FMath::Clamp(SmoothStep(SnowLine, SnowLine + 14.0, HRel) * SmoothStep(0.55, 0.80, NY) * C.SnowAmount, 0.0, 1.0);
        const double Rem = FMath::Max(0.0, 1.0 - RockMix - SnowF);
        const double DuffPatch = SmoothStep(0.42, 0.66, N2) * 0.62 * SmoothStep(12.0, 42.0, d);
        W.R = RockMix;
        W.Sn = SnowF;
        W.D = Rem * FMath::Clamp(0.32 + DuffPatch * 0.95, 0.0, 1.0);
        W.G = Rem - W.D;
    }
    else
    {
        const double High = SmoothStep(9.0, 20.0, HRel);
        const double SlopeRock = SmoothStep(0.92, 0.70, NY);
        W.R = FMath::Clamp(High * (0.55 + 0.35 * SlopeRock) + SlopeRock * 0.45, 0.0, 0.9);
        W.Sa = 1.0 - W.R;
        const double Gravelly = SmoothStep(0.62, 0.80, Fbm(S * 0.009 + 2.7, Lat * 0.009 + 8.3, SD + 233, 2)) * 0.35 * SmoothStep(9.0, 26.0, d);
        if (Gravelly > 0.001)
        {
            W.Gr += W.Sa * Gravelly;
            W.Sa *= (1.0 - Gravelly);
        }
    }
    if (Def.bLake && Lat > 18.0)
    {
        const double LakeW = LakeMask(S, Lat);
        if (LakeW > 0.02)
        {
            const double SandF = LakeW * (1.0 - SmoothStep(0.4, 2.2, -HRel));
            if (SandF > 0.001) W.MixTo(W.Sa, FMath::Min(1.0, SandF) * 0.9);
            const double Under = SmoothStep(-1.0, -2.6, HRel) * LakeW;
            if (Under > 0.001) W.MixTo(W.Gr, Under * 0.88);
        }
    }
    if (d > 170.0 || HRel > 55.0)
    {
        const double HighRock = FMath::Clamp(SmoothStep(45.0, 110.0, HRel) * (0.65 + 0.25 * (1.0 - NY)), 0.0, 0.85);
        if (HighRock > 0.001) W.MixTo(W.R, HighRock);
        const double SnowLine = 115.0 + 30.0 * VNoise(S * 0.006 + 3.3, Lat * 0.006 + 7.1, SD + 220);
        const double SnowAmt = C.SnowAmount > 0.0 ? FMath::Max(C.SnowAmount, 0.30) : 0.0;
        const double SnowF = FMath::Clamp(SmoothStep(SnowLine, SnowLine + 35.0, HRel) * SmoothStep(0.40, 0.75, NY) * SnowAmt, 0.0, 1.0);
        if (SnowF > 0.001) W.MixTo(W.Sn, SnowF);
    }
    {
        const double Jitter = (VNoise(S * 0.2, Lat * 0.2, SD + 212) - 0.5) * 1.2;
        const double Sh = 1.0 - SmoothStep(Zone==ApexRegions::Rainforest ? 4.4 : 5.8, Zone==ApexRegions::Rainforest ? 6.7 : 8.4, d + Jitter);
        if (Zone == ApexRegions::Rainforest)
        {
            const double Duff = 1. - SmoothStep(4.4,6.7,d+Jitter);
            W.MixTo(W.D,Duff);
            W.MixTo(W.G,(1.-Duff)*Sh*.72);
        }
        else if (Sh > 0.001)
        {
            W.MixTo(W.Gr, Sh * (Zone == ApexRegions::Akina ? .56 : .92));
            W.MixTo(W.Gr, (1.-SmoothStep(5.8,7.3,d)) * .55);
        }
    }
    if (Zone == ApexRegions::Akina && d > 10. && d < 55. && HRel > .5)
    {
        const double Face = SmoothStep(.5, 3., HRel) * SmoothStep(.98, .72, NY);
        W.MixTo(W.R, Face*.84);
    }
    W.Normalize();
    // Leaf litter / forest duff overlay weight (stored in vertex colour alpha).
    {
        double Lt = 0.0;
        if (Def.Biome == 1)
            Lt = 0.26 + 0.32 * SmoothStep(0.32, 0.72, Fbm(S * 0.0085 + 1.2, Lat * 0.0085 + 9.4, SD + 251, 2));
        else if (Def.Biome == 0)
            Lt = (Season == 2 ? 0.20 : 0.07) + 0.26 * SmoothStep(0.40, 0.75, N1);
        else
            Lt = 0.04 + 0.10 * SmoothStep(0.55, 0.80, N1) * SmoothStep(10.0, 26.0, d);
        const double Drift = (1.0 - SmoothStep(8.6, 13.8, d)) * SmoothStep(6.6, 8.4, d);
        Lt += Drift * ((Season == 2 ? 0.52 : 0.24) * (0.45 + 0.55 * VNoise(S * 0.13 + 2.1, Lat * 0.13 + 5.3, SD + 252)));
        Lt *= (1.0 - 0.85 * W.Sn) * (1.0 - 0.78 * W.Gr) * (1.0 - 0.72 * W.Sa * (Def.Biome == 2 ? 1.0 : 0.35));
        if (Zone == ApexRegions::Akina) Lt *= 1. - .93 * W.R;
        W.Lt = FMath::Clamp(Lt, 0.0, 0.88);
    }
    return W;
}

FLayerW TerrainLayers(double SM, double LatM, double HRel, double NY, const FBlend& B)
{
    FLayerW Out = ZoneLayerWeights(B.A, SM, LatM, HRel, NY);
    if (B.B != B.A && B.T > 0.0)
    {
        const FLayerW Other = ZoneLayerWeights(B.B, SM, LatM, HRel, NY);
        const double T = B.T;
        Out.G += (Other.G - Out.G) * T; Out.D += (Other.D - Out.D) * T;
        Out.R += (Other.R - Out.R) * T; Out.Sa += (Other.Sa - Out.Sa) * T;
        Out.Sn += (Other.Sn - Out.Sn) * T; Out.Gr += (Other.Gr - Out.Gr) * T;
        Out.Lt += (Other.Lt - Out.Lt) * T;
        Out.Normalize();
    }
    return Out;
}

struct FAtmosLook
{
    FLinearColor SunColor, HemiSky, HemiGround, FogColor;
    double SunIntensity, SunAzimuth, SunElevation, HemiIntensity, FogDensity;
};
FAtmosLook BlendAtmos(const FBlend& B)
{
    const FLook& A = LookAt(PaletteIndex(B.A));
    const FLook& C = LookAt(PaletteIndex(B.B));
    const double T = B.T;
    FAtmosLook Out;
    Out.SunColor = LerpColor(A.SunColor, C.SunColor, T);
    Out.SunIntensity = A.SunIntensity + (C.SunIntensity - A.SunIntensity) * T;
    Out.SunAzimuth = A.SunAzimuth + (C.SunAzimuth - A.SunAzimuth) * T;
    Out.SunElevation = A.SunElevation + (C.SunElevation - A.SunElevation) * T;
    Out.HemiSky = LerpColor(A.HemiSky, C.HemiSky, T);
    Out.HemiGround = LerpColor(A.HemiGround, C.HemiGround, T);
    Out.HemiIntensity = A.HemiIntensity + (C.HemiIntensity - A.HemiIntensity) * T;
    Out.FogColor = LerpColor(A.FogColor, C.FogColor, T);
    Out.FogDensity = A.FogDensity + (C.FogDensity - A.FogDensity) * T;
    return Out;
}

FVector TrackPoint(double S, double LatCm, double ZOffset = 0.0)
{
    FVector P = ApexPath::PointAt(S, LatCm);
    P.Z += ZOffset;
    return P;
}

double TrackGrade(double S)
{
    return (ApexPath::ElevationAt(S + 50.0) - ApexPath::ElevationAt(S - 50.0)) / 100.0;
}

// Shared adaptive station rows so road, markings, terrain edges and rails all
// use the same chords through the tight switchbacks.
void BuildStationRows(double StartS, double EndS, TArray<double>& Rows)
{
    Rows.Reset();
    Rows.Add(StartS);
    double S = StartS;
    while (S < EndS - 0.01)
    {
        double Step = 1000.0;
        for (int32 Iter = 0; Iter < 4; ++Iter)
        {
            const double TestEnd = FMath::Min(EndS, S + Step);
            double MaxK = 0.0;
            for (int32 K = 1; K <= 4; ++K)
            {
                const double PS = S + (TestEnd - S) * double(K) / 4.0;
                MaxK = FMath::Max(MaxK, FMath::Abs(ApexPath::Curvature(PS)));
            }
            const double Allowed = MaxK > 1e-9 ? FMath::Sqrt(40.0 / MaxK) : 1000.0;
            const double NewStep = FMath::Clamp(FMath::Min(Step, Allowed), 150.0, 1000.0);
            if (FMath::IsNearlyEqual(NewStep, Step, 1e-3))
            {
                Step = NewStep;
                break;
            }
            Step = NewStep;
        }
        double Next = FMath::Min(EndS, S + FMath::Max(Step, 50.0));
        if (Next >= EndS - 0.01 || Next <= S + 1e-3) Next = EndS;
        Rows.Add(Next);
        S = Next;
    }
    if (Rows.Num() == 1) Rows.Add(EndS);
}

// Keep the analytical road elevation for carving; the mesh centerline uses interpolated Z.
double CarveHeight(double Z, const FApexRoadNearest& Hit)
{
    if (Hit.Distance >= 1800.0) return Z;
    const double Weight = 1.0 - SmoothStep(1000.0, 1800.0, Hit.Distance);
    return Z + (FMath::Min(Z, Hit.RoadZ - 6.0) - Z) * Weight;
}

double CarvedTerrainZ(double S, double LatM, int32 Season)
{
    const double Z = ApexPath::ElevationAt(S) + RelHeight(S * 0.01, LatM, Season) * 100.0;
    FApexRoadNearest Hit;
    return ApexPath::NearestRoad(ApexPath::PointAt(S, LatM * 100.0), S, Hit) ? CarveHeight(Z, Hit) : Z;
}

constexpr double NearRibbonRadiusCm = 1650.0;
constexpr double TerrainGridStepCm = 700.0;
constexpr double TerrainGridTileCm = 28000.0;
constexpr int32 TerrainGridCellsPerTile = 40;
constexpr int32 TerrainGridWindowRadius = 2;
constexpr int32 TerrainGridWidth = 2 * TerrainGridWindowRadius + 1;
constexpr int32 TerrainGridWindow = TerrainGridWidth * TerrainGridWidth;
constexpr double ShoulderDistancesM[] = {5.8, 6.3, 7.0, 7.8, 8.4, 9.5, 11.0, 12.5, 14.0, 15.5, 16.5};

// A contiguous window maps to distinct slots, including at negative world coordinates.
int32 TerrainSlot(int32 X, int32 Y)
{
    const auto Wrap = [](int32 I) { return (I % TerrainGridWidth + TerrainGridWidth) % TerrainGridWidth; };
    return Wrap(Y) * TerrainGridWidth + Wrap(X);
}
constexpr double WorldTerrainLowRadiusCm = 1590.0;
constexpr double WorldTerrainFadeCm = 1650.0;
constexpr double WorldTerrainNearMarginCm = 1500.0;
constexpr double WorldTerrainShelfDropCm = 15.0;

// Single-valued world-space terrain height field: nearest road branch supplies
// elevation/biome, and cells near any road lane are lowered below the lowest
// nearby road so the world grid can never poke through a driving lane.
// A fixed massif in world space, shared by both legs of every switchback.
// Overlapping spurs break up the silhouette without introducing tile seams.
double AkinaMountain(double X, double Y, double GroundZ)
{
    static const FVector2D Step(ApexPath::CenterAt(ApexPath::CycleLengthCm) - ApexPath::CenterAt(0.));
    FVector2D P = FVector2D(X, Y) - ApexPath::AkinaSummitCm;
    P -= Step * FMath::RoundToDouble(FVector2D::DotProduct(P, Step) / Step.SizeSquared());
    if (P.SizeSquared() >= 43000.*43000.) return GroundZ;
    P *= .01;
    const double Fade = 1. - SmoothStep(320., 430., P.Size());
    const double U = P.X + 24. * (VNoise(P.X*.012, P.Y*.017, SeedInt+708) - .5);
    const double V = P.Y + 31. * (VNoise(P.X*.015, P.Y*.01, SeedInt+709) - .5);
    const auto Spur = [U,V](double CX, double CY, double RX, double RY, double Height)
    {
        const double R = FMath::Sqrt(FMath::Square((U-CX)/RX) + FMath::Square((V-CY)/RY));
        return Height * FMath::Max(0., 1. - R);
    };
    const double Rock = (Fbm(U*.018, V*.018, SeedInt+710, 4) - .5) * 32.;
    const double Top = FMath::Max(
        FMath::Max(Spur(0., 0., 260., 286., 228.), Spur(70., -82., 221., 246., 193.)),
        FMath::Max(Spur(-83., -30., 183., 170., 138.), Spur(35., 78., 172., 151., 112.)));
    const double Crest = 100. * (Top + Rock * SmoothStep(0., 55., Top));
    return FMath::Lerp(GroundZ, FMath::Max(GroundZ, Crest), Fade * SmoothStep(0., 18., Top));
}

double HinterlandZ(double X, double Y)
{
    const double Hills=Fbm(X*.000033+4.1,Y*.000033-1.8,SeedInt+675,3);
    const double Ridges=VNoise(X*.000085+7.4,Y*.000085+2.9,SeedInt+676);
    return AkinaMountain(X, Y, 6200.*(Hills-.38)+950.*(Ridges-.5));
}

// Between switchbacks, the nearest road jumps from one terrace to the
// other. Fit one hillside to all nearby road samples, with each terrace
// falling away from the summit. Coordinates and distances here are metres.
double PassSlope(double X, double Y, double OriginS, double Background)
{
    struct FAnchor { FVector Point; double Radius; };
    static const auto Anchors = []
    {
        TArray<FAnchor> Result;
        for (int32 M = -100; M <= 2700; M += 10)
        {
            const FVector P = ApexPath::CenterAt(M * 100.) * .01;
            Result.Add({P, (FVector2D(P) - ApexPath::AkinaSummitCm*.01).Size()});
        }
        return Result;
    }();
    const FVector P = (FVector(X, Y, 0.) - ApexPath::CenterAt(OriginS)) * .01;
    const double R = (FVector2D(P)-ApexPath::AkinaSummitCm*.01).Size();
    double Weight=0., Height=0.;
    for (const auto& A : Anchors)
    {
        const double D2=FVector::DistSquared2D(P,A.Point);
        if (D2>=145.*145.) continue;
        const double W=FMath::Square((145.*145.-D2)/(D2+175.));
        Height+=W*(A.Point.Z + .54*(A.Radius-R));
        Weight+=W;
    }
    return Weight>0. ? Height*100./Weight : Background;
}

double BlendLandscape(double X,double Y,const FApexRoadNearest& Hit,double Relief,double MinNearZ,bool bNear)
{
    const double LocalZ=Hit.RoadZ+Relief*100.;
    // Two equally close road legs can have different elevations and biomes.
    // Blend onto a single world-space height field before reaching the skyline.
    const double Lake=LakeMask(Hit.Station*.01,Hit.Lateral*.01);
    const double M = PositiveMod(Hit.Station * .01, CycleLenM);
    const double Blend=SmoothStep(2400.,9200.,Hit.Distance)*(1.-Lake);
    double Z = Blend > 0.0 ? FMath::Lerp(LocalZ, HinterlandZ(X,Y), Blend) : LocalZ;
    const double Fit = SmoothStep(310.,480.,M) * (1.-SmoothStep(2070.,2290.,M))
        * SmoothStep(1240.,2470.,Hit.Distance) * (1.-SmoothStep(4650.,12600.,Hit.Distance)) * (1.-Lake);
    if (Fit>0.)
    {
        const double Slope = PassSlope(X,Y,Hit.Station - M*100.,Z);
        const double Ledge = 235.*(VNoise(X*.0005,Y*.0005,SeedInt+718)-.5);
        Z = FMath::Lerp(Z, Slope+Ledge, Fit);
    }
    // Cut level pads in the hillside, outside the drivable shoulder. Use
    // the actual building axes so the inner side of a bend is not pinched.
    if (M < 2600. && Hit.Distance > 1000. && Hit.Distance < 5000.)
    {
        struct FPad { double Station, Lateral, HalfLength, HalfWidth; };
        static constexpr FPad Pads[] = {
            {130., 23.5, 16., 10.}, {560., -18.8, 10., 7.}, {742., 22.5, 7., 7.},
            {806., 18.8, 10., 7.}, {1112., 18.2, 8., 6.}, {1572., -18.5, 10., 7.},
            {1443., 19.8, 15., 8.}, {2380., -23.5, 16., 10.}
        };
        for (const auto& Pad : Pads)
        {
            if (FMath::Abs(M-Pad.Station) > 65.) continue;
            const FApexRoadFrame Frame = ApexPath::FrameAt(Hit.Station + (Pad.Station-M)*100.);
            const FVector D = (FVector(X,Y,0.) - Frame.Center) * .01;
            const double U = FMath::Abs(D.X*Frame.Right.Y - D.Y*Frame.Right.X);
            const double V = FMath::Abs((D | Frame.Right) - Pad.Lateral);
            const double Mask = SmoothStep(10., 16., Hit.Distance*.01)
                * (1.-SmoothStep(0., 12., FMath::Max(U-Pad.HalfLength, V-Pad.HalfWidth)));
            Z = FMath::Lerp(Z, Frame.Center.Z - 12., Mask);
        }
    }
    if(bNear)
    {
        const double Shelf=1.-SmoothStep(WorldTerrainLowRadiusCm,WorldTerrainFadeCm,Hit.Distance);
        Z=FMath::Lerp(Z,FMath::Min(Z,MinNearZ-WorldTerrainShelfDropCm),Shelf);
    }
    return Z;
}

struct FWorldVertex
{
    FVector Position;
    double StationM, LateralM, Relief, WaterZ;
    bool bHasRoad;
    FBlend Blend;
};

FWorldVertex SampleWorldTerrain(double X, double Y, double HintS, int32 Season)
{
    FApexRoadNearest Hit;
    double MinNearZ = 0.0;
    bool bNear = false;
    if (!ApexPath::QueryTerrainRoad(FVector(X, Y, 0.0), HintS, WorldTerrainLowRadiusCm, WorldTerrainNearMarginCm,
        Hit, MinNearZ, bNear))
    {
        return {FVector(X, Y, HinterlandZ(X, Y)), HintS * 0.01, 0.0, 0.0, 0.0, false, ApexRegions::BlendAt(HintS)};
    }
    const double SM = Hit.Station * 0.01;
    const double LatM = Hit.Lateral * 0.01;
    const FBlend Blend = ApexRegions::BlendAt(Hit.Station);
    const double HRel = RelHeight(SM, LatM, Season, Blend);
    const double Z = BlendLandscape(X,Y,Hit,HRel,MinNearZ,bNear);
    const double Relief = FMath::Lerp(HRel, (Z-Hit.RoadZ)*.01, Blend.Weight(ApexRegions::Akina));
    return {FVector(X, Y, Z), SM, LatM, Relief, Hit.RoadZ - 120.0, true, Blend};
}

double WorldTerrainHeight(double X, double Y, double HintS, int32 Season)
{
    return SampleWorldTerrain(X, Y, HintS, Season).Position.Z;
}

// Height on the same diagonal and three vertices used by the rendered 7 m grid.
double WorldTerrainTriangleZ(const FVector& XY, double Station, int32 Season)
{
    const double Step = TerrainGridStepCm;
    const double X = FMath::FloorToDouble(XY.X / Step) * Step;
    const double Y = FMath::FloorToDouble(XY.Y / Step) * Step;
    const double U = (XY.X - X) / Step, V = (XY.Y - Y) / Step;
    const double A = WorldTerrainHeight(X, Y, Station, Season);
    const double C = WorldTerrainHeight(X + Step, Y + Step, Station, Season);
    const double Edge = U > V ? WorldTerrainHeight(X + Step, Y, Station, Season)
                              : WorldTerrainHeight(X, Y + Step, Station, Season);
    return A * (1.0 - FMath::Max(U, V)) + C * FMath::Min(U, V) + Edge * FMath::Abs(U - V);
}

/* ------------------------------------------------------------------ */
/*  Mesh builder                                                       */
/* ------------------------------------------------------------------ */
struct FStrip
{
    TArray<FVector> Points;
    TArray<int32> Indices;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<FVector2D> UV1s, UV2s, UV3s;
    TArray<FProcMeshTangent> Tangents;

    void AddVertex(const FVector& P, const FVector& N, const FVector2D& UV, const FLinearColor& C)
    {
        Points.Add(P); Normals.Add(N); UVs.Add(UV); Colors.Add(C);
    }
    void AddVertexEx(const FVector& P, const FVector& N, const FVector2D& UV, const FLinearColor& C,
        const FVector2D& UV1, const FVector2D& UV2, const FVector2D& UV3)
    {
        Points.Add(P); Normals.Add(N); UVs.Add(UV); Colors.Add(C);
        UV1s.Add(UV1); UV2s.Add(UV2); UV3s.Add(UV3);
    }
    void ReserveGrid(int32 Rows, int32 Cols)
    {
        const int32 Vertices = Points.Num() + Rows * Cols;
        Points.Reserve(Vertices);
        Normals.Reserve(Vertices);
        UVs.Reserve(Vertices);
        Colors.Reserve(Vertices);
        Indices.Reserve(Indices.Num() + 6 * (Rows - 1) * (Cols - 1));
    }

    // Road grids advance along the route first, world grids along X first.
    void AddGridIndices(int32 Rows, int32 Cols, bool bWorldGrid = false)
    {
        const int32 Base = Points.Num() - Rows * Cols;
        const int32 StepB = bWorldGrid ? 1 : Cols;
        const int32 StepD = bWorldGrid ? Cols : 1;
        for (int32 Row = 0; Row < Rows - 1; ++Row)
        {
            for (int32 Col = 0; Col < Cols - 1; ++Col)
            {
                const int32 A = Base + Row * Cols + Col;
                const int32 C = A + Cols + 1;
                Indices.Append({A, C, A + StepB, A, A + StepD, C});
            }
        }
    }

    void AddQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FLinearColor& Color, const FVector& Normal = FVector::ZeroVector)
    {
        const int32 I = Points.Num();
        Points.Append({A, B, C, D});
        FVector N = Normal;
        if (N.IsNearlyZero()) N = FVector::CrossProduct(B - A, D - A).GetSafeNormal();
        if (N.IsNearlyZero()) N = FVector::UpVector;
        Normals.Append({N, N, N, N});
        UVs.Append({FVector2D(0, 0), FVector2D(0, 1), FVector2D(1, 1), FVector2D(1, 0)});
        Colors.Append({Color, Color, Color, Color});
        Indices.Append({I, I + 2, I + 1, I, I + 3, I + 2});
    }
    // Quad with explicit normals and UVs (front normal = (B-A) x (D-A)); the
    // vertex order A,B,C,D must follow the section profile.
    void AddQuadManual(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector& Normal,
        const FVector2D& UA, const FVector2D& UB, const FVector2D& UC, const FVector2D& UD, const FLinearColor& Color)
    {
        const int32 I = Points.Num();
        Points.Append({A, B, C, D});
        Normals.Append({Normal, Normal, Normal, Normal});
        UVs.Append({UA, UB, UC, UD});
        Colors.Append({Color, Color, Color, Color});
        Indices.Append({I, I + 2, I + 1, I, I + 3, I + 2});
    }
    // Water surface quad: Up normal, +X tangent, UV in metres of world XY (used by the procedural wave shader).
    void AddWaterQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FLinearColor& Color)
    {
        const int32 I = Points.Num();
        Points.Append({A, B, C, D});
        Normals.Append({FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector});
        UVs.Append({FVector2D(A.X, A.Y) * 0.01, FVector2D(B.X, B.Y) * 0.01, FVector2D(C.X, C.Y) * 0.01, FVector2D(D.X, D.Y) * 0.01});
        Colors.Append({Color, Color, Color, Color});
        Tangents.Append({FProcMeshTangent(1.f, 0.f, 0.f), FProcMeshTangent(1.f, 0.f, 0.f), FProcMeshTangent(1.f, 0.f, 0.f), FProcMeshTangent(1.f, 0.f, 0.f)});
        Indices.Append({I, I + 2, I + 1, I, I + 3, I + 2});
    }
    void AddTriangle(const FVector& A, const FVector& B, const FVector& C, const FLinearColor& Color)
    {
        const int32 I = Points.Num();
        const FVector N = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
        AddVertex(A, N, FVector2D(0, 0), Color);
        AddVertex(B, N, FVector2D(1, 0), Color);
        AddVertex(C, N, FVector2D(0, 1), Color);
        Indices.Append({I, I + 2, I + 1});
    }
    void Commit(UProceduralMeshComponent* Mesh, int32 Section) const
    {
        if (Points.IsEmpty())
        {
            if (Mesh->GetProcMeshSection(Section)) Mesh->ClearMeshSection(Section);
            return;
        }
        if (UV1s.Num() == Points.Num() && UV2s.Num() == Points.Num() && UV3s.Num() == Points.Num())
            Mesh->CreateMeshSection_LinearColor(Section, Points, Indices, Normals, UVs, UV1s, UV2s, UV3s, Colors, Tangents, false);
        else
            Mesh->CreateMeshSection_LinearColor(Section, Points, Indices, Normals, UVs, Colors, Tangents, false);
    }
};

namespace RoadSection
{
enum { Asphalt, Shoulder, Paint, Detail, Rail, Sign, Wetland, Retaining };
static_assert(Retaining == AApexRoad::RetainingSection);
}

namespace PropSlot
{
enum { Broadleaf, BroadleafB, Blossom, BlossomB, Conifer, ConiferB, Bush, Fern, Cactus, Rock, RockB, Grass, GrassB, Flower, FlowerB, Decor, RailPost, Calathea, Anthurium, Roots, Outcrop, RockFace, FallenPetal, FallenLeaf, Count };
}

struct FPropDefinition
{
    const TCHAR* ComponentName;
    const TCHAR* Mesh;
    const TCHAR* Fallback;
    int32 CullStart;
    int32 CullEnd;
};

const FPropDefinition PropDefinitions[] = {
    {TEXT("Broadleaf"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Broadleaf_A.SM_Nat_Broadleaf_A"),
        TEXT("/Engine/BasicShapes/Cone.Cone"), 56000, 76000},
    {TEXT("BroadleafB"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Broadleaf_B.SM_Nat_Broadleaf_B"),
        TEXT("/Game/World/Blender/SM_FoliageBroadleaf.SM_FoliageBroadleaf"), 56000, 76000},
    {TEXT("Blossom"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Blossom_A.SM_Nat_Blossom_A"),
        TEXT("/Game/World/Blender/SM_FoliageBroadleaf.SM_FoliageBroadleaf"), 56000, 76000},
    {TEXT("BlossomB"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Blossom_B.SM_Nat_Blossom_B"),
        TEXT("/Game/World/Blender/SM_FoliageBroadleaf.SM_FoliageBroadleaf"), 56000, 76000},
    {TEXT("Conifers"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Conifer_A.SM_Nat_Conifer_A"),
        TEXT("/Engine/BasicShapes/Cone.Cone"), 60000, 84000},
    {TEXT("ConiferB"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Conifer_B.SM_Nat_Conifer_B"),
        TEXT("/Game/World/Blender/SM_FoliageConifer.SM_FoliageConifer"), 60000, 84000},
    {TEXT("Bushes"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Shrub_A.SM_Nat_Shrub_A"),
        TEXT("/Engine/BasicShapes/Sphere.Sphere"), 25000, 37000},
    {TEXT("Ferns"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Fern.SM_Nat_Fern"),
        TEXT("/Game/World/Blender/SM_FoliageBush.SM_FoliageBush"), 17000, 25000},
    {TEXT("Cacti"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Cactus.SM_Nat_Cactus"),
        TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), 38000, 55000},
    {TEXT("Rocks"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Rock_A.SM_Nat_Rock_A"),
        TEXT("/Engine/BasicShapes/Sphere.Sphere"), 42000, 62000},
    {TEXT("RocksB"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Rock_B.SM_Nat_Rock_B"),
        TEXT("/Game/World/Blender/SM_ApexRock.SM_ApexRock"), 42000, 62000},
    {TEXT("Grass"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Grass_A.SM_Nat_Grass_A"),
        TEXT("/Engine/BasicShapes/Cone.Cone"), 8800, 14200},
    {TEXT("GrassTall"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Grass_B.SM_Nat_Grass_B"),
        TEXT("/Game/World/Blender/SM_FoliageGrass.SM_FoliageGrass"), 11500, 18000},
    {TEXT("Flowers"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Flower_A.SM_Nat_Flower_A"),
        TEXT("/Engine/BasicShapes/Sphere.Sphere"), 10500, 16500},
    {TEXT("FlowersB"), TEXT("/Game/World/Natural/Meshes/SM_Nat_Flower_B.SM_Nat_Flower_B"),
        TEXT("/Game/World/Blender/SM_ApexFlower.SM_ApexFlower"), 10000, 16000},
    {TEXT("RoadsideDecor"), TEXT("/Game/World/Blender/SM_RoadsideBeam.SM_RoadsideBeam"),
        TEXT("/Engine/BasicShapes/Cube.Cube"), 50000, 75000},
    {TEXT("RailPosts"), TEXT("/Game/World/Blender/SM_RailPost.SM_RailPost"),
        TEXT("/Engine/BasicShapes/Cube.Cube"), 50000, 75000},
    {TEXT("Calathea"), TEXT("/Game/World/Regions/SM_Region_Calathea.SM_Region_Calathea"),
        TEXT("/Game/World/Natural/Meshes/SM_Nat_Fern.SM_Nat_Fern"), 7200, 11500},
    {TEXT("Anthurium"), TEXT("/Game/World/Regions/SM_Region_Anthurium.SM_Region_Anthurium"),
        TEXT("/Game/World/Natural/Meshes/SM_Nat_Fern.SM_Nat_Fern"), 8400, 14500},
    {TEXT("Roots"), TEXT("/Game/World/Regions/SM_Region_Roots.SM_Region_Roots"),
        TEXT("/Game/World/Natural/Meshes/SM_Nat_Rock_A.SM_Nat_Rock_A"), 8000, 13500},
    {TEXT("Outcrop"), TEXT("/Game/World/Regions/SM_Region_Outcrop.SM_Region_Outcrop"),
        TEXT("/Game/World/Natural/Meshes/SM_Nat_Rock_B.SM_Nat_Rock_B"), 17000, 28000},
    {TEXT("RockFace"), TEXT("/Game/World/Regions/SM_Region_RockFace.SM_Region_RockFace"),
        TEXT("/Game/World/Natural/Meshes/SM_Nat_Rock_A.SM_Nat_Rock_A"), 22000, 34000},
    {TEXT("FallenPetals"), TEXT("/Game/World/Blender/SM_ApexPetal.SM_ApexPetal"),
        TEXT("/Game/World/Ambient/Meshes/SM_ApexPetal.SM_ApexPetal"), 3800, 6800},
    {TEXT("FallenLeaves"), TEXT("/Game/World/Blender/SM_ApexLeaf.SM_ApexLeaf"),
        TEXT("/Game/World/Ambient/Meshes/SM_ApexLeaf.SM_ApexLeaf"), 4200, 7500},
};
static_assert(UE_ARRAY_COUNT(PropDefinitions) == PropSlot::Count);

struct FPropBatch
{
    TArray<FTransform> Transforms;
    TArray<float> Colors;

    void Add(const FTransform& Transform, const FLinearColor& Color)
    {
        Transforms.Add(Transform);
        Colors.Append({Color.R, Color.G, Color.B});
    }

    void Apply(UInstancedStaticMeshComponent* Component) const
    {
        if (Component->GetInstanceCount() > 0) Component->ClearInstances();
        if (Transforms.IsEmpty() || !Component->GetStaticMesh()) return;
        Component->AddInstances(Transforms, false, false, false);
        Component->SetCustomData(0, Transforms.Num() - 1, Colors, true);
        Component->UpdateBounds();
    }
};

struct FRoadRow
{
    double Station;
    FApexRoadFrame Frame;
    double Elevation;
    FBlend Blend;
};

void BuildRoadGeometry(FStrip& Asphalt, FStrip& RoadDetail, FStrip& Paint, const TArray<FRoadRow>& Rows, double StartS, double EndS)
{
    static const double LatM[] = {-5.8, -4.2, -2.9, -1.4, 0.0, 1.4, 2.9, 4.2, 5.8};
    constexpr int32 Cols = UE_ARRAY_COUNT(LatM);
    struct FAsphaltColumn { double BaseWear, Dust; };
    static const auto Columns = []
    {
        TStaticArray<FAsphaltColumn, Cols> Result;
        for (int32 C = 0; C < Cols; ++C)
        {
            const double D = FMath::Abs(LatM[C]);
            const double T1 = FMath::Exp(-FMath::Square((D - 2.05) / 0.42));
            const double T2 = FMath::Exp(-FMath::Square((D - 3.65) / 0.42));
            Result[C] = {0.955 - 0.085 * FMath::Max(T1, T2), SmoothStep(4.5, 5.8, D) * 0.14};
        }
        return Result;
    }();
    const int32 RowCount = Rows.Num();
    // Half-precision vertex UVs collapse adjacent rows after several km.
    // Keep the varying part tile-local and pass a whole-number phase separately.
    // Every longitudinal texture frequency repeats after 2,000 UV units.
    const double BaseV = FMath::FloorToDouble(StartS / 480.);
    const FVector2D Phase(PositiveMod(BaseV, 2000.), ApexPath::NormalizeStation(StartS)*.01/100.);
    Asphalt.ReserveGrid(RowCount, Cols);
    for (int32 r = 0; r < RowCount; ++r)
    {
        const double S = Rows[r].Station;
        const double SM = S * 0.01;
        const FVector& Right = Rows[r].Frame.Right;
        const double SnowWeight = Rows[r].Blend.Weight(ApexRegions::Snow);
        const double MudWeight = Rows[r].Blend.Weight(ApexRegions::Rainforest);
        const double WidthScale = Rows[r].Blend.HalfWidthCm()/ApexRegions::PavedHalfWidthCm;
        const double dZ = TrackGrade(S);
        FVector N(-dZ * Right.Y, dZ * Right.X, 1.0);
        N.Normalize();
        for (int32 c = 0; c < Cols; ++c)
        {
            const double Lat = LatM[c] * WidthScale;
            const double WearNoise = VNoise(SM * 0.08 + 2.3, Lat * 0.42 + 5.1, SeedInt + 510);
            const double Wear = Columns[c].BaseWear + 0.075 * (WearNoise - 0.5);
            const double Dust = Columns[c].Dust;
            const FLinearColor Col(
                float(FMath::Clamp(Wear + Dust, 0.55, 1.0)),
                float(FMath::Clamp(Wear + Dust * 0.72, 0.55, 1.0)),
                float(FMath::Clamp(Wear + Dust * 0.38, 0.55, 1.0)),
                1.f);
            const FVector P = Rows[r].Frame.Point(Lat * 100.0);
            Asphalt.AddVertexEx(P,N,FVector2D((Lat+5.8)/4.8, S/480. - BaseV),Col,
                FVector2D(SnowWeight,MudWeight), Phase,
                FVector2D(Rows[r].Blend.Weight(ApexRegions::Akina), (S-StartS)*.01));
        }
    }
    Asphalt.AddGridIndices(RowCount, Cols);
    auto AddRoadQuad = [](FStrip& Strip, FVector A, FVector B, FVector C, FVector D, const FLinearColor& Col)
    {
        if (FVector::CrossProduct(B - A, D - A).Z < 0.0) Swap(B, D);
        Strip.AddQuad(A, B, C, D, Col);
    };
    auto AddBand = [&](FStrip& Strip, const FApexRoadFrame& A, const FApexRoadFrame& B,
        double L0, double L1, double Z, const FLinearColor& Col)
    {
        AddRoadQuad(Strip, A.Point(L0, Z), B.Point(L0, Z), B.Point(L1, Z), A.Point(L1, Z), Col);
    };
    auto AddSegments = [&](FStrip& Strip, double S0, double S1, int32 Count, double L0, double L1, double Z, const FLinearColor& Col)
    {
        FApexRoadFrame A = ApexPath::FrameAt(S0);
        for (int32 I = 1; I <= Count; ++I)
        {
            const FApexRoadFrame B = ApexPath::FrameAt(S0 + (S1 - S0) * double(I) / double(Count));
            AddBand(Strip, A, B, L0, L1, Z, Col);
            A = B;
        }
    };
    auto AddStripRange = [&](FStrip& Strip, double S0, double S1, double Lat0, double Lat1, double Z, const FLinearColor& Col)
    {
        if (S1 <= S0) return;
        double MaxK = 0.0;
        for (int32 K = 0; K <= 4; ++K)
        {
            MaxK = FMath::Max(MaxK, FMath::Abs(ApexPath::Curvature(S0 + (S1 - S0) * double(K) / 4.0)));
        }
        const double Allowed = MaxK > 1e-9 ? FMath::Sqrt(40.0 / MaxK) : 1000.0;
        const double Step = FMath::Clamp(Allowed, 100.0, 500.0);
        const int32 N = FMath::Max(1, FMath::CeilToInt((S1 - S0) / Step));
        AddSegments(Strip, S0, S1, N, Lat0, Lat1, Z, Col);
    };

    // The pass has paved shoulders and a solid yellow centre stripe.
    const FLinearColor Edge = Hex(0xf2f0e4);
    const FLinearColor Centre = Hex(0xf6d46a);
    for (int32 r=0; r<RowCount-1; ++r)
    {
        const auto& A=Rows[r];
        const auto& B=Rows[r+1];
        if (B.Station-A.Station<1.e-4 || A.Blend.Weight(ApexRegions::Rainforest)>.22) continue;
        const auto EdgeLine=[](const FRoadRow& Row)
        {
            const double Weight=Row.Blend.Weight(ApexRegions::Akina);
            return FVector2D(Row.Blend.HalfWidthCm()-FMath::Lerp(37.5,165.,Weight),FMath::Lerp(7.5,5.,Weight));
        };
        const FVector2D From=EdgeLine(A),To=EdgeLine(B);
        const double Wear=.72+.27*VNoise(A.Station*.0027,.37,SeedInt+509);
        for (double Side : {-1.,1.})
            AddRoadQuad(Paint,A.Frame.Point(Side*From.X-From.Y,1.8),B.Frame.Point(Side*To.X-To.Y,1.8),
                B.Frame.Point(Side*To.X+To.Y,1.8),A.Frame.Point(Side*From.X+From.Y,1.8),MulColor(Edge,Wear));
        if(ApexRegions::Index(A.Station)==ApexRegions::Akina)
            AddBand(Paint,A.Frame,B.Frame,-10.,10.,2.,MulColor(Hex(0xf1b43d),Wear));
    }
    for(double S=StartS; S<EndS-.5; S+=1000.)
    {
        if(ApexRegions::Index(S)==ApexRegions::Akina || ApexRegions::Weight(ApexRegions::Rainforest,S)>.22) continue;
        AddSegments(Paint,S+250.,S+720.,3,-7.,7.,2.,Centre);
    }

    // Asphalt surface details: dark repair patches, transverse tar seams and
    // longitudinal sealed cracks, deterministic per 100 m chunk.
    const int32 Chunk0 = FMath::FloorToInt(StartS / PropChunkCm);
    const int32 Chunk1 = FMath::FloorToInt((EndS - 0.5) / PropChunkCm);
    for (int32 Ci = Chunk0; Ci <= Chunk1; ++Ci)
    {
        const double BaseS = double(Ci) * PropChunkCm;
        const FBlend Cover = ApexRegions::BlendAt(BaseS + .5 * PropChunkCm);
        const double HalfWidth=Cover.HalfWidthCm();
        if (Cover.Weight(ApexRegions::Rainforest) > .30 || Cover.Weight(ApexRegions::Snow) > .30) continue;
        FApexRng Rng(ApexHash(Ci, SeedInt, 5301));
        if (Rng.Next() < 0.62)
        {
            const double S0 = BaseS + Rng.Range(500.0, 8000.0);
            const double S1 = S0 + Rng.Range(180.0, 620.0);
            const double Lane = Rng.Next() < 0.5 ? -1.0 : 1.0;
            const double W = HalfWidth*Rng.Range(.50,.80);
            const double CenterLat = Lane * HalfWidth * Rng.Range(.32,.48);
            AddStripRange(RoadDetail, S0, S1, CenterLat - W * 0.5, CenterLat + W * 0.5, 0.70, Hex(0x44484e));
        }
        if (Rng.Next() < 0.72)
        {
            const double Ss = BaseS + Rng.Range(300.0, 9500.0);
            const double Width = Rng.Range(7.0, 14.0);
            const double L0 = -HalfWidth*Rng.Range(.32,.87);
            const double L1 = HalfWidth*Rng.Range(.32,.87);
            AddStripRange(RoadDetail, Ss, Ss + Width, L0, L1, 0.75, Hex(0x1d1f22));
        }
        if (Rng.Next() < 0.55)
        {
            const double S0 = BaseS + Rng.Range(200.0, 6500.0);
            const double Len = Rng.Range(1200.0, 3600.0);
            double Lat = HalfWidth*Rng.Range(-.78,.78);
            // A seal follows the crack. Filling its bounding rectangle used
            // to make a wide, straight black bar through the driving line.
            const double Half = Rng.Range(1.6, 3.5);
            const int32 Segs = FMath::CeilToInt(Len/145.);
            FApexRoadFrame Prev = ApexPath::FrameAt(S0);
            for (int32 Seg = 1; Seg <= Segs; ++Seg)
            {
                const FApexRoadFrame Next = ApexPath::FrameAt(S0 + Len * Seg / Segs);
                const double NextLat = FMath::Clamp(Lat + Rng.Range(-10., 10.), -.86*HalfWidth, .86*HalfWidth);
                AddRoadQuad(RoadDetail, Prev.Point(Lat-Half,.78), Next.Point(NextLat-Half,.78),
                    Next.Point(NextLat+Half,.78), Prev.Point(Lat+Half,.78), Hex(0x393a3e));
                Prev = Next;
                Lat = NextLat;
            }
        }
    }

    // Chevron warning markings approaching the tight switchback turns.
    const double Cycle = ApexPath::CycleLengthCm;
    const TArray<double>& Chevrons = ApexPath::ChevronStations();
    const int32 Cycle0 = FMath::FloorToInt(StartS / Cycle);
    const int32 Cycle1 = FMath::FloorToInt(EndS / Cycle);
    for (int32 Cyc = Cycle0; Cyc <= Cycle1; ++Cyc)
    {
        for (const double LocalChevron : Chevrons)
        {
            const double Xc = LocalChevron + double(Cyc) * Cycle;
            if (Xc < StartS || Xc >= EndS || ApexRegions::Weight(ApexRegions::Rainforest,Xc)>.4) continue;
            const double Xa = Xc + 100.0;
            const double Xb = Xc - 110.0;
            const double WingLat = 165.;
            const double Thick = 20.0;
            for (int32 Side = -1; Side <= 1; Side += 2)
            {
                const double Dx = Xb - Xa;
                const double Dl = double(Side) * WingLat;
                const double Len = FMath::Sqrt(Dx * Dx + Dl * Dl);
                const double Nx = -Dl / Len;
                const double Nl = Dx / Len;
                const double H = Thick * 0.5;
                const FVector P0 = TrackPoint(Xa + Nx * H, 0.0 + Nl * H, 2.0);
                const FVector P1 = TrackPoint(Xb + Nx * H, Dl + Nl * H, 2.0);
                const FVector P2 = TrackPoint(Xb - Nx * H, Dl - Nl * H, 2.0);
                const FVector P3 = TrackPoint(Xa - Nx * H, 0.0 - Nl * H, 2.0);
                AddRoadQuad(Paint, P0, P1, P2, P3, Edge);
            }
        }
    }

    // Touge hairpin surface treatment on the tightest switchbacks (R <= 34 m):
    // red-brown anti-skid friction paving across the lane plus alternating
    // red/white painted kerbs along the asphalt edge. Built into the existing
    // detail and paint strips so the road geometry and collision are untouched.
    const double KerbStep = 400.0;
    auto TightCurve = [](double X) { return FMath::Abs(ApexPath::Curvature(X)) >= 1.0 / 3400.0; };
    auto HairpinCurve = [](double X) { return FMath::Abs(ApexPath::Curvature(X)) >= 1.0 / 2950.0; };
    for (double X0 = FMath::CeilToDouble(StartS / KerbStep) * KerbStep; X0 + KerbStep <= EndS + 0.01; X0 += KerbStep)
    {
        if (!TightCurve(X0 + 60.0) && !TightCurve(X0 + 200.0) && !TightCurve(X0 + 340.0)) continue;
        if (ApexRegions::Weight(ApexRegions::Rainforest,X0+KerbStep*.5)>.001) continue;
        const bool bAntiSkid = HairpinCurve(X0 + 60.0) || HairpinCurve(X0 + 200.0) || HairpinCurve(X0 + 340.0);
        const FApexRoadFrame FA = ApexPath::FrameAt(X0);
        const FApexRoadFrame FB = ApexPath::FrameAt(X0 + KerbStep);
        const int32 SegIndex = FMath::RoundToInt(X0 / KerbStep);
        const FLinearColor KerbCol = (SegIndex & 1) ? Hex(0xd23a2d) : Hex(0xf1eee4);
        constexpr double HalfWidth=ApexRegions::PavedHalfWidthCm;
        AddBand(Paint, FA, FB, HalfWidth-19., HalfWidth, 2.6, KerbCol);
        AddBand(Paint, FA, FB, -HalfWidth, 19.-HalfWidth, 2.6, KerbCol);
        if (bAntiSkid) AddBand(RoadDetail, FA, FB, 19.-HalfWidth, HalfWidth-19., 0.82, Hex(0x57332d));
    }
}

// Keep shorelines aligned with the global route across streamed tile boundaries.
void BuildWetland(FStrip& WaterStrip, double Start, double End)
{
    if (ApexRegions::Index((Start+End)*.5)!=ApexRegions::Rainforest) return;
    const FLinearColor Color(.025f,.14f,.13f);
    for (double Side : {-1.,1.})
    {
        auto Last=ApexWetland::Sample(Start,Side);
        auto Frame=ApexPath::FrameAt(Start);
        FVector A=Frame.Point(Last.Min,ApexWetland::SurfaceZ);
        FVector D=Frame.Point(Last.Max,ApexWetland::SurfaceZ);
        for (double S=Start; S<End;)
        {
            S=FMath::Min(S+200.,End);
            const auto Span=ApexWetland::Sample(S,Side);
            Frame=ApexPath::FrameAt(S);
            const FVector B=Frame.Point(Span.Min,ApexWetland::SurfaceZ);
            const FVector C=Frame.Point(Span.Max,ApexWetland::SurfaceZ);
            if (Last.HasWater() || Span.HasWater())
                WaterStrip.AddWaterQuad(A,B,C,D,Color);
            A=B; D=C; Last=Span;
        }
    }
}

// Build against the final carved ribbon, so the wall always runs into the
// bank, even with another switchback or the summit sightline just behind it.
void BuildRetainingWall(FStrip& Wall, const TArray<FRoadRow>& Rows, const FVector* Pos, bool bRight)
{
    constexpr int32 Cols = UE_ARRAY_COUNT(ShoulderDistancesM);
    static_assert(ShoulderDistancesM[6] == 11. && ShoulderDistancesM[9] == 15.5);
    struct FProfile { FVector Foot, Lip, Bank; double U, Rise; };
    const auto Sample = [&](int32 R)
    {
        const double M = PositiveMod(Rows[R].Station * .01, CycleLenM);
        const double Side = bRight ? 1. : -1.;
        double Rise = 0.;
        if (M < 2600. && AkinaCutWeight(M, Side) > .65)
        {
            constexpr double Spans[][2] = {{30.,106.},{183.,331.},{398.,473.},{858.,965.},
                {1170.,1280.},{1352.,1484.},{1690.,1810.},{2030.,2150.},{2300.,2430.}};
            for (const auto& Span : Spans)
                if (M >= Span[0] && M <= Span[1])
                {
                    Rise = 305. * SmoothStep(0., 14., FMath::Min(M-Span[0], Span[1]-M));
                    break;
                }
        }
        const FVector& Toe = Pos[R*Cols + (bRight ? 6 : Cols-1-6)];
        FVector Bank = Pos[R*Cols + (bRight ? 9 : Cols-1-9)];
        Rise = FMath::Clamp(Bank.Z - Toe.Z - 24., 0., Rise);
        FVector Lip = Toe + (Bank-Toe).GetSafeNormal2D() * (Rise*.27);
        Bank.Z = Lip.Z = Toe.Z + Rise - 6.;
        return FProfile{Toe - FVector(0,0,64.), Lip, Bank, Side*Rows[R].Station/320., Rise};
    };
    FProfile Prev = Sample(0);
    for (int32 R=1; R<Rows.Num(); ++R)
    {
        const FProfile Next = Sample(R);
        if (FMath::Max(Prev.Rise, Next.Rise) > 0.)
        {
            const auto& A = bRight ? Prev : Next;
            const auto& B = bRight ? Next : Prev;
            const FVector Along = B.Foot-A.Foot;
            const FVector Normal = FVector::CrossProduct(Along,A.Lip-A.Foot).GetSafeNormal();
            const FLinearColor Tint = FLinearColor::White;
            // The collision collector consumes each face and cap as a pair.
            Wall.AddQuadManual(A.Foot,B.Foot,B.Lip,A.Lip,Normal,
                {A.U,1.},{B.U,1.},{B.U,1.-(58.+B.Rise)/320.},{A.U,1.-(58.+A.Rise)/320.},Tint);
            Wall.AddQuadManual(A.Lip,B.Lip,B.Bank,A.Bank,FVector::UpVector,
                {A.U,0.},{B.U,0.},{B.U,-1.4},{A.U,-1.4},Tint);
            const FProcMeshTangent Tangent(Along.GetSafeNormal(),true);
            for(int32 I=0; I<8; ++I) Wall.Tangents.Add(Tangent);
        }
        Prev = Next;
    }
}

void BuildTerrainSide(FStrip& Terrain, FStrip& Wall, const TArray<FRoadRow>& Rows, bool bRight, int32 Season)
{
    // Safe road-relative ribbon only (16.5 m): min curve radius is 22 m and the
    // tightest folded centerlines are 44 m apart, so these ribbons never fold
    // over each other or another leg. Surrounding terrain is a world XY grid.
    constexpr int32 Cols = UE_ARRAY_COUNT(ShoulderDistancesM);
    const auto Lateral = [bRight,&Rows](int32 Row,int32 Col)
    {
        const int32 I=bRight ? Col : Cols-1-Col;
        // Follow the road at the inner edge and retain the world-grid seam.
        const double Inset=(ApexRegions::PavedHalfWidthCm-Rows[Row].Blend.HalfWidthCm())*.01;
        const double D=ShoulderDistancesM[I]-Inset*FMath::Max(0.,1.-I*.20);
        return bRight ? D : -D;
    };
    const int32 RowCount = Rows.Num();
    Terrain.ReserveGrid(RowCount, Cols);
    const int32 Base = Terrain.Points.AddUninitialized(RowCount * Cols);
    FVector* Pos = Terrain.Points.GetData() + Base;
    TArray<double> HRel;
    HRel.SetNumUninitialized(RowCount * Cols);
    for (int32 r = 0; r < RowCount; ++r)
    {
        const double S = Rows[r].Station;
        const double SM = S * 0.01;
        for (int32 c = 0; c < Cols; ++c)
        {
            const double LatM = Lateral(r,c);
            const int32 I = r * Cols + c;
            HRel[I] = RelHeight(SM, LatM, Season, Rows[r].Blend);
            const FVector XY = Rows[r].Frame.Point(LatM * 100.0);
            double Z = Rows[r].Elevation + HRel[I] * 100.0;
            FApexRoadNearest Hit;
            if (ApexPath::NearestRoad(XY, S, Hit)) Z = CarveHeight(Z, Hit);
            if (c==(bRight ? 0 : Cols-1)) Z=Rows[r].Frame.Center.Z;
            if (FMath::Abs(LatM) > 14.)
            {
                const double GridZ = WorldTerrainTriangleZ(XY, S, Season);
                Z = FMath::Lerp(Z,GridZ,SmoothStep(14.,16.5,FMath::Abs(LatM)));
            }
            Pos[I] = FVector(XY.X, XY.Y, Z);
        }
    }
    for (int32 r = 0; r < RowCount; ++r)
    {
        const double S = Rows[r].Station;
        const double SM = S * 0.01;
        for (int32 c = 0; c < Cols; ++c)
        {
            const int32 I = r * Cols + c;
            const int32 R1 = FMath::Min(RowCount - 1, r + 1);
            const int32 R0 = FMath::Max(0, r - 1);
            const int32 C1 = FMath::Min(Cols - 1, c + 1);
            const int32 C0 = FMath::Max(0, c - 1);
            const FVector PX = Pos[R1 * Cols + c] - Pos[R0 * Cols + c];
            const FVector PL = Pos[r * Cols + C1] - Pos[r * Cols + C0];
            FVector N = FVector::CrossProduct(PX, PL).GetSafeNormal();
            if (N.IsNearlyZero()) N = FVector::UpVector;
            if (N.Z < 0.0) N = -N;
            const double LatM = Lateral(r,c);
            const FLinearColor Col = TerrainColor(SM, LatM, HRel[I], N.Z, Rows[r].Blend);
            const FLayerW W = TerrainLayers(SM, LatM, HRel[I], N.Z, Rows[r].Blend);
            FLinearColor ColA = Col; ColA.A = float(W.Lt);
            Terrain.Normals.Add(N);
            Terrain.UVs.Emplace(LatM * 0.14, SM * 0.14);
            Terrain.UV1s.Emplace(float(W.G), float(W.D));
            Terrain.UV2s.Emplace(float(W.R), float(W.Sa));
            Terrain.UV3s.Emplace(float(W.Sn), float(W.Gr));
            Terrain.Colors.Add(ColA);
        }
    }
    Terrain.AddGridIndices(RowCount, Cols);
    if (RowCount > 1) BuildRetainingWall(Wall, Rows, Pos, bRight);
}

void BuildWorldTerrainTile(FStrip& Terrain, FStrip& WaterStrip, int32 TileX, int32 TileY, int32 Season, double HintS)
{
    constexpr int32 N = TerrainGridCellsPerTile + 1;
    constexpr int32 HN = N + 2; // one-cell halo for seamless normals across tile edges
    const double X0 = double(TileX) * TerrainGridTileCm;
    const double Y0 = double(TileY) * TerrainGridTileCm;
    bool bMaybeLake = false;
    TArray<FWorldVertex> Vertices;
    Vertices.SetNumUninitialized(HN * HN);
    for (int32 HY = -1; HY <= N; ++HY)
    {
        for (int32 HX = -1; HX <= N; ++HX)
        {
            const int32 HI = (HY + 1) * HN + (HX + 1);
            const double X = X0 + double(HX) * TerrainGridStepCm;
            const double Y = Y0 + double(HY) * TerrainGridStepCm;
            const FWorldVertex V = SampleWorldTerrain(X, Y, HintS, Season);
            Vertices[HI] = V;
            // Test the four corners, four edge midpoints and center for lake proximity.
            if (!bMaybeLake && HX % (TerrainGridCellsPerTile / 2) == 0 && HY % (TerrainGridCellsPerTile / 2) == 0
                && V.bHasRoad)
            {
                const double Local = PositiveMod(V.StationM, CycleLenM);
                bMaybeLake = Local > 1650.0 && Local < 3300.0;
            }
        }
    }
    Terrain.ReserveGrid(N, N);
    for (int32 IY = 0; IY < N; ++IY)
    {
        for (int32 IX = 0; IX < N; ++IX)
        {
            const int32 HI = (IY + 1) * HN + (IX + 1);
            const FWorldVertex& V = Vertices[HI];
            const FVector PX = Vertices[HI + 1].Position - Vertices[HI - 1].Position;
            const FVector PY = Vertices[HI + HN].Position - Vertices[HI - HN].Position;
            FVector Normal = FVector::CrossProduct(PX, PY).GetSafeNormal();
            if (Normal.IsNearlyZero()) Normal = FVector::UpVector;
            if (Normal.Z < 0.0) Normal = -Normal;
            const FLinearColor Col = TerrainColor(V.StationM, V.LateralM, V.Relief, Normal.Z, V.Blend);
            const FLayerW W = TerrainLayers(V.StationM, V.LateralM, V.Relief, Normal.Z, V.Blend);
            FLinearColor ColA = Col; ColA.A = float(W.Lt);
            Terrain.AddVertexEx(V.Position, Normal, FVector2D(V.Position.X, V.Position.Y) / TerrainGridStepCm, ColA,
                FVector2D(float(W.G), float(W.D)), FVector2D(float(W.R), float(W.Sa)), FVector2D(float(W.Sn), float(W.Gr)));
        }
    }
    Terrain.AddGridIndices(N, N, true);
    if (!bMaybeLake) return;

    // Missing hits have zero lateral offset and cannot contribute water.
    TArray<uint8> Wet;
    Wet.SetNumUninitialized(HN * HN);
    for (int32 IY = 0; IY < N; ++IY)
    {
        for (int32 IX = 0; IX < N; ++IX)
        {
            const int32 I = (IY + 1) * HN + IX + 1;
            const FWorldVertex& V = Vertices[I];
            Wet[I] = V.LateralM > 14.0 && V.LateralM < 260.0 && LakeSurfaceWeight(V.StationM) > 0.01;
        }
    }
    const auto WaterPoint = [&](int32 I) { return FVector(Vertices[I].Position.X, Vertices[I].Position.Y, Vertices[I].WaterZ); };
    const FLinearColor Color(0.03f, 0.16f, 0.20f, 1.f);
    for (int32 Y = 0; Y < N - 1; ++Y)
    {
        for (int32 X = 0; X < N - 1; ++X)
        {
            const int32 A = (Y + 1) * HN + X + 1, D = A + HN;
            if (Wet[A] && Wet[A + 1] && Wet[D + 1] && Wet[D])
                WaterStrip.AddWaterQuad(WaterPoint(A), WaterPoint(A + 1), WaterPoint(D + 1), WaterPoint(D), Color);
        }
    }
}

namespace Roadside
{
enum class EFeature : uint8 { Left, Right, Viewpoint, Chapel };
struct FSite
{
    double StationM, LateralM; // Sorted by station in the 9 km cycle, +right.
    EFeature Feature;
};
constexpr FSite Sites[] = {
    {32, 9.5, EFeature::Right}, {130, 23.5, EFeature::Chapel}, {288, -10, EFeature::Viewpoint},
    {1012, 9.5, EFeature::Right}, {1140, 9.5, EFeature::Left}, {1628, -10, EFeature::Viewpoint},
    {2060, 9.5, EFeature::Left}, {2380, -23.5, EFeature::Chapel}, {2680, -10, EFeature::Viewpoint},
    {3040, 9.5, EFeature::Right}, {3220, -9.5, EFeature::Left}, {3685, 10, EFeature::Viewpoint},
    {4015, 9.5, EFeature::Left}, {4160, -9.5, EFeature::Right}, {4610, 10, EFeature::Viewpoint},
    {5080, 9.5, EFeature::Right}, {5348, -9.5, EFeature::Left}, {5740, -10, EFeature::Viewpoint},
    {6040, 9.5, EFeature::Left}, {6380, -23.5, EFeature::Chapel}, {6675, 10, EFeature::Viewpoint},
    {7015, 9.5, EFeature::Right}, {7200, 9.5, EFeature::Left}, {7605, -10, EFeature::Viewpoint},
    {8140, 9.5, EFeature::Left}, {8370, 9.5, EFeature::Right}, {8720, 10, EFeature::Viewpoint},
};

// The nearest branch of a foliage candidate determines its clearing, even if
// the candidate came from a neighbouring tile or the far side of a hairpin.
bool InClearing(double Station, double LateralCm)
{
    if (FMath::Abs(LateralCm) > 3300.0) return false;
    const double LocalM = ApexPath::NormalizeStation(Station) * 0.01;
    const int32 I = Algo::LowerBoundBy(Sites, LocalM - 15.0, &FSite::StationM);
    if (I == UE_ARRAY_COUNT(Sites)) return false;
    const FSite& Site = Sites[I];
    const bool bChapel = Site.Feature == EFeature::Chapel;
    const double Ahead = Site.StationM - LocalM;
    const double TowardSite = FMath::Sign(Site.LateralM) * LateralCm * 0.01;
    return Ahead < (bChapel ? 25.0 : 12.0) && Ahead > (bChapel ? -15.0 : -6.0)
        && TowardSite > 0.0 && TowardSite < FMath::Abs(Site.LateralM) + (bChapel ? 9.0 : 5.0);
}

// Convex profiles in the local Y/Z plane, CCW looking from +X.
// X follows traffic, so the low-X cap is the face seen on approach.
struct FShape
{
    FStrip& Mesh;
    FVector Origin, Forward, Right;

    FVector Point(double X, double Y, double Z) const
    {
        return Origin + X * Forward + Y * Right + Z * FVector::UpVector;
    }

    void Prism(double X0, double X1, std::initializer_list<FVector2D> Profile, const FLinearColor& Color) const
    {
        const auto* P = Profile.begin();
        const int32 Count = int32(Profile.size());
        auto Cap = [&](double X, int32 I) { return Point(X, P[I].X, P[I].Y); };
        for (int32 I = 1; I < Count - 1; ++I)
        {
            Mesh.AddTriangle(Cap(X0, 0), Cap(X0, I + 1), Cap(X0, I), Color);
            Mesh.AddTriangle(Cap(X1, 0), Cap(X1, I), Cap(X1, I + 1), Color);
        }
        for (int32 I = 0; I < Count; ++I)
        {
            const int32 J = (I + 1) % Count;
            Mesh.AddQuad(Cap(X0, I), Cap(X0, J), Cap(X1, J), Cap(X1, I), Color);
        }
    }

    void Box(double X0, double X1, double Y0, double Y1, double Z0, double Z1, const FLinearColor& Color) const
    {
        Prism(X0, X1, {{Y0,Z0}, {Y1,Z0}, {Y1,Z1}, {Y0,Z1}}, Color);
    }
};

// Footprint half extents of the Blender-built parish church asset
// (/Game/World/Chapel/Meshes/SM_ApexChapel): 22.6 m along the road axis and
// 12.7 m across it including porch, lychgate and churchyard.
constexpr double ChapelHalfLength = 1130.0, ChapelHalfWidth = 655.0;
constexpr double ChapelRadius = 1306.0;

struct FChapelPlacement
{
    FVector Location = FVector::ZeroVector;
    double YawDeg = 0.0;
};

// Deterministic terrain-aware placement shared by the streaming mesh pass and
// the ISM landmark pass. Orientation: local +X along traffic, porch/clock on
// road-right (-Y for right-hand sites, facing the approach tower at -X).
bool ComputeChapelPlacement(const FSite& Site, double Offset, int32 Season, FChapelPlacement& Out)
{
    const double S = Offset + Site.StationM * 100.0;
    const FApexRoadFrame Frame = ApexPath::FrameAt(S);
    const FVector Forward(Frame.Right.Y, -Frame.Right.X, 0.0);
    const FVector Right = Frame.Right;
    const FVector Origin = Frame.Point(Site.LateralM * 100.0);
    FApexRoadNearest Hit;
    double MinRoadZ;
    bool bNear;
    if (!ApexPath::QueryTerrainRoad(Origin, S, ChapelRadius, NearRibbonRadiusCm, Hit, MinRoadZ, bNear) ||
        FMath::Abs(Hit.Station - S) > 2500.0 ||
        Hit.Distance < ApexPath::RailLateralCm + ChapelRadius + 50.0) return false;
    if (LakeSurfaceWeight(Hit.Station * 0.01) > 0.01 && Hit.Lateral + ChapelRadius >= 1400.0) return false;
    // Church walls and churchyard boundary sit beyond the near terrain ribbon;
    // only the porch steps and lychgate lip graze the blended strip.
    if (Hit.Distance - ChapelHalfWidth < NearRibbonRadiusCm) return false;
    double Low = DBL_MAX, High = -DBL_MAX;
    for (double X : {-ChapelHalfLength, -ChapelHalfLength * 0.5, 0.0, ChapelHalfLength * 0.5, ChapelHalfLength})
        for (double Y : {-ChapelHalfWidth, 0.0, ChapelHalfWidth})
        {
            const FVector P = Origin + Forward * X + Right * Y;
            const double Z = WorldTerrainTriangleZ(P, S, Season);
            Low = FMath::Min(Low, Z);
            High = FMath::Max(High, Z);
        }
    if (High - Low > 260.0) return false;
    // Floor level sits just above the highest terrain corner; foundation
    // skirts extend 2.4 m down so no wall, pier or gravestone can float.
    Out.Location = FVector(Origin.X, Origin.Y, High + 10.0);
    Out.YawDeg = FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X));
    return true;
}

// Crisp textured sign face on the approach-facing side of the board. UV cell
// [U0,U1] indexes the three-column T_Signs atlas (right arrow, left arrow,
// viewpoint plaque).
void AddSignFace(FStrip& Sign, const FShape& G, double X, double YMin, double YMax, double ZMin, double ZMax,
    double U0, double U1)
{
    // Viewer approaches along -X, so +Y is to their right: u0..u1 maps left to right.
    const FVector A = G.Point(X, YMax, ZMin);
    const FVector B = G.Point(X, YMin, ZMin);
    const FVector C = G.Point(X, YMin, ZMax);
    const FVector D = G.Point(X, YMax, ZMax);
    const FVector N = -G.Forward;
    const FLinearColor White(1.f, 1.f, 1.f, 1.f);
    Sign.AddQuadManual(A, B, C, D, N,
        FVector2D(U1, 1.0), FVector2D(U0, 1.0), FVector2D(U0, 0.0), FVector2D(U1, 0.0), White);
}

void AddSign(const FShape& G, EFeature Feature, FStrip& Sign)
{
    const FLinearColor Metal = Hex(0x5b6368), Ink = Hex(0x23282e);
    G.Box(0, 12, -6, 6, -40, 246, Metal);
    G.Box(-9, 0, -5.5, 5.5, 240, 252, Metal);
    if (Feature == EFeature::Viewpoint)
    {
        // Enamel scenic-overlook plaque: dark metal backing + textured face.
        G.Box(-7, 0, -71, 71, 163, 289, Ink);
        AddSignFace(Sign, G, -7.8, -70.0, 70.0, 164.0, 288.0, 2.0 / 3.0, 1.0);
        return;
    }
    G.Box(-7, 0, -106, 106, 163, 273, Ink);
    const bool bRight = Feature == EFeature::Right;
    AddSignFace(Sign, G, -7.8, -105.0, 105.0, 164.0, 272.0, bRight ? 0.0 : 1.0 / 3.0, bRight ? 1.0 / 3.0 : 2.0 / 3.0);
}

void AppendSites(FStrip& Mesh, FStrip& Sign, double StartS, double EndS, int32 Season)
{
    const double Cycle = ApexPath::CycleLengthCm;
    for (double Offset = FMath::FloorToDouble(StartS / Cycle) * Cycle; Offset < EndS; Offset += Cycle)
    {
        const int32 First = Algo::LowerBoundBy(Sites, (StartS - Offset) * .01, &FSite::StationM);
        for (int32 Index = First; Index < UE_ARRAY_COUNT(Sites); ++Index)
        {
            const FSite& Site = Sites[Index];
            const double S = Offset + Site.StationM * 100.0;
            if (S >= EndS) break;
            const FApexRoadFrame Frame = ApexPath::FrameAt(S);
            const bool bChapel = Site.Feature == EFeature::Chapel;
            if (bChapel)
            {
                // Chapels are instanced static meshes streamed separately so
                // they keep PBR materials and LODs; see RebuildWorld.
                FChapelPlacement Placement;
                ComputeChapelPlacement(Site, Offset, Season, Placement);
                continue;
            }
            FShape G{Mesh, Frame.Point(Site.LateralM * 100.0), FVector(Frame.Right.Y,-Frame.Right.X,0), Frame.Right};
            FApexRoadNearest Hit;
            const double Radius = 105.0;
            double MinRoadZ;
            bool bNear;
            if (!ApexPath::QueryTerrainRoad(G.Origin, S, Radius, NearRibbonRadiusCm, Hit, MinRoadZ, bNear) ||
                FMath::Abs(Hit.Station - S) > 2500.0 ||
                Hit.Distance < ApexPath::RailLateralCm + Radius + 50.0) continue;
            if (LakeSurfaceWeight(Hit.Station * 0.01) > 0.01 && Hit.Lateral + Radius >= 1400.0) continue;
            G.Origin.Z = CarvedTerrainZ(S, Site.LateralM, Season);
            AddSign(G, Site.Feature, Sign);
        }
    }
}
} // namespace Roadside

/* ------------------------------------------------------------------ */
/*  World-diversity landmarks (Blender-built static meshes, instanced) */
/* ------------------------------------------------------------------ */
namespace Landmarks
{
enum EKind : uint8
{
    Torii, Shrine, TougeStop, CastleRuin, ForestLodge, MarshalPost, GasStation,
    RockArch, Windpump, Mirror, HairpinBoard, UtilityPole, Oasis, Boathouse, Motel,
    WaterTower, MountainHouse, Gantry, RoadSign, MarshalBooth, Grandstand, CatchFence, Count
};
enum class EFacing : uint8 { Road, Fixed };
enum class EFit : uint8 { Average, Max, RoadLevel };

struct FAssetDef
{
    const TCHAR* ComponentName;
    const TCHAR* MeshPath;
    int32 CullStart;
    int32 CullEnd;
    bool bCastShadow;
    float FootprintX; // half extent along the road axis in metres (unscaled)
    float FootprintY; // half extent across the road axis in metres (unscaled)
};

const FAssetDef AssetDefs[] = {
    {TEXT("LmTorii"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexTorii.SM_ApexTorii"), 150000, 190000, true, 1.5f, 10.5f},
    {TEXT("LmShrine"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexShrine.SM_ApexShrine"), 120000, 160000, true, 4.5f, 3.5f},
    {TEXT("LmTougeStop"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexTougeStop.SM_ApexTougeStop"), 130000, 170000, true, 7.0f, 5.2f},
    {TEXT("LmCastleRuin"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexCastleRuin.SM_ApexCastleRuin"), 170000, 210000, true, 11.0f, 10.0f},
    {TEXT("LmForestLodge"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexForestLodge.SM_ApexForestLodge"), 130000, 170000, true, 7.0f, 5.8f},
    {TEXT("LmMarshalPost"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexMarshalPost.SM_ApexMarshalPost"), 65000, 95000, true, 2.8f, 2.8f},
    {TEXT("LmGasStation"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexGasStation.SM_ApexGasStation"), 140000, 180000, true, 8.5f, 6.0f},
    {TEXT("LmRockArch"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexRockArch.SM_ApexRockArch"), 160000, 200000, true, 5.5f, 14.0f},
    {TEXT("LmWindpump"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexWindpump.SM_ApexWindpump"), 100000, 140000, true, 5.0f, 3.0f},
    {TEXT("LmMirror"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexMirror.SM_ApexMirror"), 45000, 72000, true, 1.0f, 1.0f},
    {TEXT("LmHairpinBoard"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexHairpinBoard.SM_ApexHairpinBoard"), 45000, 72000, true, 1.2f, 1.2f},
    {TEXT("LmUtilityPole"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexUtilityPole.SM_ApexUtilityPole"), 38000, 56000, false, 6.0f, 1.5f},
    {TEXT("LmOasis"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexOasis.SM_ApexOasis"), 150000, 190000, true, 10.0f, 8.5f},
    {TEXT("LmBoathouse"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexBoathouse.SM_ApexBoathouse"), 140000, 180000, true, 4.5f, 8.0f},
    {TEXT("LmMotel"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexMotel.SM_ApexMotel"), 140000, 180000, true, 9.0f, 6.0f},
    {TEXT("LmWaterTower"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexExtWaterTower.SM_ApexExtWaterTower"), 120000, 160000, true, 1.55f, 1.55f},
    {TEXT("LmMountainHouse"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexExtMountainHouse.SM_ApexExtMountainHouse"), 130000, 170000, true, 4.5f, 3.8f},
    {TEXT("LmGantry"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexExtGantry.SM_ApexExtGantry"), 150000, 190000, true, 0.65f, 8.1f},
    {TEXT("LmRoadSign"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexExtRoadSign.SM_ApexExtRoadSign"), 45000, 70000, true, 0.25f, 0.55f},
    {TEXT("LmMarshalBooth"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexExtMarshalBooth.SM_ApexExtMarshalBooth"), 120000, 160000, true, 4.9f, 2.0f},
    {TEXT("LmGrandstand"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexExtGrandstand.SM_ApexExtGrandstand"), 170000, 210000, true, 7.5f, 4.3f},
    {TEXT("LmCatchFence"), TEXT("/Game/World/Landmarks/Meshes/SM_ApexExtCatchFence.SM_ApexExtCatchFence"), 80000, 115000, true, 2.1f, 0.85f},
};
static_assert(UE_ARRAY_COUNT(AssetDefs) == EKind::Count);

struct FSite
{
    EKind Kind;
    double StationM;
    double LateralM;
    double YawDeg;
    double Scale;
    double ZBiasCm;
    EFacing Facing;
    EFit Fit;
    double ClearAlongM;
    double ClearAcrossM;
};

const FSite Sites[] = {
    // Akina approach.
    // Old toll gate / tea house at the foot of Aone Pass.
    {TougeStop, 806.0, 18.8, 0.0, 1.0, 4.0, EFacing::Road, EFit::Average, 7.5, 6.5},
    {Windpump, 902.0, -19.0, 20.0, 1.05, 0.0, EFacing::Road, EFit::Average, 5.5, 4.0},
    // Upgraded library assets: minka house among the blossoms, overhead Aone Pass gantry,
    // red lattice water tower before the toll gate.
    {MountainHouse, 560.0, -18.8, 0.0, 1.0, -8.0, EFacing::Road, EFit::Average, 8.0, 8.5},
    {Gantry, 640.0, 0.0, 0.0, 1.0, -10.0, EFacing::Fixed, EFit::RoadLevel, 2.0, 9.0},
    {WaterTower, 742.0, 22.5, 0.0, 1.05, -6.0, EFacing::Road, EFit::Average, 5.0, 7.0},

    // Akina pass.
    // Torii gate spanning the road right before the guardrails begin.
    {Torii, 1005.6, 0.0, 0.0, 1.06, -10.0, EFacing::Fixed, EFit::RoadLevel, 2.2, 10.0},
    {Shrine, 1112.0, 18.2, 0.0, 1.12, 6.0, EFacing::Road, EFit::Average, 5.2, 4.2},
    // Rest lodge on the eastern shoulder above the two switchbacks.
    {ForestLodge, 1443.0, 19.8, 0.0, 1.0, 16.0, EFacing::Road, EFit::Average, 22.0, 10.0},
    // Hairpin theatre: numbered board + convex mirror on the outside, marshal post inside.
    // Curve spans (with transition ramps): 263-472, 1030-1090, 1160-1221, 1320-1389, 1658-1736, 1826-1904.
    {HairpinBoard, 1018.5, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 1024.5, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 1038.0, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 1148.8, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 1154.8, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 1168.3, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 1309.0, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 1315.0, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 1328.5, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 251.8, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 257.8, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 271.3, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 1646.3, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 1652.3, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 1665.8, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 1814.4, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 1820.4, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 1833.4, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {RoadSign, 1136.0, -9.2, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 0.8, 0.9},
    {RoadSign, 1311.0, 9.2, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 0.8, 0.9},
    {RoadSign, 1481.0, -9.2, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 0.8, 0.9},
    {MarshalBooth, 1572.0, -18.5, 0.0, 1.0, -6.0, EFacing::Road, EFit::Average, 7.5, 8.0},

    // Lakeside.
    {Boathouse, 2508.0, 22.8, 0.0, 1.0, 18.0, EFacing::Road, EFit::RoadLevel, 17.0, 12.0},

    // Snow valley lodges.
    {Windpump, 3462.0, 18.5, 15.0, 1.05, 0.0, EFacing::Road, EFit::Average, 5.5, 4.0},
    {ForestLodge, 3885.0, 21.0, 0.0, 0.95, 4.0, EFacing::Road, EFit::Average, 11.0, 7.0},
    {Windpump, 3930.0, -18.5, -25.0, 1.0, 0.0, EFacing::Road, EFit::Average, 5.5, 4.0},
    {MountainHouse, 3560.0, 19.5, 0.0, 0.95, -8.0, EFacing::Road, EFit::Average, 7.0, 7.5},
    {WaterTower, 3620.0, -22.5, 0.0, 1.0, -6.0, EFacing::Road, EFit::Average, 5.0, 7.0},

    // Snow pass and desert approach.
    // Curve spans: 4035-4097, 4177-4239, 4339-4405, 4505-4571, 4671-4752, 4852-4933.
    {HairpinBoard, 4023.5, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 4029.5, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 4043.0, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 4165.3, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 4171.3, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 4184.8, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {CastleRuin, 4300.0, -36.0, -15.0, 0.95, -10.0, EFacing::Road, EFit::Max, 19.0, 28.0},
    {HairpinBoard, 4327.2, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 4333.2, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 4346.7, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 4493.2, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 4499.2, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 4512.7, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 4659.3, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 4665.3, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 4678.8, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 4840.5, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 4846.5, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 4860.0, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    // Racing spectator cluster: solar marshal booth, FIA catchfence run and grandstand.
    {RoadSign, 4027.0, -9.2, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 0.8, 0.9},
    {RoadSign, 4330.0, -9.2, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 0.8, 0.9},
    {MarshalBooth, 4106.0, 18.5, 0.0, 1.0, -4.0, EFacing::Road, EFit::Average, 8.0, 9.0},
    {CatchFence, 4148.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4152.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4156.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4160.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4164.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4168.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4172.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4176.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4180.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {CatchFence, 4184.0, 10.5, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 2.2, 1.1},
    {Grandstand, 4158.0, 22.0, 0.0, 1.2, -25.0, EFacing::Road, EFit::Average, 10.5, 9.5},

    // ---- Zone 5: Red Mesa scorched dunes (5000-6000 m) ----
    {RockArch, 5006.0, 0.0, 0.0, 1.0, -15.0, EFacing::Fixed, EFit::RoadLevel, 3.5, 14.0},
    {GasStation, 5232.0, 21.8, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 9.0, 7.0},
    {Windpump, 5272.0, 29.5, 25.0, 1.12, 0.0, EFacing::Road, EFit::Average, 5.5, 4.0},
    {Motel, 5302.0, 23.0, 0.0, 1.0, 0.0, EFacing::Road, EFit::Average, 9.5, 7.0},
    {Oasis, WestPoolS, WestPoolLat, 15.0, 1.2, -15.0, EFacing::Road, EFit::Max, 13.5, 11.0},

    // Desert windpumps.
    {Windpump, 6172.0, 18.5, 15.0, 1.05, 0.0, EFacing::Road, EFit::Average, 5.5, 4.0},
    {Windpump, 6640.0, -18.5, -20.0, 1.08, 0.0, EFacing::Road, EFit::Average, 5.5, 4.0},

    // Rainforest switchbacks.
    // Curve spans: 7035-7113, 7223-7283, 7363-7429, 7529-7595, 7675-7736, 7836-7914.
    {HairpinBoard, 7023.0, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 7029.0, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 7043.0, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 7211.6, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 7217.6, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 7231.1, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 7351.9, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 7357.9, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 7371.4, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 7517.9, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 7523.9, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 7537.4, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {HairpinBoard, 7664.0, -9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 7670.0, -9.8, -8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 7683.5, 11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {CastleRuin, 7788.0, 34.0, 10.0, 1.0, -300.0, EFacing::Road, EFit::Max, 19.0, 28.0},
    {HairpinBoard, 7824.2, 9.8, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {Mirror, 7830.2, 9.8, 8.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 1.4, 1.4},
    {MarshalPost, 7843.7, -11.4, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 3.2, 3.2},
    {MarshalBooth, 7288.0, -18.0, 0.0, 1.0, -4.0, EFacing::Road, EFit::Average, 8.0, 9.0},
    {Grandstand, 7332.0, -22.0, 0.0, 1.2, -25.0, EFacing::Road, EFit::Average, 10.5, 9.5},
    {RoadSign, 7355.0, 9.2, 0.0, 1.0, 0.0, EFacing::Fixed, EFit::Average, 0.8, 0.9},

    // Second desert arch and oasis before the transition to rainforest.
    {RockArch, 6006.0, 0.0, 0.0, 1.0, -15.0, EFacing::Fixed, EFit::RoadLevel, 3.5, 14.0},
    {Oasis, EastPoolS, EastPoolLat, -10.0, 1.12, -15.0, EFacing::Road, EFit::Max, 13.5, 11.0},
    {Windpump, 6505.0, 20.0, 20.0, 1.1, 0.0, EFacing::Road, EFit::Average, 5.5, 4.0},
};

struct FPoleLine
{
    double StartM;
    double EndM;
    double LateralM;
};
const FPoleLine PoleLines[] = {
    {756.0, 996.0, -9.4},   // paired sweeps by the toll stop
    {6790.0, 6994.0, 9.7},  // maple-plains lane after the last bend
};
constexpr double PoleSpacingM = 12.0;

double CycleDeltaM(double A, double B)
{
    double D = FMath::Fmod(A - B, CycleLenM);
    if (D > CycleLenM * 0.5) D -= CycleLenM;
    if (D < -CycleLenM * 0.5) D += CycleLenM;
    return D;
}

bool InClearing(double StationCm, double LateralCm)
{
    const double M = PositiveMod(StationCm * 0.01, CycleLenM);
    const double LatM = LateralCm * 0.01;
    for (const FSite& Site : Sites)
    {
        if (Site.ClearAlongM <= 0.0) continue;
        const double Along = Site.ClearAlongM * Site.Scale;
        const double Across = Site.ClearAcrossM * Site.Scale;
        if (FMath::Abs(CycleDeltaM(M, Site.StationM)) < Along && FMath::Abs(LatM - Site.LateralM) < Across) return true;
    }
    for (const FPoleLine& Line : PoleLines)
    {
        if (M > Line.StartM - 2.0 && M < Line.EndM + PoleSpacingM + 2.0 && FMath::Abs(LatM - Line.LateralM) < 1.7) return true;
    }
    return false;
}

// Terrain height at a world point, matching the near shoulder ribbon inside
// 16.5 m of the road and the world terrain grid beyond it.
double SceneryGroundZWorld(const FVector& P, double HintS, int32 Season)
{
    FApexRoadNearest Hit;
    if (ApexPath::NearestRoad(P, HintS, Hit) && FMath::Abs(Hit.Station - HintS) < 6000.0 &&
        FMath::Abs(Hit.Lateral) <= NearRibbonRadiusCm)
    {
        const double Z = ApexPath::ElevationAt(Hit.Station) + RelHeight(Hit.Station * 0.01, Hit.Lateral * 0.01, Season) * 100.0;
        return CarveHeight(Z, Hit);
    }
    return SampleWorldTerrain(P.X, P.Y, HintS, Season).Position.Z;
}

bool ComputePlacement(const FSite& Site, double Offset, int32 Season, FTransform& Out)
{
    const EKind Kind = Site.Kind;
    const FAssetDef& Def = AssetDefs[Kind];
    const double S = Offset + Site.StationM * 100.0;
    const FApexRoadFrame Frame = ApexPath::FrameAt(S);
    const FVector Forward(Frame.Right.Y, -Frame.Right.X, 0.0);
    const FVector Right = Frame.Right;
    double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X)) + Site.YawDeg;
    if (Site.Facing == EFacing::Road && Site.LateralM < 0.0) Yaw += 180.0;
    const FVector OriginXY = Frame.Point(Site.LateralM * 100.0);

    // Side landmarks must stay clear of every nearby road branch.
    const double FootprintRadius = FMath::Sqrt(Def.FootprintX * Def.FootprintX + Def.FootprintY * Def.FootprintY) * Site.Scale * 100.0;
    if (Kind != Torii && Kind != RockArch && Kind != Boathouse && Kind != Gantry && FootprintRadius > 300.0)
    {
        FApexRoadNearest Hit;
        if (ApexPath::NearestRoad(OriginXY, S, Hit) && Hit.Distance < FootprintRadius + 700.0) return false;
    }

    double Z = Frame.Center.Z;
    if (Site.Fit == EFit::RoadLevel)
    {
        Z = Frame.Center.Z + Site.ZBiasCm;
    }
    else
    {
        const double YawRad = FMath::DegreesToRadians(Yaw);
        const FVector FX(FMath::Cos(YawRad), FMath::Sin(YawRad), 0.0);
        const FVector FY(-FMath::Sin(YawRad), FMath::Cos(YawRad), 0.0);
        const double HX = Def.FootprintX * 100.0 * Site.Scale;
        const double HY = Def.FootprintY * 100.0 * Site.Scale;
        const double SampleScale = Site.Fit == EFit::Max ? 0.55 : 1.0;
        double Sum = 0.0, MaxH = -DBL_MAX;
        int32 Count = 0;
        for (int32 IX = -1; IX <= 1; ++IX)
        {
            for (int32 IY = -1; IY <= 1; ++IY)
            {
                const FVector P = OriginXY + FX * (HX * SampleScale * double(IX)) + FY * (HY * SampleScale * double(IY));
                const double H = SceneryGroundZWorld(P, S, Season);
                Sum += H;
                MaxH = FMath::Max(MaxH, H);
                ++Count;
            }
        }
        Z = (Site.Fit == EFit::Max ? MaxH : Sum / double(Count)) + Site.ZBiasCm;
    }
    Out = FTransform(FRotator(0.0, Yaw, 0.0), FVector(OriginXY.X, OriginXY.Y, Z), FVector(Site.Scale));
    return true;
}

void CollectInstances(double WindowStart, double WindowEnd, int32 Season, TArray<TArray<FTransform>>& OutByKind)
{
    OutByKind.Reset();
    OutByKind.SetNum(EKind::Count);
    const double Cycle = ApexPath::CycleLengthCm;
    for (double Offset = FMath::FloorToDouble(WindowStart / Cycle) * Cycle; Offset < WindowEnd; Offset += Cycle)
    {
        for (const FSite& Site : Sites)
        {
            const double S = Offset + Site.StationM * 100.0;
            if (S < WindowStart - 2500.0 || S > WindowEnd + 2500.0) continue;
            FTransform T;
            if (ComputePlacement(Site, Offset, Season, T)) OutByKind[Site.Kind].Add(T);
        }
        for (const FPoleLine& Line : PoleLines)
        {
            // The pole and three 12 m spans share a mesh. Anchor its central
            // conductor to the next pole even on the inside of a curve.
            constexpr double WireHeightCm = 780.0;
            constexpr double WireLengthCm = 1200.0;
            auto WireAnchor = [&](double Station)
            {
                FVector P = ApexPath::PointAt(Station, Line.LateralM * 100.0);
                P.Z = SceneryGroundZWorld(P, Station, Season) + WireHeightCm;
                return P;
            };
            FVector Anchor;
            bool bFirst = true;
            for (double M = Line.StartM; M <= Line.EndM + 1e-6; M += PoleSpacingM)
            {
                const double S = Offset + M * 100.0;
                if (S < WindowStart - 2500.0 || S > WindowEnd + 2500.0) continue;
                if (bFirst)
                {
                    Anchor = WireAnchor(S);
                    bFirst = false;
                }
                const FVector NextAnchor = WireAnchor(S + PoleSpacingM * 100.0);
                const FVector Span = NextAnchor - Anchor;
                const FQuat Rotation = Span.Rotation().Quaternion();
                const FVector Base = Anchor - Rotation.GetUpVector() * WireHeightCm;
                const FVector Scale(Span.Size() / WireLengthCm, 1.0, 1.0);
                OutByKind[UtilityPole].Emplace(Rotation, Base, Scale);
                Anchor = NextAnchor;
            }
        }
    }
}
} // namespace Landmarks

int32 ZoneForPoint(double SM, double LatM)
{
    const FBlend B = ComputeBlend(SM);
    const int32 Z = B.T < 0.5 ? B.A : B.B;
    if (ZoneDefs[Z].bLake && LatM > 15.0 && LakeSurfaceWeight(SM) > 0.02) return -1;
    return Z;
}

// Galvanised W-beam guardrail drawn straight from the same ApexPath rail
// segments used for collision. The cross-section follows the standard W
// profile (31-34 cm tall, 8 cm deep) with the two ridges facing the road.
void BuildRailGeometry(FStrip& Rail, double StartS, double EndS)
{
    // (o, z) in cm relative to the rail line and RailHeightCm; +o points away
    // from the road. Points run CCW around the closed profile.
    static const double ProfileO[] = {1.5, 0.0, -7.2, -8.0, -2.5, -8.0, -7.2, 0.0, 1.5};
    static const double ProfileZ[] = {17.0, 17.0, 11.0, 6.0, 0.0, -6.0, -11.0, -17.0, -17.0};
    constexpr int32 Cols = UE_ARRAY_COUNT(ProfileO);
    static const auto Arc = []
    {
        TStaticArray<double, Cols + 1> Distances;
        Distances[0] = 0.;
        for (int32 I = 0; I < Cols; ++I)
        {
            const int32 J = (I + 1) % Cols;
            const double Do = ProfileO[J] - ProfileO[I];
            const double Dz = ProfileZ[J] - ProfileZ[I];
            Distances[I+1] = Distances[I] + FMath::Sqrt(Do*Do + Dz*Dz);
        }
        return Distances;
    }();
    constexpr double TileCm = 110.0;
    ApexPath::VisitRailSegments(StartS, EndS, [&](const FApexRailSegment& R, double Offset)
    {
        const double WorldMid = 0.5 * (R.StartS + R.EndS) + Offset;
        if (WorldMid < StartS || WorldMid >= EndS) return;
        const double S0 = R.StartS + Offset;
        const double S1 = R.EndS + Offset;
        if (S1 - S0 < 1.0) return;
        const FApexRoadFrame F0 = ApexPath::FrameAt(S0);
        const FApexRoadFrame F1 = ApexPath::FrameAt(S1);
        const double Side = double(R.Side);
        FVector P0[Cols], P1[Cols];
        for (int32 I = 0; I < Cols; ++I)
        {
            const double Lat = Side * (ApexPath::RailLateralCm + ProfileO[I]);
            const double Z = ApexPath::RailHeightCm + ProfileZ[I];
            P0[I] = F0.Point(Lat, Z);
            P1[I] = F1.Point(Lat, Z);
        }
        const double Tone = 0.90 + 0.10 * VNoise(S0 * 0.004 + 3.1, Side * 7.0, SeedInt + 5501);
        const FLinearColor Col(float(Tone), float(Tone), float(Tone), 1.f);
        const double U0 = S0 / TileCm, U1 = S1 / TileCm;
        for (int32 I = 0; I < Cols; ++I)
        {
            const int32 J = (I + 1) % Cols;
            // Mirroring the W section across the road also reverses winding. Keep the
            // outward face, tangent handedness and normal map in agreement on grades.
            const FVector Along = ((P1[I]-P0[I]) + (P1[J]-P0[J])).GetSafeNormal();
            const FVector Across = (P0[J]-P0[I]) + (P1[J]-P1[I]);
            const FVector N = FVector::CrossProduct(Across, Along).GetSafeNormal() * Side;
            const double V0 = Arc[I] / TileCm, V1 = Arc[I+1] / TileCm;
            if (Side > 0.)
                Rail.AddQuadManual(P0[I], P0[J], P1[J], P1[I], N,
                    FVector2D(U0, V0), FVector2D(U0, V1), FVector2D(U1, V1), FVector2D(U1, V0), Col);
            else
                Rail.AddQuadManual(P0[I], P1[I], P1[J], P0[J], N,
                    FVector2D(U0, V0), FVector2D(U1, V0), FVector2D(U1, V1), FVector2D(U0, V1), Col);
            for (int32 K = 0; K < 4; ++K) Rail.Tangents.Emplace(Along, Side > 0.);
        }
    });
}

void BuildProps(double StartS, double EndS, int32 Season,
    const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Components, const TArray<FRoadRow>& Rows)
{
    FPropBatch Batches[PropSlot::Count];
    const int32 GroundSeason = ApexSeasons::Wrap(Season);
    // One XY projection and one clearance query per candidate. Reuse the hit for shoulder carving.
    auto Place = [GroundSeason](double S, double LatM, double Sink, FVector& P)
    {
        const double LatCm = LatM * 100.0;
        P = ApexPath::PointAt(S, LatCm);
        FApexRoadNearest Hit;
        const bool bHit = ApexPath::NearestRoad(P, S, Hit);
        if (Roadside::InClearing(bHit ? Hit.Station : S, bHit ? Hit.Lateral : LatCm)) return false;
        if (Landmarks::InClearing(bHit ? Hit.Station : S, bHit ? Hit.Lateral : LatCm)) return false;
        if (bHit && FMath::Abs(Hit.Station - S) > 2500.0 && Hit.Distance < 1200.0) return false;
        if (FMath::Abs(LatCm) <= NearRibbonRadiusCm)
        {
            P.Z = ApexPath::ElevationAt(S) + RelHeight(S * 0.01, LatCm * 0.01, GroundSeason) * 100.0;
            if (bHit) P.Z = CarveHeight(P.Z, Hit);
        }
        else P.Z = WorldTerrainHeight(P.X, P.Y, S, GroundSeason);
        P.Z -= Sink;
        return true;
    };
    // Height-only sampler (no clearing checks) for local terrain slope used to bed trees
    // into hillsides and skip near-vertical rock faces.
    auto TerrainH = [GroundSeason](double S, double LatM)
    {
        const double LatCm = LatM * 100.0;
        const FVector P = ApexPath::PointAt(S, LatCm);
        double Z;
        if (FMath::Abs(LatCm) <= NearRibbonRadiusCm)
        {
            FApexRoadNearest Hit;
            Z = ApexPath::ElevationAt(S) + RelHeight(S * 0.01, LatM, GroundSeason) * 100.0;
            if (ApexPath::NearestRoad(P, S, Hit)) Z = CarveHeight(Z, Hit);
        }
        else Z = WorldTerrainHeight(P.X, P.Y, S, GroundSeason);
        return Z;
    };
    auto SlopeAt = [&TerrainH](double S, double LatM)
    {
        const double H0 = TerrainH(S, LatM);
        const double HS = TerrainH(S + 250.0, LatM);
        const double HL = TerrainH(S, LatM + 2.5);
        return FMath::Sqrt(FMath::Square((HS - H0) / 250.0) + FMath::Square((HL - H0) / 250.0));
    };
    // Leave room for both the Fuji cone and the western summit around the
    // gantry bend. Nearer trees can still frame the foothills.
    const double CycleStart = StartS - ApexPath::NormalizeStation(StartS);
    const FVector Vistas[] = {ApexPath::CenterAt(CycleStart), ApexPath::CenterAt(CycleStart + 139000.),
        ApexPath::CenterAt(CycleStart + 57000.), ApexPath::CenterAt(CycleStart + 59000.),
        ApexPath::CenterAt(CycleStart + 61000.), ApexPath::CenterAt(CycleStart + 63000.),
        ApexPath::CenterAt(CycleStart + 64000.)};
    const auto MasksSummit = [&Vistas](const FVector& P, double WidthCm, double HeightCm)
    {
        for (int32 I = 0; I < UE_ARRAY_COUNT(Vistas); ++I)
        {
            const FVector D = P - Vistas[I];
            if (D.X < 0. || D.X > 37000. || D.Z + HeightCm < 165. + D.X * .086) continue;
            if (FMath::Abs(D.Y - .23 * D.X) < WidthCm + D.X * .115) return true;
            if (I == 2 && FMath::Abs(D.Y + .48 * D.X) < WidthCm + D.X * .14) return true;
        }
        return false;
    };
    // Beyond the shoulder strip steep terrain is drawn as 7m triangles.
    // Seat trunks on that surface, not on the unmeshed height function.
    const auto BedTrunk = [GroundSeason](FVector& P, double S, double Lat, double Scale)
    {
        if (FMath::Abs(Lat) > 15.5)
            P.Z = WorldTerrainTriangleZ(P, S, GroundSeason) - 72. * Scale;
        else
            P.Z -= 36. * Scale;
    };
    // Reserve the stone cut toe, and leave the near half of the ravine
    // clear of tall crowns. The opposite ridge keeps its forest canopy.
    const auto ClearBank = [](double SM, double Lat)
    {
        const double D = FMath::Abs(Lat);
        return (D < 15. && AkinaCutWeight(SM, Lat) > .12) ||
               (D < 55. && ApexAkinaFoliage::ValleyWindow(PositiveMod(SM, CycleLenM), Lat));
    };
    const int32 C0 = FMath::FloorToInt(StartS / PropChunkCm);
    const int32 C1 = FMath::FloorToInt((EndS - 0.5) / PropChunkCm);
    for (int32 Ci = C0; Ci <= C1; ++Ci)
    {
        const double BaseS = double(Ci) * PropChunkCm;
        // The final stretch returns to the valley before the garage.
        const FBlend BatchMix = ApexRegions::BlendAt(BaseS + PropChunkCm * .5);
        const double HalfWidth=BatchMix.HalfWidthCm();
        const int32 Region = BatchMix.T < .5 ? BatchMix.A : BatchMix.B;
        Season=Climate[Region];
        double Frac[3] = {};
        Frac[ZoneDefs[Region].Biome]=1.;
        // Broadleaf clusters and tall secondary canopy.
        {
            const int32 Count = Region==ApexRegions::Rainforest ? 91 : Region==ApexRegions::Akina ? 42 : 0;
            if (Count > 0)
            {
                FApexRng Rng(ApexHash(Ci, SeedInt, 4101));
                struct FCluster { double Station, LatM; };
                constexpr int32 ClusterCount = 6;
                FCluster Clusters[ClusterCount];
                for (int32 i = 0; i < ClusterCount; ++i)
                {
                    const double Cs = BaseS + Rng.Next() * PropChunkCm;
                    const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                    const double Cd = 16.0 + FMath::Pow(Rng.Next(), 1.55) * 115.0;
                    Clusters[i] = {Cs, Side * Cd};
                }
                for (int32 i = 0; i < Count; ++i)
                {
                    double Station, LatM;
                    if (Rng.Next() < 0.62)
                    {
                        const FCluster& Cl = Clusters[FMath::FloorToInt(Rng.Next() * ClusterCount) % ClusterCount];
                        Station = Cl.Station + (Rng.Next() + Rng.Next() - 1.0) * 1700.0;
                        LatM = Cl.LatM + (Rng.Next() + Rng.Next() - 1.0) * 12.0;
                    }
                    else
                    {
                        Station = BaseS + Rng.Next() * PropChunkCm;
                        const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                        LatM = Side * (11.5 + FMath::Pow(Rng.Next(), 1.3) * 158.0);
                    }
                    const double Scale = 0.70 + Rng.Next() * 0.46;
                    const double Rot = Rng.Next() * 2.0 * ApexPi;
                    const double ColPick = Rng.Next();
                    const double Jit = 0.86 + Rng.Next() * 0.26;
                    const double AD = FMath::Abs(LatM);
                    if (AD < 11.2 || AD > 184.0) continue;
                    const double SM = Station * 0.01;
                    const int32 Z = ZoneForPoint(SM, LatM);
                    if (Z < 0 || ZoneDefs[Z].Biome == 2) continue;
                    if (Z == ApexRegions::Akina && ClearBank(SM, LatM)) continue;
                    FVector P;
                    const double Slope = (FMath::Abs(LatM) <= 16.0) ? SlopeAt(Station, LatM) : 0.0;
                    if (Slope > 0.95) continue;
                    if (!Place(Station, LatM, (30.0 + 20.0 * FMath::Min(Slope, 0.95)) * Scale, P)) continue;
                    const FLook& C = LookAt(PaletteIndex(Z));
                    const bool bMapleZone = Z==ApexRegions::Akina;
                    if (bMapleZone) BedTrunk(P, Station, LatM, Scale);
                    if (bMapleZone && MasksSummit(P, 640. * Scale, 1150. * Scale)) continue;
                    const int32 Slot = Rng.Next() < (bMapleZone ? 0.74 : 0.) ? PropSlot::BroadleafB : PropSlot::Broadleaf;
                    const FLinearColor Col = Slot == PropSlot::BroadleafB
                        ? TintFromHue(ColPick < .36 ? Hex(0xff7953) : ColPick < .72 ? Hex(0xffddb0) : Hex(0xffb83f), Jit, .42)
                        : TintFromHue(ColPick < 0.19 ? C.LeafA : ColPick < 0.32 ? C.LeafB : C.LeafC, Jit);
                    Batches[Slot].Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P,
                        Z==ApexRegions::Rainforest ? FVector(Scale*1.46,Scale*1.46,Scale*1.76) :
                            FVector(Scale, Scale*(.92+Rng.Next()*.18),Scale)),
                        Z==ApexRegions::Rainforest ? FLinearColor(.49f,.92f,.54f)*float(Jit) : Col);
                }
            }
        }
        // Stagger trunks on the two verges. Aim the asymmetric overhang at
        // the lane using its imported local axis, independent of GLB swizzles.
        if (Region==ApexRegions::Akina)
        {
            using namespace ApexAkinaFoliage;
            const UStaticMesh* Overhang = Components[PropSlot::BlossomB]->GetStaticMesh();
            const double BranchYaw = Overhang ? Overhang->GetBounds().Origin.Rotation().Yaw : 0.;
            // Keep trunks on the level shoulder, outside the pass and lake rails.
            const double InnerTree = FMath::Max(HalfWidth * .01 + 2.6, ApexPath::RailLateralCm * .01 + .9);
            const auto CrownInClearing = [](double M, double LatM, double Radius)
            {
                for (const Landmarks::FSite& Site : Landmarks::Sites)
                {
                    if (FMath::Abs(M - Site.StationM) < Site.ClearAlongM * Site.Scale + Radius &&
                        FMath::Abs(LatM - Site.LateralM) < Site.ClearAcrossM * Site.Scale + Radius) return true;
                }
                return false;
            };
            const int32 LocalChunk = FMath::RoundToInt((BaseS - CycleStart) / PropChunkCm);
            FApexRng Rng(ApexHash(LocalChunk, SeedInt, 4301));
            for (int32 K = 0; K < 11; ++K)
            {
                for (int32 Side : {-1,1})
                {
                    const double S = BaseS + (K + .5 + .18 * Side + Rng.Range(-.14,.14)) * (PropChunkCm / 11.);
                    const double M = (S - CycleStart) * .01;
                    const EGrove Grove = GroveAt(M);
                    // End the arch before the blue panel, opening the left
                    // side first and the right as the bend unwinds.
                    if ((M >= 610. && M < 663.) || (Grove == EGrove::Right && Side < 0) ||
                        (Grove == EGrove::Left && Side > 0)) continue;
                    const bool bOpening = Grove == EGrove::Left || Grove == EGrove::Right;
                    const bool bArcade = Grove == EGrove::Arcade;
                    const bool bCherry = Grove != EGrove::Maple;
                    if (!bCherry && (Rng.Next() > .17 || Side > 0)) continue;
                    const bool bVillage = bOpening && M >= 550. && M < 690.;
                    const double LatM = Side * (!bCherry ? Rng.Range(9.4,12.4) : bVillage ? Rng.Range(12.4,14.5)
                        : InnerTree + (bArcade ? Rng.Range(.0,.65) : Rng.Range(.15,1.05)));
                    const double Height = bArcade ? Rng.Range(1.04,1.22) : Rng.Range(bCherry && !bOpening ? .94 : .84,1.1);
                    const double Spread = bArcade ? Rng.Range(1.06,1.20) : Height;
                    FVector P;
                    if (!Place(S, LatM, 69. * Height, P) || MasksSummit(P, 740.*Spread, 1080.*Height)) continue;
                    // Place checks the trunk. Reserve space for the crown next to
                    // buildings, the torii and the hairpin mirrors as well.
                    if (bCherry && CrownInClearing(M, LatM, 5.5 * Spread)) continue;
                    const bool bArch = bCherry && !bOpening && Rng.Next() < (bArcade ? .84 : .48);
                    const int32 Slot = bArch ? PropSlot::BlossomB : bCherry ? PropSlot::Blossom : PropSlot::BroadleafB;
                    const double Yaw = bArch ? ApexPath::HeadingDeg(S) - Side * 90. - BranchYaw + Rng.Range(-15.,15.) : Rng.Next() * 360.;
                    const FLinearColor Hue = bCherry
                        ? LerpColor(Hex(0xffbad0), Hex(0xfff7f4), Rng.Next())
                        : LerpColor(Hex(0xff6437), Hex(0xffc967), Rng.Next());
                    Batches[Slot].Add(FTransform(FRotator(0.,Yaw,0.), P, FVector(Spread,Spread,Height)),
                        TintFromHue(Hue, bCherry ? Rng.Range(1.53,1.93) : Rng.Range(.95,1.19), bCherry ? .40 : .55));
                }
            }
            // Windrows in the paved margin, outside the painted line. Interpolate
            // the same A-C diagonal as the road to avoid floating on hill crests.
            FApexRng Litter(ApexHash(LocalChunk, SeedInt, 4302));
            const bool bWoodedPass = LocalChunk >= 9;
            const int32 LitterPatches = bWoodedPass ? 14 : 25;
            for (int32 Patch = 0; Patch < LitterPatches; ++Patch)
            {
                const double Anchor = BaseS + Litter.Range(180., PropChunkCm - 180.);
                const EGrove Grove = GroveAt((Anchor - CycleStart) * .01);
                const bool bPink = Grove != EGrove::Maple && Litter.Next() < .89;
                const bool bLeft = bPink && (Grove == EGrove::Left || Grove == EGrove::Right)
                    ? Grove == EGrove::Left : Litter.Next() < .5;
                const double Band = HalfWidth*(160./580.);
                const double Inner = bLeft ? -HalfWidth : HalfWidth-Band;
                const double Margin = HalfWidth-Litter.Range(4.,Band*.76);
                const int32 Count = bPink ? 12 : 6;
                for (int32 I = 0; I < Count; ++I)
                {
                    const double S = Anchor + Litter.Range(-175.,175.);
                    const double Lat = (bLeft ? -1. : 1.) * FMath::Clamp(Margin + Litter.Range(-18.,18.), HalfWidth-Band+2., HalfWidth-2.);
                    const int32 R = Algo::UpperBoundBy(Rows, S, &FRoadRow::Station);
                    const FRoadRow& A = Rows[R - 1];
                    const FRoadRow& B = Rows[R];
                    const double U = (S - A.Station) / (B.Station - A.Station);
                    const double V = (Lat - Inner) / Band;
                    const FVector P0 = A.Frame.Point(Inner);
                    const FVector P1 = B.Frame.Point(Inner + Band);
                    const FVector Right = U >= V ? B.Frame.Right : A.Frame.Right;
                    const FVector P = FMath::Lerp(P0, P1, U) + Right * ((V-U) * Band);
                    const FVector N = FVector::CrossProduct(P1-P0, Right).GetSafeNormal();
                    const FQuat Q = FQuat::FindBetweenNormals(FVector::UpVector,N)
                        * FQuat(FVector::UpVector, Litter.Next() * 2. * ApexPi);
                    const double Size = bPink ? Litter.Range(.29,.53) : Litter.Range(.43,.78);
                    const FLinearColor Tint = bPink ? LerpColor(Hex(0xff9db6),Hex(0xffeee9),Litter.Next())
                        : LerpColor(Hex(0x9d3916),Hex(0xe8a03a),Litter.Next());
                    Batches[bPink ? PropSlot::FallenPetal : PropSlot::FallenLeaf].Add(
                        FTransform(Q, P + N * Litter.Range(.65,.95), FVector(Size,Size,Size*.48)), Tint);
                }
            }
            // Low white daisies sit among golden, taller grass heads in loose
            // groups. Keep their deepest roots beyond the drivable asphalt.
            FApexRng Meadow(ApexHash(LocalChunk, SeedInt, 4303));
            const int32 MeadowPatches = bWoodedPass ? 14 : 28;
            for (int32 Patch = 0; Patch < MeadowPatches; ++Patch)
            {
                const double Anchor = BaseS + Meadow.Range(145., PropChunkCm - 145.);
                const double Side = Meadow.Next() < .5 ? -1. : 1.;
                const double Depth = HalfWidth*.01+Meadow.Range(.60,2.85);
                const bool bFlowers = Meadow.Next() < .48;
                for (int32 I = 0; I < 4; ++I)
                {
                    const double S = Anchor + Meadow.Range(-135.,135.);
                    const double Lat = Side * (Depth + Meadow.Range(-.27,.42));
                    FVector P;
                    if (!Place(S, Lat, 4., P)) continue;
                    const bool bWhite = bFlowers && I < 3;
                    const double Width = Meadow.Range(.46,.78);
                    const double H = bWhite ? Meadow.Range(.48,.79) : Meadow.Range(.63,1.18);
                    const FLinearColor Tint = bWhite ? FLinearColor(1.10f,1.15f,1.31f) : FLinearColor(1.57f,1.03f,.52f);
                    Batches[bWhite ? PropSlot::Flower : PropSlot::GrassB].Add(
                        FTransform(FRotator(0.,Meadow.Next()*360.,0.), P, FVector(Width,Width,H)), Tint);
                }
            }
        }
        // Each species owns its seed. Draw placement first, then its appearance in the original order.
        auto Scatter = [&](int32 Count, int32 Seed, double MinLat, double Power, double Spread, auto Generate)
        {
            FApexRng Rng(ApexHash(Ci, SeedInt, Seed));
            for (int32 I = 0; I < Count; ++I)
            {
                const double Station = BaseS + Rng.Next() * PropChunkCm;
                const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                const double LatM = Side * (MinLat + FMath::Pow(Rng.Next(), Power) * Spread);
                Generate(Rng, Station, LatM);
            }
        };
        // Break up the bare valley floor behind the first row. Keep a low
        // understory inside the view cones rather than a clear-cut swath.
        if (Region == ApexRegions::Akina && BaseS - CycleStart < 82500.)
        {
            Scatter(36,4304,13.8,1.25,34.,[&](FApexRng& Rng,double S,double Lat)
            {
                if (ClearBank(S*.01, Lat)) return;
                FVector P;
                if (!Place(S,Lat,4.,P)) return;
                BedTrunk(P,S,Lat,.65);
                const double Scale = Rng.Range(.70,1.12);
                const double Yaw = Rng.Next() * 360.;
                if (Rng.Next() < .28 || MasksSummit(P,690.*Scale,1180.*Scale))
                {
                    Batches[PropSlot::Bush].Add(FTransform(FRotator(0.,Yaw,0.),P,FVector(2.4*Scale,2.*Scale,1.22*Scale)),
                        FLinearColor(.94f,.94f,.67f));
                    return;
                }
                P.Z -= 24. * Scale;
                const bool bMaple = Rng.Next() < .48;
                Batches[bMaple ? PropSlot::BroadleafB : PropSlot::Broadleaf].Add(
                    FTransform(FRotator(0.,Yaw,0.),P,FVector(Scale)),
                    bMaple ? FLinearColor(1.23f,.82f,.46f) : FLinearColor(.80f,1.02f,.65f));
            });
        }
        if (Region!=ApexRegions::Rainforest)
        {
            FApexRng Verge(ApexHash(Ci,SeedInt,4316));
            const int32 TuftCount=Region==ApexRegions::Akina?96:(Region==ApexRegions::Snow?35:16);
            for(int32 I=0; I<TuftCount; ++I)
            {
                const double St=BaseS+Verge.Next()*PropChunkCm;
                const double L=(Verge.Next()<.5?-1.:1.)*(ApexRegions::HalfWidthCm(St)+Verge.Range(18.,278.));
                const double H=Verge.Range(.42,1.35);
                const FVector P=ApexPath::FrameAt(St).Point(L,-5.8);
                const auto Tint=Region==ApexRegions::Akina ? FLinearColor(.98f,1.08f,.54f) :
                    Region==ApexRegions::Snow ? FLinearColor(.81f,.89f,.97f) : FLinearColor(1.42f,.93f,.34f);
                Batches[I%2?PropSlot::Grass:PropSlot::GrassB].Add(
                    FTransform(FRotator(0.,Verge.Range(0.,360.),0.),P,FVector(H,H,H*1.08)),Tint);
            }
        }
        // Root flares, large overlapping leaves and a continuous tree line.
        // Placement shares the bridge/landmark exclusion and nearest-branch test.
        if (Region==ApexRegions::Rainforest)
        {
            Scatter(38,4901,11.4,1.7,29.,[&](FApexRng& Rng,double S,double Lat)
            {
                // Break up the canopy with younger trees beneath the tallest crowns.
                const double H=Rng.Range(.78,1.74);
                FVector P;
                if (!Place(S,Lat,42.*H,P)) return;
                const double Yaw=Rng.Next()*360.;
                const double Height=H*Rng.Range(1.04,1.65);
                const FRotator Lean(Rng.Range(-5.,5.),Yaw,Rng.Range(-5.,5.));
                Batches[PropSlot::Broadleaf].Add(FTransform(Lean,P,FVector(1.05*H,1.05*H,Height)),
                    FLinearColor(.43f,.88f,.52f)*float(Rng.Range(.84,1.22)));
                if (FMath::Abs(Lat)<19. && Rng.Next()<.57)
                {
                    P.Z+=22.*H;
                    Batches[PropSlot::Roots].Add(FTransform(FRotator(0,Yaw,0),P,FVector(H,H,.74*H)),FLinearColor(.63f,.65f,.52f));
                }
            });
            // Interrupted reed beds follow the inner banks, with gaps to see the water.
            FApexRng Reeds(ApexHash(Ci,SeedInt,4947));
            for (int32 Group=0;Group<30;++Group)
            {
                const double Center=BaseS+Reeds.Range(85.,PropChunkCm-85.);
                const double Side=Reeds.Next()<.5 ? -1. : 1.;
                const auto Channel=ApexWetland::Sample(Center,Side);
                if (Channel.Max-Channel.Min<160.) continue;
                const double Bank=Side>0. ? Channel.Min : Channel.Max;
                for (int32 J=0;J<5;++J)
                {
                    const double S=Center+Reeds.Range(-80.,80.);
                    const FVector P=ApexPath::FrameAt(S).Point(Bank+Reeds.Range(-36.,36.),-7.);
                    const double H=Reeds.Range(1.1,2.1);
                    Batches[J%2 ? PropSlot::Grass : PropSlot::GrassB].Add(
                        FTransform(FRotator(0.,Reeds.Range(0.,360.),Side*7.),P,FVector(.94,.94,H*1.48)),
                        FLinearColor(.56f,.74f,.35f)*float(Reeds.Range(.72,1.2)));
                }
            }
            // Sparse irregular clumps push out through the soft road edge.
            // Anchor them to the actual driving plane, not the lower shoulder.
            FApexRng Tufts(ApexHash(Ci, SeedInt, 4945));
            for(int32 Clump=0; Clump<8; ++Clump)
            {
                const double Center=BaseS + Tufts.Range(250.,PropChunkCm-250.);
                const double Side=Tufts.Next()<.5 ? -1. : 1.;
                const double EdgeCm=ApexRegions::HalfWidthCm(Center)+Tufts.Range(-37.,17.);
                const int32 Num=2+int32(Tufts.Next()*5.);
                for(int32 J=0; J<Num; ++J)
                {
                    const double St=Center+Tufts.Range(-156.,156.);
                    const double L=Side*(EdgeCm+Tufts.Range(-28.,54.));
                    const double H=Tufts.Range(.56,1.24)*FMath::Clamp((FMath::Abs(L)-ApexRegions::HalfWidthCm(St)+55.)/70.,.51,1.);
                    const FVector P=ApexPath::FrameAt(St).Point(L,-2.8);
                    Batches[J%2?PropSlot::GrassB:PropSlot::Grass].Add(
                        FTransform(FRotator(0.,Tufts.Range(0.,360.),-Side*10.),P,FVector(H,H,H*1.22)),
                        FLinearColor(.53f,.81f,.32f)*float(Tufts.Range(.8,1.23)));
                }
            }
            // Fill the newly exposed inner shoulder, keeping the ferns out of the lane.
            for(int32 I=0; I<106; ++I)
            {
                const double St=BaseS + Tufts.Next()*PropChunkCm;
                const double L=(Tufts.Next()<.5 ? -1.:1.)*(ApexRegions::HalfWidthCm(St)+Tufts.Range(17.,205.));
                const double H=Tufts.Range(.61,1.52);
                Batches[I%2?PropSlot::Grass:PropSlot::GrassB].Add(
                    FTransform(FRotator(0.,Tufts.Range(0.,360.),0.),ApexPath::FrameAt(St).Point(L,-6.8),FVector(H,H,H*1.14)),
                    FLinearColor(.41f,.75f,.33f)*float(Tufts.Range(.70,1.28)));
            }
            Scatter(132,4902,7.45,1.62,14.,[&](FApexRng& Rng,double S,double Lat)
            {
                const double H=FMath::Min((FMath::Abs(Lat)-6.5)*.84,Rng.Range(.76,3.35));
                FVector P;
                if(!Place(S,Lat,9.*H,P)) return;
                const int32 Kind=Rng.Next()<.58 ? PropSlot::Anthurium : PropSlot::Calathea;
                Batches[Kind].Add(FTransform(FRotator(0,Rng.Next()*360.,0),P,FVector(H)),
                    FLinearColor(.58f,.91f,.62f)*float(Rng.Range(.8,1.22)));
            });
        }
        if (Region==ApexRegions::Akina || Region==ApexRegions::Desert)
        {
            const bool bRockWall=Region==ApexRegions::Akina;
            Scatter(bRockWall ? 10 : 22,4903,14.,1.4, bRockWall ? 24. : 78.,[&](FApexRng& Rng,double S,double Lat)
            {
                // Embed rock only in established cuts, behind the stone toe.
                if (bRockWall && (AkinaCutWeight(S*.01,Lat)<.78 || FMath::Abs(Lat)<18.)) return;
                const double H=bRockWall ? Rng.Range(6.,12.) : Rng.Range(1.1,6.);
                FVector P;
                if(!Place(S,Lat,H*(bRockWall?54.:32.),P)) return;
                if (bRockWall)
                {
                    P.Z = WorldTerrainTriangleZ(P, S, GroundSeason) - H*54.;
                    if (MasksSummit(P, H*88., H*120.)) return;
                }
                FApexRoadNearest Near;
                if(ApexPath::NearestRoad(P,S,Near) && Near.Distance<820.+H*86.) return;
                const double Yaw=ApexPath::HeadingDeg(S)+Rng.Range(-15.,15.)+(bRockWall?(Lat<0.?180.:0.):Rng.Next()*360.);
                Batches[bRockWall ? PropSlot::RockFace : PropSlot::Outcrop].Add(
                    FTransform(FRotator(0,Yaw,0),P,FVector(H)),bRockWall ? FLinearColor(.78f,.81f,.77f) : FLinearColor(1.f,.61f,.32f));
            });
        }
        // Mountain conifers.
        Scatter(FMath::RoundToInt(Frac[1] * (Region==ApexRegions::Snow ? 74. : 46.)), 4102, 10.2, 1.45, 148.0,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                const double Scale = 0.78 + Rng.Next() * 0.44;
                const double Sy = Scale * (0.95 + Rng.Next() * 0.09);
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double ColPick = Rng.Next();
                const double Jit = 0.85 + Rng.Next() * 0.26;
                const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                if (Z < 0 || ZoneDefs[Z].Biome != 1) return;
                if (Z==ApexRegions::Akina && ClearBank(Station*.01,LatM)) return;
                const double Slope = (FMath::Abs(LatM) <= 16.0) ? SlopeAt(Station, LatM) : 0.0;
                if (Slope > 1.00) return;
                FVector P;
                if (!Place(Station, LatM, (40.0 + 22.0 * FMath::Min(Slope, 1.0)) * Scale, P)) return;
                if (Z == ApexRegions::Akina)
                {
                    // Narrow dark cedar silhouettes read behind wider maple crowns.
                    const double H = Scale * FMath::Lerp(1.0,1.65,SmoothStep(13.,38.,FMath::Abs(LatM)));
                    BedTrunk(P, Station, LatM, Scale);
                    if (MasksSummit(P, 415.*Scale, 1200.*H)) return;
                    Batches[PropSlot::Conifer].Add(FTransform(FRotator(0.,FMath::RadiansToDegrees(Rot),0.),
                        P,FVector(Scale,Sy,H)), FLinearColor(.53f,.79f,.71f) * float(Jit));
                    return;
                }
                const FLook& C = LookAt(PaletteIndex(Z));
                const FLinearColor Col = TintFromHue(ColPick < 0.48 ? C.ConiferA : ColPick < 0.80 ? C.ConiferB : C.ConiferC, Jit);
                const int32 Slot = Rng.Next() < 0.55 ? PropSlot::Conifer : PropSlot::ConiferB;
                Batches[Slot].Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Sy, Scale)), Col);
            });
        // Desert cacti.
        Scatter(FMath::RoundToInt(Frac[2] * 14.0), 4103, 11.5, 1.35, 128.0,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                const double Scale = 2.4 + Rng.Next() * 3.0;
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double Jit = 0.86 + Rng.Next() * 0.26;
                const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                if (Z < 0 || ZoneDefs[Z].Biome != 2) return;
                FVector P;
                if (!Place(Station, LatM, 4.0, P)) return;
                const FLook& C = LookAt(PaletteIndex(Z));
                Batches[PropSlot::Cactus].Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Scale * (0.9 + Rng.Next() * 0.3), Scale)), TintFromHue(C.Cactus, Jit, 0.45));
            });
        // Boulders on mountains and deserts.
        Scatter(FMath::RoundToInt(Frac[1] * 12.0 + Frac[2] * 14.0), 4104, 10.5, 1.2, 225.0,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                const int32 Slot = Rng.Next() < 0.5 ? PropSlot::Rock : PropSlot::RockB;
                const double Big = Rng.Next() > 0.88 ? 1.7 : 1.0;
                const double BaseRaw = (0.42 + Rng.Next() * 1.25) * Big;
                const double Base = BaseRaw * (Slot == PropSlot::Rock ? 1.0 : 3.8);
                const double Sx = Base * (0.85 + Rng.Next() * 0.4);
                const double Sy = Base * (0.7 + Rng.Next() * 0.45);
                const double Sz = Base * (0.85 + Rng.Next() * 0.4);
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double Jit = 0.82 + Rng.Next() * 0.3;
                const double TiltX = Rng.Range(-12.0, 12.0);
                const double TiltZ = Rng.Range(-12.0, 12.0);
                const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                if (Z < 0) return;
                if (Z==ApexRegions::Akina && ClearBank(Station*.01,LatM)) return;
                FVector P;
                if (!Place(Station, LatM, (Slot == PropSlot::Rock ? 15.0 : 5.0) * Base, P)) return;
                if (Z==ApexRegions::Akina && FMath::Abs(LatM)>15.5)
                    P.Z=WorldTerrainTriangleZ(P,Station,GroundSeason)-(Slot==PropSlot::Rock ? 15. : 5.)*Base;
                const FLook& C = LookAt(PaletteIndex(Z));
                Batches[Slot].Add(FTransform(FRotator(TiltX, FMath::RadiansToDegrees(Rot), TiltZ), P, FVector(Sx, Sy, Sz)), TintFromHue(C.Rock, Jit, 0.55));
            });
        // Bushes.
        Scatter(FMath::RoundToInt(Frac[0] * 32.0 + Frac[1] * 17.0 + Frac[2] * 18.0), 4105, 9.0, 1.32, 112.0,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                const double Scale = 0.70 + Rng.Next() * 0.95;
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double ColPick = Rng.Next();
                const double Jit = 0.86 + Rng.Next() * 0.26;
                const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                if (Z < 0) return;
                FVector P;
                if (!Place(Station, LatM, 8.0 * Scale, P)) return;
                const FLook& C = LookAt(PaletteIndex(Z));
                const FLinearColor Col = TintFromHue(ColPick < 0.5 ? C.Bush : ColPick < 0.78 ? C.LeafC : C.ConiferB, Jit);
                Batches[PropSlot::Bush].Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale * (0.9 + Rng.Next() * 0.3), Scale, Scale * (0.9 + Rng.Next() * 0.3))), Col);
            });
        // Grass tufts and flowers.
        Scatter(FMath::RoundToInt(Frac[0] * 300.0 + Frac[1] * 140.0 + Frac[2] * 34.0), 4106, 7.05, 2.2, 32.0,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double ColPick = Rng.Next();
                const double SubPick = Rng.Next();
                const double Jit = 0.86 + Rng.Next() * 0.28;
                const double SM = Station * 0.01;
                const int32 Z = ZoneForPoint(SM, LatM);
                if (Z < 0) return;
                const FZoneDef& Def = ZoneDefs[Z];
                double FlowerChance = 0.04;
                if (Def.Biome == 0) FlowerChance = Season == 0 ? (Def.bLake ? 0.16 : 0.12) : Season == 1 ? 0.14 : 0.20;
                else if (Def.Biome == 1) FlowerChance = 0.26;
                else if (Def.Biome == 2) FlowerChance = 0.05;
                const FLook& C = LookAt(PaletteIndex(Z));
                const bool bFlower = Season != ApexSeasons::Winter && ColPick < FlowerChance;
                const int32 Slot = bFlower ? (SubPick < 0.55 ? PropSlot::Flower : PropSlot::FlowerB)
                                           : (SubPick < 0.38 ? PropSlot::GrassB : PropSlot::Grass);
                const double Scale = Slot == PropSlot::Flower ? 0.55 + Rng.Next() * 0.55
                                   : Slot == PropSlot::FlowerB ? 0.80 + Rng.Next() * 0.65
                                   : Slot == PropSlot::GrassB ? 0.85 + Rng.Next() * 0.65
                                   : 0.55 + Rng.Next() * 0.55;
                FVector P;
                if (!Place(Station, LatM, 4.0 * Scale, P)) return;
                const FLinearColor Col = TintFromHue(bFlower ? (SubPick < 0.55 ? C.FlowerA : C.FlowerB)
                    : LerpColor(C.Grass, SubPick < 0.5 ? C.GroundB : C.GroundC, 0.5), Jit, bFlower ? 0.64 : 0.62);
                const FTransform Xf(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Scale * (0.85 + Rng.Next() * 0.35), Scale));
                Batches[Slot].Add(Xf, Col);
            });
        // Woodland ferns and lakeside / mountain tall grass & reeds.
        // Extra dense near-road verge band of grass tufts and wildflowers for a lush road edge.
        Scatter(FMath::RoundToInt(Frac[0] * 125.0 + Frac[1] * 78.0 + Frac[2] * 15.0), 4107, 7.0, 1.35, 12.5,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double ColPick = Rng.Next();
                const double SubPick = Rng.Next();
                const double Jit = 0.86 + Rng.Next() * 0.28;
                const double SM = Station * 0.01;
                const int32 Z = ZoneForPoint(SM, LatM);
                if (Z < 0) return;
                const FZoneDef& Def = ZoneDefs[Z];
                const FLook& C = LookAt(PaletteIndex(Z));
                double FlowerChance = Def.Biome == 1 ? 0.30 : Def.Biome == 2 ? 0.04 : (Season == 3 ? 0.0 : 0.24);
                const bool bFlower = Season != ApexSeasons::Winter && ColPick < FlowerChance;
                const int32 Slot = bFlower ? (SubPick < 0.55 ? PropSlot::Flower : PropSlot::FlowerB)
                                           : (SubPick < 0.42 ? PropSlot::GrassB : PropSlot::Grass);
                const double Scale = Slot == PropSlot::Flower ? 0.60 + Rng.Next() * 0.58
                                   : Slot == PropSlot::FlowerB ? 0.85 + Rng.Next() * 0.70
                                   : Slot == PropSlot::GrassB ? 0.95 + Rng.Next() * 0.70
                                   : 0.62 + Rng.Next() * 0.60;
                FVector P;
                if (!Place(Station, LatM, 4.5 * Scale, P)) return;
                const FLinearColor Col = TintFromHue(bFlower ? (SubPick < 0.55 ? C.FlowerA : C.FlowerB)
                    : LerpColor(C.Grass, SubPick < 0.5 ? C.GroundB : C.GroundC, 0.5), Jit, bFlower ? 0.64 : 0.62);
                Batches[Slot].Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P,
                    FVector(Scale, Scale * (0.85 + Rng.Next() * 0.35), Scale)), Col);
            });
        Scatter(FMath::RoundToInt(Frac[1] * 20.0 + Frac[0] * 7.0), 4110, 8.6, 1.55, 44.0,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                const double Scale = 1.00 + Rng.Next() * 1.15;
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double ColPick = Rng.Next();
                const double Jit = 0.84 + Rng.Next() * 0.30;
                const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                if (Z < 0 || ZoneDefs[Z].Biome == 2) return;
                FVector P;
                if (!Place(Station, LatM, 1.2 * Scale, P)) return;
                const FLook& C = LookAt(PaletteIndex(Z));
                const FLinearColor Col = TintFromHue(ColPick < 0.6 ? C.LeafC : C.Bush, Jit);
                Batches[PropSlot::Fern].Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Scale, Scale)), Col);
            });
        Scatter(FMath::RoundToInt(Frac[0] * 58.0 + Frac[1] * 45.0 + Frac[2] * 16.0), 4111, 7.8, 1.85, 42.0,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                const double Scale = 0.95 + Rng.Next() * 0.75;
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double ColPick = Rng.Next();
                const double Jit = 0.84 + Rng.Next() * 0.30;
                const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                if (Z < 0) return;
                FVector P;
                if (!Place(Station, LatM, 4.0 * Scale, P)) return;
                const FLook& C = LookAt(PaletteIndex(Z));
                const FLinearColor Col = TintFromHue(ColPick < 0.5 ? C.Grass : LerpColor(C.GroundB, C.GroundC, 0.5), Jit, 0.6);
                Batches[PropSlot::GrassB].Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Scale * (0.9 + Rng.Next() * 0.35), Scale)), Col);
            });
        // Dense reed belts along the lake shore inside the spring lakeside zone.
        Scatter(FMath::RoundToInt(Frac[0] * 34.0), 4112, 13.0, 1.2, 16.0,
            [&](FApexRng& Rng, double Station, double LatM)
            {
                if (LatM < 13.0 || LatM > 30.0) return;
                const double SM = Station * 0.01;
                const int32 Z = ZoneForPoint(SM, LatM);
                if (Z < 0 || !ZoneDefs[Z].bLake) return;
                const double Scale = 2.2 + Rng.Next() * 1.4;
                const double Rot = Rng.Next() * 2.0 * ApexPi;
                const double Jit = 0.88 + Rng.Next() * 0.24;
                FVector P;
                if (!Place(Station, LatM, 4.0 * Scale, P)) return;
                const FLook& C = LookAt(PaletteIndex(Z));
                const FLinearColor Col = TintFromHue(LerpColor(C.Grass, C.GroundB, 0.35), Jit, 0.55);
                Batches[PropSlot::GrassB].Add(FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P,
                    FVector(Scale, Scale * (0.9 + Rng.Next() * 0.3), Scale)), Col);
            });
    }

    // Roadside delineator posts.
    for (double S = FMath::CeilToDouble(StartS / 2000.0) * 2000.0; S < EndS; S += 2000.0)
    {
        const double Yaw = ApexPath::HeadingDeg(S);
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            const double LatM = double(Side) * (ApexRegions::HalfWidthCm(S)*.01+.64);
            const FVector BaseP = ApexPath::PointAt(S, LatM * 100.0);
            const FVector P(BaseP.X, BaseP.Y, CarvedTerrainZ(S, LatM, Season) + 40.0);
            Batches[PropSlot::Decor].Add(FTransform(FRotator(0.0, Yaw, 0.0), P, FVector(0.10, 0.10, 0.80)), Hex(0xf0ede2));
        }
    }

    // Guardrails: rendered from the same base-cycle rail segment list that
    // AApexRoad::GetRailSegments exposes for collision. The W-beam strip is
    // built into the procedural rail section; posts are instanced here.
    ApexPath::VisitRailSegments(StartS, EndS, [&](const FApexRailSegment& Rail, double Offset)
    {
        const double WorldMid = 0.5 * (Rail.StartS + Rail.EndS) + Offset;
        if (WorldMid < StartS || WorldMid >= EndS) return;
        const double S0 = Rail.StartS + Offset;
        if (Rail.EndS - Rail.StartS < 1.0) return;
        // The galvanised I-post stands just behind the rail line, sunk 22 cm
        // into the shoulder so slopes never expose a gap under the beam.
        const FVector PostXY = ApexPath::PointAt(S0, double(Rail.Side) * (ApexPath::RailLateralCm + 3.0));
        const FVector PostP(PostXY.X, PostXY.Y, ApexPath::ElevationAt(S0) - 22.0);
        Batches[PropSlot::RailPost].Add(FTransform(FRotator(0.0, ApexPath::HeadingDeg(S0), 0.0), PostP, FVector(1.0, 1.0, 1.06)), Hex(0xffffff));
    });

    // The torii and rock arch are authored locations. Avoid generic colour
    // gates at kilometre marks that no longer correspond to a region.
    for (int32 Slot = 0; Slot < PropSlot::Count; ++Slot) Batches[Slot].Apply(Components[Slot]);
}

} // namespace

/* ================================================================== */
/*  AApexRoad                                                          */
/* ================================================================== */

AApexRoad::AApexRoad()
{
    PrimaryActorTick.bCanEverTick = false;
    Horizon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PhotographicHorizon"));
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Origin"));

    Horizon->SetupAttachment(RootComponent);
    Horizon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Horizon->SetCastShadow(false);
    Horizon->SetVisibleInRayTracing(false);
    Horizon->SetRelativeScale3D(FVector(8000));
    Surface = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("RoadAndTerrain"));
    Surface->SetupAttachment(RootComponent);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Surface->SetMobility(EComponentMobility::Movable);

    Water = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("LakeWater"));
    Water->SetupAttachment(RootComponent);
    Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Water->SetMobility(EComponentMobility::Movable);
    Water->SetCastShadow(false);

    Chapels = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Chapels"));
    Chapels->SetupAttachment(RootComponent);
    Chapels->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Chapels->SetMobility(EComponentMobility::Movable);
    Chapels->SetCastShadow(true);
    Chapels->SetCullDistances(150000, 200000);

    for (const FPropDefinition& Def : PropDefinitions)
    {
        auto* C = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Def.ComponentName);
        PropTemplates.Add(C);
        C->SetupAttachment(RootComponent);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetMobility(EComponentMobility::Movable);
    }

    Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
    Sun->SetupAttachment(RootComponent);
    Sun->SetRelativeRotation(FRotator(-38.0f, -55.0f, 0.0f));
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetIntensity(3.2f);
    Sun->SetLightColor(FLinearColor(1.f, .91f, .77f));
    Sun->SetAtmosphereSunLight(true);
    Sun->SetLightSourceAngle(.72f);
    Sun->SetShadowBias(.34f);
    Sun->SetShadowSlopeBias(.42f);
    Sun->ContactShadowLengthInWS=true;
    Sun->ContactShadowLength=14.f;
    Sun->ContactShadowNonCastingIntensity=.45f;

    // Cool night fill for the manual time-of-day slider; stays off (intensity 0) at all other times.
    Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
    Moon->SetupAttachment(RootComponent);
    Moon->SetMobility(EComponentMobility::Movable);
    Moon->SetIntensity(0.0f);
    Moon->SetLightColor(FLinearColor(0.55f, 0.68f, 0.95f));
    Moon->SetAtmosphereSunLight(false);
    Moon->SetCastShadows(false);
    Moon->SetVisibility(false);
    Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
    Atmosphere->SetupAttachment(RootComponent);

    SkyLightComp = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
    SkyLightComp->SetupAttachment(RootComponent);
    SkyLightComp->SetMobility(EComponentMobility::Movable);
    SkyLightComp->SetRealTimeCapture(true);
    SkyLightComp->SetIntensity(1.15f);

    Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("DistanceHaze"));
    Fog->SetupAttachment(RootComponent);
    Fog->SetFogDensity(0.0042f);
    Fog->SetFogHeightFalloff(0.15f);
    Fog->SetStartDistance(1800.f);
    Fog->SetFogMaxOpacity(.84f);
    Fog->SetDirectionalInscatteringExponent(8.f);
    Fog->SetDirectionalInscatteringStartDistance(6000.f);
    Fog->SetVolumetricFog(true);
    Fog->SetVolumetricFogScatteringDistribution(0.53f);
    Fog->SetVolumetricFogExtinctionScale(1.5f);
    Fog->SetVolumetricFogAlbedo(FColor(236, 236, 236));
    Fog->SetVolumetricFogDistance(15000.f);

    PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("SceneryPostProcess"));
    PostProcess->SetupAttachment(RootComponent);
    PostProcess->bUnbound = true;
    PostProcess->BlendWeight = 1.f;

    Cloud = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("VolumetricClouds"));
    Cloud->SetupAttachment(RootComponent);
}

FVector AApexRoad::RoadPointAt(double S, double Lat)
{
    return ApexPath::PointAt(S, Lat);
}

double AApexRoad::StationAt(FVector World, double HintS)
{
    return ApexPath::StationAt(World, HintS);
}

double AApexRoad::NearestStation(FVector World, double HintS)
{
    FApexRoadNearest Hit;
    if (ApexPath::NearestRoad(World, HintS, Hit)) return Hit.Station;
    return ApexPath::StationAt(World, HintS);
}

double AApexRoad::HeadingAt(double S)
{
    return ApexPath::HeadingDeg(S);
}

double AApexRoad::CurvatureAt(double S)
{
    return ApexPath::Curvature(S);
}

double AApexRoad::GroundAt(double S, double Lat, int32 InSeason)
{
    const int32 Sea = ApexSeasons::Wrap(InSeason);
    if (FMath::Abs(Lat) <= 150.) return ApexPath::ElevationAt(S);
    const double LatM = Lat * 0.01;
    if (FMath::Abs(LatM) <= NearRibbonRadiusCm * 0.01) return CarvedTerrainZ(S, LatM, Sea);
    const FVector P = ApexPath::PointAt(S, Lat);
    return WorldTerrainHeight(P.X, P.Y, S, Sea);
}

double AApexRoad::WheelGroundZ(const FVector& Point, double StationHint) const
{
    double S = StationAt(Point, StationHint);
    FVector Delta = Point - ApexPath::CenterAt(S);
    double Distance = Delta.Size2D();
    // StationAt keeps driving progress on one leg of a hairpin. Beyond that
    // leg's shoulder the tyres can already be on the opposite leg's ribbon,
    // above the recessed world grid. Only change the ground sample, not progress.
    constexpr double RibbonQueryCm = NearRibbonRadiusCm + 30.;
    if (Distance > RibbonQueryCm)
    {
        FApexRoadNearest Hit;
        if (ApexPath::NearestRoad(Point, S, Hit) && Hit.Distance <= RibbonQueryCm)
        {
            S = Hit.Station;
            Delta = Point - Hit.Center;
            Distance = Hit.Distance;
        }
    }
    const double HalfWidth=ApexRegions::HalfWidthCm(S);
    if (Distance < HalfWidth-15.) return ApexPath::ElevationAt(S);

    const int32 TX = FMath::FloorToInt(Point.X/TerrainGridTileCm);
    const int32 TY = FMath::FloorToInt(Point.Y/TerrainGridTileCm);
    double Z = -DBL_MAX;
    const auto* GridTile = TerrainTiles.IsEmpty() ? nullptr : &TerrainTiles[TerrainSlot(TX, TY)];
    const auto* GridSection = GridTile && GridTile->TileX == TX && GridTile->TileY == TY && GridTile->Mesh
        ? GridTile->Mesh->GetProcMeshSection(0) : nullptr;
    if (GridSection)
    {
        const double X=(Point.X-TX*TerrainGridTileCm)/TerrainGridStepCm;
        const double Y=(Point.Y-TY*TerrainGridTileCm)/TerrainGridStepCm;
        const int32 IX=FMath::Clamp(FMath::FloorToInt(X),0,TerrainGridCellsPerTile-1);
        const int32 IY=FMath::Clamp(FMath::FloorToInt(Y),0,TerrainGridCellsPerTile-1);
        const int32 Stride=TerrainGridCellsPerTile+1, A=IY*Stride+IX;
        const double U=X-IX, V=Y-IY;
        const auto& Vert=GridSection->ProcVertexBuffer;
        Z=Vert[A].Position.Z*(1.-FMath::Max(U,V))+Vert[A+Stride+1].Position.Z*FMath::Min(U,V)
            +Vert[A+(U>V?1:Stride)].Position.Z*FMath::Abs(U-V);
    }
    if (Distance <= RibbonQueryCm)
    {
        // Sample the actual shoulder triangles, including overlaps at the world-grid seam.
        for (const auto& Tile : Tiles)
        {
            const auto& Rows=Tile.StationRows;
            if (Rows.Num()<2 || S<Rows[0]-50. || S>Rows.Last()+50.) continue;
            const int32 Row=Algo::LowerBound(Rows,S);
            const int32 Side=FRotator(0,HeadingAt(S),0).UnrotateVector(Delta).Y>0.?1:0;
            const auto* Section=Tile.Ground->GetProcMeshSection(RoadSection::Shoulder);
            if (!Section) continue;
            constexpr int32 IndicesPerRow = (UE_ARRAY_COUNT(ShoulderDistancesM) - 1) * 6;
            for (int32 R=FMath::Max(0,Row-2); R<=FMath::Min(Row,Rows.Num()-2); ++R)
            {
                const int32 Start=(Side*(Rows.Num()-1)+R)*IndicesPerRow;
                for(int32 I=Start;I<Start+IndicesPerRow;I+=3)
                {
                    const auto& Vert=Section->ProcVertexBuffer;
                    const auto& Id=Section->ProcIndexBuffer;
                    const FVector A=Vert[Id[I]].Position, AB=Vert[Id[I+1]].Position-A, AC=Vert[Id[I+2]].Position-A, AP=Point-A;
                    const double Area=AB.X*AC.Y-AB.Y*AC.X;
                    if (FMath::Abs(Area)<.001) continue;
                    const double U=(AP.X*AC.Y-AP.Y*AC.X)/Area, V=(AB.X*AP.Y-AB.Y*AP.X)/Area;
                    if (U>=-1.e-6 && V>=-1.e-6 && U+V<=1.000001)
                        Z=FMath::Max(Z,A.Z+AB.Z*U+AC.Z*V);
                }
            }
        }
        if (Distance<=HalfWidth) Z=FMath::Max(Z,ApexPath::ElevationAt(S));
    }
    return Z>-DBL_MAX ? Z : WorldTerrainHeight(Point.X,Point.Y,S,Season);
}

void AApexRoad::GetRailSegments(double S, TArray<TPair<FVector, FVector>>& Out) const
{
    constexpr double CacheHalfRange = 2500.0;
    constexpr double RefreshSlack = 400.0;
    if (RailCacheHint < -1e29 || S < RailCacheStart + RefreshSlack || S > RailCacheEnd - RefreshSlack)
    {
        RailCacheHint = S;
        RailCacheStart = S - CacheHalfRange;
        RailCacheEnd = S + CacheHalfRange;
        RailCache.Reset();
        ApexPath::AppendRailSegments(RailCacheStart, RailCacheEnd, RailCache);
    }
    Out = RailCache;
}

// Legacy X-parameterized wrappers for code that has not migrated to the
// arc-length API yet. They intentionally compile against station arguments.
double AApexRoad::CenterY(double X)
{
    return ApexPath::CenterAt(X).Y;
}

double AApexRoad::CenterYDerivative(double X)
{
    return FMath::Tan(FMath::DegreesToRadians(ApexPath::HeadingDeg(X)));
}

double AApexRoad::CenterYCurvature(double X)
{
    return ApexPath::Curvature(X);
}

double AApexRoad::Elevation(double X)
{
    return ApexPath::ElevationAt(X);
}

double AApexRoad::GroundZ(double X, double Y, int32 Season)
{
    const FVector W(X, Y, 0.0);
    const double St = ApexPath::StationAt(W, X);
    const FVector C = ApexPath::PointAt(St, 0.0);
    const FVector R = ApexPath::RightAt(St);
    const double Lat = (W.X - C.X) * R.X + (W.Y - C.Y) * R.Y;
    return GroundAt(St, Lat, Season);
}

void AApexRoad::BeginPlay()
{
    Super::BeginPlay();

    UMaterialInterface* BasicMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto MakeDyn = [&](const TCHAR* Path, const FLinearColor& Color, bool bTint = false) -> UMaterialInstanceDynamic*
    {
        UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path);
        if (!Base) Base = BasicMat;
        if (!Base) return nullptr;
        auto* Mid = UMaterialInstanceDynamic::Create(Base, this);
        if (Mid && Base == BasicMat) Mid->SetVectorParameterValue(TEXT("Color"), Color);
        else if (Mid && bTint) Mid->SetVectorParameterValue(TEXT("Tint"), Color);
        return Mid;
    };

    TerrainMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexTerrain.M_ApexTerrain"), Hex(0x6b913e));
    AsphaltMaterial = MakeDyn(TEXT("/Game/World/Regions/M_ApexRegionalTrack.M_ApexRegionalTrack"), Hex(0x222428));
    PaintMaterial = MakeDyn(TEXT("/Game/World/Natural/Materials/M_ApexRoadPaint.M_ApexRoadPaint"), Hex(0xf2f0e4));
    RoadDetailMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexRoadDetail.M_ApexRoadDetail"), Hex(0x2a2c30));
    PropMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexProp.M_ApexProp"), FLinearColor::White);
    RockMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexRock.M_ApexRock"), Hex(0x8a8278));
    RailMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexRail.M_ApexRail"), Hex(0x9aa1a6));
    SignMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexSign.M_ApexSign"), FLinearColor::White);
    WaterMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexWater.M_ApexWater"), FLinearColor(0.02f, 0.15f, 0.18f, 1.f));
    if (WaterMaterial) WaterMaterial->SetVectorParameterValue(TEXT("WaterColor"), FLinearColor(0.025f, 0.16f, 0.19f, 1.f));
    StemMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexPropFixed.M_ApexPropFixed"), Hex(0x4f8e44), true);

    auto LoadMesh = [](const TCHAR* Primary, const TCHAR* Fallback) -> UStaticMesh*
    {
        UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Primary);
        if (!M) M = LoadObject<UStaticMesh>(nullptr, Fallback);
        return M;
    };
    for (int32 Slot = 0; Slot < PropSlot::Count; ++Slot)
    {
        const FPropDefinition& Def = PropDefinitions[Slot];
        auto* C = PropTemplates[Slot].Get();
        if (UStaticMesh* Mesh = LoadMesh(Def.Mesh, Def.Fallback)) C->SetStaticMesh(Mesh);
        C->SetNumCustomDataFloats(3);
        // The vehicle can travel half a streaming cell before the grid
        // recentres. Distant treetops must not survive past its ground edge.
        constexpr int32 GroundLimit=int32(TerrainGridWindowRadius*TerrainGridTileCm-ChunkLenCm*.5)-3000;
        C->SetCullDistances(FMath::Min(Def.CullStart,GroundLimit-6000),FMath::Min(Def.CullEnd,GroundLimit));
    }
    // Natural (CC0) meshes ship with their own authored PBR materials; only the
    // legacy procedural fallbacks need the shared tinted materials.
    auto IsNatural = [](UInstancedStaticMeshComponent* C)
    {
        const UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
        return M && M->GetPathName().Contains(TEXT("/Natural/"));
    };
    if (!IsNatural(PropTemplates[PropSlot::Cactus])) PropTemplates[PropSlot::Cactus]->SetMaterial(0, PropMaterial);
    PropTemplates[PropSlot::Decor]->SetMaterial(0, PropMaterial);
    for (int32 Slot : {PropSlot::FallenPetal, PropSlot::FallenLeaf})
    {
        PropTemplates[Slot]->SetMaterial(0, PropMaterial);
        PropTemplates[Slot]->SetCastShadow(false);
        PropTemplates[Slot]->SetVisibleInRayTracing(false);
    }
    if (!IsNatural(PropTemplates[PropSlot::Rock])) PropTemplates[PropSlot::Rock]->SetMaterial(0, RockMaterial ? RockMaterial.Get() : PropMaterial.Get());
    if (!IsNatural(PropTemplates[PropSlot::RockB])) PropTemplates[PropSlot::RockB]->SetMaterial(0, RockMaterial ? RockMaterial.Get() : PropMaterial.Get());
    PropTemplates[PropSlot::RailPost]->SetMaterial(0, RailMaterial ? RailMaterial.Get() : PropMaterial.Get());
    if (!IsNatural(PropTemplates[PropSlot::Flower]))
    {
        PropTemplates[PropSlot::Flower]->SetMaterial(0, StemMaterial);
        PropTemplates[PropSlot::Flower]->SetMaterial(1, PropMaterial);
    }
    if (!IsNatural(PropTemplates[PropSlot::FlowerB]))
    {
        PropTemplates[PropSlot::FlowerB]->SetMaterial(0, StemMaterial);
        PropTemplates[PropSlot::FlowerB]->SetMaterial(1, PropMaterial);
    }
    for (int32 Slot : {PropSlot::Grass, PropSlot::GrassB, PropSlot::Flower, PropSlot::FlowerB, PropSlot::Fern})
    {
        // Thousands of fine blades are cheaper to ground with contact shadows. Keep
        // tree trunks, crowns and shrubs in the ray tracing scene for off-screen hits.
        PropTemplates[Slot]->SetCastShadow(false);
        PropTemplates[Slot]->SetVisibleInRayTracing(false);
    }
    // Dense close-up meshes remain rasterized. Their small silhouettes don't
    // justify rebuilding the ray tracing scene for every streamed cluster.
    for (int32 Slot : {PropSlot::Calathea,PropSlot::Anthurium,PropSlot::Roots,PropSlot::Outcrop,PropSlot::RockFace})
        PropTemplates[Slot]->SetVisibleInRayTracing(false);
    // Wrapping natural foliage materials in MIDs lets the seasonal frost tint
    // flow to every streamed ISM tile (tiles copy the template material pointers).
    for (int32 Slot : {PropSlot::Broadleaf, PropSlot::BroadleafB, PropSlot::Blossom, PropSlot::BlossomB, PropSlot::Conifer, PropSlot::ConiferB,
        PropSlot::Bush, PropSlot::Fern, PropSlot::Cactus, PropSlot::Grass, PropSlot::GrassB, PropSlot::Flower, PropSlot::FlowerB})
    {
        UInstancedStaticMeshComponent* C = PropTemplates[Slot].Get();
        if (!C || !IsNatural(C)) continue;
        const int32 NumMats = C->GetNumMaterials();
        for (int32 M = 0; M < NumMats; ++M)
        {
            UMaterialInterface* BaseMat = C->GetMaterial(M);
            if (!BaseMat) continue;
            if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BaseMat, this))
            {
                C->SetMaterial(M, Mid);
                PropSeasonMIDs.Add(Mid);
            }
        }
    }
    if (PostProcess)
    {
        PostProcess->bUnbound = true;
        PostProcess->BlendWeight = 1.f;
        PostProcess->Priority = 10.f;
        FPostProcessSettings& S = PostProcess->Settings;
        S.bOverride_BloomThreshold = true; S.BloomThreshold = 1.1f;
        S.bOverride_VignetteIntensity = true; S.VignetteIntensity = .16f;
        S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = .78f;
        S.bOverride_AmbientOcclusionRadiusInWS = true; S.AmbientOcclusionRadiusInWS = true;
        S.bOverride_AmbientOcclusionRadius = true; S.AmbientOcclusionRadius = 62.f;
        S.bOverride_AmbientOcclusionPower = true; S.AmbientOcclusionPower = 1.36f;
        S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.f;
        S.bOverride_Sharpen = true; S.Sharpen = .30f;
        S.bOverride_ToneCurveAmount = true; S.ToneCurveAmount = 1.f;
        S.bOverride_ExpandGamut = true; S.ExpandGamut = 1.f;
        S.bOverride_FilmSlope = true; S.FilmSlope = .88f;
        S.bOverride_FilmToe = true; S.FilmToe = .50f;
        // Recover detail in the carbon weave and wheels without blowing out the sky.
        S.bOverride_LocalExposureShadowContrastScale = true; S.LocalExposureShadowContrastScale = .68f;
        S.bOverride_LocalExposureHighlightContrastScale = true; S.LocalExposureHighlightContrastScale = .92f;
        S.bOverride_ColorGammaShadows = true; S.ColorGammaShadows = FVector4(1.04f,1.05f,1.06f,1.f);
        S.bOverride_FilmShoulder = true; S.FilmShoulder = 0.28f;
        S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.015f, 1.015f, 1.015f, 1.f);
        S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
        S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.f;
    }
    if (Chapels)
    {
        if (UStaticMesh* ChapelMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/World/Chapel/Meshes/SM_ApexChapel.SM_ApexChapel")))
            Chapels->SetStaticMesh(ChapelMesh);
    }
    InitializeLandmarks();
    Horizon->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    if(auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/World/Horizon/M_RoadHorizon.M_RoadHorizon")))
    {
        HorizonMaterial=UMaterialInstanceDynamic::Create(Mat,this);
        Horizon->SetMaterial(0,HorizonMaterial);
    }
    if (Cloud)
    {
        UMaterialInterface* CloudBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
        if (CloudBase)
        {
            CloudMaterial = UMaterialInstanceDynamic::Create(CloudBase, this);
            if (CloudMaterial) Cloud->SetMaterial(CloudMaterial);
        }
        if (!CloudMaterial) UE_LOG(LogTemp, Warning, TEXT("ApexLighting: volumetric cloud material unavailable; cloud layer disabled."));
    }
    ApplyLightingSettings();
    bStarted = true;
    Cell = MIN_int32;
    ApexSnowPeaks::Build(*this);
    Stream(0.0);
}

void AApexRoad::UpdateAtmosphere(double FocusX)
{
    if (!Sun || !Fog || !SkyLightComp) return;
    FBlend B = ComputeBlend(FocusX * 0.01);
    // Quantize atmospheric updates to avoid invalidating light state for
    // sub-pixel movement. Terrain and road materials blend at full precision.
    B.T=FMath::RoundToDouble(B.T*128.)/128.;
    const float Snow=float(B.Weight(ApexRegions::Snow));
    const float Autumn=float(B.Weight(ApexRegions::Akina));
    const float Jungle=float(B.Weight(ApexRegions::Rainforest));
    if (Season == AtmosSeason && B.A == AtmosZoneA && B.B == AtmosZoneB && B.T == AtmosBlend) return;
    AtmosZoneA = B.A;
    AtmosZoneB = B.B;
    AtmosBlend = B.T;
    // HDRI sky weights per palette: 0 spring cumulus, 1 summer cirrus,
    // 2 autumn golden clouds, 3 winter overcast, 4 desert sunset.
    static const float SkyPalette[10][5] = {
        {1,0,0,0,0}, {1,0,0,0,0}, {1,0,0,0,0},
        {1,0,0,0,0}, {0,.42f,0,.58f,0},
        {0,0,0,0,1}, {0,0,1,0,0}, {0,0,1,0,0}, {0,0,0,0,1},
        {0,0,0,1,0}};
    // Photographed sun azimuth (deg, math convention from +X) inside each HDRI.
    static const double SkyImageSunAz[5] = {34.2, 35.9, 37.5, 32.9, 35.7};
    const float* WA = SkyPalette[FMath::Clamp(PaletteIndex(B.A), 0, 9)];
    const float* WB = SkyPalette[FMath::Clamp(PaletteIndex(B.B), 0, 9)];
    float SkyW[5];
    for (int32 I = 0; I < 5; ++I) SkyW[I] = WA[I] + (WB[I] - WA[I]) * float(B.T);
    const double Sand = FMath::Lerp(ZoneDefs[B.A].Biome == 2 ? 1.0 : 0.0, ZoneDefs[B.B].Biome == 2 ? 1.0 : 0.0, B.T);
    const FAtmosLook L = BlendAtmos(B);
    const FApexLightingPreferences& Light = GetDefault<UApexPreferences>()->Lighting;
    // Manual time of day (physical-sky mode only). A simple equinox sun at 35N:
    // sunrise 06:00, sunset 18:00, solar noon altitude 55 deg. Time never advances
    // by itself: Light.TimeOfDay only changes when the player moves the slider.
    const bool bManualTime = Light.bManualTime && Light.SkyMode == 0;
    double SunEl = L.SunElevation;
    double SunAz = L.SunAzimuth;
    float DayF = 1.f; // direct sunlight factor
    float SkyF = 1.f; // skylight / fog daylight factor
    FLinearColor SunColor = L.SunColor;
    FLinearColor FogColor = L.FogColor;
    if (bManualTime)
    {
        const double Hours = FMath::Clamp(double(Light.TimeOfDay), 0.0, 24.0);
        const double HourAngle = 15.0 * (Hours - 12.0);
        const double Lat = FMath::DegreesToRadians(35.0);
        const double SinEl = FMath::Cos(Lat) * FMath::Cos(FMath::DegreesToRadians(HourAngle)); // declination 0
        SunEl = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(SinEl, -1.0, 1.0)));
        SunAz = 180.0 + HourAngle; // 06:00 east, 12:00 south, 18:00 west
        DayF = float(FMath::SmoothStep(0.0, 10.0, SunEl));
        SkyF = float(FMath::SmoothStep(-6.0, 8.0, SunEl));
        const float Warmth = float(FMath::Clamp(SunEl / 30.0, 0.0, 1.0));
        // Warm orange near the horizon, near-neutral white high in the sky.
        SunColor = LerpColor(FLinearColor(1.0f, 0.55f, 0.30f, 1.f), FLinearColor(1.0f, 0.97f, 0.92f, 1.f), Warmth);
        // Daytime haze drifts toward pale sky light; at night it becomes dark blue-grey.
        const float DayMix = float(FMath::Clamp(SunEl / 40.0, 0.0, 1.0)) * 0.35f;
        const FLinearColor DayFog = LerpColor(L.FogColor, FLinearColor(0.62f, 0.70f, 0.80f, 1.f), DayMix);
        FogColor = LerpColor(FLinearColor(0.02f, 0.035f, 0.06f, 1.f), DayFog, SkyF);
    }
    // Per-channel tint: the palette colours are linear and must keep their luminance when tinted.
    auto Tint = [](const FLinearColor& C, const FLinearColor& T) { return FLinearColor(C.R * T.R, C.G * T.G, C.B * T.B, C.A); };
    double YawSum = 0.0, WSum = 0.0;
    for (int32 I = 0; I < 5; ++I)
    {
        if (SkyW[I] <= 1e-4f) continue;
        const double D = FMath::Fmod(SkyImageSunAz[I] - L.SunAzimuth + 540.0, 360.0) - 180.0;
        YawSum += SkyW[I] * D;
        WSum += SkyW[I];
    }
    const float SkyYawRad = float(FMath::DegreesToRadians(WSum > 1e-4 ? YawSum / WSum : 0.0));
    if (HorizonMaterial)
    {
        static const TCHAR* WNames[5] = {TEXT("W0"), TEXT("W1"), TEXT("W2"), TEXT("W3"), TEXT("W4")};
        for (int32 I = 0; I < 5; ++I) HorizonMaterial->SetScalarParameterValue(WNames[I], SkyW[I]);
        HorizonMaterial->SetScalarParameterValue(TEXT("SkyYaw"), SkyYawRad);
        HorizonMaterial->SetScalarParameterValue(TEXT("SkyBright"), 0.92f);
        HorizonMaterial->SetScalarParameterValue(TEXT("Sand"), Sand);
        HorizonMaterial->SetScalarParameterValue(TEXT("Autumn"), Autumn);
        HorizonMaterial->SetScalarParameterValue(TEXT("Winter"), Snow);
    }
    AtmosSeason = Season;
    // Directional light points down from the seasonal sun. A lower angle models
    // the car panels and gives roadside silhouettes longer shadows.
    Sun->SetRelativeRotation(FRotator(4.0 - SunEl - Light.SunElevationOffset, SunAz + 180.0 + Light.SunAzimuthOffset, 0.0));
    Sun->SetVisibility(SunEl > -0.5);
    Sun->SetIntensity(float(L.SunIntensity * .94) * FMath::Clamp(Light.SunIntensityScale, 0.05f, 10.f) * DayF);
    Sun->SetLightColor(Tint(SunColor, Light.SunTint));
    // Manual time only: a dim cool moon fill rises as the sky darkens so dusk and night stay drivable.
    if (Moon)
    {
        // Fades in while the sun is still 18 deg up, so golden hour / dusk stay readable instead of dipping to black.
        const float NightUp = bManualTime ? float(FMath::Clamp((18.0f - float(SunEl)) / 18.0f, 0.0f, 1.0f)) : 0.f;
        Moon->SetVisibility(NightUp > 0.01f);
        Moon->SetIntensity(0.60f * NightUp);
        Moon->SetRelativeRotation(FRotator(-32.0f, float(SunAz) + 35.0f + float(Light.SunAzimuthOffset), 0.0f));
    }
    // The captured sky already carries the colour of the season. Keep a neutral fill
    // on the car's dark side and blend the reflected ground light across biome seams.
    SkyLightComp->SetIntensity(float(L.HemiIntensity * 1.88) * FMath::Clamp(Light.SkyLightIntensityScale, 0.05f, 10.f) * SkyF);
    SkyLightComp->SetLightColor(Tint(LerpColor(L.HemiSky, Hex(0xfff1de), .28 + .24 * Autumn + .38 * Sand), Light.SkyLightTint));
    SkyLightComp->SetLowerHemisphereColor(MulColor(LerpColor(MulColor(L.HemiGround, .52), MulColor(Hex(0xffba80), .46), Sand), SkyF));
    // Real-time sky capture is already time-sliced by the renderer.
    Fog->SetFogDensity(FMath::Clamp(float(FMath::Clamp(L.FogDensity * (1.65 + Sand * .4 + Jungle * 1.85), .0022, .025)) * FMath::Clamp(Light.FogDensityScale, 0.f, 5.f), 0.0001f, 0.1f));
    Fog->SetFogHeightFalloff(FMath::Clamp((.15f + .18f * Jungle) * FMath::Clamp(Light.FogHeightFalloffScale, 0.05f, 5.f), 0.005f, 3.f));
    Fog->SetStartDistance(FMath::Clamp((1800.f - 1350.f * Jungle) * FMath::Clamp(Light.FogStartDistanceScale, 0.f, 3.f), 0.f, 30000.f));
    Fog->SetFogMaxOpacity(FMath::Clamp(Light.FogMaxOpacity, 0.f, 1.f));
    Fog->SetDirectionalInscatteringExponent(FMath::Clamp(Light.DirectionalInscatteringExponent, 1.f, 64.f));
    Fog->SetDirectionalInscatteringStartDistance(FMath::Clamp(Light.DirectionalInscatteringStartDistance, 0.f, 50000.f));
    Fog->SetVolumetricFogScatteringDistribution(FMath::Clamp(Light.VolumetricFogScatteringDistribution, 0.f, 1.f));
    Fog->SetVolumetricFogExtinctionScale((1.5f + Jungle) * FMath::Clamp(Light.VolumetricFogExtinctionScale, 0.f, 5.f));
    Fog->SetVolumetricFogDistance(FMath::Clamp(Light.VolumetricFogDistance, 0.f, 60000.f));
    Fog->SetVolumetricFog(Light.bVolumetricFog);
    Fog->SetFogInscatteringColor(Tint(FogColor, Light.FogInscatteringTint));
    Fog->SetDirectionalInscatteringColor(MulColor(Tint(SunColor, Light.SunTint), 0.92 * DayF));
    if (PostProcess)
    {
        FPostProcessSettings& S = PostProcess->Settings;
        const float WhiteTemp = 6650.f+290.f*Autumn-650.f*Snow;
        S.bOverride_WhiteTemp = true;
        S.WhiteTemp = FMath::Clamp(FMath::Lerp(WhiteTemp,6100.f,float(Sand)) + Light.WhiteTempOffset, 1500.f, 15000.f);
        S.bOverride_WhiteTint = true;
        S.WhiteTint = FMath::Clamp(0.06f*Autumn-.04f*Snow + Light.WhiteTintOffset, -1.f, 1.f);
        S.bOverride_BloomIntensity = true;
        S.BloomIntensity = FMath::Max(0.f, (.28f + .12f * float(Sand)) * FMath::Clamp(Light.BloomIntensityScale, 0.f, 5.f));
        S.bOverride_BloomThreshold = true;
        S.BloomThreshold = FMath::Clamp(Light.BloomThreshold, -1.f, 10.f);
        S.bOverride_ColorSaturation = true;
        const float Sat = (.99f-.07f*Snow) * FMath::Clamp(Light.SaturationScale, 0.f, 3.f);
        S.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);
        S.bOverride_AutoExposureBias = true;
        S.AutoExposureBias = FMath::Clamp(Light.ExposureBias, -8.f, 8.f);
        S.bOverride_VignetteIntensity = true;
        S.VignetteIntensity = FMath::Clamp(Light.VignetteIntensity, 0.f, 1.f);
        S.bOverride_AmbientOcclusionIntensity = true;
        S.AmbientOcclusionIntensity = FMath::Clamp(Light.AmbientOcclusionIntensity, 0.f, 1.f);
        S.bOverride_AmbientOcclusionRadius = true;
        S.AmbientOcclusionRadius = FMath::Clamp(Light.AmbientOcclusionRadius, 1.f, 500.f);
        S.bOverride_Sharpen = true;
        S.Sharpen = FMath::Clamp(Light.Sharpness, 0.f, 1.f);
    }
    if (WaterMaterial)
    {
        WaterMaterial->SetVectorParameterValue(TEXT("WaterColor"), Light.WaterColor);
        WaterMaterial->SetScalarParameterValue(TEXT("Winter"), Snow);
        WaterMaterial->SetScalarParameterValue(TEXT("Autumn"), Autumn);
        WaterMaterial->SetScalarParameterValue(TEXT("WaterRoughness"), FMath::Clamp(Light.WaterRoughness, 0.005f, 1.f));
        WaterMaterial->SetScalarParameterValue(TEXT("WaterSpecular"), FMath::Clamp(Light.WaterSpecular, 0.f, 1.f));
        WaterMaterial->SetScalarParameterValue(TEXT("WaveStrength"), FMath::Clamp(Light.WaveStrength, 0.f, 5.f));
        WaterMaterial->SetScalarParameterValue(TEXT("WaveScale"), FMath::Clamp(Light.WaveScale, 0.05f, 5.f));
        WaterMaterial->SetScalarParameterValue(TEXT("WaveSpeed"), FMath::Clamp(Light.WaveSpeed, 0.f, 5.f));
        WaterMaterial->SetScalarParameterValue(TEXT("RippleStrength"), FMath::Clamp(Light.RippleStrength, 0.f, 5.f));
        WaterMaterial->SetScalarParameterValue(TEXT("RippleScale"), FMath::Clamp(Light.RippleScale, 0.05f, 5.f));
        WaterMaterial->SetScalarParameterValue(TEXT("WaterFresnelPower"), FMath::Clamp(Light.WaterFresnelPower, 0.5f, 12.f));
        WaterMaterial->SetScalarParameterValue(TEXT("WaterOpacity"), FMath::Clamp(Light.WaterOpacity, 0.f, 1.f));
        WaterMaterial->SetScalarParameterValue(TEXT("DepthFadeDistance"), FMath::Clamp(Light.DepthFadeDistance, 1.f, 5000.f));
        // The refraction pin consumes an IOR; strength 0 collapses it to vacuum (no bending).
        const float EffectiveIOR = 1.f + (FMath::Clamp(Light.WaterIOR, 1.f, 2.f) - 1.f) * FMath::Clamp(Light.RefractionStrength, 0.f, 2.f);
        WaterMaterial->SetScalarParameterValue(TEXT("WaterIOR"), EffectiveIOR);
    }
    if (AsphaltMaterial)
    {
        float Wet = .12f+.22f*Snow+.08f*Autumn+.26f*Jungle;
        Wet *= 1.f - .70f * float(Sand);
        AsphaltMaterial->SetScalarParameterValue(TEXT("Wetness"), Wet);
    }
    const float Frost = 0.84f*Snow;
    for (UMaterialInstanceDynamic* Mid : PropSeasonMIDs)
    {
        if (Mid) Mid->SetScalarParameterValue(TEXT("Frost"), Frost);
    }
}

void AApexRoad::ConfigureLighting(int32 Quality, bool bShadows, bool bRayLighting)
{
    const FApexLightingPreferences& Light = GetDefault<UApexPreferences>()->Lighting;
    if (Sun)
    {
        Sun->SetCastShadows(bShadows);
        Sun->SetCastRaytracedShadows(bRayLighting ? ECastRayTracedShadow::Enabled : ECastRayTracedShadow::Disabled);
        Sun->SetDynamicShadowDistanceMovableLight(FMath::Clamp(Light.ShadowDistance, 1000.f, 40000.f));
        Sun->SetDynamicShadowCascades(FMath::Clamp(Light.ShadowCascades, 1, 4));
    }
    if (Cloud)
    {
        const float QualityScale = Quality >= 3 ? 1.5f : Quality == 2 ? 1.f : 0.6f;
        const float Scale = FMath::Clamp(QualityScale * FMath::Clamp(Light.CloudSampleScale, 0.1f, 4.f), 0.1f, 6.f);
        Cloud->SetViewSampleCountScale(Scale);
        Cloud->SetReflectionViewSampleCountScale(Scale);
        Cloud->SetShadowViewSampleCountScale(Scale);
        Cloud->SetShadowReflectionViewSampleCountScale(Scale);
    }
    if (Fog) Fog->SetVolumetricFog(Light.bVolumetricFog);
}

void AApexRoad::ApplyLightingSettings()
{
    const FApexLightingPreferences& Light = GetDefault<UApexPreferences>()->Lighting;
    // SkyMode 0: physical sky atmosphere + volumetric cloud layer. SkyMode 1: original HDRI backdrop on top of the physical atmosphere.
    const bool bPhysicalOnly = Light.SkyMode == 0;
    if (Horizon) Horizon->SetVisibility(!bPhysicalOnly);
    const bool bClouds = bPhysicalOnly && Light.bVolumetricClouds && CloudMaterial != nullptr;
    if (Cloud)
    {
        Cloud->SetVisibility(bClouds);
        Cloud->SetHiddenInGame(!bClouds);
        Cloud->SetLayerBottomAltitude(FMath::Clamp(Light.CloudLayerBottomAltitude, 0.5f, 60.f));
        Cloud->SetLayerHeight(FMath::Clamp(Light.CloudLayerHeight, 0.5f, 40.f));
    }
    if (Atmosphere)
    {
        Atmosphere->SetRayleighScatteringScale(FMath::Clamp(Light.RayleighScatteringScale, 0.f, 1.f));
        Atmosphere->SetRayleighExponentialDistribution(FMath::Clamp(Light.RayleighExponentialDistribution, 0.5f, 40.f));
        Atmosphere->SetMieScatteringScale(FMath::Clamp(Light.MieScatteringScale, 0.f, 1.f));
        Atmosphere->SetMieAbsorptionScale(FMath::Clamp(Light.MieAbsorptionScale, 0.f, 1.f));
        Atmosphere->SetMieExponentialDistribution(FMath::Clamp(Light.MieExponentialDistribution, 0.5f, 40.f));
        Atmosphere->SetMieAnisotropy(FMath::Clamp(Light.MieAnisotropy, -0.99f, 0.99f));
        Atmosphere->SetOtherAbsorptionScale(FMath::Clamp(Light.OtherAbsorptionScale, 0.f, 1.f));
        Atmosphere->SetMultiScatteringFactor(FMath::Clamp(Light.MultiScatteringFactor, 0.f, 10.f));
        Atmosphere->SetSkyLuminanceFactor(FLinearColor(FMath::Max(0.f, Light.SkyLuminanceTint.R), FMath::Max(0.f, Light.SkyLuminanceTint.G), FMath::Max(0.f, Light.SkyLuminanceTint.B), 1.f));
        Atmosphere->SetAerialPespectiveViewDistanceScale(FMath::Clamp(Light.AerialPerspectiveViewDistanceScale, 0.f, 10.f));
        Atmosphere->SetHeightFogContribution(FMath::Clamp(Light.HeightFogContribution, 0.f, 4.f));
    }
    if (SkyLightComp) SkyLightComp->SetRealTimeCapture(Light.bSkyLightRealTimeCapture);
    if (Sun)
    {
        Sun->SetLightSourceAngle(FMath::Clamp(Light.SunSourceAngle, 0.05f, 5.f));
        Sun->ContactShadowLength = FMath::Clamp(Light.ContactShadowLength, 0.f, 100.f);
        Sun->ContactShadowNonCastingIntensity = FMath::Clamp(Light.ContactShadowIntensity, 0.f, 1.f);
        const float CloudShadow = FMath::Clamp(Light.CloudShadowStrength, 0.f, 1.f);
        Sun->bCastCloudShadows = CloudShadow > 0.f;
        Sun->CloudShadowStrength = CloudShadow;
        Sun->MarkRenderStateDirty();
    }
    if (CloudMaterial)
    {
        CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalCoverage"), -1.f + 2.f * FMath::Clamp(Light.CloudCoverage, 0.f, 1.f));
        CloudMaterial->SetScalarParameterValue(TEXT("Cloud_GlobalDensity"), FMath::Clamp(Light.CloudDensity, 0.0001f, 0.1f));
        CloudMaterial->SetVectorParameterValue(TEXT("Cloud_AlbedoColor"), FLinearColor(FMath::Max(0.f, Light.CloudAlbedo.R), FMath::Max(0.f, Light.CloudAlbedo.G), FMath::Max(0.f, Light.CloudAlbedo.B), 0.5f));
        const float WindRad = FMath::DegreesToRadians(Light.CloudWindDirection);
        CloudMaterial->SetVectorParameterValue(TEXT("Layout_WindControls"), FLinearColor(FMath::Cos(WindRad), FMath::Sin(WindRad), FMath::Clamp(Light.CloudWindSpeed, 0.f, 5.f), 0.3333f));
        CloudMaterial->SetVectorParameterValue(TEXT("Multiscatter_Controls"), FLinearColor(FMath::Clamp(Light.CloudScatterContribution, 0.f, 1.f), 0.25f, 0.18f, 1.f));
        CloudMaterial->SetVectorParameterValue(TEXT("Phase_Controls"), FLinearColor(FMath::Clamp(Light.CloudPhaseBlend, 0.f, 1.f), 0.1667f, 0.575f, 1.f));
        CloudMaterial->SetVectorParameterValue(TEXT("Noise_Strength"), FLinearColor(FMath::Clamp(Light.CloudDetailStrength, 0.f, 1.f), 0.08f, 0.03f, 2.5f));
    }
}

void AApexRoad::RefreshLighting(bool bForce)
{
    if (!bForce) return;
    ApplyLightingSettings();
    if (!bStarted) return;
    AtmosSeason = -1;
    UpdateAtmosphere(LastFocusS);
}

void AApexRoad::GetChapelInstances(TArray<FTransform>& OutTransforms, const UStaticMesh*& OutMesh) const
{
    OutTransforms.Reset();
    OutMesh = Chapels ? Chapels->GetStaticMesh() : nullptr;
    if (!Chapels || !OutMesh) return;
    const int32 Count = Chapels->GetInstanceCount();
    OutTransforms.Reserve(Count);
    for (int32 I = 0; I < Count; ++I)
    {
        FTransform T;
        if (Chapels->GetInstanceTransform(I, T, true)) OutTransforms.Add(T);
    }
}

void AApexRoad::InitializeLandmarks()
{
    if (LandmarkComponents.Num() > 0) return;
    LandmarkComponents.Reserve(Landmarks::Count);
    for (int32 I = 0; I < Landmarks::Count; ++I)
    {
        const Landmarks::FAssetDef& Def = Landmarks::AssetDefs[I];
        UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, FName(Def.ComponentName));
        C->SetupAttachment(RootComponent);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCastShadow(Def.bCastShadow);
        C->SetCullDistances(Def.CullStart, Def.CullEnd);
        if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Def.MeshPath)) C->SetStaticMesh(Mesh);
        AddInstanceComponent(C);
        C->RegisterComponent();
        LandmarkComponents.Add(C);
    }
}

void AApexRoad::GetLandmarkInstances(const FString& AssetName, TArray<FTransform>& OutTransforms) const
{
    OutTransforms.Reset();
    for (int32 I = 0; I < LandmarkComponents.Num() && I < Landmarks::Count; ++I)
    {
        const Landmarks::FAssetDef& Def = Landmarks::AssetDefs[I];
        if (!AssetName.Equals(FString(Def.ComponentName), ESearchCase::IgnoreCase) &&
            !FString(Def.MeshPath).Contains(AssetName)) continue;
        UInstancedStaticMeshComponent* C = LandmarkComponents[I].Get();
        if (!C) continue;
        const int32 Count = C->GetInstanceCount();
        for (int32 K = 0; K < Count; ++K)
        {
            FTransform T;
            if (C->GetInstanceTransform(K, T, true)) OutTransforms.Add(T);
        }
    }
}

void AApexRoad::Stream(double FocusX)
{
    LastFocusS = FocusX;
    if (!bStarted) return;
    Season=Climate[ApexRegions::Index(FocusX)];
    ApexSnowPeaks::Update(*this,FocusX);
    UpdateAtmosphere(FocusX);
    const int32 NewCell = FMath::FloorToInt(FocusX / ChunkLenCm);
    if (NewCell == Cell) return;
    Cell = NewCell;
    RebuildWorld(NewCell);
}

void AApexRoad::RebuildWorld(int32 NewCell)
{
    if (!Surface) return;
    constexpr int32 Behind=5, Ahead=7, Count=Behind+Ahead;
    const FVector HorizonPoint = ApexPath::CenterAt(double(NewCell) * ChunkLenCm);
    Horizon->SetRelativeLocation(FVector(HorizonPoint.X, HorizonPoint.Y, 0.0));
    SkyLightComp->SetRelativeLocation(HorizonPoint + FVector(0,0,250.));
    if(!Tiles.Num())
    {
        UMaterialInterface* Stone = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/World/Chapel/Materials/M_ChapelStone.M_ChapelStone"));
        Tiles.SetNum(Count);
        for(int32 I=0;I<Count;++I)
        {
            auto& Tile=Tiles[I];
            auto Make=[this](USceneComponent* Component)
            {
                Component->SetupAttachment(RootComponent);
                AddInstanceComponent(Component);
                Component->RegisterComponent();
            };
            Tile.Ground=I==0?Surface.Get():NewObject<UProceduralMeshComponent>(this);
            if(I>0)
            {
                Tile.Ground->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Make(Tile.Ground);
            }
            Tile.Ground->SetMaterial(RoadSection::Asphalt, AsphaltMaterial);
            Tile.Ground->SetMaterial(RoadSection::Shoulder, TerrainMaterial);
            Tile.Ground->SetMaterial(RoadSection::Paint, PaintMaterial);
            Tile.Ground->SetMaterial(RoadSection::Detail, RoadDetailMaterial);
            Tile.Ground->SetMaterial(RoadSection::Rail, RailMaterial);
            Tile.Ground->SetMaterial(RoadSection::Sign, SignMaterial);
            Tile.Ground->SetMaterial(RoadSection::Wetland, WaterMaterial);
            Tile.Ground->SetMaterial(RoadSection::Retaining, Stone);
            for (const auto& Template : PropTemplates)
            {
                auto* Comp = Template.Get();
                if(I>0)
                {
                    Comp=NewObject<UInstancedStaticMeshComponent>(this);
                    Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Comp->SetNumCustomDataFloats(3);
                    Comp->SetStaticMesh(Template->GetStaticMesh());
                    Comp->SetCastShadow(Template->CastShadow);
                    Comp->SetVisibleInRayTracing(Template->bVisibleInRayTracing);
                    Comp->SetCullDistances(Template->InstanceStartCullDistance,Template->InstanceEndCullDistance);
                    for(int32 M=0;M<Template->GetNumMaterials();++M) Comp->SetMaterial(M,Template->GetMaterial(M));
                    Make(Comp);
                }
                // These leaves receive lighting but need no Lumen surface cards.
                if (!Template->bVisibleInRayTracing)
                {
                    Comp->SetAffectDynamicIndirectLighting(false);
                    Comp->SetAffectDistanceFieldLighting(false);
                }
                Tile.Props.Add(Comp);
            }
        }
    }
    for(int32 Index=NewCell-Behind;Index<NewCell+Ahead;++Index)
    {
        auto& Tile=Tiles[(Index%Count+Count)%Count];
        if(Tile.Index==Index) continue;
        Tile.Index=Index;
        const double Start=Index*ChunkLenCm,End=Start+ChunkLenCm;
        BuildStationRows(Start, End, Tile.StationRows);
        TArray<FRoadRow> Rows;
        Rows.Reserve(Tile.StationRows.Num());
        for (double S : Tile.StationRows) Rows.Add({S, ApexPath::FrameAt(S), ApexPath::ElevationAt(S), ApexRegions::BlendAt(S)});
        {
            FStrip Asphalt, Paint, RoadDetail, Rail, Sign;
            BuildRoadGeometry(Asphalt, RoadDetail, Paint, Rows, Start, End);
            Roadside::AppendSites(Paint, Sign, Start, End, Season);
            BuildRailGeometry(Rail, Start, End);
            Asphalt.Commit(Tile.Ground, RoadSection::Asphalt);
            Paint.Commit(Tile.Ground, RoadSection::Paint);
            RoadDetail.Commit(Tile.Ground, RoadSection::Detail);
            Rail.Commit(Tile.Ground, RoadSection::Rail);
            Sign.Commit(Tile.Ground, RoadSection::Sign);
        }
        FStrip Marsh, Terrain, Wall;
        BuildWetland(Marsh,Start,End);
        Marsh.Commit(Tile.Ground, RoadSection::Wetland);
        BuildTerrainSide(Terrain, Wall, Rows, false, Season);
        BuildTerrainSide(Terrain, Wall, Rows, true, Season);
        Terrain.Commit(Tile.Ground, RoadSection::Shoulder);
        Wall.Commit(Tile.Ground, RoadSection::Retaining);
        BuildProps(Start, End, Climate[ApexRegions::Index((Start+End)*.5)], Tile.Props, Rows);
        for (int32 Slot : {PropSlot::Grass,PropSlot::GrassB,PropSlot::Flower,PropSlot::FlowerB,
            PropSlot::Fern,PropSlot::Bush,PropSlot::Calathea,PropSlot::Anthurium})
            GrassPress.Bind(Tile.Props[Slot].Get(),Slot==PropSlot::Bush);
    }

    // Non-overlapping world-space terrain grid surrounding the curved near
    // ribbon. Tiles are 280 m squares on a fixed 7 m world grid; the window is
    // 5x5 tiles centered on the focus station's world position.
    if (!TerrainTiles.Num())
    {
        TerrainTiles.SetNum(TerrainGridWindow);
        for (int32 I = 0; I < TerrainTiles.Num(); ++I)
        {
            auto* Mesh = NewObject<UProceduralMeshComponent>(this);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetupAttachment(RootComponent);
            AddInstanceComponent(Mesh);
            Mesh->SetMaterial(0, TerrainMaterial);
            Mesh->SetMaterial(1, WaterMaterial);
            Mesh->RegisterComponent();
            TerrainTiles[I].Mesh = Mesh;
        }
    }
    // Bias the surrounding grid window slightly ahead of the focused station cell.
    const double TerrainHintS = (double(NewCell)+.5) * ChunkLenCm;
    const FVector FocusWorld = ApexPath::CenterAt(TerrainHintS);
    // Cull whole instance batches before submitting them for individual LOD
    // and lighting work. World bounds keep the opposite leg of hairpins visible.
    // Cover both ends of the current cell plus a camera and run-off margin.
    for (const FApexRoadTile& Tile : Tiles)
    {
        for (UInstancedStaticMeshComponent* Batch : Tile.Props)
        {
            const double Range = Batch->InstanceEndCullDistance + ChunkLenCm * .5 + 5000.;
            const bool bVisible = Batch->GetInstanceCount() > 0 &&
                (Batch->InstanceEndCullDistance <= 0 ||
                Batch->Bounds.GetBox().ComputeSquaredDistanceToPoint(FocusWorld) <= Range * Range);
            if (Batch->IsVisible() != bVisible) Batch->SetVisibility(bVisible);
        }
    }
    const int32 FocusTileX = FMath::FloorToInt(FocusWorld.X / TerrainGridTileCm);
    const int32 FocusTileY = FMath::FloorToInt(FocusWorld.Y / TerrainGridTileCm);
    if (FocusTileX != TerrainGridFocusX || FocusTileY != TerrainGridFocusY)
    {
        TerrainGridFocusX = FocusTileX;
        TerrainGridFocusY = FocusTileY;
        for (int32 Y = FocusTileY - TerrainGridWindowRadius; Y <= FocusTileY + TerrainGridWindowRadius; ++Y)
        {
            for (int32 X = FocusTileX - TerrainGridWindowRadius; X <= FocusTileX + TerrainGridWindowRadius; ++X)
            {
                auto& Tile = TerrainTiles[TerrainSlot(X, Y)];
                if (Tile.TileX == X && Tile.TileY == Y) continue;
                Tile.TileX = X;
                Tile.TileY = Y;
                FStrip GridStrip, GridWater;
                BuildWorldTerrainTile(GridStrip, GridWater, X, Y, Season, TerrainHintS);
                GridStrip.Commit(Tile.Mesh, 0);
                GridWater.Commit(Tile.Mesh, 1);
            }
        }
    }

    // Parish church landmarks for the streamed road window. Rebuilt with the
    // cell so the 9 km loop repeats identically on every lap.
    if (Chapels)
    {
        Chapels->ClearInstances();
        if (Chapels->GetStaticMesh())
        {
            const double WindowStart = double(NewCell - Behind) * ChunkLenCm;
            const double WindowEnd = double(NewCell + Ahead) * ChunkLenCm;
            const double Cycle = ApexPath::CycleLengthCm;
            TArray<FTransform> Transforms;
            for (double Offset = FMath::FloorToDouble(WindowStart / Cycle) * Cycle; Offset < WindowEnd; Offset += Cycle)
            {
                for (const Roadside::FSite& Site : Roadside::Sites)
                {
                    if (Site.Feature != Roadside::EFeature::Chapel) continue;
                    const double S = Offset + Site.StationM * 100.0;
                    if (S < WindowStart - 2000.0 || S > WindowEnd + 2000.0) continue;
                    Roadside::FChapelPlacement Placement;
                    if (!Roadside::ComputeChapelPlacement(Site, Offset, Season, Placement)) continue;
                    Transforms.Add(FTransform(FRotator(0.0, Placement.YawDeg, 0.0), Placement.Location, FVector::OneVector));
                }
            }
            if (Transforms.Num() > 0) Chapels->AddInstances(Transforms, false, false, false);
        }
    }

    // World-diversity landmarks (touge gate/shrine/lodge, hairpin furniture,
    // lakeside boathouse, desert arch/outpost/motel/oasis, castle ruins).
    if (LandmarkComponents.Num() == Landmarks::Count)
    {
        TArray<TArray<FTransform>> PerKind;
        Landmarks::CollectInstances(double(NewCell - Behind) * ChunkLenCm, double(NewCell + Ahead) * ChunkLenCm, Season, PerKind);
        LandmarkInstanceCount = 0;
        for (int32 I = 0; I < Landmarks::Count; ++I)
        {
            UInstancedStaticMeshComponent* C = LandmarkComponents[I].Get();
            if (!C) continue;
            C->ClearInstances();
            if (C->GetStaticMesh() && PerKind.IsValidIndex(I) && PerKind[I].Num() > 0)
            {
                C->AddInstances(PerKind[I], false, false, false);
                LandmarkInstanceCount += PerKind[I].Num();
            }
        }
    }
    ApexPassDetails::Update(*this, (NewCell - Behind) * ChunkLenCm, (NewCell + Ahead) * ChunkLenCm);
    ApexStructureCollision::Rebuild(*this);
}
