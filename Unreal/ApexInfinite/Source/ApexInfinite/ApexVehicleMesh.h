#pragma once

#include "Components/StaticMeshComponent.h"
#include "ApexVehicleMesh.generated.h"

// The player vehicle is one visual unit. Never reveal individual calipers
// while the body and wheels are waiting for separate material pipelines.
UCLASS(Transient)
class UApexVehicleMesh : public UStaticMeshComponent
{
    GENERATED_BODY()
public:
    virtual void PrecachePSOs() override;
};
