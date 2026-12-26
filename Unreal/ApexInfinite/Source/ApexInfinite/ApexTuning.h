#pragma once

#include "CoreMinimal.h"
#include "Math/Color.h"

enum class EApexTuneParam : uint8 { Torque, Return, Brake, Steering, Count };

struct FApexTuneSpec
{
    const TCHAR* Label;
    float Min, Max, Recommended;

    float Clamp(float Value) const
    {
        return FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : Recommended;
    }
};

struct FApexStroke
{
    FColor Color = FColor::White;
    // Coordinates in normalized workshop canvas space, inclusive of both edges.
    TArray<FVector2D> Points;
};

struct APEXINFINITE_API FApexTuneProfile
{
    float Torque = 100, Return = 14, Brake = 100, Steering = 100;
    // Paint finish: 0 = gloss clear coat, 1 = matte.
    float Finish = 0;
    bool bCustomPaint = false;
    FLinearColor Paint = FLinearColor::White;
    TArray<FApexStroke> Strokes;

    float Value(EApexTuneParam Param) const;
    void SetValue(EApexTuneParam Param, float Percent);
};

namespace ApexTune
{
    // Append only. The stable-key files also store the garage index in their v1/v2 header.
    constexpr int32 CarCount = 8;
    constexpr int32 SlotCount = 5;
    constexpr int32 MaxStrokes = 96;
    constexpr int32 MaxPointsPerStroke = 256;

    // Stable on-disk key for each playable car. Records are keyed by this id instead of
    // the numeric slot so old saves from removed vehicles can never select or load them.
    APEXINFINITE_API const TCHAR* CarKey(int32 Car);
    APEXINFINITE_API const FApexTuneSpec& Spec(EApexTuneParam Param);
    // A failed load leaves Out intact. Save commits a single slot.
    APEXINFINITE_API bool Load(int32 Car, int32 Slot, FApexTuneProfile& Out);
    APEXINFINITE_API bool Save(int32 Car, int32 Slot, const FApexTuneProfile& Profile);
    // INDEX_NONE selects factory settings. Each car has its own selection.
    APEXINFINITE_API int32 ActiveSlot(int32 Car);
    APEXINFINITE_API bool SetActiveSlot(int32 Car, int32 Slot);
}
