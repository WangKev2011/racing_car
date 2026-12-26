#include "ApexLiveryComponent.h"
#include "ApexTuning.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 Pixels = 192;
constexpr int32 Stations = 17;
constexpr int32 HalfWidthSamples = 9;
constexpr double BrushRadius = 2.75; // Canvas pixels; about 2 cm diameter on the hood.

struct FHood
{
    const TCHAR* Shell;
    double RearX, FrontX, HalfWidth, DepthBias;
    uint16 Height[Stations][HalfWidthSamples];
};

// Body-local centimetres. Heights are hundredths of a cm, read from vertical intersections
// with the compiled Blender shell LOD 0, ordered rear to nose, centre to right.
// Both halves and LODs 0/1/2 were checked against the interpolant for the depth bias.
// These tables also work in cooked builds where CPU render buffers may have been discarded.
const FHood Hoods[ApexTune::CarCount] = {
#include "ApexReplacementHoods.inl"
};

FVector HoodPoint(const FHood& Hood, int32 Column, int32 Row)
{
    const double Forward = 1.0 - double(Row) / Pixels;
    const double Side = 2.0 * Column / Pixels - 1.0;
    const double S = Forward * (Stations - 1);
    const double T = FMath::Abs(Side) * (HalfWidthSamples - 1);
    const int32 I = FMath::Min(int32(S), Stations - 2);
    const int32 J = FMath::Min(int32(T), HalfWidthSamples - 2);
    const auto RowHeight = [&](int32 K)
    {
        return FMath::Lerp(double(Hood.Height[K][J]), double(Hood.Height[K][J + 1]), T - J);
    };
    const double Z = 0.01 * FMath::Lerp(RowHeight(I), RowHeight(I + 1), S - I);
    return FVector(FMath::Lerp(Hood.RearX, Hood.FrontX, Forward), Side * Hood.HalfWidth, Z + Hood.DepthBias);
}

// Source-over in linear light. Vertex color buffers contain linear bytes.
FColor Over(FColor Source, FColor Dest)
{
    if (Source.A == 255 || Dest.A == 0) return Source;
    const float Alpha = Source.A / 255.f;
    const float Background = (Dest.A / 255.f) * (1.f - Alpha);
    const float Total = Alpha + Background;
    auto Mix = [&](uint8 S, uint8 D) { return uint8(FMath::RoundToInt((S * Alpha + D * Background) / Total)); };
    return FColor(Mix(Source.R, Dest.R), Mix(Source.G, Dest.G), Mix(Source.B, Dest.B), FMath::RoundToInt(Total * 255.f));
}

struct FHoodInkCanvas
{
    TArray<FColor> Colors;
    TArray<uint8> LastStroke;

    FHoodInkCanvas()
    {
        Colors.Init(FColor::Transparent, Pixels * Pixels);
        LastStroke.Init(0, Pixels * Pixels);
    }

    void Segment(FVector2D A, FVector2D B, FColor Color, uint8 Stroke)
    {
        // Scan the capsule's narrow row spans, including both round end caps.
        if (A.Y > B.Y) Swap(A, B);
        const FVector2D D = B - A;
        const double LengthSq = D.SizeSquared();
        const int32 FirstRow = FMath::Max(0, FMath::CeilToInt(A.Y - BrushRadius));
        const int32 LastRow = FMath::Min(Pixels - 1, FMath::FloorToInt(B.Y + BrushRadius));
        for (int32 Y = FirstRow; Y <= LastRow; ++Y)
        {
            const double T0 = D.Y > 0.0 ? FMath::Clamp((Y - BrushRadius - A.Y) / D.Y, 0.0, 1.0) : 0.0;
            const double T1 = D.Y > 0.0 ? FMath::Clamp((Y + BrushRadius - A.Y) / D.Y, 0.0, 1.0) : 1.0;
            const double X0 = A.X + T0 * D.X, X1 = A.X + T1 * D.X;
            const int32 Left = FMath::Max(0, FMath::CeilToInt(FMath::Min(X0, X1) - BrushRadius));
            const int32 Right = FMath::Min(Pixels - 1, FMath::FloorToInt(FMath::Max(X0, X1) + BrushRadius));
            for (int32 X = Left; X <= Right; ++X)
            {
                const int32 Index = Y * Pixels + X;
                if (LastStroke[Index] == Stroke) continue;
                const FVector2D Delta = FVector2D(X, Y) - A;
                const double T = LengthSq > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Delta, D) / LengthSq, 0.0, 1.0) : 0.0;
                if ((Delta - T * D).SizeSquared() <= BrushRadius * BrushRadius)
                {
                    Colors[Index] = Over(Color, Colors[Index]);
                    LastStroke[Index] = Stroke;
                }
            }
        }
    }

    void Paint(const TArray<FApexStroke>& Strokes)
    {
        const int32 Count = FMath::Min(ApexTune::MaxStrokes, Strokes.Num());
        for (int32 I = 0; I < Count; ++I)
        {
            const FApexStroke& Stroke = Strokes[I];
            if (Stroke.Color.A == 0) continue;
            const FColor Color = FLinearColor(Stroke.Color).ToFColor(false);
            TOptional<FVector2D> Previous;
            const int32 Points = FMath::Min(ApexTune::MaxPointsPerStroke, Stroke.Points.Num());
            for (int32 J = 0; J < Points; ++J)
            {
                const FVector2D P = Stroke.Points[J];
                if (!(P.X >= 0 && P.X <= 1 && P.Y >= 0 && P.Y <= 1))
                {
                    Previous.Reset();
                    continue;
                }
                const FVector2D Pixel = P * (Pixels - 1);
                Segment(Previous.IsSet() ? Previous.GetValue() : Pixel, Pixel, Color, uint8(I + 1));
                Previous = Pixel;
            }
        }
    }
};

void AddRun(FProcMeshSection& Section, const FHood& Hood, int32 Y, int32 Left, int32 Right, FColor Color)
{
    const FVector P[] = {HoodPoint(Hood, Left, Y), HoodPoint(Hood, Right, Y),
        HoodPoint(Hood, Right, Y + 1), HoodPoint(Hood, Left, Y + 1)};
    const FVector Normal = FVector::CrossProduct(P[1] - P[0], P[3] - P[0]).GetSafeNormal();
    const uint32 Base = Section.ProcVertexBuffer.Num();
    for (const FVector& Position : P)
    {
        FProcMeshVertex& V = Section.ProcVertexBuffer.AddDefaulted_GetRef();
        V.Position = Position;
        V.Normal = Normal;
        V.Color = Color;
        V.UV0 = FVector2D(0.5, 0.5); // Centre of M_TireMist has unit coverage.
        Section.SectionLocalBox += Position;
    }
    Section.ProcIndexBuffer.Append({Base, Base + 2, Base + 1, Base, Base + 3, Base + 2});
}

void BuildSections(const FHoodInkCanvas& Canvas, const FHood& Hood, FProcMeshSection (&Sections)[2])
{
    // Split scanline runs at every surface knot; long marks cannot cut across hood creases.
    constexpr int32 KnotWidth = Pixels / (2 * (HalfWidthSamples - 1));
    for (int32 Y = 0; Y < Pixels; ++Y)
    {
        for (int32 X = 0; X < Pixels;)
        {
            const FColor Color = Canvas.Colors[Y * Pixels + X];
            const int32 Left = X++;
            const int32 Limit = (Left / KnotWidth + 1) * KnotWidth;
            while (X < Limit && Canvas.Colors[Y * Pixels + X] == Color) ++X;
            if (Color.A != 0) AddRun(Sections[Color.A < 255], Hood, Y, Left, X, Color);
        }
    }
}
}

UApexLiveryComponent::UApexLiveryComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UApexLiveryComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
    if (IsValid(InkMesh)) InkMesh->DestroyComponent();
    InkMesh = nullptr;
    Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UApexLiveryComponent::Apply(UStaticMeshComponent* Body, int32 CarIndex, const TArray<FApexStroke>& Strokes)
{
    UStaticMesh* Shell = IsValid(Body) ? Body->GetStaticMesh() : nullptr;
    FProcMeshSection Sections[2];
    if (Shell && CarIndex >= 0 && CarIndex < UE_ARRAY_COUNT(Hoods) && Hoods[CarIndex].Shell &&
        Shell->GetFName() == FName(Hoods[CarIndex].Shell) && !Strokes.IsEmpty())
    {
        FHoodInkCanvas Canvas;
        Canvas.Paint(Strokes);
        BuildSections(Canvas, Hoods[CarIndex], Sections);
    }

    if (Sections[0].ProcIndexBuffer.IsEmpty() && Sections[1].ProcIndexBuffer.IsEmpty())
    {
        if (IsValid(InkMesh))
        {
            InkMesh->DestroyComponent();
            InkMesh = nullptr;
        }
        return;
    }

    if (!IsValid(InkMesh))
    {
        InkMesh = NewObject<UProceduralMeshComponent>(GetOwner(), NAME_None, RF_Transient);
        InkMesh->SetMobility(EComponentMobility::Movable);
        InkMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        InkMesh->SetGenerateOverlapEvents(false);
        InkMesh->SetCanEverAffectNavigation(false);
        InkMesh->SetCastShadow(false);
        InkMesh->PrimaryComponentTick.bCanEverTick = false;
        InkMesh->SetupAttachment(Body);
        InkMesh->RegisterComponent();
    }
    else if (InkMesh->GetAttachParent() != Body)
    {
        InkMesh->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetIncludingScale);
    }

    const TCHAR* Materials[] = {
        TEXT("/Game/World/Materials/M_ApexPaint.M_ApexPaint"),
        TEXT("/Game/Cars/Effects/M_TireMist.M_TireMist")
    };
    for (int32 I = 0; I < 2; ++I)
    {
        if (Sections[I].ProcIndexBuffer.IsEmpty())
        {
            if (InkMesh->GetProcMeshSection(I)) InkMesh->ClearMeshSection(I);
            continue;
        }
        if (!InkMesh->GetMaterial(I)) InkMesh->SetMaterial(I, LoadObject<UMaterialInterface>(nullptr, Materials[I]));
        InkMesh->SetProcMeshSection(I, Sections[I]);
    }
}
