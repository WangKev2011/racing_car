#include "ApexPassDetails.h"
#include "ApexRoad.h"
#include "ApexRoadPath.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace ApexPassDetails
{
namespace
{
    // All dimensions below are centimetres in the imported landmark's frame.
    // M_ApexRoadDetail reads linear vertex colours directly.
    struct FDetailBatch
    {
        FProcMeshSection Section;

        void Quad(const FTransform& Frame, const FVector& A, const FVector& B,
            const FVector& C, const FVector& D, FColor Color)
        {
            const uint32 I = Section.ProcVertexBuffer.Num();
            FProcMeshVertex V;
            V.Color = Color;
            V.Normal = Frame.TransformVectorNoScale(FVector::CrossProduct(B - A, D - A).GetSafeNormal());
            V.Tangent = FProcMeshTangent(Frame.TransformVectorNoScale((B - A).GetSafeNormal()), false);
            for (const FVector& P : {A, B, C, D})
            {
                V.Position = Frame.TransformPosition(P);
                Section.SectionLocalBox += V.Position;
                Section.ProcVertexBuffer.Add(V);
            }
            Section.ProcIndexBuffer.Append({I, I+2, I+1, I, I+3, I+2});
        }

        void Box(const FTransform& Frame, FVector Center, FVector HalfSize, FColor Color)
        {
            const FVector Axis[] = {{HalfSize.X, 0, 0}, {0, HalfSize.Y, 0}, {0, 0, HalfSize.Z}};
            for (int32 I = 0; I < 3; ++I)
            {
                const FVector U = Axis[(I+1)%3], V = Axis[(I+2)%3];
                const FVector Front = Center + Axis[I], Back = Center - Axis[I];
                Quad(Frame, Front-U-V, Front+U-V, Front+U+V, Front-U+V, Color);
                Quad(Frame, Back-U-V, Back-U+V, Back+U+V, Back+U-V, Color);
            }
        }

        void Sleeve(const FTransform& Frame)
        {
            // SM_ApexUtilityPole already carries three sagging 12 m spans.
            // Wrap only the timber between the buried extension and first peg.
            constexpr int32 Sides = 12;
            const FColor Rubber(4, 5, 6), Yellow(240, 143, 5);
            FVector Previous[10];
            for (int32 I = 0; I <= Sides; ++I)
            {
                const double Angle = (I % Sides) * (2.0 * UE_DOUBLE_PI / Sides);
                const FVector N(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
                const FVector Outer = N * 18.5;
                // Shared zigzag boundaries close the stripes without overlaid decals.
                const double Rise = 8.0 * FMath::Cos(2.0 * Angle);
                FVector Profile[10];
                Profile[0] = N * 13.0 + FVector(0, 0, 26);
                Profile[1] = Outer + FVector(0, 0, 26);
                for (int32 K = 0; K < 6; ++K)
                    Profile[2+K] = Outer + FVector(0, 0, 38.0 + K * 14.0 + Rise);
                Profile[8] = Outer + FVector(0, 0, 120);
                Profile[9] = N * 13.0 + FVector(0, 0, 120);
                for (int32 K = 0; K < 9; ++K)
                {
                    if (I > 0)
                        Quad(Frame, Previous[K], Profile[K], Profile[K+1], Previous[K+1],
                            K == 2 || K == 4 || K == 6 ? Yellow : Rubber);
                    Previous[K] = Profile[K];
                }
                Previous[9] = Profile[9];
            }
        }

        void Gantry(const FTransform& Frame)
        {
            // Keep the blue face (|Y| <= 330, Z = 572..832) entirely clear.
            const FColor Steel(68, 77, 83), Housing(9, 12, 15);
            for (double Side : {-1., 1.})
            {
                // Amber delineators on the two vertical frame rails.
                for (double Z : {601., 803.})
                {
                    Box(Frame, {-55., Side*339., Z}, {2., 5.5, 18.}, Housing);
                    Box(Frame, {-57.5, Side*339., Z}, {1., 4., 15.}, FColor(252, 105, 4));
                }
                // Paired overhanging sign lamps, with recessed lenses facing down.
                const double Y = Side * 187.;
                Box(Frame, {-50., Y, 858.}, {3., 4., 13.}, Steel);
                Box(Frame, {-77., Y, 869.}, {27., 4., 2.}, Steel);
                Box(Frame, {-104., Y, 864.}, {12., 29., 4.}, Housing);
                Box(Frame, {-104., Y, 859.}, {9., 25., 1.}, FColor(235, 226, 191));
            }
        }
    };
}

void Update(AApexRoad& Road, double WindowStartCm, double WindowEndCm)
{
    // Mirror CollectInstances' 25 m padding. The other pole line (6790 m)
    // cannot share a 2400 m streaming window with the pass approach.
    TArray<FTransform> Poles, Gantries;
    const double Cycle = WindowStartCm - ApexPath::NormalizeStation(WindowStartCm);
    for (double Base = Cycle; Base < WindowEndCm; Base += ApexPath::CycleLengthCm)
    {
        if (WindowEndCm + 2500. < Base + 64000. || WindowStartCm - 2500. > Base + 99600.)
            continue;
        Road.GetLandmarkInstances(TEXT("LmUtilityPole"), Poles);
        Road.GetLandmarkInstances(TEXT("LmGantry"), Gantries);
        break;
    }

    UProceduralMeshComponent* Mesh = Road.PassDetails.Get();
    if (Poles.IsEmpty() && Gantries.IsEmpty())
    {
        if (Mesh && Mesh->GetNumSections()) Mesh->ClearAllMeshSections();
        return;
    }
    if (!Mesh)
    {
        Mesh = NewObject<UProceduralMeshComponent>(&Road);
        Road.PassDetails = Mesh;
        Mesh->SetupAttachment(Road.GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->SetVisibleInRayTracing(false);
        // Allow for the batch's half-length inside the poles' 560 m cull distance.
        Mesh->SetCullDistance(33000.f);
        Mesh->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/World/Materials/M_ApexRoadDetail.M_ApexRoadDetail")));
        Road.AddInstanceComponent(Mesh);
        Mesh->RegisterComponent();
    }

    FDetailBatch Batch;
    const int32 Quads = 108 * Poles.Num() + 96 * Gantries.Num();
    Batch.Section.ProcVertexBuffer.Reserve(4 * Quads);
    Batch.Section.ProcIndexBuffer.Reserve(6 * Quads);
    const FTransform& Parent = Mesh->GetComponentTransform();
    for (const FTransform& Pole : Poles) Batch.Sleeve(Pole.GetRelativeTransform(Parent));
    for (const FTransform& Sign : Gantries) Batch.Gantry(Sign.GetRelativeTransform(Parent));
    Batch.Section.bEnableCollision = false;
    Mesh->SetProcMeshSection(0, Batch.Section);
}
}
