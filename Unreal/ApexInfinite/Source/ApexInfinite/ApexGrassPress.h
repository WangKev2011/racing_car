#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;

/** Owned by one road. All contact and recovery state is local to the world. */
class FApexGrassPress
{
public:
    /** Call immediately after replacing a streamed foliage component's instances. */
    void Bind(UInstancedStaticMeshComponent* Component, bool bSmallBush = false);
    /** The two axle pairs contain local X and half track width in cm. */
    void Update(const FTransform& Car, FVector2D Front, FVector2D Rear, float Dt);
    /** Restore every live impression and break the wheel path at a teleport. */
    void Reset();

private:
    struct FBend
    {
        FTransform Rest;
        FVector Direction = FVector::ForwardVector;
        float Pressure = 0.f;
        float Contact = 0.f;
        float Hold = 0.f;
    };
    struct FBatch
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
        FBox2D Bounds{ForceInit};
        TMap<FIntPoint,TArray<int32>> Cells;
        TMap<int32,FBend> Bent;
        bool bBush = false;
    };
    TArray<FBatch> Batches;
    FVector Previous[4]{};
    bool bPrevious = false;
};
