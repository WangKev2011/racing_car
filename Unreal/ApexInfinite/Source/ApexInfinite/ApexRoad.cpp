#include "ApexRoad.h"
#include "Algo/BinarySearch.h"
#include "ApexSeasons.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "ApexRoadPath.h"

namespace
{
constexpr double ApexPi = 3.14159265358979323846;
constexpr double ZoneLenM = 1000.0;
constexpr double CycleLenM = 9000.0;
constexpr double BlendHalfM = 90.0;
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
        {Hex(0xfff1d6),3.05,32,47, Hex(0xcfe4ff),Hex(0x6f9c62),0.58, Hex(0xd8e9f6),0.0019, Hex(0xffffff),Hex(0xc6d5e8),
         Hex(0x6b913e),Hex(0x9ab458),Hex(0xb2b667),Hex(0xc5b278),Hex(0x8f8882),Hex(0xf2f6fb),Hex(0x93836f),
         Hex(0xff9cc6),Hex(0xffd0e2),Hex(0x729844), Hex(0x2f8060),Hex(0x3f9670),Hex(0x58a880),
         Hex(0x5fb84e),Hex(0xff78ae),Hex(0xffe98a),Hex(0x4f9a5c),Hex(0x52ab52), Hex(0xd6e4f2),Hex(0xbdb4d6),0.30,0.72},
        // 1 spring mountain
        {Hex(0xfff4e0),2.85,52,41, Hex(0xc6e0f8),Hex(0x4f8256),0.62, Hex(0xcfe6ef),0.0026, Hex(0xf8fcff),Hex(0xbfd0de),
         Hex(0x35853f),Hex(0x61ad50),Hex(0x22623a),Hex(0xa6dd82),Hex(0x8a8682),Hex(0xf2f6fb),Hex(0x857f75),
         Hex(0x6cc65e),Hex(0x3f9e52),Hex(0xb4e784), Hex(0x186a4a),Hex(0x268858),Hex(0x40a070),
         Hex(0x4fae60),Hex(0xfff0a8),Hex(0xffb6d2),Hex(0x4f9a5c),Hex(0x4fa65c), Hex(0xc4dce8),Hex(0x93aec2),0.95,1.0},
        // 2 spring lake
        {Hex(0xfff9e4),3.15,24,53, Hex(0xd0eeff),Hex(0x5f9f8c),0.60, Hex(0xd0edf0),0.0017, Hex(0xffffff),Hex(0xc4d9e6),
         Hex(0x46a75c),Hex(0x78c572),Hex(0xf286b0),Hex(0xffbcdc),Hex(0x8f9894),Hex(0xf2f7fb),Hex(0x929786),
         Hex(0x7fd274),Hex(0xffc2dc),Hex(0x4bb37e), Hex(0x2f8872),Hex(0x3f9e82),Hex(0x58b294),
         Hex(0x5cba72),Hex(0xff8cbc),Hex(0xfff2b0),Hex(0x4f9a5c),Hex(0x62b884), Hex(0xc8e4ee),Hex(0xa6c1d8),0.20,0.70},
        // 3 summer plains (wheat)
        {Hex(0xfff3cc),3.40,38,60, Hex(0xc8e2ff),Hex(0xa88f44),0.60, Hex(0xcde4f6),0.0019, Hex(0xffffff),Hex(0xbdd0e4),
         Hex(0xb98f26),Hex(0xd4a934),Hex(0x6aa845),Hex(0xe3b944),Hex(0x9a917e),Hex(0xf2f6fb),Hex(0xa78f60),
         Hex(0x4f9e3e),Hex(0x74bd4c),Hex(0x348a3e), Hex(0x2f7f52),Hex(0x1f6e44),Hex(0x4a9460),
         Hex(0xc9a83a),Hex(0xffd24a),Hex(0xffe38a),Hex(0x5f9c50),Hex(0x7a9a42), Hex(0xc2daf0),Hex(0xa4bcda),0.20,0.72},
        // 4 summer mountain
        {Hex(0xfff6dc),3.35,48,56, Hex(0xbfdcff),Hex(0x447a58),0.62, Hex(0xc4e2f4),0.0025, Hex(0xffffff),Hex(0xb6c9e0),
         Hex(0x2f7c3f),Hex(0x5aa84f),Hex(0x1d5c34),Hex(0x98d47e),Hex(0x807d7a),Hex(0xf2f7fc),Hex(0x7f7a70),
         Hex(0x2f9c50),Hex(0x5cc25c),Hex(0x1f864c), Hex(0x12603f),Hex(0x217c4f),Hex(0x38925f),
         Hex(0x49a852),Hex(0xffd24a),Hex(0xff8a5a),Hex(0x4f9a5c),Hex(0x3f9550), Hex(0xb6d4ec),Hex(0x7f9fc4),1.0,1.0},
        // 5 summer desert
        {Hex(0xfff5e4),3.20,28,43, Hex(0xd6e6fa),Hex(0xb19b7d),0.60, Hex(0xdcccb8),0.0023, Hex(0xffeccb),Hex(0xe8c193),
         Hex(0xc5a47c),Hex(0xdabe97),Hex(0xa57a55),Hex(0xe0bd91),Hex(0x976e55),Hex(0xdab797),Hex(0xb79977),
         Hex(0x8a9a4a),Hex(0xa08a48),Hex(0x6f8c42), Hex(0x5a7a45),Hex(0x4a6a3a),Hex(0x708a50),
         Hex(0xbb9645),Hex(0xff7f3a),Hex(0xffb84a),Hex(0x3f8f4e),Hex(0x998a48), Hex(0xf2cd96),Hex(0xc99258),0.0,0.88},
        // 6 autumn plains (maple)
        {Hex(0xffd28e),2.95,40,29, Hex(0xd6d6ec),Hex(0xa87a48),0.60, Hex(0xf0d0aa),0.0024, Hex(0xffecd2),Hex(0xd9b696),
         Hex(0xab7c36),Hex(0xcf9a46),Hex(0xc45e2c),Hex(0xdea44a),Hex(0x90806e),Hex(0xf4efe8),Hex(0x99825f),
         Hex(0xff7f2c),Hex(0xd93a24),Hex(0xffb837), Hex(0x536c40),Hex(0x3f5c32),Hex(0x6f7e42),
         Hex(0xbd944a),Hex(0xff6e2e),Hex(0xffc65a),Hex(0x7f7c40),Hex(0xa36c32), Hex(0xecc8a4),Hex(0xd2a17e),0.25,0.72},
        // 7 autumn mountain
        {Hex(0xffbe78),2.80,46,22, Hex(0xdbc6d2),Hex(0x865a44),0.58, Hex(0xe9bf9a),0.0030, Hex(0xffdcbe),Hex(0xcf9f86),
         Hex(0x99522e),Hex(0xbd7c3e),Hex(0x6c3f28),Hex(0xd0944c),Hex(0x82705f),Hex(0xf0e6dc),Hex(0x876f5e),
         Hex(0xd9371f),Hex(0xff7d2c),Hex(0xffb83f), Hex(0x3f5432),Hex(0x5c5c32),Hex(0xc07a2c),
         Hex(0xab743c),Hex(0xff8a48),Hex(0xffc866),Hex(0x7a6c3a),Hex(0x8a5230), Hex(0xe6bc9c),Hex(0xb98468),0.80,1.0},
        // 8 autumn desert (gobi)
        {Hex(0xffcc80),3.05,36,27, Hex(0xf0d6b6),Hex(0xb88852),0.60, Hex(0xeecb98),0.0028, Hex(0xffe4c2),Hex(0xd6b18c),
         Hex(0xcc923e),Hex(0xe0ae60),Hex(0xa3663a),Hex(0xecbc6e),Hex(0xb56a3c),Hex(0xe8b878),Hex(0xac8252),
         Hex(0xc9923c),Hex(0xb87a32),Hex(0xdcaa48), Hex(0x7a7a40),Hex(0x6a6a38),Hex(0x8f8a48),
         Hex(0xb98a45),Hex(0xffa44a),Hex(0xffcc78),Hex(0x7a8c4c),Hex(0xa67c3e), Hex(0xe9c696),Hex(0xbe8c5a),0.0,0.88},
        // Winter daylight: warm low sun, cool skylight and patchy snow over dark rock.
        {Hex(0xffedcf),2.55,38,23, Hex(0xcadcf2),Hex(0xc2cbd2),.66, Hex(0xc0d4e0),.0027, Hex(0xf5f8fa),Hex(0xafc3d5),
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
const FZoneDef ZoneDefs[9] = {
    {0, false, 1},  // spring blossom plains
    {1, false, 1},  // spring emerald pass
    {0, true, 1},   // spring lakeside
    {0, false, 1},  // summer golden fields
    {1, false, -1}, // summer alpine ridge
    {2, false, 1},  // summer scorched dunes
    {0, false, 1},  // autumn maple meadows
    {1, false, 1},  // autumn crimson ridge
    {2, false, 1},  // autumn golden gobi
};
const uint32 ZoneAccents[9] = {0xffb7d5, 0x9fe6a0, 0x7fe3d4, 0xffd35a, 0x5fe08a, 0xff9a4d, 0xff8e4a, 0xff7a5c, 0xffc46b};

int32 PaletteIndex(int32 Zone, int32 Season)
{
    const FZoneDef& D = ZoneDefs[FMath::Clamp(Zone, 0, 8)];
    if(Season==ApexSeasons::Winter) return 9;
    const int32 SeasonBase = Season == 0 ? 0 : Season == 1 ? 3 : 6;
    if (D.Biome == 2) return Season == 2 ? 8 : 5;
    if (Season == 0 && D.bLake) return 2;
    return SeasonBase + (D.Biome == 1 ? 1 : 0);
}
int32 ZoneAtSM(double S)
{
    const double Sc = FMath::Max(0.0, S);
    const int32 Z = FMath::FloorToInt(Sc / ZoneLenM) % 9;
    return Z < 0 ? Z + 9 : Z;
}

struct FBlend
{
    int32 A = 0, B = 0, Zone = 0, Cycle = 0;
    double T = 0.0, Local = 0.0;
};
FBlend ComputeBlend(double SM)
{
    FBlend Out;
    const double Sc = FMath::Max(0.0, SM);
    const int32 ZIndex = FMath::FloorToInt(Sc / ZoneLenM);
    const int32 Zone = ((ZIndex % 9) + 9) % 9;
    const double Local = Sc - double(ZIndex) * ZoneLenM;
    Out.Zone = Zone;
    Out.Cycle = FMath::FloorToInt(double(ZIndex) / 9.0);
    Out.Local = Local;
    if (Local >= ZoneLenM - BlendHalfM)
    {
        Out.A = Zone;
        Out.B = (Zone + 1) % 9;
        Out.T = 0.5 * SmoothStep(0.0, BlendHalfM, Local - (ZoneLenM - BlendHalfM));
    }
    else if (Local < BlendHalfM && ZIndex > 0)
    {
        Out.A = (Zone + 8) % 9;
        Out.B = Zone;
        Out.T = 0.5 + 0.5 * SmoothStep(0.0, BlendHalfM, Local);
    }
    else
    {
        Out.A = Zone;
        Out.B = Zone;
        Out.T = 0.0;
    }
    return Out;
}

/* ------------------------------------------------------------------ */
/*  Lake and terrain sampler (port of web world-terrain.ts)            */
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
    return W * SmoothStep(18.0, 44.0, LatM) * (1.0 - SmoothStep(205.0, 250.0, LatM));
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
double ZoneRel(int32 Zone, double S, double Lat, int32 SD)
{
    const FZoneDef& Def = ZoneDefs[Zone];
    const double d = FMath::Abs(Lat);
    const double Side = Lat >= 0.0 ? 1.0 : -1.0;
    // Soft gravel shoulder tucked just below the asphalt edge; the extra drop
    // guarantees terrain never peeks through the road on tight bends.
    double h = -0.035 - 0.030 * SmoothStep(5.8, 8.4, d);
    if (Def.Biome == 0)
    {
        const double Lead = SmoothStep(10.0, 36.0, d);
        const double Hill = SmoothStep(16.0, 80.0, d);
        const double Roll = Fbm(S * 0.0048 + 3.7, Lat * 0.0048 + 11.3, SD + 101, 2) * 2.0 - 1.0;
        const double Fine = VNoise(S * 0.022 + 1.1, Lat * 0.022 + 5.7, SD + 102) * 2.0 - 1.0;
        const double Broad = SmoothStep(40.0, 255.0, d);
        const double BroadH = Fbm(S * 0.0017 + 20.3, Lat * 0.0017 + 7.9, SD + 103, 2) - 0.38;
        h += Lead * 1.15 + Hill * (2.4 * Roll + 0.45 * Fine) + Broad * (15.0 * BroadH);
        if (Def.bLake && Lat > 18.0)
        {
            const double W = LakeMask(S, Lat);
            if (W > 0.0)
            {
                const double Bed = -4.2 - 1.3 * SmoothStep(44.0, 110.0, Lat);
                h = h * (1.0 - W) + Bed * W;
            }
        }
    }
    else if (Def.Biome == 1)
    {
        const double Up = Side * double(Def.UpSide);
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
    else
    {
        const double DunePhase = S * 0.043 + Lat * 0.031 + 1.25 * FMath::Sin(S * 0.0085 + 0.8) + 0.75 * FMath::Sin(Lat * 0.013 + 2.1);
        const double Dune = FMath::Pow(0.5 + 0.5 * FMath::Sin(DunePhase), 1.35);
        const double AmpMod = 0.62 + 0.38 * VNoise(S * 0.006 + 5.1, Lat * 0.004 + 2.3, SD + 131);
        const double DuneH = SmoothStep(8.4, 58.0, d) * (2.6 + 8.2 * Dune) * AmpMod;
        const double Pan = SmoothStep(50.0, 250.0, d) * (Fbm(S * 0.0026 + 11.7, Lat * 0.0026 + 3.9, SD + 132, 2) - 0.42) * 13.0;
        // Reserve the eroded flat-topped formations for the rocky Gobi.
        h += DuneH + Pan + (Zone == 8 ? MesaField(S, Lat, SD) : 0.0);
    }
    return h;
}

double RelHeight(double SM, double LatM, int32 Season)
{
    const FBlend B = ComputeBlend(SM);
    const double Ha = ZoneRel(B.A, SM, LatM, SeedInt);
    double H = Ha;
    if (B.B != B.A && B.T > 0.0)
    {
        const double Hb = ZoneRel(B.B, SM, LatM, SeedInt);
        H = Ha + (Hb - Ha) * B.T;
    }
    // Far layered mountain ranges beyond the near terrain ribbon.
    const double d = FMath::Abs(LatM);
    if (d > 260.0)
    {
        // Leave the skyline to the panoramic mountain ranges. These nearer
        // foothills supply parallax, strongest on mountain roads.
        auto FoothillRelief = [Season](int32 Zone) {
            const double Scale = ZoneDefs[Zone].Biome == 1 ? 0.39 : 0.19;
            return Scale * LookAt(PaletteIndex(Zone, Season)).Relief;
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

FLinearColor ZoneTerrainColor(int32 Zone, double S, double Lat, double HRel, double NY, int32 Season)
{
    const FZoneDef& Def = ZoneDefs[Zone];
    const FLook& C = LookAt(PaletteIndex(Zone, Season));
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
        return LerpColor(Out,C.Shoulder,.48*(1.-SmoothStep(6.,10.,d)));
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
    const double Sh = 1.0 - SmoothStep(6.6, 9.6, d + Jitter);
    if (Sh > 0.001) Out = LerpColor(Out, C.Shoulder, Sh * 0.9);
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

FLinearColor TerrainColor(double SM, double LatM, double HRel, double NY, int32 Season)
{
    const FBlend B = ComputeBlend(SM);
    FLinearColor Out = ZoneTerrainColor(B.A, SM, LatM, HRel, NY, Season);
    if (B.B != B.A && B.T > 0.0)
    {
        Out = LerpColor(Out, ZoneTerrainColor(B.B, SM, LatM, HRel, NY, Season), B.T);
    }
    return Out;
}

struct FAtmosLook
{
    FLinearColor SunColor, HemiSky, HemiGround, FogColor, CloudColor;
    double SunIntensity, SunAzimuth, SunElevation, HemiIntensity, FogDensity;
};
FAtmosLook BlendAtmos(double SM, int32 Season)
{
    const FBlend B = ComputeBlend(SM);
    const FLook& A = LookAt(PaletteIndex(B.A, Season));
    const FLook& C = LookAt(PaletteIndex(B.B, Season));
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
    Out.CloudColor = LerpColor(A.CloudColor, C.CloudColor, T);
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

double OriginalTerrainZ(double S, double LatM, int32 Season)
{
    const double SM = S * 0.01;
    const double H = RelHeight(SM, LatM, Season);
    return ApexPath::ElevationAt(S) + H * 100.0;
}

// Terrain world Z with clearance cut under every nearby road branch. This is
// what prevents folded switchback terrain from covering an adjacent leg.
double CarvedTerrainZ(double S, double LatM, int32 Season)
{
    double Z = OriginalTerrainZ(S, LatM, Season);
    const FVector P = ApexPath::PointAt(S, LatM * 100.0);
    FApexRoadNearest Hit;
    if (ApexPath::NearestRoad(P, S, Hit) && Hit.Distance < 1800.0)
    {
        const double Weight = 1.0 - SmoothStep(1000.0, 1800.0, Hit.Distance);
        const double Target = FMath::Min(Z, Hit.RoadZ - 6.0);
        Z = Z + (Target - Z) * Weight;
    }
    return Z;
}

bool PropBlockedByOtherRoad(double S, double LatM, int32 Season)
{
    const FVector P = ApexPath::PointAt(S, LatM * 100.0);
    FApexRoadNearest Hit;
    if (!ApexPath::NearestRoad(P, S, Hit)) return false;
    const double DS = FMath::Abs(Hit.Station - S);
    if (DS <= 2500.0) return false; // own branch shoulder
    return Hit.Distance < 1200.0;   // keep folded adjacent branch clear
}

constexpr double NearRibbonRadiusCm = 1650.0;
constexpr double TerrainGridStepCm = 700.0;
constexpr double TerrainGridTileCm = 28000.0;
constexpr int32 TerrainGridCellsPerTile = 40;
constexpr int32 TerrainGridWindowRadius = 2;
constexpr int32 TerrainGridWindow = 5 * 5;
constexpr double WorldTerrainLowRadiusCm = 1590.0;
constexpr double WorldTerrainFadeCm = 1650.0;
constexpr double WorldTerrainNearMarginCm = 1500.0;
constexpr double WorldTerrainShelfDropCm = 15.0;

// Single-valued world-space terrain height field: nearest road branch supplies
// elevation/biome, and cells near any road lane are lowered below the lowest
// nearby road so the world grid can never poke through a driving lane.
double HinterlandZ(double X, double Y)
{
    const double Hills=Fbm(X*.000033+4.1,Y*.000033-1.8,SeedInt+675,3);
    const double Ridges=VNoise(X*.000085+7.4,Y*.000085+2.9,SeedInt+676);
    return 6200.*(Hills-.38)+950.*(Ridges-.5);
}

double BlendLandscape(double X,double Y,const FApexRoadNearest& Hit,double Relief,double MinNearZ,bool bNear)
{
    const double LocalZ=Hit.RoadZ+Relief*100.;
    // Two equally close road legs can have different elevations and biomes.
    // Blend onto a single world-space height field before reaching the skyline.
    const double Lake=LakeMask(Hit.Station*.01,Hit.Lateral*.01);
    const double Blend=SmoothStep(2400.,9200.,Hit.Distance)*(1.-Lake);
    double Z=FMath::Lerp(LocalZ,HinterlandZ(X,Y),Blend);
    if(bNear)
    {
        const double Shelf=1.-SmoothStep(WorldTerrainLowRadiusCm,WorldTerrainFadeCm,Hit.Distance);
        Z=FMath::Lerp(Z,FMath::Min(Z,MinNearZ-WorldTerrainShelfDropCm),Shelf);
    }
    return Z;
}

double WorldTerrainHeight(double X, double Y, double HintS, int32 Season)
{
    FApexRoadNearest Hit;
    double MinNearZ = 0.0;
    bool bNear = false;
    if (!ApexPath::QueryTerrainRoad(FVector(X, Y, 0.0), HintS, WorldTerrainLowRadiusCm, WorldTerrainNearMarginCm,
        Hit, MinNearZ, bNear))
    {
        return HinterlandZ(X,Y);
    }
    const double SM = Hit.Station * 0.01;
    const double LatM = Hit.Lateral * 0.01;
    const double HRel = RelHeight(SM, LatM, Season);
    return BlendLandscape(X,Y,Hit,HRel,MinNearZ,bNear);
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

    int32 AddVertex(const FVector& P, const FVector& N, const FVector2D& UV, const FLinearColor& C)
    {
        const int32 I = Points.Num();
        Points.Add(P); Normals.Add(N); UVs.Add(UV); Colors.Add(C);
        return I;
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
    void Commit(UProceduralMeshComponent* Mesh, int32 Section) const
    {
        if (!Mesh || Points.Num() == 0) return;
        Mesh->CreateMeshSection_LinearColor(Section, Points, Indices, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
    }
};

void AddInstanceColored(UInstancedStaticMeshComponent* Comp, const FTransform& T, const FLinearColor& Col)
{
    if (!Comp || !Comp->GetStaticMesh()) return;
    const int32 Index = Comp->AddInstance(T, false);
    if (Index >= 0)
    {
        Comp->SetCustomDataValue(Index, 0, Col.R, false);
        Comp->SetCustomDataValue(Index, 1, Col.G, false);
        Comp->SetCustomDataValue(Index, 2, Col.B, false);
    }
}

void BuildRoadGeometry(FStrip& Asphalt, FStrip& RoadDetail, FStrip& Paint, const TArray<double>& Rows, double StartS, double EndS)
{
    static const double LatM[] = {-5.8, -4.2, -2.9, -1.4, 0.0, 1.4, 2.9, 4.2, 5.8};
    const int32 Cols = UE_ARRAY_COUNT(LatM);
    const int32 RowCount = Rows.Num();
    const int32 Base = Asphalt.Points.Num();
    for (int32 r = 0; r < RowCount; ++r)
    {
        const double S = Rows[r];
        const double SM = S * 0.01;
        const double H = FMath::DegreesToRadians(ApexPath::HeadingDeg(S));
        const double dZ = TrackGrade(S);
        FVector N(-dZ * FMath::Cos(H), -dZ * FMath::Sin(H), 1.0);
        N.Normalize();
        for (int32 c = 0; c < Cols; ++c)
        {
            const double Lat = LatM[c];
            const double AbsLat = FMath::Abs(Lat);
            const double WearNoise = VNoise(SM * 0.08 + 2.3, Lat * 0.42 + 5.1, SeedInt + 510);
            const double Track1 = FMath::Exp(-FMath::Square((AbsLat - 2.05) / 0.42));
            const double Track2 = FMath::Exp(-FMath::Square((AbsLat - 3.65) / 0.42));
            const double Wear = 0.955 - 0.085 * FMath::Max(Track1, Track2) + 0.075 * (WearNoise - 0.5);
            const double Dust = SmoothStep(4.5, 5.8, AbsLat) * 0.14;
            const FLinearColor Col(
                float(FMath::Clamp(Wear + Dust, 0.55, 1.0)),
                float(FMath::Clamp(Wear + Dust * 0.72, 0.55, 1.0)),
                float(FMath::Clamp(Wear + Dust * 0.38, 0.55, 1.0)),
                1.f);
            const FVector P = TrackPoint(S, Lat * 100.0, 0.0);
            Asphalt.AddVertex(P, N, FVector2D((Lat + 5.8) / 4.8, S / 480.0), Col);
        }
    }
    for (int32 r = 0; r < RowCount - 1; ++r)
    {
        for (int32 c = 0; c < Cols - 1; ++c)
        {
            const int32 A = Base + r * Cols + c;
            const int32 B = Base + (r + 1) * Cols + c;
            const int32 C = Base + (r + 1) * Cols + c + 1;
            const int32 D = Base + r * Cols + c + 1;
            Asphalt.Indices.Append({A, C, B, A, D, C});
        }
    }
    auto AddRoadQuad = [](FStrip& Strip, FVector A, FVector B, FVector C, FVector D, const FLinearColor& Col)
    {
        if (FVector::CrossProduct(B - A, D - A).Z < 0.0) Swap(B, D);
        Strip.AddQuad(A, B, C, D, Col);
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
        for (int32 i = 0; i < N; ++i)
        {
            const double A = S0 + (S1 - S0) * double(i) / double(N);
            const double B = S0 + (S1 - S0) * double(i + 1) / double(N);
            AddRoadQuad(Strip, TrackPoint(A, Lat0, Z), TrackPoint(B, Lat0, Z), TrackPoint(B, Lat1, Z), TrackPoint(A, Lat1, Z), Col);
        }
    };

    // Lane paint: solid warm-white edge lines and a dashed yellow centreline.
    const FLinearColor Edge = Hex(0xf2f0e4);
    const FLinearColor Centre = Hex(0xf6d46a);
    for (int32 r = 0; r < RowCount - 1; ++r)
    {
        const double S0 = Rows[r];
        const double S1 = Rows[r + 1];
        if (S1 - S0 < 1e-4) continue;
        AddRoadQuad(Paint, TrackPoint(S0, -550.0, 1.8), TrackPoint(S1, -550.0, 1.8), TrackPoint(S1, -535.0, 1.8), TrackPoint(S0, -535.0, 1.8), Edge);
        AddRoadQuad(Paint, TrackPoint(S0, 535.0, 1.8), TrackPoint(S1, 535.0, 1.8), TrackPoint(S1, 550.0, 1.8), TrackPoint(S0, 550.0, 1.8), Edge);
    }
    for (double X = StartS; X < EndS - 0.5; X += 1000.0)
    {
        const double D0 = X + 250.0;
        const double D1 = X + 720.0;
        for (int32 Seg = 0; Seg < 3; ++Seg)
        {
            const double A = D0 + (D1 - D0) * double(Seg) / 3.0;
            const double B = D0 + (D1 - D0) * double(Seg + 1) / 3.0;
            AddRoadQuad(Paint, TrackPoint(A, -7.0, 2.0), TrackPoint(B, -7.0, 2.0), TrackPoint(B, 7.0, 2.0), TrackPoint(A, 7.0, 2.0), Centre);
        }
    }

    // Asphalt surface details: dark repair patches, transverse tar seams and
    // longitudinal sealed cracks, deterministic per 100 m chunk.
    const int32 Chunk0 = FMath::FloorToInt(StartS / PropChunkCm);
    const int32 Chunk1 = FMath::FloorToInt((EndS - 0.5) / PropChunkCm);
    for (int32 Ci = Chunk0; Ci <= Chunk1; ++Ci)
    {
        const double BaseS = double(Ci) * PropChunkCm;
        FApexRng Rng(ApexHash(Ci, SeedInt, 5301));
        if (Rng.Next() < 0.62)
        {
            const double S0 = BaseS + Rng.Range(500.0, 8000.0);
            const double S1 = S0 + Rng.Range(180.0, 620.0);
            const double Lane = Rng.Next() < 0.5 ? -1.0 : 1.0;
            const double W = Rng.Range(160.0, 280.0);
            const double CenterLat = Lane * Rng.Range(2.55, 3.15) * 100.0;
            AddStripRange(RoadDetail, S0, S1, CenterLat - W * 0.5, CenterLat + W * 0.5, 0.70, Hex(0x36393e));
        }
        if (Rng.Next() < 0.72)
        {
            const double Ss = BaseS + Rng.Range(300.0, 9500.0);
            const double Width = Rng.Range(7.0, 14.0);
            const double L0 = -Rng.Range(180.0, 540.0);
            const double L1 = Rng.Range(180.0, 540.0);
            AddStripRange(RoadDetail, Ss, Ss + Width, L0, L1, 0.75, Hex(0x1d1f22));
        }
        if (Rng.Next() < 0.55)
        {
            const double S0 = BaseS + Rng.Range(200.0, 6500.0);
            const double Len = Rng.Range(1200.0, 3600.0);
            double Lat = Rng.Range(-460.0, 460.0);
            const double W = Rng.Range(4.5, 9.0);
            constexpr int32 Segs = 4;
            double PrevS = S0;
            double PrevLat = Lat;
            for (int32 SEG = 1; SEG <= Segs; ++SEG)
            {
                const double NextS = S0 + Len * double(SEG) / double(Segs);
                const double NextLat = FMath::Clamp(Lat + Rng.Range(-28.0, 28.0), -520.0, 520.0);
                AddStripRange(RoadDetail, PrevS, NextS, FMath::Min(PrevLat, NextLat) - W * 0.5, FMath::Max(PrevLat, NextLat) + W * 0.5, 0.78, Hex(0x202226));
                PrevS = NextS;
                PrevLat = NextLat;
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
            if (Xc < StartS || Xc >= EndS) continue;
            const double Xa = Xc + 100.0;
            const double Xb = Xc - 110.0;
            const double WingLat = 165.0;
            const double Thick = 36.0;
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
}

void BuildTerrainSide(FStrip& Terrain, const TArray<double>& Rows, bool bRight, int32 Season)
{
    // Safe road-relative ribbon only (16.5 m): min curve radius is 22 m and the
    // tightest folded centerlines are 44 m apart, so these ribbons never fold
    // over each other or another leg. Surrounding terrain is a world XY grid.
    static const double DistM[] = {5.8, 6.3, 7.0, 7.8, 8.4, 9.5, 11.0, 12.5, 14.0, 15.5, 16.5};
    const int32 Cols = UE_ARRAY_COUNT(DistM);
    const int32 RowCount = Rows.Num();
    TArray<FVector> Pos;
    TArray<double> HRel;
    Pos.SetNumUninitialized(RowCount * Cols);
    HRel.SetNumUninitialized(RowCount * Cols);
    for (int32 r = 0; r < RowCount; ++r)
    {
        const double S = Rows[r];
        const double SM = S * 0.01;
        for (int32 c = 0; c < Cols; ++c)
        {
            const double LatM = bRight ? DistM[c] : -DistM[Cols - 1 - c];
            const int32 I = r * Cols + c;
            HRel[I] = RelHeight(SM, LatM, Season);
            const FVector XY = ApexPath::PointAt(S, LatM * 100.0);
            double Z = CarvedTerrainZ(S, LatM, Season);
            if (FMath::Abs(LatM) > 14.)
            {
                const double X0 = FMath::FloorToDouble(XY.X / TerrainGridStepCm) * TerrainGridStepCm;
                const double Y0 = FMath::FloorToDouble(XY.Y / TerrainGridStepCm) * TerrainGridStepCm;
                const double U = (XY.X-X0)/TerrainGridStepCm, V = (XY.Y-Y0)/TerrainGridStepCm;
                const double A = WorldTerrainHeight(X0,Y0,S,Season);
                const double C = WorldTerrainHeight(X0+TerrainGridStepCm,Y0+TerrainGridStepCm,S,Season);
                const double Edge = U>V ? WorldTerrainHeight(X0+TerrainGridStepCm,Y0,S,Season)
                                        : WorldTerrainHeight(X0,Y0+TerrainGridStepCm,S,Season);
                const double GridZ = A*(1.-FMath::Max(U,V))+C*FMath::Min(U,V)+Edge*FMath::Abs(U-V);
                Z = FMath::Lerp(Z,GridZ,SmoothStep(14.,16.5,FMath::Abs(LatM)));
            }
            Pos[I] = FVector(XY.X, XY.Y, Z);
        }
    }
    const int32 Base = Terrain.Points.Num();
    for (int32 r = 0; r < RowCount; ++r)
    {
        const double S = Rows[r];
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
            const double LatM = bRight ? DistM[c] : -DistM[Cols - 1 - c];
            const FLinearColor Col = TerrainColor(SM, LatM, HRel[I], N.Z, Season);
            Terrain.AddVertex(Pos[I], N, FVector2D(LatM * 0.14, SM * 0.14), Col);
        }
    }
    for (int32 r = 0; r < RowCount - 1; ++r)
    {
        for (int32 c = 0; c < Cols - 1; ++c)
        {
            const int32 A = Base + r * Cols + c;
            const int32 B = Base + (r + 1) * Cols + c;
            const int32 C = Base + (r + 1) * Cols + c + 1;
            const int32 D = Base + r * Cols + c + 1;
            Terrain.Indices.Append({A, C, B, A, D, C});
        }
    }
}

void BuildTerrainGeometry(FStrip& Terrain, const TArray<double>& Rows, int32 Season)
{
    BuildTerrainSide(Terrain, Rows, false, Season);
    BuildTerrainSide(Terrain, Rows, true, Season);
}

void BuildWorldWaterTile(FStrip& WaterStrip, int32 TileX, int32 TileY, double HintS)
{
    constexpr int32 N = TerrainGridCellsPerTile + 1;
    const double X0 = double(TileX) * TerrainGridTileCm;
    const double Y0 = double(TileY) * TerrainGridTileCm;
    // Cheap 3x3 station check: skip tiles nowhere near the lake zone.
    bool bMaybeLake = false;
    for (int32 SY = 0; SY < 3 && !bMaybeLake; ++SY)
    {
        for (int32 SX = 0; SX < 3 && !bMaybeLake; ++SX)
        {
            const double X = X0 + double(SX) * TerrainGridTileCm * 0.5;
            const double Y = Y0 + double(SY) * TerrainGridTileCm * 0.5;
            FApexRoadNearest Hit;
            double MinZ = 0.0;
            bool bNear = false;
            if (ApexPath::QueryTerrainRoad(FVector(X, Y, 0.0), HintS, 0.0, 0.0, Hit, MinZ, bNear))
            {
                const double Local = PositiveMod(Hit.Station * 0.01, CycleLenM);
                if (Local > 1650.0 && Local < 3300.0) bMaybeLake = true;
            }
        }
    }
    if (!bMaybeLake) return;
    TArray<FVector> Pos;
    TArray<uint8> bKeep;
    Pos.SetNumUninitialized(N * N);
    bKeep.SetNumUninitialized(N * N);
    for (int32 IY = 0; IY < N; ++IY)
    {
        for (int32 IX = 0; IX < N; ++IX)
        {
            const int32 I = IY * N + IX;
            const double X = X0 + double(IX) * TerrainGridStepCm;
            const double Y = Y0 + double(IY) * TerrainGridStepCm;
            FApexRoadNearest Hit;
            double MinZ = 0.0;
            bool bNear = false;
            uint8 bKeepThis = 0;
            double Z = ApexPath::ElevationAt(HintS) - 120.0;
            if (ApexPath::QueryTerrainRoad(FVector(X, Y, 0.0), HintS, 0.0, 0.0, Hit, MinZ, bNear))
            {
                const double SM = Hit.Station * 0.01;
                const double LatM = Hit.Lateral * 0.01;
                if (LakeSurfaceWeight(SM) > 0.01 && LatM > 14.0 && LatM < 260.0) bKeepThis = 1;
                Z = Hit.RoadZ - 120.0;
            }
            Pos[I] = FVector(X, Y, Z);
            bKeep[I] = bKeepThis;
        }
    }
    const FLinearColor Col = FLinearColor(0.03f, 0.16f, 0.20f, 1.f);
    for (int32 IY = 0; IY < N - 1; ++IY)
    {
        for (int32 IX = 0; IX < N - 1; ++IX)
        {
            const int32 A = IY * N + IX;
            const int32 B = IY * N + IX + 1;
            const int32 C = (IY + 1) * N + IX + 1;
            const int32 D = (IY + 1) * N + IX;
            if (!bKeep[A] || !bKeep[B] || !bKeep[C] || !bKeep[D]) continue;
            WaterStrip.AddQuad(Pos[A], Pos[B], Pos[C], Pos[D], Col, FVector::UpVector);
        }
    }
}

void BuildWorldTerrainTile(FStrip& Terrain, int32 TileX, int32 TileY, int32 Season, double HintS)
{
    constexpr int32 N = TerrainGridCellsPerTile + 1;
    constexpr int32 HN = N + 2; // one-cell halo for seamless normals across tile edges
    const double X0 = double(TileX) * TerrainGridTileCm;
    const double Y0 = double(TileY) * TerrainGridTileCm;
    TArray<FVector> HPos;
    TArray<double> HStationM;
    TArray<double> HLatM;
    TArray<double> HHRel;
    HPos.SetNumUninitialized(HN * HN);
    HStationM.SetNumUninitialized(HN * HN);
    HLatM.SetNumUninitialized(HN * HN);
    HHRel.SetNumUninitialized(HN * HN);
    for (int32 HY = -1; HY <= N; ++HY)
    {
        for (int32 HX = -1; HX <= N; ++HX)
        {
            const int32 HI = (HY + 1) * HN + (HX + 1);
            const double X = X0 + double(HX) * TerrainGridStepCm;
            const double Y = Y0 + double(HY) * TerrainGridStepCm;
            FApexRoadNearest Hit;
            double MinNearZ = 0.0;
            bool bNear = false;
            double SM = HintS * 0.01;
            double LM = 0.0;
            double HR = 0.0;
            double Z = 0.0;
            if (ApexPath::QueryTerrainRoad(FVector(X, Y, 0.0), HintS, WorldTerrainLowRadiusCm, WorldTerrainNearMarginCm, Hit, MinNearZ, bNear))
            {
                SM = Hit.Station * 0.01;
                LM = Hit.Lateral * 0.01;
                HR = RelHeight(SM, LM, Season);
                Z=BlendLandscape(X,Y,Hit,HR,MinNearZ,bNear);
            }
            else
            {
                Z = HinterlandZ(X,Y);
            }
            HPos[HI] = FVector(X, Y, Z);
            HStationM[HI] = SM;
            HLatM[HI] = LM;
            HHRel[HI] = HR;
        }
    }
    const int32 Base = Terrain.Points.Num();
    for (int32 IY = 0; IY < N; ++IY)
    {
        for (int32 IX = 0; IX < N; ++IX)
        {
            const int32 HI = (IY + 1) * HN + (IX + 1);
            const FVector PX = HPos[(IY + 1) * HN + (IX + 2)] - HPos[(IY + 1) * HN + IX];
            const FVector PY = HPos[(IY + 2) * HN + (IX + 1)] - HPos[IY * HN + (IX + 1)];
            FVector Normal = FVector::CrossProduct(PX, PY).GetSafeNormal();
            if (Normal.IsNearlyZero()) Normal = FVector::UpVector;
            if (Normal.Z < 0.0) Normal = -Normal;
            const FLinearColor Col = TerrainColor(HStationM[HI], HLatM[HI], HHRel[HI], Normal.Z, Season);
            Terrain.AddVertex(HPos[HI], Normal, FVector2D(HPos[HI].X / 700.0, HPos[HI].Y / 700.0), Col);
        }
    }
    for (int32 IY = 0; IY < TerrainGridCellsPerTile; ++IY)
    {
        for (int32 IX = 0; IX < TerrainGridCellsPerTile; ++IX)
        {
            const int32 A = Base + IY * N + IX;
            const int32 B = Base + IY * N + IX + 1;
            const int32 C = Base + (IY + 1) * N + IX + 1;
            const int32 D = Base + (IY + 1) * N + IX;
            Terrain.Indices.Append({A, C, B, A, D, C});
        }
    }
}

int32 ZoneForPoint(double SM, double LatM)
{
    const FBlend B = ComputeBlend(SM);
    const int32 Z = B.T < 0.5 ? B.A : B.B;
    if (Z == 2 && LatM > 15.0 && LakeSurfaceWeight(SM) > 0.02) return -1;
    return Z;
}

void BuildProps(double StartS, double EndS, int32 Season,
    UInstancedStaticMeshComponent* Broadleaf, UInstancedStaticMeshComponent* Conifer,
    UInstancedStaticMeshComponent* Bush, UInstancedStaticMeshComponent* Cactus,
    UInstancedStaticMeshComponent* Rock, UInstancedStaticMeshComponent* Grass,
    UInstancedStaticMeshComponent* Flower, UInstancedStaticMeshComponent* Decor)
{
    const int32 C0 = FMath::FloorToInt(StartS / PropChunkCm);
    const int32 C1 = FMath::FloorToInt((EndS - 0.5) / PropChunkCm);
    for (int32 Ci = C0; Ci <= C1; ++Ci)
    {
        const double BaseS = double(Ci) * PropChunkCm;
        double Frac[3] = {0.0, 0.0, 0.0};
        for (int32 K = 0; K < 5; ++K)
        {
            const double S = BaseS + (double(K) + 0.5) * 2000.0;
            const int32 Z = ZoneAtSM(S * 0.01);
            Frac[ZoneDefs[Z].Biome] += 0.2;
        }

        // Broadleaf trees / blossom & maple woods: clustered like the web route.
        {
            const int32 Count = FMath::RoundToInt(Frac[0] * 42.0 + Frac[1] * 17.0);
            if (Count > 0)
            {
                FApexRng Rng(ApexHash(Ci, SeedInt, 4101));
                struct FCluster { double Station, LatM; };
                TArray<FCluster> Clusters;
                const int32 ClusterCount = 6;
                for (int32 i = 0; i < ClusterCount; ++i)
                {
                    const double Cs = BaseS + Rng.Next() * PropChunkCm;
                    const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                    const double Cd = 16.0 + FMath::Pow(Rng.Next(), 1.55) * 115.0;
                    Clusters.Add({Cs, Side * Cd});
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
                    const double Scale = 0.72 + Rng.Next() * 0.64;
                    const double Rot = Rng.Next() * 2.0 * ApexPi;
                    const double ColPick = Rng.Next();
                    const double Jit = 0.86 + Rng.Next() * 0.26;
                    const double AD = FMath::Abs(LatM);
                    if (AD < 11.2 || AD > 184.0) continue;
                    const double SM = Station * 0.01;
                    const int32 Z = ZoneForPoint(SM, LatM);
                    if (Z < 0 || ZoneDefs[Z].Biome == 2) continue;
                    if (PropBlockedByOtherRoad(Station, LatM, Season)) continue;
                    const FLook& C = LookAt(PaletteIndex(Z, Season));
                    const FLinearColor Col = MulColor(ColPick < 0.19 ? C.LeafA : ColPick < 0.32 ? C.LeafB : C.LeafC, Jit);
                    const FVector BaseP = ApexPath::PointAt(Station, LatM * 100.0);
                    const FVector P(BaseP.X, BaseP.Y, AApexRoad::GroundAt(Station, LatM * 100.0, Season) - 25.0 * Scale);
                    AddInstanceColored(Broadleaf, FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Scale * (0.92 + Rng.Next() * 0.18), Scale)), Col);
                }
            }
        }
        // Mountain conifers.
        {
            const int32 Count = FMath::RoundToInt(Frac[1] * 60.0);
            if (Count > 0)
            {
                FApexRng Rng(ApexHash(Ci, SeedInt, 4102));
                for (int32 i = 0; i < Count; ++i)
                {
                    const double Station = BaseS + Rng.Next() * PropChunkCm;
                    const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                    const double LatM = Side * (12.0 + FMath::Pow(Rng.Next(), 1.15) * 186.0);
                    const double Scale = 0.82 + Rng.Next() * 0.78;
                    const double Sy = Scale * (0.95 + Rng.Next() * 0.25);
                    const double Rot = Rng.Next() * 2.0 * ApexPi;
                    const double ColPick = Rng.Next();
                    const double Jit = 0.85 + Rng.Next() * 0.26;
                    const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                    if (Z < 0 || ZoneDefs[Z].Biome != 1) continue;
                    if (PropBlockedByOtherRoad(Station, LatM, Season)) continue;
                    const FLook& C = LookAt(PaletteIndex(Z, Season));
                    const FLinearColor Col = MulColor(ColPick < 0.48 ? C.ConiferA : ColPick < 0.80 ? C.ConiferB : C.ConiferC, Jit);
                    const FVector BaseP = ApexPath::PointAt(Station, LatM * 100.0);
                    const FVector P(BaseP.X, BaseP.Y, AApexRoad::GroundAt(Station, LatM * 100.0, Season) - 25.0 * Scale);
                    AddInstanceColored(Conifer, FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Sy, Scale)), Col);
                }
            }
        }
        // Desert cacti.
        {
            const int32 Count = FMath::RoundToInt(Frac[2] * 14.0);
            if (Count > 0)
            {
                FApexRng Rng(ApexHash(Ci, SeedInt, 4103));
                for (int32 i = 0; i < Count; ++i)
                {
                    const double Station = BaseS + Rng.Next() * PropChunkCm;
                    const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                    const double LatM = Side * (11.5 + FMath::Pow(Rng.Next(), 1.35) * 128.0);
                    const double Scale = 0.78 + Rng.Next() * 0.72;
                    const double Rot = Rng.Next() * 2.0 * ApexPi;
                    const double Jit = 0.86 + Rng.Next() * 0.26;
                    const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                    if (Z < 0 || ZoneDefs[Z].Biome != 2) continue;
                    if (PropBlockedByOtherRoad(Station, LatM, Season)) continue;
                    const FLook& C = LookAt(PaletteIndex(Z, Season));
                    const FVector BaseP = ApexPath::PointAt(Station, LatM * 100.0);
                    const FVector P(BaseP.X, BaseP.Y, AApexRoad::GroundAt(Station, LatM * 100.0, Season) - 8.0 * Scale);
                    AddInstanceColored(Cactus, FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Scale * (0.9 + Rng.Next() * 0.3), Scale)), MulColor(C.Cactus, Jit));
                }
            }
        }
        // Boulders on mountains and deserts.
        {
            const int32 Count = FMath::RoundToInt(Frac[1] * 12.0 + Frac[2] * 14.0);
            if (Count > 0)
            {
                FApexRng Rng(ApexHash(Ci, SeedInt, 4104));
                for (int32 i = 0; i < Count; ++i)
                {
                    const double Station = BaseS + Rng.Next() * PropChunkCm;
                    const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                    const double LatM = Side * (10.5 + FMath::Pow(Rng.Next(), 1.2) * 225.0);
                    const double Big = Rng.Next() > 0.88 ? 1.7 : 1.0;
                    const double Base = (0.42 + Rng.Next() * 1.25) * Big;
                    const double Sx = Base * (0.85 + Rng.Next() * 0.4);
                    const double Sy = Base * (0.7 + Rng.Next() * 0.45);
                    const double Sz = Base * (0.85 + Rng.Next() * 0.4);
                    const double Rot = Rng.Next() * 2.0 * ApexPi;
                    const double Jit = 0.82 + Rng.Next() * 0.3;
                    const double TiltX = Rng.Range(-12.0, 12.0);
                    const double TiltZ = Rng.Range(-12.0, 12.0);
                    const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                    if (Z < 0) continue;
                    if (PropBlockedByOtherRoad(Station, LatM, Season)) continue;
                    const FLook& C = LookAt(PaletteIndex(Z, Season));
                    const FVector BaseP = ApexPath::PointAt(Station, LatM * 100.0);
                    const FVector P(BaseP.X, BaseP.Y, AApexRoad::GroundAt(Station, LatM * 100.0, Season) - 15.0 * Base);
                    AddInstanceColored(Rock, FTransform(FRotator(TiltX, FMath::RadiansToDegrees(Rot), TiltZ), P, FVector(Sx, Sy, Sz)), MulColor(C.Rock, Jit));
                }
            }
        }
        // Bushes.
        {
            const int32 Count = FMath::RoundToInt(Frac[0] * 22.0 + Frac[1] * 10.0 + Frac[2] * 12.0);
            if (Count > 0)
            {
                FApexRng Rng(ApexHash(Ci, SeedInt, 4105));
                for (int32 i = 0; i < Count; ++i)
                {
                    const double Station = BaseS + Rng.Next() * PropChunkCm;
                    const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                    const double LatM = Side * (9.6 + FMath::Pow(Rng.Next(), 1.35) * 118.0);
                    const double Scale = 0.62 + Rng.Next() * 0.9;
                    const double Rot = Rng.Next() * 2.0 * ApexPi;
                    const double ColPick = Rng.Next();
                    const double Jit = 0.86 + Rng.Next() * 0.26;
                    const int32 Z = ZoneForPoint(Station * 0.01, LatM);
                    if (Z < 0) continue;
                    if (PropBlockedByOtherRoad(Station, LatM, Season)) continue;
                    const FLook& C = LookAt(PaletteIndex(Z, Season));
                    const FLinearColor Col = MulColor(ColPick < 0.5 ? C.Bush : ColPick < 0.78 ? C.LeafC : C.ConiferB, Jit);
                    const FVector BaseP = ApexPath::PointAt(Station, LatM * 100.0);
                    const FVector P(BaseP.X, BaseP.Y, AApexRoad::GroundAt(Station, LatM * 100.0, Season) - 10.0 * Scale);
                    AddInstanceColored(Bush, FTransform(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale * (0.9 + Rng.Next() * 0.3), Scale, Scale * (0.9 + Rng.Next() * 0.3))), Col);
                }
            }
        }
        // Grass tufts and flowers.
        {
            const int32 Count = FMath::RoundToInt(Frac[0] * 150.0 + Frac[1] * 68.0 + Frac[2] * 18.0);
            if (Count > 0)
            {
                FApexRng Rng(ApexHash(Ci, SeedInt, 4106));
                for (int32 i = 0; i < Count; ++i)
                {
                    const double Station = BaseS + Rng.Next() * PropChunkCm;
                    const double Side = Rng.Next() < 0.5 ? -1.0 : 1.0;
                    const double LatM = Side * (7.1 + FMath::Pow(Rng.Next(), 2.4) * 29.0);
                    const double Scale = 0.66 + Rng.Next() * 0.94;
                    const double Rot = Rng.Next() * 2.0 * ApexPi;
                    const double ColPick = Rng.Next();
                    const double SubPick = Rng.Next();
                    const double Jit = 0.86 + Rng.Next() * 0.28;
                    const double SM = Station * 0.01;
                    const int32 Z = ZoneForPoint(SM, LatM);
                    if (Z < 0) continue;
                    if (PropBlockedByOtherRoad(Station, LatM, Season)) continue;
                    const FZoneDef& Def = ZoneDefs[Z];
                    double FlowerChance = 0.04;
                    if (Def.Biome == 0) FlowerChance = Season == 0 ? (Def.bLake ? 0.12 : 0.09) : Season == 1 ? 0.12 : 0.18;
                    else if (Def.Biome == 1) FlowerChance = 0.22;
                    const FLook& C = LookAt(PaletteIndex(Z, Season));
                    const bool bFlower = Season != ApexSeasons::Winter && ColPick < FlowerChance;
                    const FLinearColor Col = MulColor(bFlower ? (SubPick < 0.55 ? C.FlowerA : C.FlowerB) : LerpColor(C.Grass, C.GroundB, 0.58), Jit);
                    const FVector BaseP = ApexPath::PointAt(Station, LatM * 100.0);
                    const FVector P(BaseP.X, BaseP.Y, AApexRoad::GroundAt(Station, LatM * 100.0, Season) - 4.0 * Scale);
                    const FTransform T(FRotator(0.0, FMath::RadiansToDegrees(Rot), 0.0), P, FVector(Scale, Scale * (0.85 + Rng.Next() * 0.35), Scale));
                    if (bFlower) AddInstanceColored(Flower, T, Col);
                    else AddInstanceColored(Grass, T, Col);
                }
            }
        }
    }

    // Roadside delineator posts.
    for (double S = FMath::CeilToDouble(StartS / 2500.0) * 2500.0; S < EndS; S += 2500.0)
    {
        const double Yaw = ApexPath::HeadingDeg(S);
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            const double LatM = double(Side) * 6.25;
            const FVector BaseP = ApexPath::PointAt(S, LatM * 100.0);
            const FVector P(BaseP.X, BaseP.Y, CarvedTerrainZ(S, LatM, Season) + 40.0);
            AddInstanceColored(Decor, FTransform(FRotator(0.0, Yaw, 0.0), P, FVector(0.10, 0.10, 0.80)), Hex(0xf0ede2));
        }
    }

    // Guardrails: rendered from the same base-cycle rail segment list that
    // AApexRoad::GetRailSegments exposes for collision.
    const TArray<FApexRailSegment>& BaseRails = ApexPath::RailSegments();
    const double CycleLen = ApexPath::CycleLengthCm;
    for (const FApexRailSegment& Rail : BaseRails)
    {
        const double BaseMid = 0.5 * (Rail.StartS + Rail.EndS);
        const double KMin = FMath::FloorToDouble((StartS - BaseMid) / CycleLen) - 1.0;
        const double KMax = FMath::CeilToDouble((EndS - BaseMid) / CycleLen) + 1.0;
        for (double K = KMin; K <= KMax; K += 1.0)
        {
            const double WorldMid = BaseMid + K * CycleLen;
            if (WorldMid < StartS || WorldMid >= EndS) continue;
            const double S0 = Rail.StartS + K * CycleLen;
            const double S1 = Rail.EndS + K * CycleLen;
            const FVector P0 = ApexPath::RailPointWorld(S0, Rail.Side, ApexPath::RailHeightCm);
            const FVector P1 = ApexPath::RailPointWorld(S1, Rail.Side, ApexPath::RailHeightCm);
            const FVector Mid = 0.5 * (P0 + P1);
            const FVector Dir = P1 - P0;
            const double Len = Dir.Size();
            if (Len < 1.0) continue;
            AddInstanceColored(Decor, FTransform(Dir.Rotation(), Mid, FVector(Len / 100.0, 0.10, 0.24)), Hex(0x8f979f));
            FVector PostP = ApexPath::PointAt(S0, double(Rail.Side) * ApexPath::RailLateralCm);
            PostP.Z = ApexPath::ElevationAt(S0) + 38.0;
            AddInstanceColored(Decor, FTransform(FRotator(0.0, ApexPath::HeadingDeg(S0), 0.0), PostP, FVector(0.11, 0.12, 0.76)), Hex(0x5a6067));
        }
    }

    // Zone gateway arches at each kilometre boundary.
    for (int32 K = FMath::CeilToInt(StartS / 100000.0); K <= FMath::FloorToInt(EndS / 100000.0); ++K)
    {
        const double BX = double(K) * 100000.0;
        if (BX < StartS || BX >= EndS) continue;
        const int32 Zone = ((K % 9) + 9) % 9;
        const FLinearColor Accent = Hex(ZoneAccents[Zone]);
        const FLinearColor Trim = MulColor(Accent, 1.35);
        const double Yaw = ApexPath::HeadingDeg(BX);
        const FVector Center = ApexPath::PointAt(BX, 0.0);
        const double BaseZ = ApexPath::ElevationAt(BX);
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            const FVector P = ApexPath::PointAt(BX, double(Side) * 865.0);
            AddInstanceColored(Decor, FTransform(FRotator(0.0, Yaw, 0.0), FVector(P.X, P.Y, BaseZ + 400.0), FVector(0.58, 0.58, 8.2)), Accent);
        }
        AddInstanceColored(Decor, FTransform(FRotator(0.0, Yaw, 0.0), FVector(Center.X, Center.Y, BaseZ + 720.0), FVector(0.68, 18.0, 0.78)), Accent);
        AddInstanceColored(Decor, FTransform(FRotator(0.0, Yaw, 0.0), FVector(Center.X, Center.Y, BaseZ + 676.0), FVector(0.80, 18.25, 0.10)), Trim);
    }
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

    Broadleaf = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Broadleaf"));
    Conifer = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Conifers"));
    Bush = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Bushes"));
    Cactus = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cacti"));
    Rock = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Rocks"));
    Grass = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Grass"));
    Flower = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Flowers"));
    Decor = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RoadsideDecor"));
    for (UInstancedStaticMeshComponent* C : {Broadleaf.Get(), Conifer.Get(), Bush.Get(), Cactus.Get(), Rock.Get(), Grass.Get(), Flower.Get(), Decor.Get()})
    {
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
    Fog->SetStartDistance(0.0f);
    Fog->SetFogMaxOpacity(0.92f);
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
    if (FMath::Abs(Lat) <= 580.0) return ApexPath::ElevationAt(S);
    const double LatM = Lat * 0.01;
    if (FMath::Abs(LatM) <= NearRibbonRadiusCm * 0.01) return CarvedTerrainZ(S, LatM, Sea);
    const FVector P = ApexPath::PointAt(S, Lat);
    return WorldTerrainHeight(P.X, P.Y, S, Sea);
}

double AApexRoad::WheelGroundZ(const FVector& Point, double StationHint) const
{
    const double S = StationAt(Point, StationHint);
    const FVector Delta = Point - RoadPointAt(S);
    const double Distance = Delta.Size2D();
    if (Distance < 565.) return ApexPath::ElevationAt(S);

    const int32 TX = FMath::FloorToInt(Point.X/TerrainGridTileCm);
    const int32 TY = FMath::FloorToInt(Point.Y/TerrainGridTileCm);
    double Z = -DBL_MAX;
    for (const auto& Tile : TerrainTiles)
    {
        if (Tile.TileX!=TX || Tile.TileY!=TY || !Tile.Mesh) continue;
        const auto* Section = Tile.Mesh->GetProcMeshSection(0);
        if (!Section) break;
        const double X=(Point.X-TX*TerrainGridTileCm)/TerrainGridStepCm;
        const double Y=(Point.Y-TY*TerrainGridTileCm)/TerrainGridStepCm;
        const int32 IX=FMath::Clamp(FMath::FloorToInt(X),0,TerrainGridCellsPerTile-1);
        const int32 IY=FMath::Clamp(FMath::FloorToInt(Y),0,TerrainGridCellsPerTile-1);
        const int32 Stride=TerrainGridCellsPerTile+1, A=IY*Stride+IX;
        const double U=X-IX, V=Y-IY;
        const auto& Vert=Section->ProcVertexBuffer;
        Z=Vert[A].Position.Z*(1.-FMath::Max(U,V))+Vert[A+Stride+1].Position.Z*FMath::Min(U,V)
            +Vert[A+(U>V?1:Stride)].Position.Z*FMath::Abs(U-V);
        break;
    }
    if (Distance <= 1680.)
    {
        // Sample the actual shoulder triangles, including overlaps at the world-grid seam.
        for (const auto& Tile : Tiles)
        {
            const auto& Rows=Tile.StationRows;
            if (Rows.Num()<2 || S<Rows[0]-50. || S>Rows.Last()+50.) continue;
            const int32 Row=Algo::LowerBound(Rows,S);
            const int32 Side=FRotator(0,HeadingAt(S),0).UnrotateVector(Delta).Y>0.?1:0;
            const auto* Section=Tile.Ground->GetProcMeshSection(1);
            if (!Section) continue;
            constexpr int32 IndicesPerRow=10*6; // ten shoulder strips per side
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
        if (Distance<=580.) Z=FMath::Max(Z,ApexPath::ElevationAt(S));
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
    return ApexPath::PointAt(X, 0.0).Y;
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
    auto LoadMaterialBase = [](const TCHAR* Path) -> UMaterialInterface*
    {
        return LoadObject<UMaterialInterface>(nullptr, Path);
    };
    auto MakeDyn = [&](const TCHAR* Path, const FLinearColor& FallbackColor) -> UMaterialInstanceDynamic*
    {
        UMaterialInterface* Base = LoadMaterialBase(Path);
        if (!Base) Base = BasicMat;
        if (!Base) return nullptr;
        UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
        if (Mid && Base == BasicMat) Mid->SetVectorParameterValue(TEXT("Color"), FallbackColor);
        return Mid;
    };
    auto MakeFixed = [&](const TCHAR* Path, const FLinearColor& Tint, const FLinearColor& FallbackColor) -> UMaterialInstanceDynamic*
    {
        UMaterialInterface* Base = LoadMaterialBase(Path);
        if (Base)
        {
            UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
            if (Mid) Mid->SetVectorParameterValue(TEXT("Tint"), Tint);
            return Mid;
        }
        if (!BasicMat) return nullptr;
        UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BasicMat, this);
        if (Mid) Mid->SetVectorParameterValue(TEXT("Color"), FallbackColor);
        return Mid;
    };

    TerrainMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexTerrain.M_ApexTerrain"), Hex(0x6b913e));
    AsphaltMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexAsphalt.M_ApexAsphalt"), Hex(0x222428));
    PaintMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexPaint.M_ApexPaint"), Hex(0xf2f0e4));
    RoadDetailMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexRoadDetail.M_ApexRoadDetail"), Hex(0x2a2c30));
    PropMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexProp.M_ApexProp"), FLinearColor::White);
    WaterMaterial = MakeDyn(TEXT("/Game/World/Materials/M_ApexWater.M_ApexWater"), FLinearColor(0.02f, 0.15f, 0.18f, 1.f));
    if (WaterMaterial) WaterMaterial->SetVectorParameterValue(TEXT("WaterColor"), FLinearColor(0.025f, 0.16f, 0.19f, 1.f));
    TrunkMaterial = MakeFixed(TEXT("/Game/World/Materials/M_ApexPropFixed.M_ApexPropFixed"), Hex(0x5a3f2b), Hex(0x5a3f2b));
    StemMaterial = MakeFixed(TEXT("/Game/World/Materials/M_ApexPropFixed.M_ApexPropFixed"), Hex(0x4f8e44), Hex(0x4f8e44));

    auto LoadMesh = [](const TCHAR* Primary, const TCHAR* Fallback) -> UStaticMesh*
    {
        UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Primary);
        if (!M) M = LoadObject<UStaticMesh>(nullptr, Fallback);
        return M;
    };
    auto SetupISM = [](UInstancedStaticMeshComponent* C, UStaticMesh* Mesh)
    {
        if (!C) return;
        if (Mesh) C->SetStaticMesh(Mesh);
        C->SetNumCustomDataFloats(3);
        C->ClearInstances();
    };

    SetupISM(Broadleaf, LoadMesh(TEXT("/Game/World/Blender/SM_FoliageBroadleaf.SM_FoliageBroadleaf"), TEXT("/Engine/BasicShapes/Cone.Cone")));
    SetupISM(Conifer, LoadMesh(TEXT("/Game/World/Blender/SM_FoliageConifer.SM_FoliageConifer"), TEXT("/Engine/BasicShapes/Cone.Cone")));
    SetupISM(Bush, LoadMesh(TEXT("/Game/World/Blender/SM_FoliageBush.SM_FoliageBush"), TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    SetupISM(Cactus, LoadMesh(TEXT("/Game/World/Blender/SM_ApexCactus.SM_ApexCactus"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
    SetupISM(Rock, LoadMesh(TEXT("/Game/World/Blender/SM_ApexRock.SM_ApexRock"), TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    SetupISM(Grass, LoadMesh(TEXT("/Game/World/Blender/SM_FoliageGrass.SM_FoliageGrass"), TEXT("/Engine/BasicShapes/Cone.Cone")));
    SetupISM(Flower, LoadMesh(TEXT("/Game/World/Blender/SM_ApexFlower.SM_ApexFlower"), TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    SetupISM(Decor, LoadMesh(TEXT("/Game/World/Blender/SM_RoadsideBeam.SM_RoadsideBeam"), TEXT("/Engine/BasicShapes/Cube.Cube")));

    if (Cactus) Cactus->SetMaterial(0, PropMaterial);
    if (Rock) Rock->SetMaterial(0, PropMaterial);
    if (Flower) { Flower->SetMaterial(0, StemMaterial); Flower->SetMaterial(1, PropMaterial); }
    if (Decor) Decor->SetMaterial(0, PropMaterial);

    Broadleaf->SetCullDistances(52000, 72000);
    Conifer->SetCullDistances(56000, 80000);
    Bush->SetCullDistances(24000, 36000);
    Cactus->SetCullDistances(38000, 55000);
    Rock->SetCullDistances(42000, 62000);
    Grass->SetCullDistances(8500, 14000);
    Flower->SetCullDistances(10000, 16000);
    Decor->SetCullDistances(50000, 75000);
    Grass->SetCastShadow(false);
    Flower->SetCastShadow(false);
    Horizon->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    if(auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/World/Horizon/M_RoadHorizon.M_RoadHorizon")))
    {
        HorizonMaterial=UMaterialInstanceDynamic::Create(Mat,this);
        Horizon->SetMaterial(0,HorizonMaterial);
    }
    bStarted = true;
    Cell = MIN_int32;
    Stream(0.0);
}

void AApexRoad::NextSeason(int32 Direction)
{
    Season = ApexSeasons::Wrap(Season + Direction);
    if (bStarted)
    {
        Cell = MIN_int32;
        Stream(LastFocusS);
    }
}

void AApexRoad::UpdateAtmosphere(double FocusX)
{
    if (!Sun || !Fog || !SkyLightComp) return;
    const double SM = FMath::Max(0.0, FocusX * 0.01);
    const FAtmosLook L = BlendAtmos(SM, Season);
    const double Az = FMath::DegreesToRadians(L.SunAzimuth);
    const double El = FMath::DegreesToRadians(L.SunElevation);
    const FVector SunDir(FMath::Cos(Az) * FMath::Cos(El), FMath::Sin(Az) * FMath::Cos(El), FMath::Sin(El));
    const FRotator SunRot = (-SunDir).Rotation();
    Sun->SetRelativeRotation(SunRot);
    Sun->SetIntensity(float(L.SunIntensity*.88));
    Sun->SetLightColor(L.SunColor);
    SkyLightComp->SetIntensity(float(L.HemiIntensity * 1.78));
    SkyLightComp->SetLightColor(L.HemiSky);
    SkyLightComp->SetLowerHemisphereColor(MulColor(L.HemiGround, 0.45));
    Fog->SetFogDensity(float(FMath::Clamp(L.FogDensity * 1.25, 0.0020, 0.0055)));
    Fog->SetFogInscatteringColor(L.FogColor);
    Fog->SetDirectionalInscatteringColor(MulColor(L.SunColor, 0.85));
    Fog->SetDirectionalInscatteringExponent(4.0f);
    Fog->SetDirectionalInscatteringStartDistance(0.0f);
}

void AApexRoad::SetSunShadows(bool bEnabled)
{
    Sun->SetCastShadows(bEnabled);
}

void AApexRoad::Stream(double FocusX)
{
    LastFocusS = FocusX;
    if (!bStarted) return;
    if(HorizonMaterial)
    {
        const FBlend B=ComputeBlend(FocusX*.01);
        const double Sand=FMath::Lerp(ZoneDefs[B.A].Biome==2?1.:0.,ZoneDefs[B.B].Biome==2?1.:0.,B.T);
        HorizonMaterial->SetScalarParameterValue(TEXT("Sand"),Sand);
        HorizonMaterial->SetScalarParameterValue(TEXT("Autumn"),Season==2?1.f:0.f);
        HorizonMaterial->SetScalarParameterValue(TEXT("Winter"),Season==ApexSeasons::Winter?1.f:0.f);
    }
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
    const FVector HorizonPoint = ApexPath::PointAt(double(NewCell) * ChunkLenCm, 0.0);
    Horizon->SetRelativeLocation(FVector(HorizonPoint.X, HorizonPoint.Y, 0.0));
    if(!Tiles.Num())
    {
        Tiles.SetNum(Count);
        TArray<UInstancedStaticMeshComponent*> Templates={Broadleaf,Conifer,Bush,Cactus,Rock,Grass,Flower,Decor};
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
            Tile.Lake=I==0?Water.Get():NewObject<UProceduralMeshComponent>(this);
            if(I>0)
            {
                for(auto* Mesh:{Tile.Ground.Get(),Tile.Lake.Get()})
                { Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); Make(Mesh); }
                Tile.Lake->SetCastShadow(false);
            }
            for(auto* Template:Templates)
            {
                auto* Comp=Template;
                if(I>0)
                {
                    Comp=NewObject<UInstancedStaticMeshComponent>(this);
                    Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Comp->SetNumCustomDataFloats(3);
                    Comp->SetStaticMesh(Template->GetStaticMesh());
                    Comp->SetCastShadow(Template->CastShadow);
                    Comp->SetCullDistances(Template->InstanceStartCullDistance,Template->InstanceEndCullDistance);
                    for(int32 M=0;M<Template->GetNumMaterials();++M) Comp->SetMaterial(M,Template->GetMaterial(M));
                    Make(Comp);
                }
                Tile.Props.Add(Comp);
            }
        }
    }
    for(int32 Index=NewCell-Behind;Index<NewCell+Ahead;++Index)
    {
        auto& Tile=Tiles[(Index%Count+Count)%Count];
        if(Tile.Index==Index && Tile.Season==Season) continue;
        Tile.Index=Index; Tile.Season=Season;
        const double Start=Index*ChunkLenCm,End=Start+ChunkLenCm;
        Tile.Ground->ClearAllMeshSections(); Tile.Lake->ClearAllMeshSections();
        for(auto& Comp:Tile.Props) Comp->ClearInstances();
        FStrip Asphalt,Terrain,Paint,RoadDetail;
        auto& Rows = Tile.StationRows;
        BuildStationRows(Start,End,Rows);
        BuildRoadGeometry(Asphalt,RoadDetail,Paint,Rows,Start,End);
        BuildTerrainGeometry(Terrain,Rows,Season);
        Asphalt.Commit(Tile.Ground,0); Tile.Ground->SetMaterial(0,AsphaltMaterial);
        Terrain.Commit(Tile.Ground,1); Tile.Ground->SetMaterial(1,TerrainMaterial);
        Paint.Commit(Tile.Ground,2); Tile.Ground->SetMaterial(2,PaintMaterial);
        RoadDetail.Commit(Tile.Ground,3); Tile.Ground->SetMaterial(3,RoadDetailMaterial);
        auto& P=Tile.Props;
        BuildProps(Start,End,Season,P[0],P[1],P[2],P[3],P[4],P[5],P[6],P[7]);
        for(auto& Comp:P) Comp->MarkRenderStateDirty();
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
            Mesh->RegisterComponent();
            TerrainTiles[I].Mesh = Mesh;
            TerrainTiles[I].TileX = MIN_int32;
            TerrainTiles[I].TileY = MIN_int32;
            TerrainTiles[I].Season = -1;
        }
    }
    // Bias the surrounding grid window slightly ahead of the focused station cell.
    const double TerrainHintS = double(NewCell + 1) * ChunkLenCm;
    const FVector FocusWorld = ApexPath::PointAt(TerrainHintS, 0.0);
    const int32 FocusTileX = FMath::FloorToInt(FocusWorld.X / TerrainGridTileCm);
    const int32 FocusTileY = FMath::FloorToInt(FocusWorld.Y / TerrainGridTileCm);
    if (FocusTileX != TerrainGridFocusX || FocusTileY != TerrainGridFocusY || TerrainGridSeason != Season)
    {
        TerrainGridFocusX = FocusTileX;
        TerrainGridFocusY = FocusTileY;
        TerrainGridSeason = Season;
        struct FDesiredTile { int32 X; int32 Y; };
        TArray<FDesiredTile> Desired;
        Desired.Reserve(TerrainGridWindow);
        for (int32 DY = -TerrainGridWindowRadius; DY <= TerrainGridWindowRadius; ++DY)
        {
            for (int32 DX = -TerrainGridWindowRadius; DX <= TerrainGridWindowRadius; ++DX)
            {
                Desired.Add({FocusTileX + DX, FocusTileY + DY});
            }
        }
        TArray<bool> Used;
        Used.Init(false, TerrainTiles.Num());
        TArray<int32> Unclaimed;
        for (int32 D = 0; D < Desired.Num(); ++D)
        {
            int32 Found = -1;
            for (int32 I = 0; I < TerrainTiles.Num(); ++I)
            {
                const auto& Tile = TerrainTiles[I];
                if (!Used[I] && Tile.Mesh && Tile.TileX == Desired[D].X && Tile.TileY == Desired[D].Y && Tile.Season == Season)
                {
                    Used[I] = true;
                    Found = I;
                    break;
                }
            }
            if (Found < 0) Unclaimed.Add(D);
        }
        for (const int32 D : Unclaimed)
        {
            int32 Slot = -1;
            for (int32 I = 0; I < TerrainTiles.Num(); ++I)
            {
                if (!Used[I])
                {
                    Slot = I;
                    Used[I] = true;
                    break;
                }
            }
            if (Slot < 0) continue;
            auto& Tile = TerrainTiles[Slot];
            Tile.TileX = Desired[D].X;
            Tile.TileY = Desired[D].Y;
            Tile.Season = Season;
            Tile.Mesh->ClearAllMeshSections();
            FStrip GridStrip,GridWater;
            BuildWorldTerrainTile(GridStrip, Tile.TileX, Tile.TileY, Season, TerrainHintS);
            BuildWorldWaterTile(GridWater, Tile.TileX, Tile.TileY, TerrainHintS);
            GridStrip.Commit(Tile.Mesh, 0);
            Tile.Mesh->SetMaterial(0, TerrainMaterial);
            GridWater.Commit(Tile.Mesh, 1);
            Tile.Mesh->SetMaterial(1, WaterMaterial);
            Tile.Mesh->MarkRenderStateDirty();
        }
    }
}
