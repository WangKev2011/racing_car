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
    int32 SplashCount() const { return Spray.ActiveWater; }
    int32 SplashEmitted() const { return Spray.Emitted; }
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY(Transient) TObjectPtr<UApexMudTracks> MudTracks;
    FApexWheelSpray Spray;

    // Section 0: Anisotropic sheared filament wisps (4 verts/quad, preserving test contract).
    struct FPuff
    {
        FVector Position = FVector::ZeroVector;
        FVector Drift = FVector::ZeroVector;
        FVector StreakAxis = FVector::ForwardVector;
        float Age = 2.f, Life = 1.f, Load = 0.f, SizeScale = 1.f;
        float Aspect = 1.8f, Drag = 1.2f, Seed = 0.f;
        FLinearColor TopTint = FLinearColor::White;
        FLinearColor BottomTint = FLinearColor::Gray;
        float BaseAlpha = 0.5f;
        bool bRubber = false;
    };
    static constexpr int32 Puffs = 320; // 72 pairs/s, up to 2.1 s of live smoke.
    FPuff Smoke[Puffs];
    int32 Next = 0;
    float Carry = 0.f, SlidingSeconds = 0.f;
    FVector LastLeft = FVector::ZeroVector, LastRight = FVector::ZeroVector;
    bool bEmitting = false;
    bool bHasPuffs = false;
    FRandomStream Random{1393};
    TArray<FVector> Points;
    TArray<FColor> Colors;

    // Section 2: Continuous seamless twin tire-wake ribbons (V=0.5 ribbon UV, zero circular blobs).
    struct FWakeNode
    {
        FVector Position = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        FVector Right = FVector::RightVector;
        float Age = 2.f;
        float Life = 1.f;
        float HalfWidth = 22.f;
        float Height = 18.f;
        float Alpha = 0.f;
        float NoiseSeed = 0.f;
        FLinearColor CrestColor = FLinearColor::White;
        FLinearColor ShadowColor = FLinearColor::Gray;
        bool bValid = false;
    };
    static constexpr int32 WakeSection = 2;
    static constexpr int32 WakeSlices = 24;
    static constexpr int32 WakeRibbonQuads = 2 * 2 * (WakeSlices - 1);
    FWakeNode WakeNodes[2][WakeSlices];
    int32 WakeHead[2]{};
    int32 WakeCount[2]{};
    FVector LastWakePos[2]{};
    bool bWakeSeeded = false;
    bool bHasWake = false;
    TArray<FVector> WakePoints;
    TArray<FColor> WakeColors;

    void InitializeWake();
    void ResetWake();
    void UpdateWake(float Dt, const FVector& Left, const FVector& Right, const FVector& Forward,
        const FVector& Side, const FTransform& View, float Speed, float Density, float Load,
        bool bSnow, bool bMud, bool bDust);
};
