#pragma once
#include "CoreMinimal.h"

class AApexCar;
class UProceduralMeshComponent;

// One translucent draw for all wheels, including the short-lived impact rings.
struct FApexWheelSpray
{
    void Update(UProceduralMeshComponent& Mesh,const AApexCar& Car,float Dt,float Speed,
        const FVector& Left,const FVector& Right,const FTransform& View);
    void Reset(UProceduralMeshComponent& Mesh);
    int32 Active=0;
    int32 Emitted=0;
private:
    static constexpr int32 Capacity=384;
    struct FDrop
    {
        FVector P,V;
        double Ground=0.;
        float Age=-1.f, Size=0.f;
        bool bFine=false;
    };
    FDrop Drops[Capacity];
    FVector Last[4];
    float Carry[4]{};
    double LastS=0.;
    bool bSeeded=false;
    int32 Next=0;
    FRandomStream Rand{77141};
    TArray<FVector> Positions;
    TArray<FColor> Colors;
    void Initialize(UProceduralMeshComponent& Mesh);
};
