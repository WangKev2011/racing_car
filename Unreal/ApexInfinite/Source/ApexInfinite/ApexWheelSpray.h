#pragma once
#include "CoreMinimal.h"

class AApexCar;
class UProceduralMeshComponent;

// One draw for water jets, spray mist, snow, mud clods and foliage.
struct FApexWheelSpray
{
    void Update(UProceduralMeshComponent& Mesh, const AApexCar& Car, float Dt, float Speed,
        const FVector& Left, const FVector& Right, const FTransform& View, bool bSnow, float Kick);
    void Reset(UProceduralMeshComponent& Mesh);
    int32 Active = 0, ActiveWater = 0;
    int32 Emitted = 0;

private:
    static constexpr int32 WaterSlots = 384;
    static constexpr int32 FragmentSlots = 192;
    static constexpr int32 TotalQuads = WaterSlots + FragmentSlots * 2;

    enum class EKind : uint8 { Snow, Clod, Leaf, Grass };

    struct FSpray
    {
        FVector P = FVector::ZeroVector;
        FVector V = FVector::ZeroVector;
        double Ground = 0.;
        float Age = -1.f, Life = 0.f, Size = 0.f, Drag = 0.f;
        float Tone = 0.f, Mud = 0.f, Energy = 0.f;
        bool bMist = false;
    };

    struct FDrop
    {
        FVector P = FVector::ZeroVector;
        FVector V = FVector::ZeroVector;
        FVector AxisA = FVector::ForwardVector;
        FVector AxisB = FVector::RightVector;
        double Ground = 0.;
        float Age = -1.f;
        float Life = 0.f;
        float Size = 0.f;
        float Drag = 0.f;
        float Spin = 0.f;
        float FlutterPhase = 0.f;
        float FlutterAmp = 0.f;
        float Tone = 0.5f;
        uint8 Wheel = 2;
        EKind Kind = EKind::Clod;
    };

    FSpray WaterDrops[WaterSlots];
    FDrop Fragments[FragmentSlots];
    FVector Last[4]{};
    float Carry[4]{};
    double LastS = 0.;
    bool bSeeded = false;
    int32 NextWater = 0;
    int32 NextFragment = 0;
    float FragmentCarry = 0.f;
    FRandomStream Rand{77141};
    TArray<FVector> Positions;
    TArray<FColor> Colors;

    void Initialize(UProceduralMeshComponent& Mesh);
    void EmitFragments(const FVector* Patch, const FVector& Forward, const FVector& Side,
        double Station, float Dt, float Speed, float Kick, bool bSnow, float WheelRadius);
    void EmitWater(const FVector& Contact, const FVector& Travel, const FVector& Out, double Surface,
        double RimRadius, float Power, float Mud, float Age, bool bRear);
    void DrawWater(const FTransform& View, const FVector& Anchor);
};
