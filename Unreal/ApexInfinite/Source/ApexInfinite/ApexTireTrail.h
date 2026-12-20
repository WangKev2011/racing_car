#pragma once
#include "ProceduralMeshComponent.h"
#include "ApexTireTrail.generated.h"

UCLASS()
class UApexTireTrail : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    void Render(float Dt, FVector LeftPatch, FVector RightPatch, const FTransform& View,
        float Slip, float Speed, bool bDust, int32 Season);
    void ClearTrail();
private:
    struct FPuff { FVector Position=FVector::ZeroVector, Drift=FVector::ZeroVector; float Age=2, Life=1; FLinearColor Tint; };
    static constexpr int32 Puffs=64;
    FPuff Smoke[Puffs];
    int32 Next=0;
    float Carry=0;
    bool bReady=false;
    FRandomStream Random{1393};
    TArray<FVector> Points, Normals;
    TArray<FVector2D> UV;
    TArray<FLinearColor> Colors;
};
