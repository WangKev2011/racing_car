#pragma once
#include "CoreMinimal.h"

class AApexRoad;

namespace ApexStructureCollision
{
    // Refresh after the road has replaced the streamed landmark instances.
    void Rebuild(AApexRoad& Road);

    // Returns the largest inward speed removed by a contact, in cm/s.
    double Resolve(AApexRoad& Road, const FVector& Previous, FVector& Position,
        double BodyYaw, double Length, FVector& Velocity, double& YawVelocity);
}
