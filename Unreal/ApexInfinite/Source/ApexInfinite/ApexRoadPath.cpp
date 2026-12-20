#include "ApexRoadPath.h"

namespace
{
constexpr double PathPi = 3.14159265358979323846;
constexpr double SampleStepCm = 25.0;
constexpr double SpatialCellCm = 2000.0;
constexpr double BranchWindowCm = 5000.0;
constexpr double CoarseStepCm = 1000.0;
constexpr double CoarseCellCm = 4000.0;
constexpr double SeedCellCm = 10000.0;

struct FCurvKey
{
    double S = 0.0;
    double K = 0.0;
    double CumAngle = 0.0;
};

struct FPathSample
{
    double X = 0.0;
    double Y = 0.0;
    double Z = 0.0;
    double Heading = 0.0;
};

struct FPathCmd
{
    int32 Type; // 0 straight (Length), 1 turn (AngleDeg, Radius, Transition)
    double A;
    double B;
    double C;
};

struct FRailSpan
{
    double A = 0.0;
    double B = 0.0;
    int32 Side = 1;
};

const TArray<TArray<FPathCmd>>& ZoneCommands()
{
    static const TArray<TArray<FPathCmd>> Zones = {
        // 0 spring blossom plains (gentle sweeps)
        {
            {0, 5000, 0, 0}, {1, 30, 7000, 1100}, {0, 10000, 0, 0}, {1, -30, 7000, 1100},
            {0, 8000, 0, 0}, {1, -25, 6000, 1000}, {0, 9000, 0, 0}, {1, 25, 6000, 1000},
            {0, 10000, 0, 0}, {1, 20, 8500, 1100}, {0, 8000, 0, 0}, {1, -20, 8500, 1100},
        },
        // 1 spring emerald pass (true 90 / 120 / 180 switchbacks)
        {
            {0, 3000, 0, 0}, {1, 90, 3200, 1000}, {0, 7000, 0, 0}, {1, -90, 3200, 1000},
            {0, 10000, 0, 0}, {1, 120, 2800, 1000}, {0, 10000, 0, 0}, {1, -120, 2800, 1000},
            {0, 10000, 0, 0}, {1, 180, 2200, 900}, {0, 9000, 0, 0}, {1, -180, 2200, 900},
        },
        // 2 spring lakeside
        {
            {0, 8000, 0, 0}, {1, -35, 7500, 1100}, {0, 12000, 0, 0}, {1, 35, 7500, 1100},
            {0, 8000, 0, 0}, {1, 50, 6500, 1200}, {0, 16000, 0, 0}, {1, -50, 6500, 1200},
            {0, 10000, 0, 0}, {1, 25, 8000, 1100}, {0, 9000, 0, 0}, {1, -25, 8000, 1100},
        },
        // 3 summer golden fields
        {
            {0, 6000, 0, 0}, {1, 40, 7200, 1200}, {0, 12000, 0, 0}, {1, -40, 7200, 1200},
            {0, 8000, 0, 0}, {1, -30, 6500, 1100}, {0, 10000, 0, 0}, {1, 30, 6500, 1100},
            {0, 8000, 0, 0}, {1, 20, 8500, 1200}, {0, 9000, 0, 0}, {1, -20, 8500, 1200},
        },
        // 4 summer alpine ridge (true 90 / 120 / 180 switchbacks)
        {
            {0, 3500, 0, 0}, {1, -90, 3300, 1000}, {0, 8000, 0, 0}, {1, 90, 3300, 1000},
            {0, 10000, 0, 0}, {1, -120, 2700, 950}, {0, 10000, 0, 0}, {1, 120, 2700, 950},
            {0, 10000, 0, 0}, {1, -180, 2300, 900}, {0, 10000, 0, 0}, {1, 180, 2300, 900},
        },
        // 5 summer scorched dunes
        {
            {0, 10000, 0, 0}, {1, 55, 8000, 1400}, {0, 18000, 0, 0}, {1, -55, 8000, 1400},
            {0, 12000, 0, 0}, {1, -35, 7000, 1200}, {0, 14000, 0, 0}, {1, 35, 7000, 1200},
            {0, 8000, 0, 0},
        },
        // 6 autumn maple plains
        {
            {0, 6000, 0, 0}, {1, -30, 7000, 1100}, {0, 10000, 0, 0}, {1, 30, 7000, 1100},
            {0, 8000, 0, 0}, {1, 35, 6200, 1100}, {0, 10000, 0, 0}, {1, -35, 6200, 1100},
            {0, 8000, 0, 0}, {1, 20, 8000, 1100}, {0, 9000, 0, 0}, {1, -20, 8000, 1100},
        },
        // 7 autumn crimson ridge (true 90 / 120 / 180 switchbacks)
        {
            {0, 3500, 0, 0}, {1, 180, 2200, 900}, {0, 11000, 0, 0}, {1, -90, 3200, 1000},
            {0, 8000, 0, 0}, {1, 120, 2700, 950}, {0, 10000, 0, 0}, {1, -120, 2700, 950},
            {0, 8000, 0, 0}, {1, 90, 3200, 1000}, {0, 10000, 0, 0}, {1, -180, 2200, 900},
        },
        // 8 autumn golden gobi
        {
            {0, 16000, 0, 0}, {1, -45, 7800, 1300}, {0, 16000, 0, 0}, {1, 45, 7800, 1300},
            {0, 10000, 0, 0}, {1, 40, 7000, 1200}, {0, 14000, 0, 0}, {1, -40, 7000, 1200},
            {0, 6000, 0, 0},
        },
    };
    return Zones;
}

uint64 CellKey(int32 X, int32 Y)
{
    return (uint64(uint32(X)) << 32) | uint64(uint32(Y));
}

struct FApexPathState
{
    TArray<FCurvKey> Keys;
    TArray<FPathSample> Samples;
    TArray<FApexRailSegment> Rails;
    TArray<double> Chevrons;
    TMap<uint64, TArray<int32>> Spatial;
    TArray<double> CoarseX;
    TArray<double> CoarseY;
    TArray<double> CoarseZ;
    double CoarseMinX = 0.0;
    double CoarseMinY = 0.0;
    int32 CoarseCols = 0;
    int32 CoarseRows = 0;
    TArray<int32> CoarseCellStart;
    TArray<int32> CoarseCellItems;
    double SeedMinX = 0.0;
    double SeedMinY = 0.0;
    int32 SeedCols = 0;
    int32 SeedRows = 0;
    TArray<int32> SeedNearest;
    int32 SampleCount = 0;
    double TransX = 0.0;
    double TransY = 0.0;

    FApexPathState()
    {
        BuildCurvatureKeys();
        BuildChevrons();
        BuildSamples();
        BuildSpatialGrid();
        BuildCoarse();
        BuildRails();
    }

    void AddKey(double S, double K)
    {
        if (Keys.Num() > 0 && FMath::IsNearlyEqual(Keys.Last().S, S, 1e-6))
        {
            Keys.Last().K = K;
            return;
        }
        Keys.Add({S, K, 0.0});
    }

    void BuildCurvatureKeys()
    {
        Keys.Reset();
        Keys.Add({0.0, 0.0, 0.0});
        double S = 0.0;
        const TArray<TArray<FPathCmd>>& Zones = ZoneCommands();
        for (int32 Z = 0; Z < Zones.Num(); ++Z)
        {
            const double ZoneStart = S;
            for (const FPathCmd& Cmd : Zones[Z])
            {
                if (Cmd.Type == 0)
                {
                    S += Cmd.A;
                    AddKey(S, 0.0);
                }
                else
                {
                    const double Angle = FMath::Abs(Cmd.A) * PathPi / 180.0;
                    const double R = FMath::Max(1.0, Cmd.B);
                    const double T = FMath::Max(1.0, Cmd.C);
                    const double K = (Cmd.A >= 0.0 ? 1.0 : -1.0) / R;
                    const double HoldLen = Angle * R - T;
                    if (HoldLen <= 0.0)
                    {
                        // Keep well-formed even if a spec is edited badly.
                        S += Angle * R;
                        AddKey(S, 0.0);
                        continue;
                    }
                    S += T;
                    AddKey(S, K);
                    S += HoldLen;
                    AddKey(S, K);
                    S += T;
                    AddKey(S, 0.0);
                }
            }
            S = ZoneStart + ApexPath::ZoneLengthCm;
            AddKey(S, 0.0);
        }
        if (Keys.Num() > 0)
        {
            Keys.Last().S = ApexPath::CycleLengthCm;
            Keys.Last().K = 0.0;
        }
        double Cum = 0.0;
        for (int32 I = 1; I < Keys.Num(); ++I)
        {
            FCurvKey& A = Keys[I - 1];
            FCurvKey& B = Keys[I];
            const double DS = B.S - A.S;
            Cum += 0.5 * (A.K + B.K) * DS;
            B.CumAngle = Cum;
        }
    }

    int32 FindSegment(double LocalS) const
    {
        int32 Lo = 0;
        int32 Hi = Keys.Num() - 1;
        while (Hi - Lo > 1)
        {
            const int32 Mid = (Lo + Hi) >> 1;
            if (Keys[Mid].S <= LocalS) Lo = Mid;
            else Hi = Mid;
        }
        return Lo;
    }

    void BuildChevrons()
    {
        Chevrons.Reset();
        for (int32 I = 1; I < Keys.Num(); ++I)
        {
            if (Keys[I - 1].K == 0.0 && FMath::Abs(Keys[I].K) >= 1.0 / 4000.0)
            {
                const double TurnStart = Keys[I - 1].S;
                constexpr int32 Count = 5;
                for (int32 K = 0; K < Count; ++K)
                {
                    const double S = TurnStart - 3200.0 + 650.0 * double(K);
                    if (S > 0.0 && S < ApexPath::CycleLengthCm) Chevrons.Add(S);
                }
            }
        }
    }

    double CurvatureLocal(double LocalS) const
    {
        LocalS = FMath::Clamp(LocalS, 0.0, ApexPath::CycleLengthCm);
        if (Keys.Num() < 2) return 0.0;
        const int32 I = FindSegment(LocalS);
        const FCurvKey& A = Keys[I];
        const FCurvKey& B = Keys[FMath::Min(I + 1, Keys.Num() - 1)];
        const double DS = B.S - A.S;
        if (DS <= 1e-9) return A.K;
        return A.K + (B.K - A.K) * (LocalS - A.S) / DS;
    }

    double HeadingLocal(double LocalS) const
    {
        LocalS = FMath::Clamp(LocalS, 0.0, ApexPath::CycleLengthCm);
        if (Keys.Num() < 2 || LocalS <= 0.0) return 0.0;
        if (LocalS >= ApexPath::CycleLengthCm)
        {
            return Keys.Last().CumAngle;
        }
        const int32 I = FindSegment(LocalS);
        const FCurvKey& A = Keys[I];
        const FCurvKey& B = Keys[FMath::Min(I + 1, Keys.Num() - 1)];
        const double DS = B.S - A.S;
        const double T = LocalS - A.S;
        if (DS <= 1e-9) return A.CumAngle;
        const double Slope = (B.K - A.K) / DS;
        return A.CumAngle + A.K * T + 0.5 * Slope * T * T;
    }

    void BuildSamples()
    {
        SampleCount = FMath::RoundToInt(ApexPath::CycleLengthCm / SampleStepCm);
        Samples.SetNum(SampleCount + 1);
        double X = 0.0;
        double Y = 0.0;
        for (int32 I = 0; I <= SampleCount; ++I)
        {
            const double S = double(I) * SampleStepCm;
            Samples[I].X = X;
            Samples[I].Y = Y;
            Samples[I].Z = ElevationLocal(S);
            Samples[I].Heading = HeadingLocal(S);
            if (I == SampleCount) break;
            const double SMid = (double(I) + 0.5) * SampleStepCm;
            const double HMid = HeadingLocal(SMid);
            X += FMath::Cos(HMid) * SampleStepCm;
            Y += FMath::Sin(HMid) * SampleStepCm;
        }
        TransX = X;
        TransY = Y;
    }

    double ElevationLocal(double S) const
    {
        const double U = ApexPath::NormalizeStation(S);
        double Z = 2700.0 * FMath::Sin(2.0 * PathPi * U / ApexPath::CycleLengthCm + 0.7)
            + 800.0 * FMath::Sin(4.0 * PathPi * U / ApexPath::CycleLengthCm + 2.1)
            + 220.0 * FMath::Sin(6.0 * PathPi * U / ApexPath::CycleLengthCm + 0.2);
        for (const int32 Zone : {1, 4, 7})
        {
            const double Local = U - double(Zone) * ApexPath::ZoneLengthCm;
            if (Local > 0.0 && Local < ApexPath::ZoneLengthCm)
            {
                const double W = FMath::Sin(PathPi * Local / ApexPath::ZoneLengthCm);
                // Longer climbs with a smaller crest and dip on the mountain pass.
                Z += W * W * (1650.0 + 310.0 * FMath::Sin(4.0 * PathPi * Local / ApexPath::ZoneLengthCm));
            }
        }
        return Z + 125.0 * FMath::Sin(48.0 * PathPi * U / ApexPath::CycleLengthCm);
    }

    void SampleAt(double S, double& OutX, double& OutY, double& OutZ, double& OutHeading) const
    {
        const double Cycles = FMath::FloorToDouble(S / ApexPath::CycleLengthCm);
        double Local = S - Cycles * ApexPath::CycleLengthCm;
        if (Local < 0.0) Local += ApexPath::CycleLengthCm;
        if (Local >= ApexPath::CycleLengthCm) Local -= ApexPath::CycleLengthCm;
        const double FI = Local / SampleStepCm;
        const int32 I = FMath::Clamp(FMath::FloorToInt(FI), 0, SampleCount - 1);
        const double T = FMath::Clamp(FI - double(I), 0.0, 1.0);
        const FPathSample& A = Samples[I];
        const FPathSample& B = Samples[FMath::Min(I + 1, SampleCount)];
        OutX = A.X + (B.X - A.X) * T + Cycles * TransX;
        OutY = A.Y + (B.Y - A.Y) * T + Cycles * TransY;
        OutZ = A.Z + (B.Z - A.Z) * T;
        OutHeading = A.Heading + (B.Heading - A.Heading) * T;
    }

    void BuildSpatialGrid()
    {
        Spatial.Reset();
        for (int32 I = 0; I < SampleCount; ++I)
        {
            const int32 IX = FMath::FloorToInt(Samples[I].X / SpatialCellCm);
            const int32 IY = FMath::FloorToInt(Samples[I].Y / SpatialCellCm);
            Spatial.FindOrAdd(CellKey(IX, IY)).Add(I);
        }
    }

    void BuildCoarse()
    {
        const int32 Stride = FMath::RoundToInt(CoarseStepCm / SampleStepCm);
        const int32 Count = FMath::RoundToInt(ApexPath::CycleLengthCm / CoarseStepCm);
        CoarseX.SetNum(Count);
        CoarseY.SetNum(Count);
        CoarseZ.SetNum(Count);
        double MinX = TNumericLimits<double>::Max();
        double MinY = TNumericLimits<double>::Max();
        double MaxX = TNumericLimits<double>::Lowest();
        double MaxY = TNumericLimits<double>::Lowest();
        for (int32 I = 0; I < Count; ++I)
        {
            const FPathSample& P = Samples[I * Stride];
            CoarseX[I] = P.X;
            CoarseY[I] = P.Y;
            CoarseZ[I] = P.Z;
            MinX = FMath::Min(MinX, P.X);
            MaxX = FMath::Max(MaxX, P.X);
            MinY = FMath::Min(MinY, P.Y);
            MaxY = FMath::Max(MaxY, P.Y);
        }
        // Pad the coarse fields by 1 km so world-space terrain queries tile
        // beyond the route's bounding box without falling off the lookup.
        constexpr double FieldPadCm = 100000.0;
        MinX -= FieldPadCm;
        MaxX += FieldPadCm;
        MinY -= FieldPadCm;
        MaxY += FieldPadCm;
        CoarseMinX = MinX;
        CoarseMinY = MinY;
        CoarseCols = FMath::Max(1, FMath::FloorToInt((MaxX - MinX) / CoarseCellCm) + 1);
        CoarseRows = FMath::Max(1, FMath::FloorToInt((MaxY - MinY) / CoarseCellCm) + 1);
        const int32 Cells = CoarseCols * CoarseRows;
        CoarseCellStart.SetNumZeroed(Cells + 1);
        TArray<int32> SampleCell;
        SampleCell.SetNum(Count);
        for (int32 I = 0; I < Count; ++I)
        {
            const int32 IX = FMath::Clamp(FMath::FloorToInt((CoarseX[I] - CoarseMinX) / CoarseCellCm), 0, CoarseCols - 1);
            const int32 IY = FMath::Clamp(FMath::FloorToInt((CoarseY[I] - CoarseMinY) / CoarseCellCm), 0, CoarseRows - 1);
            const int32 Cell = IY * CoarseCols + IX;
            SampleCell[I] = Cell;
            ++CoarseCellStart[Cell + 1];
        }
        for (int32 C = 1; C <= Cells; ++C) CoarseCellStart[C] += CoarseCellStart[C - 1];
        TArray<int32> Cursor;
        Cursor.SetNumUninitialized(Cells);
        for (int32 C = 0; C < Cells; ++C) Cursor[C] = CoarseCellStart[C];
        CoarseCellItems.SetNum(Count);
        for (int32 I = 0; I < Count; ++I)
        {
            CoarseCellItems[Cursor[SampleCell[I]]++] = I;
        }

        // Coarse nearest-sample field for points farther than one search cell
        // away from every branch (used by world-space terrain sampling).
        SeedMinX = MinX;
        SeedMinY = MinY;
        SeedCols = FMath::Max(1, FMath::FloorToInt((MaxX - MinX) / SeedCellCm) + 1);
        SeedRows = FMath::Max(1, FMath::FloorToInt((MaxY - MinY) / SeedCellCm) + 1);
        SeedNearest.SetNum(SeedCols * SeedRows);
        for (int32 SY = 0; SY < SeedRows; ++SY)
        {
            for (int32 SX = 0; SX < SeedCols; ++SX)
            {
                const double CX = SeedMinX + (double(SX) + 0.5) * SeedCellCm;
                const double CY = SeedMinY + (double(SY) + 0.5) * SeedCellCm;
                int32 BestIdx = 0;
                double BestD2 = TNumericLimits<double>::Max();
                for (int32 I = 0; I < Count; ++I)
                {
                    const double DX = CoarseX[I] - CX;
                    const double DY = CoarseY[I] - CY;
                    const double D2 = DX * DX + DY * DY;
                    if (D2 < BestD2)
                    {
                        BestD2 = D2;
                        BestIdx = I;
                    }
                }
                SeedNearest[SY * SeedCols + SX] = BestIdx;
            }
        }
    }

    void BuildRails()
    {
        Rails.Reset();
        TArray<FRailSpan> Spans;
        for (const int32 Zone : {1, 4, 7})
        {
            const double ZS = double(Zone) * ApexPath::ZoneLengthCm;
            const double ZE = ZS + ApexPath::ZoneLengthCm;
            for (int32 Side = -1; Side <= 1; Side += 2)
            {
                Spans.Add({ZS + 1200.0, ZS + 49500.0, Side});
                Spans.Add({ZS + 50500.0, ZE - 1200.0, Side});
            }
        }
        // Lakeside right-hand guardrail with an access gap.
        Spans.Add({201500.0, 247000.0, 1});
        Spans.Add({248000.0, 295500.0, 1});

        for (const FRailSpan& Span : Spans)
        {
            double S = Span.A;
            while (S < Span.B - 1e-6)
            {
                const double K = FMath::Max(
                    FMath::Abs(CurvatureLocal(S)),
                    FMath::Max(FMath::Abs(CurvatureLocal(FMath::Min(Span.B, S + 250.0))), FMath::Abs(CurvatureLocal(FMath::Min(Span.B, S + 500.0)))));
                double Step = K > 1e-9 ? FMath::Sqrt(40.0 / K) : 800.0;
                Step = FMath::Clamp(Step, 250.0, 800.0);
                if (S + Step > Span.B) Step = Span.B - S;
                if (Step < 1.0) break;
                Rails.Add({S, S + Step, Span.Side});
                S += Step;
            }
        }
        Rails.Sort([](const FApexRailSegment& A, const FApexRailSegment& B) { return A.StartS < B.StartS; });
    }

    // Nearest sample in the 3x3 spatial cells around a base-cycle XY point.
    bool FindNearestSampleInGrid(double WX, double WY, int32& OutIndex, double& OutD2) const
    {
        const int32 IX = FMath::FloorToInt(WX / SpatialCellCm);
        const int32 IY = FMath::FloorToInt(WY / SpatialCellCm);
        bool bFound = false;
        double Best = TNumericLimits<double>::Max();
        int32 BestIdx = -1;
        for (int32 DX = -1; DX <= 1; ++DX)
        {
            for (int32 DY = -1; DY <= 1; ++DY)
            {
                if (const TArray<int32>* Cell = Spatial.Find(CellKey(IX + DX, IY + DY)))
                {
                    for (const int32 Idx : *Cell)
                    {
                        const double DXp = Samples[Idx].X - WX;
                        const double DYp = Samples[Idx].Y - WY;
                        const double D2 = DXp * DXp + DYp * DYp;
                        if (D2 < Best)
                        {
                            Best = D2;
                            BestIdx = Idx;
                            bFound = true;
                        }
                    }
                }
            }
        }
        OutIndex = BestIdx;
        OutD2 = Best;
        return bFound;
    }

    double CenterDist2(const FVector& World, double S) const
    {
        double X, Y, Z, H;
        SampleAt(S, X, Y, Z, H);
        const double DX = X - World.X;
        const double DY = Y - World.Y;
        return DX * DX + DY * DY;
    }

    double RefineStationDist(const FVector& World, double GuessS, double HalfWindow = -1.0, int32 Iterations = 22) const
    {
        const double Half = HalfWindow > 0.0 ? HalfWindow : SampleStepCm * 1.5;
        double A = GuessS - Half;
        double B = GuessS + Half;
        const double GR = 0.6180339887498949;
        double C = B - GR * (B - A);
        double D = A + GR * (B - A);
        double FC = CenterDist2(World, C);
        double FD = CenterDist2(World, D);
        for (int32 I = 0; I < Iterations; ++I)
        {
            if (FC < FD)
            {
                B = D;
                D = C;
                FD = FC;
                C = B - GR * (B - A);
                FC = CenterDist2(World, C);
            }
            else
            {
                A = C;
                C = D;
                FC = FD;
                D = A + GR * (B - A);
                FD = CenterDist2(World, D);
            }
        }
        return 0.5 * (A + B);
    }

    bool NearestRoadInternal(const FVector& World, double HintS, FApexRoadNearest& Out) const
    {
        const int32 HintCycle = FMath::FloorToInt(HintS / ApexPath::CycleLengthCm);
        bool bFound = false;
        double BestD2 = TNumericLimits<double>::Max();
        double BestS = HintS;
        for (int32 Cycle = HintCycle - 1; Cycle <= HintCycle + 1; ++Cycle)
        {
            const double WX = World.X - double(Cycle) * TransX;
            const double WY = World.Y - double(Cycle) * TransY;
            int32 SampleIdx = -1;
            double SampleD2 = 0.0;
            if (!FindNearestSampleInGrid(WX, WY, SampleIdx, SampleD2)) continue;
            const double BaseS = double(SampleIdx) * SampleStepCm;
            const double GuessWorldS = BaseS + double(Cycle) * ApexPath::CycleLengthCm;
            const double RefinedS = RefineStationDist(World, GuessWorldS);
            double X, Y, Z, H;
            SampleAt(RefinedS, X, Y, Z, H);
            const double DX = X - World.X;
            const double DY = Y - World.Y;
            const double D2 = DX * DX + DY * DY;
            if (D2 < BestD2)
            {
                BestD2 = D2;
                BestS = RefinedS;
                bFound = true;
            }
        }
        if (!bFound) return false;
        double X, Y, Z, H;
        SampleAt(BestS, X, Y, Z, H);
        const double Hx = HeadingLocal(ApexPath::NormalizeStation(BestS));
        const double Rx = -FMath::Sin(Hx);
        const double Ry = FMath::Cos(Hx);
        Out.Station = BestS;
        Out.Distance = FMath::Sqrt(BestD2);
        Out.Lateral = (World.X - X) * Rx + (World.Y - Y) * Ry;
        Out.RoadZ = ElevationLocal(ApexPath::NormalizeStation(BestS));
        Out.Center = FVector(X, Y, Out.RoadZ);
        return true;
    }

    bool QueryTerrainRoadInternal(const FVector& World, double HintS, double NearRadius, double NearMargin,
        FApexRoadNearest& OutNearest, double& OutMinNearRoadZ, bool& bOutHasNear) const
    {
        const int32 HintCycle = FMath::FloorToInt(HintS / ApexPath::CycleLengthCm);
        const int32 Count = CoarseX.Num();
        if (Count == 0) return false;
        const double NearLimit = NearRadius + NearMargin;
        const double NearD2 = NearLimit * NearLimit;
        double BestD2 = TNumericLimits<double>::Max();
        int32 BestIdx = -1;
        int32 BestCycle = 0;
        double MinZ = TNumericLimits<double>::Max();
        bool bNear = false;

        // Local pass: any coarse sample within 40 m is found in the 3x3 cells.
        for (int32 Cycle = HintCycle - 1; Cycle <= HintCycle + 1; ++Cycle)
        {
            const double WX = World.X - double(Cycle) * TransX;
            const double WY = World.Y - double(Cycle) * TransY;
            const int32 IX = FMath::FloorToInt((WX - CoarseMinX) / CoarseCellCm);
            const int32 IY = FMath::FloorToInt((WY - CoarseMinY) / CoarseCellCm);
            if (IX < 0 || IY < 0 || IX >= CoarseCols || IY >= CoarseRows) continue;
            for (int32 DX = -1; DX <= 1; ++DX)
            {
                const int32 CX = IX + DX;
                if (CX < 0 || CX >= CoarseCols) continue;
                for (int32 DY = -1; DY <= 1; ++DY)
                {
                    const int32 CY = IY + DY;
                    if (CY < 0 || CY >= CoarseRows) continue;
                    const int32 Cell = CY * CoarseCols + CX;
                    const int32 Start = CoarseCellStart[Cell];
                    const int32 End = CoarseCellStart[Cell + 1];
                    for (int32 K = Start; K < End; ++K)
                    {
                        const int32 I = CoarseCellItems[K];
                        const double DXp = CoarseX[I] - WX;
                        const double DYp = CoarseY[I] - WY;
                        const double D2 = DXp * DXp + DYp * DYp;
                        if (D2 < BestD2)
                        {
                            BestD2 = D2;
                            BestIdx = I;
                            BestCycle = Cycle;
                        }
                        if (D2 <= NearD2 && CoarseZ[I] < MinZ)
                        {
                            MinZ = CoarseZ[I];
                            bNear = true;
                        }
                    }
                }
            }
        }

        // Far pass: use the precomputed seed field and a local coarse window.
        if (BestIdx < 0 || BestD2 > CoarseCellCm * CoarseCellCm)
        {
            for (int32 Cycle = HintCycle - 1; Cycle <= HintCycle + 1; ++Cycle)
            {
                const double WX = World.X - double(Cycle) * TransX;
                const double WY = World.Y - double(Cycle) * TransY;
                const int32 SX = FMath::FloorToInt((WX - SeedMinX) / SeedCellCm);
                const int32 SY = FMath::FloorToInt((WY - SeedMinY) / SeedCellCm);
                if (SX < 0 || SY < 0 || SX >= SeedCols || SY >= SeedRows) continue;
                const int32 Seed = SeedNearest[SY * SeedCols + SX];
                const int32 Lo = FMath::Max(0, Seed - 25);
                const int32 Hi = FMath::Min(Count - 1, Seed + 25);
                for (int32 I = Lo; I <= Hi; ++I)
                {
                    const double DXp = CoarseX[I] - WX;
                    const double DYp = CoarseY[I] - WY;
                    const double D2 = DXp * DXp + DYp * DYp;
                    if (D2 < BestD2)
                    {
                        BestD2 = D2;
                        BestIdx = I;
                        BestCycle = Cycle;
                    }
                }
            }
        }
        if (BestIdx < 0) return false;

        const double GuessWorldS = double(BestIdx) * CoarseStepCm + double(BestCycle) * ApexPath::CycleLengthCm;
        const double RefinedS = RefineStationDist(World, GuessWorldS, CoarseStepCm * 0.8, 16);
        double X, Y, Z, H;
        SampleAt(RefinedS, X, Y, Z, H);
        const double Hx = HeadingLocal(ApexPath::NormalizeStation(RefinedS));
        const double Rx = -FMath::Sin(Hx);
        const double Ry = FMath::Cos(Hx);
        const double DXp = World.X - X;
        const double DYp = World.Y - Y;
        const double D2 = DXp * DXp + DYp * DYp;
        OutNearest.Station = RefinedS;
        OutNearest.Distance = FMath::Sqrt(D2);
        OutNearest.Lateral = DXp * Rx + DYp * Ry;
        OutNearest.RoadZ = ElevationLocal(ApexPath::NormalizeStation(RefinedS));
        OutNearest.Center = FVector(X, Y, OutNearest.RoadZ);
        if (OutNearest.Distance <= NearLimit)
        {
            MinZ = FMath::Min(MinZ, OutNearest.RoadZ);
            bNear = true;
        }
        OutMinNearRoadZ = MinZ;
        bOutHasNear = bNear;
        return true;
    }
};

FApexPathState& State()
{
    static FApexPathState TheState;
    return TheState;
}
} // namespace

namespace ApexPath
{
void EnsureInit()
{
    (void)State();
}

double NormalizeStation(double S)
{
    double R = FMath::Fmod(S, CycleLengthCm);
    if (R < 0.0) R += CycleLengthCm;
    if (R >= CycleLengthCm) R -= CycleLengthCm;
    return R;
}

double ElevationAt(double S)
{
    return State().ElevationLocal(S);
}

FVector PointAt(double S, double LatCm)
{
    const FApexPathState& St = State();
    double X, Y, Z, Heading;
    St.SampleAt(S, X, Y, Z, Heading);
    const double H = St.HeadingLocal(NormalizeStation(S));
    return FVector(X - FMath::Sin(H) * LatCm, Y + FMath::Cos(H) * LatCm, Z);
}

FVector CenterAt(double S)
{
    return PointAt(S, 0.0);
}

FVector RightAt(double S)
{
    const double H = State().HeadingLocal(NormalizeStation(S));
    return FVector(-FMath::Sin(H), FMath::Cos(H), 0.0);
}

double HeadingRad(double S)
{
    return State().HeadingLocal(NormalizeStation(S));
}

double HeadingDeg(double S)
{
    return FMath::RadiansToDegrees(HeadingRad(S));
}

double Curvature(double S)
{
    return State().CurvatureLocal(NormalizeStation(S));
}

double StationAt(const FVector& World, double HintS)
{
    const FApexPathState& St = State();
    const int32 HintCycle = FMath::FloorToInt(HintS / CycleLengthCm);
    bool bFound = false;
    double BestD2 = TNumericLimits<double>::Max();
    double BestS = HintS;
    // Branch-safe: only consider samples whose unwrapped station is near HintS.
    for (int32 Cycle = HintCycle - 1; Cycle <= HintCycle + 1; ++Cycle)
    {
        const double WX = World.X - double(Cycle) * St.TransX;
        const double WY = World.Y - double(Cycle) * St.TransY;
        const int32 IX = FMath::FloorToInt(WX / SpatialCellCm);
        const int32 IY = FMath::FloorToInt(WY / SpatialCellCm);
        for (int32 DX = -1; DX <= 1; ++DX)
        {
            for (int32 DY = -1; DY <= 1; ++DY)
            {
                if (const TArray<int32>* Cell = St.Spatial.Find(CellKey(IX + DX, IY + DY)))
                {
                    for (const int32 Idx : *Cell)
                    {
                        const double CandidateS = double(Idx) * SampleStepCm + double(Cycle) * CycleLengthCm;
                        if (FMath::Abs(CandidateS - HintS) > BranchWindowCm) continue;
                        const double D2 = St.CenterDist2(World, CandidateS);
                        if (D2 < BestD2)
                        {
                            BestD2 = D2;
                            BestS = CandidateS;
                            bFound = true;
                        }
                    }
                }
            }
        }
    }
    if (bFound)
    {
        const double Refined = St.RefineStationDist(World, BestS);
        return Refined;
    }
    // Fallback: local coarse + golden search around HintS for points well off-road.
    const double Step = 100.0;
    for (double S = HintS - BranchWindowCm; S <= HintS + BranchWindowCm + 1e-6; S += Step)
    {
        const double D2 = St.CenterDist2(World, S);
        if (D2 < BestD2)
        {
            BestD2 = D2;
            BestS = S;
            bFound = true;
        }
    }
    if (!bFound) return HintS;
    double A = BestS - Step;
    double B = BestS + Step;
    const double GR = 0.6180339887498949;
    double C = B - GR * (B - A);
    double D = A + GR * (B - A);
    double FC = St.CenterDist2(World, C);
    double FD = St.CenterDist2(World, D);
    for (int32 I = 0; I < 24; ++I)
    {
        if (FC < FD)
        {
            B = D; D = C; FD = FC;
            C = B - GR * (B - A); FC = St.CenterDist2(World, C);
        }
        else
        {
            A = C; C = D; FC = FD;
            D = A + GR * (B - A); FD = St.CenterDist2(World, D);
        }
    }
    return 0.5 * (A + B);
}

bool NearestRoad(const FVector& World, double HintS, FApexRoadNearest& Out)
{
    return State().NearestRoadInternal(World, HintS, Out);
}

bool QueryTerrainRoad(const FVector& World, double HintS, double NearRadius, double NearMargin,
    FApexRoadNearest& OutNearest, double& OutMinNearRoadZ, bool& bOutHasNear)
{
    return State().QueryTerrainRoadInternal(World, HintS, NearRadius, NearMargin, OutNearest, OutMinNearRoadZ, bOutHasNear);
}

const TArray<FApexRailSegment>& RailSegments()
{
    return State().Rails;
}

const TArray<double>& ChevronStations()
{
    return State().Chevrons;
}

FVector RailPointWorld(double WorldS, int32 Side, double HeightCm)
{
    FVector P = PointAt(WorldS, double(Side) * RailLateralCm);
    P.Z += HeightCm;
    return P;
}

void AppendRailSegments(double WorldStartS, double WorldEndS, TArray<TPair<FVector, FVector>>& Out)
{
    if (WorldEndS < WorldStartS) Swap(WorldStartS, WorldEndS);
    const TArray<FApexRailSegment>& Rails = State().Rails;
    for (const FApexRailSegment& Seg : Rails)
    {
        const double KMin = FMath::FloorToDouble((WorldStartS - Seg.EndS) / CycleLengthCm) - 1.0;
        const double KMax = FMath::CeilToDouble((WorldEndS - Seg.StartS) / CycleLengthCm) + 1.0;
        for (double K = KMin; K <= KMax; K += 1.0)
        {
            const double S0 = Seg.StartS + K * CycleLengthCm;
            const double S1 = Seg.EndS + K * CycleLengthCm;
            if (S1 < WorldStartS || S0 > WorldEndS) continue;
            Out.Add(TPair<FVector, FVector>(RailPointWorld(S0, Seg.Side), RailPointWorld(S1, Seg.Side)));
        }
    }
}
} // namespace ApexPath
