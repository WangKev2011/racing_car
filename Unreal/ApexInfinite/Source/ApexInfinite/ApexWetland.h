#pragma once

#include "ApexRegions.h"

// One cross-section for the bank mesh, emergent grasses and wheel contact.
// All dimensions in centimetres, ordered from left to right in the road frame.
namespace ApexWetland
{
constexpr double SurfaceZ = -2.5;

struct FChannel
{
    double Min = 0., Max = 0.;
    bool HasWater() const { return Max > Min; }
    double Depth(double Lateral) const
    {
        return FMath::SmoothStep(0., 46., FMath::Min(Lateral-Min, Max-Lateral));
    }
};

inline FChannel Sample(double Station, double Side)
{
    const double S = ApexPath::NormalizeStation(Station) * .01;
    if (S <= 6910. || S >= 8750.) return {};
    const double Envelope = FMath::SmoothStep(6910., 6950., S) * (1.-FMath::SmoothStep(8690., 8750., S));
    const double Swell = FMath::Sin((S-6986.)*.041+Side*1.25) + .34*FMath::Sin(S*.094+Side);
    const double Half = (222.+34.*FMath::Cos(.134*S))*FMath::SmoothStep(-.65, .44, Swell)*Envelope;
    const double Center = Side*(669.+38.*FMath::Cos(.062*S)+15.*FMath::Sin(.41*S));
    // Leave a dry strip for the reeds, including where the tarmac tapers.
    const double Bank=ApexRegions::HalfWidthCm(Station)+55.;
    const double Width=FMath::Clamp(FMath::Abs(Center)+Half-Bank,0.,2.*Half);
    const double Outer=Center+Side*Half;
    const double Inner=Outer-Side*Width;
    return Side>0. ? FChannel{Inner,Outer} : FChannel{Outer,Inner};
}
}
