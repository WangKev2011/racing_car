#pragma once

#include "ProceduralMeshComponent.h"
#include "ApexMudTracks.generated.h"

/** World-anchored twin tread impressions. Only the block under the tires is streamed. */
UCLASS()
class UApexMudTracks final : public UProceduralMeshComponent
{
    GENERATED_BODY()
public:
    void InitializeTracks();
    void ResetTracks();
    void Advance(const FVector& Left, const FVector& Right, double StationCm, float Slip);
    int32 SegmentCount() const { return Stored; }
    double LengthCm() const { return Stored * StepCm; }

private:
    static constexpr int32 Blocks=4, PerBlock=80, Columns=7;
    static constexpr double StepCm=20.;
    struct FRow
    {
        FVector Position[2][Columns];
        FColor Color[2][Columns];
        bool Contact[2]{};
    };
    void MakeRow(FRow& Row, const FVector& Left, const FVector& Right, double Hint,
        const FVector& Direction, float Slip);
    void Append(const FRow& A, const FRow& B);
    void Upload();

    FVector LastLeft=FVector::ZeroVector, LastRight=FVector::ZeroVector, LastDirection=FVector::ZeroVector;
    double LastStation=0.;
    bool bAnchored=false;
    FRow Previous;
    int32 Block=0, Cursor=0, Stored=0;
    TArray<FVector> Positions;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    TArray<int32> Indices;
};
