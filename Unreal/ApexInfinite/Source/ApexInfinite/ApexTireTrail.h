#pragma once
#include "ProceduralMeshComponent.h"
#include "ApexWheelSpray.h"
#include "ApexTireTrail.generated.h"

class UApexMudTracks;

UCLASS()
class UApexTireTrail : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    void Render(float Dt, FVector LeftPatch, FVector RightPatch, const FTransform& View,
        float Slip, float Speed, bool bDust, int32 Season);
    void ClearTrail();
    int32 MudSegmentCount() const;
    double MudLengthCm() const;
    int32 SplashCount() const { return Spray.Active; }
    int32 SplashEmitted() const { return Spray.Emitted; }
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY(Transient) TObjectPtr<UApexMudTracks> MudTracks;
    FApexWheelSpray Spray;
    struct FPuff { FVector Position=FVector::ZeroVector, Drift=FVector::ZeroVector; float Age=2, Life=1, Load=0; FLinearColor Tint; };
    static constexpr int32 Puffs=176;
    FPuff Smoke[Puffs];
    int32 Next=0;
    float Carry=0, SlidingSeconds=0;
    FVector LastLeft=FVector::ZeroVector, LastRight=FVector::ZeroVector;
    bool bEmitting=false;
    bool bHasPuffs=false;
    FRandomStream Random{1393};
    TArray<FVector> Points;
    TArray<FColor> Colors;
};
