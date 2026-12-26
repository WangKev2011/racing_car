#pragma once

#include "ApexRoadPath.h"

// A station is always measured along the centreline, never along the world X axis.
namespace ApexRegions
{
    enum : int32 { Akina, Snow, Desert, Rainforest, Count };
    inline constexpr double Starts[] = {0., 260000., 470000., 680000.};
    inline constexpr double PavedHalfWidthCm=580.;
    inline constexpr double MudHalfWidthCm=440.;
    inline constexpr double TransitionCm = 12500.;
    static_assert(UE_ARRAY_COUNT(Starts)==Count);

    inline double StartCm(int32 Region) { return Starts[FMath::Clamp(Region,0,int32(Count)-1)]; }

    inline int32 Index(double StationCm)
    {
        const double S=ApexPath::NormalizeStation(StationCm);
        return S < Starts[Snow] ? Akina : S < Starts[Desert] ? Snow : S < Starts[Rainforest] ? Desert : Rainforest;
    }

    inline const TCHAR* Name(int32 Region)
    {
        static constexpr const TCHAR* Names[] = { TEXT("秋名山"), TEXT("雪路"), TEXT("沙漠"), TEXT("雾泽雨林") };
        return Names[FMath::Clamp(Region,0,int32(Count)-1)];
    }

    struct FBlend
    {
        int32 A, B;
        double T;

        double Weight(int32 Region) const
        {
            return (A == Region ? 1. - T : 0.) + (B == Region ? T : 0.);
        }

        double HalfWidthCm() const
        {
            return FMath::Lerp(PavedHalfWidthCm, MudHalfWidthCm, Weight(Rainforest));
        }
    };

    // Compute this once per road row or terrain vertex. The same two weights
    // drive height, material layers, road wear and lighting in either direction.
    inline FBlend BlendAt(double StationCm)
    {
        const double S = ApexPath::NormalizeStation(StationCm);
        // Finish the return to tarmac before the starting line.
        if (S > ApexPath::CycleLengthCm - 2. * TransitionCm)
            return {Rainforest, Akina, FMath::SmoothStep(ApexPath::CycleLengthCm - 2. * TransitionCm, ApexPath::CycleLengthCm, S)};
        for (int32 I = 1; I < Count; ++I)
        {
            const double Start = Starts[I] - TransitionCm;
            const double End = Starts[I] + TransitionCm;
            if (S <= Start) return {I - 1, I - 1, 0.};
            if (S < End) return {I - 1, I, FMath::SmoothStep(Start, End, S)};
        }
        return {Rainforest, Rainforest, 0.};
    }

    inline double HalfWidthCm(double StationCm)
    {
        return BlendAt(StationCm).HalfWidthCm();
    }

    inline double Weight(int32 Region, double StationCm)
    {
        return BlendAt(StationCm).Weight(Region);
    }
}
