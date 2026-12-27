#pragma once

#include "CoreMinimal.h"

struct FApexDriftRating
{
    int32 Percent = INDEX_NONE;
    const TCHAR* Tip = TEXT("");
};

// Sample actual sideslip over simulation time, independent of rendering and
// the points counter. An S turn stays one attempt until rear grip returns.
struct FApexDriftAttempt
{
    double Seconds = 0.;
    double AngleCredit = 0.;
    double ShoulderTime = 0.;
    double EntryKmh = 0.;

    void Sample(double Dt, double Slip, double Sweep, bool bShoulder)
    {
        // The same sweep blend as the tire model. A 10 degree fast arc and
        // a committed 45 degree hairpin can both earn full angle credit.
        const double Low = FMath::Lerp(23., 8., Sweep);
        const double High = FMath::Lerp(50., 16., Sweep);
        const double Control = FMath::SmoothStep(0., Low, Slip)
            * (1. - FMath::SmoothStep(High, High * 1.5, Slip));
        AngleCredit += Dt * Control;
        if (bShoulder) ShoulderTime += Dt;
        Seconds += Dt;
    }

    FApexDriftRating Finish(double ExitKmh, double HeadingError, double Threshold) const
    {
        if (Seconds <= 0.) return {};
        const double Angle = 40. * (1. - AngleCredit / Seconds);
        const double Line = 25. * FMath::Clamp(2. * ShoulderTime / Seconds, 0., 1.);
        const double Exit = 20. * FMath::SmoothStep(3., 24., FMath::Abs(HeadingError));
        const double Speed = 15. * (1. - FMath::SmoothStep(.35, .82, ExitKmh / FMath::Max(1., EntryKmh)));
        const double Duration = FMath::Min(1., Seconds / Threshold);
        const int32 Grade = FMath::RoundToInt((100. - Angle - Line - Exit - Speed) * Duration);
        const double Worst = FMath::Max(FMath::Max(Angle, Line), FMath::Max(Exit, Speed));
        const TCHAR* Tip = Seconds + 1.e-6 < Threshold ? TEXT("保持更久")
            : Grade >= 95 ? TEXT("漂亮出弯")
            : Worst == Line ? TEXT("留在路面")
            : Worst == Exit ? TEXT("顺弯回正")
            : Worst == Speed ? TEXT("保住车速") : TEXT("稳住角度");
        return {FMath::Clamp(Grade, 0, 100), Tip};
    }
};
