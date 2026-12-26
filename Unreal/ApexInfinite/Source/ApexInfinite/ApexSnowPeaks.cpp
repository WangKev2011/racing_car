#include "ApexSnowPeaks.h"
#include "ApexRoad.h"
#include "ApexRegions.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace ApexSnowPeaks
{
namespace
{
    // The imported meshes are centred horizontally on their summits. Distances
    // below are in metres. The most distant layer has the slowest parallax.
    struct FPeak
    {
        const TCHAR* Asset;
        double X, Y, Yaw, Scale, Parallax, BaseZ, SnowLift;
    };

    // Project the landscape into a shorter depth range. Applying the same factor
    // to mesh size and focus-to-summit vectors preserves the parallax between
    // layers while keeping the opaque mountains in front of the heavy haze.
    constexpr double DepthScale = .29;
    constexpr FPeak Peaks[] = {
        {TEXT("Fuji"), 2640., 620.,   0., 30.5, .145, -250.,   0.},
        {TEXT("West"), 1910.,-850.,  36., 20.0, .195, -293., 107.},
        {TEXT("East"), 1580.,1510., -28., 17.8, .185, -242., 104.},
        {TEXT("East"), -390.,-1660.,121., 15.6, .165, -230.,  97.},
        {TEXT("West"), -830.,1470.,-112., 16.2, .195, -222., 102.},
    };
}

void Build(AApexRoad& Road)
{
    if (!Road.SnowPeaks.IsEmpty()) return;
    Road.SnowPeaks.SetNum(UE_ARRAY_COUNT(Peaks));
    for (int32 I = 0; I < Road.SnowPeaks.Num(); ++I)
    {
        const FPeak& P = Peaks[I];
        const FString Path = FString::Printf(TEXT("/Game/World/SnowPeaks/SM_Peak%s.SM_Peak%s"), P.Asset, P.Asset);
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
        if (!ensure(Mesh)) continue;
        UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Road);
        Road.SnowPeaks[I] = Part;
        Part->SetupAttachment(Road.GetRootComponent());
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetVisibleInRayTracing(false);
        Part->SetVisibility(false);
        Part->SetStaticMesh(Mesh);
        // Broaden the volcanic foothills across the skyline, keeping the
        // distance to the nearest face and the peak elevation unchanged.
        const double Width = I == 0 ? 1.35 : 1.;
        Part->SetRelativeScale3D(FVector(1., Width, 1.) * (P.Scale * DepthScale));
        Part->SetRelativeRotation(FRotator(0.,P.Yaw,0.));
        Road.AddInstanceComponent(Part);
        Part->RegisterComponent();
    }
}

void Update(AApexRoad& Road, double StationCm)
{
    const double S = ApexPath::NormalizeStation(StationCm);
    const double Desert = ApexRegions::StartCm(ApexRegions::Desert);
    // The unsighted portion of the road is the only place the cycle origin
    // changes. Approaching the seam in either direction keeps the peaks fixed.
    const bool bNext = S > ApexPath::CycleLengthCm - 2.*ApexRegions::TransitionCm;
    const double Weight = bNext ? ApexRegions::Weight(ApexRegions::Akina, StationCm) :
        1. - FMath::SmoothStep(Desert - 3.*ApexRegions::TransitionCm, Desert, S);
    if (Weight <= 0.)
    {
        for (UStaticMeshComponent* Part : Road.SnowPeaks)
            if (Part && Part->IsVisible()) Part->SetVisibility(false);
        return;
    }

    const FVector Start = ApexPath::CenterAt(StationCm - S + (bNext ? ApexPath::CycleLengthCm : 0.));
    const FVector Focus = ApexPath::CenterAt(StationCm);
    const double Lift = ApexRegions::Weight(ApexRegions::Snow, StationCm);
    for (int32 I = 0; I < Road.SnowPeaks.Num(); ++I)
    {
        UStaticMeshComponent* Part = Road.SnowPeaks[I];
        if (!Part) continue;
        const FPeak& P = Peaks[I];
        FVector Position = FMath::Lerp(Focus, Start, P.Parallax);
        Position.X += 100.*P.X;
        Position.Y += 100.*P.Y;
        // Sink peaks behind the nearby terrain, without alpha blending or
        // moving the camera. All rectangular source mesh edges are below ground.
        Position.Z = 100.*(P.BaseZ + P.SnowLift*Lift - (1. - Weight)*P.Scale*26.);
        Part->SetRelativeLocation(FMath::Lerp(Focus, Position, DepthScale));
        if (!Part->IsVisible()) Part->SetVisibility(true);
    }
}
}
