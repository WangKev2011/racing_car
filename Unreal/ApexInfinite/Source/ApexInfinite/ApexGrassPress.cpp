#include "ApexGrassPress.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace
{
constexpr double PressCellCm = 480.;
constexpr double MaxContactCm = 89.;
FIntPoint PressCell(FVector2D P)
{
    return {FMath::FloorToInt32(P.X / PressCellCm), FMath::FloorToInt32(P.Y / PressCellCm)};
}
}

void FApexGrassPress::Bind(UInstancedStaticMeshComponent* Component, bool bSmallBush)
{
    if (!Component) return;
    // The streamed tile may recycle the same component and index for a
    // completely different plant. Drop the previous generation without writing.
    Batches.RemoveAllSwap([Component](const FBatch& B)
    {
        return !B.Component.IsValid() || B.Component.Get() == Component;
    }, EAllowShrinking::No);
    if (Component->GetInstanceCount() == 0) return;
    FBatch& B = Batches.AddDefaulted_GetRef();
    B.Component = Component;
    B.bBush = bSmallBush;
    for (int32 I = 0; I < Component->GetInstanceCount(); ++I)
    {
        FTransform Plant;
        if (!Component->GetInstanceTransform(I, Plant, true)) continue;
        const FVector2D P(Plant.GetTranslation());
        B.Bounds += P;
        B.Cells.FindOrAdd(PressCell(P)).Add(I);
    }
}

void FApexGrassPress::Reset()
{
    bPrevious = false;
    for (FBatch& B : Batches)
    {
        if (B.Bent.IsEmpty()) continue;
        if (auto* C = B.Component.Get())
        {
            for (const auto& Entry : B.Bent)
                C->UpdateInstanceTransform(Entry.Key, Entry.Value.Rest, true, false, true);
            C->MarkRenderInstancesDirty();
        }
        B.Bent.Reset();
    }
}

void FApexGrassPress::Update(const FTransform& Car, FVector2D Front, FVector2D Rear, float Dt)
{
    if (Dt <= 0.f) return;
    FVector Now[4];
    FBox2D Sweep(ForceInit);
    for (int32 W = 0; W < 4; ++W)
    {
        const FVector2D Axle = W < 2 ? Front : Rear;
        Now[W] = Car.TransformPositionNoScale(FVector(Axle.X, W % 2 ? Axle.Y : -Axle.Y, 0.));
        if (bPrevious && FVector::DistSquared(Previous[W], Now[W]) > FMath::Square(2200.)) Reset();
    }
    for (int32 W = 0; W < 4; ++W)
    {
        if (!bPrevious) Previous[W] = Now[W];
        Sweep += FVector2D(Now[W]);
        Sweep += FVector2D(Previous[W]);
    }
    Sweep = Sweep.ExpandBy(MaxContactCm);
    const FIntPoint Min = PressCell(Sweep.Min), Max = PressCell(Sweep.Max);
    for (FBatch& B : Batches)
    {
        const bool bNear = Sweep.Intersect(B.Bounds);
        if (!bNear && B.Bent.IsEmpty()) continue;
        auto* C = B.Component.Get();
        if (!C) continue;
        if (bNear)
        {
            for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
            for (int32 X = Min.X; X <= Max.X; ++X)
            {
                const auto* Indices = B.Cells.Find(FIntPoint(X,Y));
                if (!Indices) continue;
                for (const int32 I : *Indices)
                {
                    FBend* Bent = B.Bent.Find(I);
                    FTransform Plant;
                    if (Bent) Plant = Bent->Rest;
                    else if (!C->GetInstanceTransform(I,Plant,true)) continue;
                    const FVector Root = Plant.GetTranslation();
                    const FVector Scale = Plant.GetScale3D().GetAbs();
                    const double Radius = FMath::Clamp(22. + 38. * FMath::Max(Scale.X,Scale.Y), 39., MaxContactCm);
                    // Swept, independent tyre paths leave the strip between
                    // the wheels standing, even across a slow rendering frame.
                    for (int32 W = 0; W < 4; ++W)
                    {
                        const FVector D = Now[W] - Previous[W];
                        const FVector V = Root - Previous[W];
                        const double T = FMath::Clamp((V.X*D.X + V.Y*D.Y) / FMath::Max(1.,D.SizeSquared2D()), 0., 1.);
                        const FVector Gap = V - D*T;
                        if (FMath::Abs(Gap.Z) > 52. || Gap.SizeSquared2D() >= Radius*Radius) continue;
                        const float Contact = float(1. - FMath::SmoothStep(.28 * Radius, Radius, Gap.Size2D()));
                        if (Contact <= .015f || (Bent && Bent->Contact >= Contact)) continue;
                        if (!Bent)
                        {
                            Bent = &B.Bent.Add(I);
                            Bent->Rest = Plant;
                            Bent->Direction = Car.GetRotation().GetForwardVector().GetSafeNormal2D();
                        }
                        if (D.SizeSquared2D() > 1. && Contact >= Bent->Pressure)
                            Bent->Direction = D.GetSafeNormal2D();
                        Bent->Contact = Contact;
                    }
                }
            }
        }
        bool bChanged = false;
        for (auto It = B.Bent.CreateIterator(); It; ++It)
        {
            FBend& Bend = It.Value();
            const float Old = Bend.Pressure;
            Bend.Hold = Bend.Contact >= Old ? .16f : FMath::Max(0.f,Bend.Hold - Dt);
            const float Decay = Bend.Hold > 0.f ? 0.f : Dt * (B.bBush ? .95f : .44f);
            Bend.Pressure = FMath::Max(Bend.Contact, Old - Decay);
            Bend.Contact = 0.f;
            if (Old == Bend.Pressure) continue;
            FTransform Pose = Bend.Rest;
            if (Bend.Pressure > 0.f)
            {
                const double Strength = FMath::SmoothStep(0.,1.,double(Bend.Pressure));
                const FVector Axis = FVector::CrossProduct(FVector::UpVector, Bend.Direction);
                Pose.SetRotation(FQuat(Axis,Strength * (B.bBush ? .36 : .68)) * Pose.GetRotation());
                Pose.SetScale3D(Pose.GetScale3D() * FVector(1.,1.,1. - Strength * (B.bBush ? .50 : .78)));
                Pose.AddToTranslation(Strength * (Bend.Direction * 9. - FVector::UpVector * 10.));
            }
            bChanged |= C->UpdateInstanceTransform(It.Key(),Pose,true,false,true);
            if (Bend.Pressure <= 0.f) It.RemoveCurrent();
        }
        // Submit only the changed instance transforms, preserving the scene proxy.
        if (bChanged) C->MarkRenderInstancesDirty();
    }
    for (int32 W = 0; W < 4; ++W) Previous[W] = Now[W];
    bPrevious = true;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexGrassPressTest, "ApexInfinite.GrassPress",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexGrassPressTest::RunTest(const FString&)
{
    FApexGrassPress Press;
    auto* Grass = NewObject<UInstancedStaticMeshComponent>();
    const FTransform Rest(FVector(0.,88.,0.));
    Grass->AddInstance(Rest);
    Grass->AddInstance(FTransform(FVector(0.,0.,0.)));
    Grass->AddInstance(FTransform(FVector(0.,88.,210.)));
    Press.Bind(Grass);
    const auto Move = [&Press](double X)
    {
        Press.Update(FTransform(FVector(X,0.,0.)), FVector2D(130.,88.), FVector2D(-130.,88.), .05f);
    };
    const auto Read = [Grass](int32 I)
    {
        FTransform Out;
        Grass->GetInstanceTransform(I,Out,true);
        return Out;
    };
    Move(-440.);
    Move(440.);
    const FTransform Flat = Read(0);
    TestTrue(TEXT("Swept track flattens and bends"), Flat.GetScale3D().Z < .3 && Flat.GetRotation().GetUpVector().X > .3);
    TestTrue(TEXT("Untouched central strip"), Read(1).Equals(FTransform::Identity));
    TestTrue(TEXT("No contact with overpass"), Read(2).GetScale3D().Z == 1.);
    for (int32 I = 0; I < 21; ++I) Move(440.);
    TestTrue(TEXT("Partial recovery"), Read(0).GetScale3D().Z > .3 && Read(0).GetScale3D().Z < .95);
    for (int32 I = 0; I < 45; ++I) Move(440.);
    TestTrue(TEXT("Full recovery"), Read(0).Equals(Rest));
    Move(-130.);
    Press.Reset();
    TestTrue(TEXT("Reset restores immediately"), Read(0).Equals(Rest));
    Move(-1800.);
    Move(1800.);
    TestTrue(TEXT("Teleport leaves no trail"), Read(0).Equals(Rest));
    Move(-130.);
    Grass->ClearInstances();
    const FTransform Replacement(FVector(4400.,280.,0.));
    Grass->AddInstance(Replacement);
    Press.Bind(Grass);
    Press.Reset();
    TestTrue(TEXT("Recycled tile retains new roots"), Read(0).Equals(Replacement));
    return true;
}
#endif
