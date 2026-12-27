#include "ApexAmbientScenery.h"
#include "ApexCar.h"
#include "ApexEffectGeometry.h"
#include "ApexPlayerController.h"
#include "ApexRegions.h"
#include "ApexRoadPath.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 PetalCount = 156;
constexpr int32 SnowFlakeCount = 168;
constexpr int32 MoteCount = 120;
constexpr int32 LeafCount = 90;
constexpr int32 DustCount = 90;

struct FWeatherPoint
{
    double X, Y, Z, NX, NY, NZ;
    FVector Position() const { return FVector(X,Y,Z); }
};
constexpr FWeatherPoint WeatherPoints[][24] = {
#include "ApexWeatherPoints.inl"
};
static_assert(UE_ARRAY_COUNT(WeatherPoints) == ApexTune::CarCount);

constexpr int32 WeatherSoftSection = 0;
constexpr int32 WeatherLitSection = 1;

const FVector AmbientMin(-2200.0, -1600.0, -240.0);
const FVector AmbientMax(1800.0, 1600.0, 440.0);
constexpr float AmbientNearFadeStartCm = 230.0f;
constexpr float AmbientNearFadeEndCm = 440.0f;

// Rich cherry-blossom rose/blush palette (for lit M_ApexProp, avoids whiteout).
const uint32 PetalColors[] = {0xe870a2, 0xf290b8, 0xd85a90, 0xf8b0cc, 0xec82ae};
const uint32 MoteColors[] = {0xfff0a0, 0xffd860, 0xfff6c8, 0xffe6b0};
const uint32 LeafColors[] = {0xd96b20, 0xb83218, 0xe0962a, 0xa82a16, 0x9c5220};
const uint32 DustColors[] = {0xeec78a, 0xdfa860, 0xf2d6a5, 0xd8b07a};

struct FBalloon
{
    int32 Zone;
    double LocalX, Lateral, Altitude, Scale, Phase, YawPhase;
};

constexpr FBalloon Balloons[][3] = {
    {{5, 30000, -42000, 26000, 5.2, 0.7, 25}, {5, 72000, 52000, 32000, 4.3, 2.1, 140}, {8, 42000, -56000, 29000, 5.8, 4.3, 250}},
    {{5, 52000, 62000, 36000, 4.6, 1.4, 75}, {8, 26000, 48000, 31000, 5.4, 3.2, 190}, {8, 74000, -40000, 27000, 4.9, 5.1, 310}}
};

struct FParticleLook
{
    FVector2f DriftXY, DriftZ;
    FVector3f SwayMin, SwayMax;
    FVector2f Frequency, SpinPitchYaw, Scale, Brightness;
    TConstArrayView<uint32> Colors;
};

const FParticleLook ParticleLooks[] = {
    {{-42, 52}, {-71, -34}, {27, 33, 12}, {85, 72, 28}, {.8f, 1.6f}, {110, 90}, {.28f, .52f}, {.56f, .78f}, PetalColors},
    {{-15, 25}, {-5, 18}, {25, 20, 12}, {60, 45, 28}, {.5f, 1.1f}, {0, 0}, {.018f, .044f}, {.55f, .86f}, MoteColors},
    {{-70, 70}, {-88, -42}, {80, 50, 40}, {150, 110, 80}, {.55f, 1.2f}, {150, 120}, {.55f, .95f}, {.54f, .78f}, LeafColors},
    {{-45, 45}, {-8, 12}, {35, 25, 10}, {75, 55, 25}, {.4f, .9f}, {0, 0}, {.025f, .058f}, {.50f, .82f}, DustColors}
};

void CreateInstancePool(UInstancedStaticMeshComponent* Comp, int32 Count)
{
    TArray<FTransform> Initial;
    Initial.Init(FTransform::Identity, Count);
    Comp->ClearInstances();
    Comp->AddInstances(Initial, false, false, false);
}

FLinearColor HexLinear(uint32 H)
{
    return FLinearColor::FromSRGBColor(FColor(uint8((H >> 16) & 255), uint8((H >> 8) & 255), uint8(H & 255), 255));
}

double WrapRange(double Value, double Min, double Max)
{
    if (Value >= Min && Value < Max) return Value;
    const double Span = Max - Min;
    double V = FMath::Fmod(Value - Min, Span);
    if (V < 0.0) V += Span;
    return V + Min;
}

float WrapAngle(float Angle)
{
    if (Angle >= 0.f && Angle < 360.f) return Angle;
    float A = FMath::Fmod(Angle, 360.f);
    if (A < 0.f) A += 360.f;
    return A;
}


}

AApexAmbientScenery::AApexAmbientScenery()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("AmbientRoot"));

    Petals = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientPetals"));
    Leaves = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientLeaves"));
    SnowFlakes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientSnowFlakes"));
    Motes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientMotes"));
    Dust = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientDust"));
    BalloonsWarm = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientBalloonsWarm"));
    BalloonsCool = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientBalloonsCool"));
    for (UInstancedStaticMeshComponent* C : {Petals.Get(), Leaves.Get(), SnowFlakes.Get(), Motes.Get(), Dust.Get(), BalloonsWarm.Get(), BalloonsCool.Get()})
    {
        C->SetupAttachment(RootComponent);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
    }
    BalloonsWarm->SetCullDistances(350000, 500000);
    BalloonsCool->SetCullDistances(350000, 500000);

    WeatherOverlay = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("WeatherAccumulationOverlay"));
    WeatherOverlay->SetupAttachment(RootComponent);
    WeatherOverlay->SetAbsolute(true, true, true);
    WeatherOverlay->SetWorldTransform(FTransform::Identity);
    WeatherOverlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    WeatherOverlay->SetGenerateOverlapEvents(false);
    WeatherOverlay->SetCastShadow(false);
    WeatherOverlay->SetVisibleInRayTracing(false);
    WeatherOverlay->SetVisibility(false);
}

void AApexAmbientScenery::BeginPlay()
{
    Super::BeginPlay();
    InitializeScenery();
}

void AApexAmbientScenery::InitializeScenery()
{
    UMaterialInterface* ParticleBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Ambient/Materials/M_ApexAmbientParticle.M_ApexAmbientParticle"));
    UMaterialInterface* PropLitBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Materials/M_ApexProp.M_ApexProp"));
    if (!ParticleBase) ParticleBase = PropLitBase;
    if (ParticleBase) ParticleMaterial = UMaterialInstanceDynamic::Create(ParticleBase, this);
    // Lit two-sided foliage/prop material gives petals, autumn leaves, and airborne snowflakes
    // genuine sunlight shading & micro-texture instead of flat unlit white dots.
    if (PropLitBase) LitFoliageMaterial = UMaterialInstanceDynamic::Create(PropLitBase, this);
    else LitFoliageMaterial = ParticleMaterial;

    UMaterialInterface* DustBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Ambient/Materials/M_ApexAmbientDust.M_ApexAmbientDust"));
    if (!DustBase) DustBase = ParticleBase;
    if (DustBase) DustMaterial = UMaterialInstanceDynamic::Create(DustBase, this);

    if (WeatherOverlay)
    {
        if (UMaterialInterface* SoftMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Cars/Effects/M_TireMist.M_TireMist")))
        {
            WeatherOverlay->SetMaterial(WeatherSoftSection, SoftMat);
        }
        if (UMaterialInterface* LitMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Materials/M_ApexPaint.M_ApexPaint")))
        {
            WeatherOverlay->SetMaterial(WeatherLitSection, LitMat);
        }
    }

    auto LoadMesh = [](const TCHAR* Primary, const TCHAR* Fallback) -> UStaticMesh*
    {
        UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, Primary);
        if (!M) M = LoadObject<UStaticMesh>(nullptr, Fallback);
        return M;
    };

    UStaticMesh* PetalMesh = LoadMesh(TEXT("/Game/World/Blender/SM_ApexPetal.SM_ApexPetal"), TEXT("/Engine/BasicShapes/Plane.Plane"));
    PetalMeshScale = (PetalMesh && PetalMesh->GetPathName().Contains(TEXT("SM_ApexPetal"))) ? 1.f : 0.16f;
    UStaticMesh* LeafMesh = LoadMesh(TEXT("/Game/World/Blender/SM_ApexLeaf.SM_ApexLeaf"), TEXT("/Engine/BasicShapes/Plane.Plane"));
    LeafMeshScale = (LeafMesh && LeafMesh->GetPathName().Contains(TEXT("SM_ApexLeaf"))) ? 1.f : 0.20f;
    UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));

    auto SetupParticle = [&](UInstancedStaticMeshComponent* C, UStaticMesh* Mesh, UMaterialInstanceDynamic* Mat, int32 Count)
    {
        if (!C) return;
        if (Mesh) C->SetStaticMesh(Mesh);
        if (Mat) C->SetMaterial(0, Mat);
        C->SetNumCustomDataFloats(3);
        CreateInstancePool(C, Count);
        C->SetVisibility(false);
    };
    SetupParticle(Petals, PetalMesh, LitFoliageMaterial, PetalCount);
    SetupParticle(Leaves, LeafMesh, LitFoliageMaterial, LeafCount);
    // Airborne snowflakes use the flat organic petal silhouette scaled down + 3D tumbling
    // under lit M_ApexProp so flakes flutter naturally instead of rendering as tiny spheres.
    SetupParticle(SnowFlakes, PetalMesh, LitFoliageMaterial, SnowFlakeCount);
    SetupParticle(Motes, SphereMesh, ParticleMaterial, MoteCount);
    SetupParticle(Dust, SphereMesh, DustMaterial, DustCount);

    UMaterialInterface* BalloonBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Materials/M_ApexPropFixed.M_ApexPropFixed"));
    if (!BalloonBase) BalloonBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    auto MakeTint = [&](uint32 Hex) -> UMaterialInstanceDynamic*
    {
        if (!BalloonBase) return nullptr;
        UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(BalloonBase, this);
        if (Mid)
        {
            const FLinearColor C = HexLinear(Hex);
            Mid->SetVectorParameterValue(TEXT("Tint"), C);
            Mid->SetVectorParameterValue(TEXT("Color"), C);
            BalloonMaterials.Add(Mid);
        }
        return Mid;
    };
    UStaticMesh* BalloonMesh = LoadMesh(TEXT("/Game/World/Blender/SM_ApexBalloon.SM_ApexBalloon"), TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto SetupBalloon = [&](UInstancedStaticMeshComponent* C, uint32 BandA, uint32 BandB, uint32 Basket)
    {
        if (BalloonMesh) C->SetStaticMesh(BalloonMesh);
        const uint32 Tints[] = {BandA, BandB, Basket};
        const int32 Slots = FMath::Min(C->GetNumMaterials(), int32(UE_ARRAY_COUNT(Tints)));
        for (int32 Slot = 0; Slot < Slots; ++Slot)
            if (auto* Mat = MakeTint(Tints[Slot])) C->SetMaterial(Slot, Mat);
        CreateInstancePool(C, UE_ARRAY_COUNT(Balloons[0]));
        C->SetVisibility(true);
    };
    SetupBalloon(BalloonsWarm, 0xf1ead8, 0xbf4a32, 0x4a3525);
    SetupBalloon(BalloonsCool, 0xe9f1ea, 0x2f6f9f, 0x44382e);

    bReady = true;
}

AApexCar* AApexAmbientScenery::ResolveCar()
{
    if (AApexCar* Existing = CachedCar.Get()) return Existing;
    CachedCar = Cast<AApexCar>(UGameplayStatics::GetPlayerPawn(this, 0));
    return CachedCar.Get();
}

int32 AApexAmbientScenery::ResolveEffect(const AApexCar* Car, double FocusX) const
{
    switch (ApexRegions::Index(FocusX))
    {
        case ApexRegions::Snow: return 4;
        case ApexRegions::Desert: return 3;
        case ApexRegions::Rainforest: return 1;
        case ApexRegions::Akina: return 0;
        default: return 2;
    }
}

UInstancedStaticMeshComponent* AApexAmbientScenery::ComponentForEffect(int32 Effect) const
{
    switch (Effect)
    {
        case 0: return Petals;
        case 1: return Motes;
        case 4: return SnowFlakes;
        case 2: return Leaves;
        case 3: return Dust;
        default: return nullptr;
    }
}

void AApexAmbientScenery::HideWeatherOverlay()
{
    if (WeatherOverlay && WeatherOverlay->IsVisible())
    {
        WeatherOverlay->SetVisibility(false);
    }
}

void AApexAmbientScenery::ResetLandings()
{
    WeatherCarIndex = INDEX_NONE;
    Landings.Reset();
    NextLanding = .65f;
    NextBand = WeatherRandom.RandRange(0,2);
    HideWeatherOverlay();
}

void AApexAmbientScenery::AdvanceLandings(float Dt, float Kmh, bool bSnow)
{
    for (int32 I = Landings.Num()-1; I >= 0; --I)
    {
        FApexLanding& L = Landings[I];
        L.Age += Dt;
        if (L.Age <= L.FallTime) continue;
        const float Wind = FMath::SmoothStep(L.WindThreshold, L.WindThreshold + 35.f, Kmh);
        if (L.Lift > 0.f || L.Age >= L.FallTime + L.HoldTime || Wind > 0.f)
        {
            L.Lift += Dt * (1.15f + Wind * 2.85f);
            if (L.Lift >= 1.f) Landings.RemoveAtSwap(I,1,EAllowShrinking::No);
        }
    }

    NextLanding -= Dt;
    if (NextLanding > 0.f) return;
    NextLanding = bSnow ? WeatherRandom.FRandRange(.30f,.58f) : WeatherRandom.FRandRange(1.30f,2.45f);
    const int32 BandLimit = bSnow ? 5 : 2;
    if (Landings.Num() >= BandLimit * 3) return;

    // Try a new panel each time. A roofless car uses upper shoulder panels.
    const auto& Points = WeatherPoints[WeatherCarIndex];
    for (int32 BandTry = 0; BandTry < 3; ++BandTry)
    {
        const int32 Band = NextBand;
        NextBand = (Band+1) % 3;
        int32 Count = 0;
        for (const FApexLanding& L : Landings) Count += (L.Point%3 == Band);
        if (Count >= BandLimit) continue;
        const int32 Start = WeatherRandom.RandRange(0,7);
        for (int32 K = 0; K < 8; ++K)
        {
            const int32 Index = Band + ((Start+K)%8)*3;
            const FVector P = Points[Index].Position();
            const double Gap = bSnow ? 21. : 45.;
            if (Landings.ContainsByPredicate([&](const FApexLanding& Other)
                { return FVector::DistSquared2D(P,Points[Other.Point].Position()) < Gap*Gap; }))
                continue;
            auto& L = Landings.AddDefaulted_GetRef();
            L.Point = Index;
            L.FallTime = WeatherRandom.FRandRange(.7f,1.18f) / (1.f + FMath::Min(Kmh,130.f)*.008f);
            L.HoldTime = bSnow ? WeatherRandom.FRandRange(6.f,11.f) : WeatherRandom.FRandRange(5.f,9.f);
            L.WindThreshold = WeatherRandom.FRandRange(22.f,bSnow ? 78.f : 54.f);
            L.Size = bSnow ? WeatherRandom.FRandRange(.38f,.96f) : WeatherRandom.FRandRange(1.45f,2.35f);
            L.Spin = WeatherRandom.FRandRange(-float(UE_PI),float(UE_PI));
            L.Seed = WeatherRandom.GetUnsignedInt();
            return;
        }
    }
}

#if WITH_DEV_AUTOMATION_TESTS
bool AApexAmbientScenery::IsWeatherClear() const
{
    return Landings.IsEmpty() && !WeatherOverlay->IsVisible() && !Petals->IsVisible() && !SnowFlakes->IsVisible();
}

int32 AApexAmbientScenery::OccupiedBands() const
{
    int32 Mask = 0;
    for (const FApexLanding& L : Landings)
        if (L.Age >= L.FallTime) Mask |= 1 << (L.Point%3);
    return Mask;
}
#endif

void AApexAmbientScenery::ActivateEffect(int32 Effect)
{
    UInstancedStaticMeshComponent* Active = ComponentForEffect(Effect);
    if (!Active) return;
    for (UInstancedStaticMeshComponent* C : {Petals.Get(), Leaves.Get(), SnowFlakes.Get(), Motes.Get(), Dust.Get()})
    {
        if (C) C->SetVisibility(false);
    }
    ActiveEffect = Effect;
    Active->SetVisibility(true);

    ParticleStates.Reset();
    ActivationSerial += 1;
    FRandomStream Rng(1337 + Effect * 977 + ActivationSerial * 131);
    auto Draw = [&](FVector2f Range) { return Rng.FRandRange(Range.X, Range.Y); };
    auto RandomOffset = [&]()
    {
        return FVector(
            Rng.FRandRange(float(AmbientMin.X), float(AmbientMax.X)),
            Rng.FRandRange(float(AmbientMin.Y), float(AmbientMax.Y)),
            Rng.FRandRange(float(AmbientMin.Z), float(AmbientMax.Z)));
    };

    const int32 Count = Active->GetInstanceCount();
    ResetLandings();

    ParticleStates.Reserve(Count);
    ParticleTransforms.SetNumUninitialized(Count, EAllowShrinking::No);
    TArray<float> Colors;
    Colors.Reserve(3 * Count);
    const float MeshScale = (Effect == 0 || Effect == 4) ? PetalMeshScale : Effect == 2 ? LeafMeshScale : 1.f;

    for (int32 I = 0; I < Count; ++I)
    {
        FApexAmbientParticle P;
        P.Offset = RandomOffset();
        P.Phase = Rng.FRandRange(0.f, float(UE_TWO_PI));
        FLinearColor Color;
        if (Effect == 4)
        {
            // Tumbling fluttering airborne snowflakes (non-spherical flat flakes under lit shader).
            P.Velocity = FVector(28., -20., Rng.FRandRange(-138.f, -68.f));
            P.SwayAmplitude = FVector(32., 44., 10.);
            P.SwayFrequency = Rng.FRandRange(.7f, 1.7f);
            P.Rotation = FRotator(Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f));
            P.RotationRate = FRotator(Rng.FRandRange(-125.f, 125.f), Rng.FRandRange(-110.f, 110.f), Rng.FRandRange(-125.f, 125.f));
            P.Scale = Rng.FRandRange(.13f, .27f) * MeshScale;
            const float Cool = Rng.FRandRange(0.58f, 0.74f);
            Color = FLinearColor(Cool * 0.90f, Cool * 0.96f, Cool * 1.04f, 1.f);
        }
        else
        {
            const FParticleLook& L = ParticleLooks[Effect];
            P.Velocity = FVector(Draw(L.DriftXY), Draw(L.DriftXY), Draw(L.DriftZ));
            P.SwayAmplitude = FVector(Rng.FRandRange(L.SwayMin.X, L.SwayMax.X),
                Rng.FRandRange(L.SwayMin.Y, L.SwayMax.Y), Rng.FRandRange(L.SwayMin.Z, L.SwayMax.Z));
            P.SwayFrequency = Draw(L.Frequency);
            if (L.SpinPitchYaw.X > 0.f)
            {
                P.Rotation = FRotator(Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f));
                P.RotationRate = FRotator(Rng.FRandRange(-L.SpinPitchYaw.X, L.SpinPitchYaw.X),
                    Rng.FRandRange(-L.SpinPitchYaw.Y, L.SpinPitchYaw.Y), Rng.FRandRange(-L.SpinPitchYaw.X, L.SpinPitchYaw.X));
            }
            P.Scale = Draw(L.Scale) * MeshScale;
            Color = HexLinear(L.Colors[Rng.RandRange(0, L.Colors.Num() - 1)]);
            Color *= Draw(L.Brightness);
        }
        ParticleStates.Add(P);
        Colors.Append({Color.R, Color.G, Color.B});
    }
    if (Count > 0) Active->SetCustomData(0, Count - 1, Colors, false);
}

void AApexAmbientScenery::UpdateWeatherOverlay(float Dt, const FVector& CamLocation, const AApexCar& Car)
{
    if (!WeatherOverlay || (ActiveEffect != 0 && ActiveEffect != 4))
    {
        HideWeatherOverlay();
        return;
    }

    const int32 Model = Car.CurrentCarIndex();
    if (Model < 0 || Model >= int32(UE_ARRAY_COUNT(WeatherPoints))) return;
    if (Model != WeatherCarIndex)
    {
        ResetLandings();
        WeatherCarIndex = Model;
    }
    const bool bSnow = ActiveEffect == 4;
    const float Speed = Car.SpeedKmh();
    AdvanceLandings(Dt, Speed, bSnow);
    if (Landings.IsEmpty())
    {
        HideWeatherOverlay();
        return;
    }

    const FTransform& Body = Car.BodyTransform();
    const double Wind = FMath::SmoothStep(5.,115.,double(Speed));
    WeatherSoftVerts.Reset();
    WeatherSoftUVs.Reset();
    WeatherSoftColors.Reset();
    WeatherSoftIndices.Reset();
    WeatherLitVerts.Reset();
    WeatherLitNormals.Reset();
    WeatherLitUVs.Reset();
    WeatherLitColors.Reset();
    WeatherLitIndices.Reset();
    for (const FApexLanding& L : Landings)
    {
        const auto& Point = WeatherPoints[Model][L.Point];
        const FVector LocalUp(Point.NX,Point.NY,Point.NZ);
        const FVector Up = Body.TransformVectorNoScale(LocalUp).GetSafeNormal();
        const double Fall = FMath::Max(0.,1.-double(L.Age)/L.FallTime);
        const double Lift = FMath::Square(double(L.Lift));
        const double Sway = FMath::Sin(L.Spin+L.Age*6.);
        const double Air = FMath::Max(Fall,Lift);
        const FVector Contact = Body.TransformPosition(Point.Position()) + Up * .16;
        const FVector Offset = FVector((15.+Wind*75.)*Fall - (26.+Wind*66.)*Lift,
            (11.*Sway + L.Spin*5.)*Air, 76.*Fall + 46.*Lift);
        const FVector Center = Contact + Body.TransformVectorNoScale(Offset);
        const double Fade = FMath::SmoothStep(24.,54.,FVector::Dist(Center,CamLocation))
            * (1. - FMath::SmoothStep(.74,1.,Air));
        if (Fade < .02) continue;
        const double Angle = L.Spin + 3.4*Fall + L.Spin*Lift;
        const FVector Fwd = (FVector::VectorPlaneProject(Body.GetUnitAxis(EAxis::X),Up).GetSafeNormal()
            .RotateAngleAxis(FMath::RadiansToDegrees(Angle),Up) + Up * (.85*Sway*Air)).GetSafeNormal();
        const FVector Side = FVector::CrossProduct(Up,Fwd).GetSafeNormal();
        const FVector Normal = FVector::CrossProduct(Fwd,Side);
        const double Size = L.Size * Fade;
        if (bSnow)
        {
            // A small flake settles, then breaks into loose grains as air lifts it.
            for (int32 Grain = 0; Grain < 3; ++Grain)
            {
                const uint32 Seed = L.Seed + 19u*Grain;
                const double Radius = Size * (Grain ? .32 : .69);
                const FVector Jitter = Fwd * (ApexFX::Hash01(Seed)-.5) + Side * (ApexFX::Hash01(Seed+2)-.5);
                const FVector Pos = Center + Jitter * (Size * (1.5 + 4.*Lift));
                ApexFX::AppendSnowClump(WeatherLitVerts, WeatherLitNormals, WeatherLitUVs,
                    WeatherLitColors, WeatherLitIndices, Pos,Fwd,Side,Normal,Radius,Radius*.85,Radius*.35,Seed);
            }
        }
        else
        {
            const float Tint = ApexFX::Hash01(L.Seed);
            ApexFX::AppendCurledPetal(WeatherLitVerts, WeatherLitNormals, WeatherLitUVs,
                WeatherLitColors, WeatherLitIndices, Center,Fwd,Side,Normal,Size,Size*.74,Size*.18,
                FLinearColor(.58f,.13f,.25f),FLinearColor(.88f,.42f+.19f*Tint,.60f+.13f*Tint),
                FLinearColor(.98f,.74f,.82f));
        }
        if (Air < .05)
        {
            const FVector C = Contact - Up*.06;
            const FVector A = Fwd*(Size*.77), B = Side*(Size*.65);
            const FColor Shade(8,4,6,uint8(92.*(1.-20.*Air)));
            ApexFX::AppendSoftQuad(WeatherSoftVerts, WeatherSoftUVs, WeatherSoftColors, WeatherSoftIndices,
                C-A-B,C+A-B,C+A+B,C-A+B,{0.,0.},{1.,0.},{1.,1.},{0.,1.},Shade,Shade,Shade,Shade);
        }
    }
    if (WeatherLitIndices.IsEmpty())
    {
        HideWeatherOverlay();
        return;
    }
    // Keep the render proxy while patches move over the same triangulation.
    auto Upload = [this](int32 Section, const TArray<FVector>& Verts, const TArray<int32>& Indices,
                         const TArray<FVector>& Normals, const TArray<FVector2D>& UVs, const TArray<FColor>& Colors)
    {
        const FProcMeshSection* Old = WeatherOverlay->GetProcMeshSection(Section);
        if (Indices.IsEmpty())
        {
            if (Old && Old->bSectionVisible) WeatherOverlay->SetMeshSectionVisible(Section, false);
            return;
        }
        if (Old && Old->ProcVertexBuffer.Num() == Verts.Num() && Old->ProcIndexBuffer.Num() == Indices.Num()
            && FMemory::Memcmp(Old->ProcIndexBuffer.GetData(), Indices.GetData(), Indices.Num() * sizeof(int32)) == 0)
        {
            WeatherOverlay->UpdateMeshSection(Section, Verts, Normals, UVs, Colors, {});
            if (!Old->bSectionVisible) WeatherOverlay->SetMeshSectionVisible(Section, true);
        }
        else WeatherOverlay->CreateMeshSection(Section, Verts, Indices, Normals, UVs, Colors, {}, false);
    };
    Upload(WeatherSoftSection, WeatherSoftVerts, WeatherSoftIndices, {}, WeatherSoftUVs, WeatherSoftColors);
    Upload(WeatherLitSection, WeatherLitVerts, WeatherLitIndices, WeatherLitNormals, WeatherLitUVs, WeatherLitColors);

    if (!WeatherOverlay->IsVisible()) WeatherOverlay->SetVisibility(true);
}

void AApexAmbientScenery::UpdateParticles(float Dt, const FVector& BoxCenter, const FVector& CamLocation, const AApexCar* Car)
{
    if (ActiveEffect < 0 || ParticleStates.Num() == 0) return;
    UInstancedStaticMeshComponent* Comp = ComponentForEffect(ActiveEffect);
    if (!Comp) return;

    double Follow = 0.10;
    if (ActiveEffect == 0) Follow = .82;
    else if (ActiveEffect == 1) Follow = 0.04;
    else if (ActiveEffect == 2) Follow = 0.12;
    else if (ActiveEffect == 3) Follow = 0.16;
    else if (ActiveEffect == 4) Follow = 0.56;

    FVector CarForward = Car ? Car->GetActorForwardVector() : FVector::ForwardVector;
    CarForward.Z = 0.0;
    if (!CarForward.Normalize()) CarForward = FVector::ForwardVector;
    const double CarSpeedCm = Car ? (double(Car->SpeedKmh()) / 3.6 * 100.0) : 0.0;
    const FVector RelativeWind = -CarForward * (CarSpeedCm * Follow);

    const bool bSpins = ActiveEffect == 0 || ActiveEffect == 2 || ActiveEffect == 4;
    const bool bShowWeather = Car && !Car->IsFallback() && (ActiveEffect == 0 || ActiveEffect == 4);
    if (bShowWeather)
    {
        UpdateWeatherOverlay(Dt, CamLocation, *Car);
    }
    else
    {
        HideWeatherOverlay();
    }

    for (int32 I = 0; I < ParticleStates.Num(); ++I)
    {
        FApexAmbientParticle& P = ParticleStates[I];
        const FVector SwayVel(
            FMath::Cos(ElapsedTime * 1.1f * P.SwayFrequency + P.Phase) * P.SwayAmplitude.X,
            FMath::Sin(ElapsedTime * 0.9f * P.SwayFrequency + P.Phase * 1.3f) * P.SwayAmplitude.Y,
            FMath::Sin(ElapsedTime * 1.7f * P.SwayFrequency + P.Phase * 0.7f) * P.SwayAmplitude.Z);
        if (Dt > 0.f)
        {
            P.Offset += (P.Velocity + RelativeWind + SwayVel) * double(Dt);
            P.Offset.X = WrapRange(P.Offset.X, AmbientMin.X, AmbientMax.X);
            P.Offset.Y = WrapRange(P.Offset.Y, AmbientMin.Y, AmbientMax.Y);
            P.Offset.Z = WrapRange(P.Offset.Z, AmbientMin.Z, AmbientMax.Z);
        }
        if (bSpins && Dt > 0.f)
        {
            P.Rotation.Pitch = WrapAngle(P.Rotation.Pitch + P.RotationRate.Pitch * Dt);
            P.Rotation.Yaw = WrapAngle(P.Rotation.Yaw + P.RotationRate.Yaw * Dt);
            P.Rotation.Roll = WrapAngle(P.Rotation.Roll + P.RotationRate.Roll * Dt);
        }
        const FVector WorldPos = BoxCenter + P.Offset;
        const float NearFade = FMath::SmoothStep(AmbientNearFadeStartCm, AmbientNearFadeEndCm,
            float(FVector::Dist(WorldPos, CamLocation)));

        float Scale = P.Scale * NearFade;
        if (ActiveEffect == 0 || ActiveEffect == 4)
        {
            const double Edge = FMath::Min3(
                FMath::Min(P.Offset.X - AmbientMin.X, AmbientMax.X - P.Offset.X),
                AmbientMax.Y - FMath::Abs(P.Offset.Y),
                FMath::Min(P.Offset.Z - AmbientMin.Z, AmbientMax.Z - P.Offset.Z));
            Scale *= FMath::SmoothStep(0.f, 145.f, float(Edge));
        }
        ParticleTransforms[I] = FTransform(bSpins ? P.Rotation.Quaternion() : FQuat::Identity,
            WorldPos, FVector(Scale));
    }
    Comp->BatchUpdateInstancesTransforms(0, ParticleTransforms, false, true, true);
}

void AApexAmbientScenery::UpdateBalloons(double FocusS)
{
    const double CycleStart = FMath::FloorToDouble(FocusS / ApexPath::CycleLengthCm) * ApexPath::CycleLengthCm;
    UInstancedStaticMeshComponent* Groups[] = {BalloonsWarm.Get(), BalloonsCool.Get()};
    for (int32 Group = 0; Group < UE_ARRAY_COUNT(Balloons); ++Group)
    {
        FTransform Transforms[UE_ARRAY_COUNT(Balloons[0])];
        for (int32 I = 0; I < UE_ARRAY_COUNT(Transforms); ++I)
        {
            const FBalloon& Slot = Balloons[Group][I];
            double S = CycleStart + Slot.Zone * ApexPath::ZoneLengthCm + Slot.LocalX;
            if (S < FocusS - 120000.0) S += ApexPath::CycleLengthCm;
            const float Phase = float(Slot.Phase);
            const double SwayX = FMath::Sin(ElapsedTime * 0.07f + Phase) * 420.0;
            const double SwayY = FMath::Sin(ElapsedTime * 0.09f + Phase * 1.7f) * 260.0;
            const double Bob = FMath::Sin(ElapsedTime * 0.18f + Phase * 2.1f) * 150.0;
            FVector Location = ApexPath::PointAt(S + SwayX, Slot.Lateral + SwayY);
            Location.Z += Slot.Altitude + Bob;
            const float Yaw = float(Slot.YawPhase + double(ElapsedTime) * 2.0);
            Transforms[I] = FTransform(FRotator(0.0, Yaw, 0.0), Location, FVector(Slot.Scale));
        }
        Groups[Group]->BatchUpdateInstancesTransforms(0, MakeConstArrayView(Transforms), false, true, true);
    }
}

void AApexAmbientScenery::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bReady) return;
    UWorld* World = GetWorld();
    if (!World || World->IsPaused()) return;

    AApexCar* Car = ResolveCar();
    FVector CamLoc = FVector::ZeroVector;
    FRotator CamRot = FRotator::ZeroRotator;
    APlayerController* PC = World->GetFirstPlayerController();
    if (PC && PC->PlayerCameraManager)
    {
        CamLoc = PC->PlayerCameraManager->GetCameraLocation();
        CamRot = PC->PlayerCameraManager->GetCameraRotation();
    }
    else
    {
        if (!Car) return;
        CamLoc = Car->GetActorLocation() + FVector(0.0, 0.0, 150.0);
        CamRot = Car->GetActorRotation();
    }

    const double FocusX = Car ? Car->RoadStation() : 0.;
    const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.05f);
    ElapsedTime += Dt;

    FVector Forward = CamRot.Vector();
    Forward.Z = 0.0;
    if (!Forward.Normalize()) Forward = FVector::ForwardVector;
    const FVector BoxCenter = CamLoc + Forward * 500.0;

    const auto* Driver = Cast<AApexPlayerController>(PC);
    if (!Driver || Driver->GetPlayState() != EApexPlayState::Driving)
    {
        if (ActiveEffect != INDEX_NONE)
        {
            if (auto* Active = ComponentForEffect(ActiveEffect)) Active->SetVisibility(false);
            ActiveEffect = INDEX_NONE;
            ResetLandings();
        }
        UpdateBalloons(FocusX);
        return;
    }

    const int32 Desired = ResolveEffect(Car, FocusX);
    if (Desired != ActiveEffect || ParticleStates.Num() == 0)
    {
        ActivateEffect(Desired);
    }
    UpdateParticles(Dt, BoxCenter, CamLoc, Car);
    UpdateBalloons(FocusX);
}
