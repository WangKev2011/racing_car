#include "ApexAmbientScenery.h"
#include "ApexRegions.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ApexCar.h"
#include "ApexRoadPath.h"

namespace
{
constexpr int32 PetalCount = 148;
constexpr int32 MoteCount = 120;
constexpr int32 LeafCount = 85;
constexpr int32 DustCount = 90;

const FVector AmbientMin(-2200.0, -1600.0, -240.0);
const FVector AmbientMax(1800.0, 1600.0, 440.0);
// Particles drifting within this radius of the camera fade to nothing so a
// single close petal or leaf can never read as a giant screen-filling polygon.
constexpr float AmbientNearFadeStartCm = 230.0f;
constexpr float AmbientNearFadeEndCm = 440.0f;

const uint32 PetalColors[] = {0xff9cc8, 0xffdcea, 0xfff3f8, 0xffb7d5, 0xffc9e0};
const uint32 MoteColors[] = {0xfff0a0, 0xffd860, 0xfff6c8, 0xffe6b0};
const uint32 LeafColors[] = {0xff8428, 0xe0401f, 0xffb83f, 0xd9371f, 0xc86a2a};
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

// Petals, motes, leaves and dust. Winter uses a fixed tint and a different wind model.
struct FParticleLook
{
    FVector2f DriftXY, DriftZ;
    FVector3f SwayMin, SwayMax;
    FVector2f Frequency, SpinPitchYaw, Scale, Brightness;
    TConstArrayView<uint32> Colors;
};
const FParticleLook ParticleLooks[] = {
    {{-42,52}, {-71,-34}, {27,33,12}, {85,72,28}, {.8f,1.6f}, {110,90}, {.27f,.49f}, {.79f,.99f}, PetalColors},
    {{-15,25}, {-5,18}, {25,20,12}, {60,45,28}, {.5f,1.1f}, {0,0}, {.018f,.044f}, {.55f,.86f}, MoteColors},
    {{-70,70}, {-88,-42}, {80,50,40}, {150,110,80}, {.55f,1.2f}, {150,120}, {.55f,.95f}, {.70f,.98f}, LeafColors},
    {{-45,45}, {-8,12}, {35,25,10}, {75,55,25}, {.4f,.9f}, {0,0}, {.025f,.058f}, {.50f,.82f}, DustColors}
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
    // bTickEvenWhenPaused stays false so the scenery freezes with SetPause(true).

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("AmbientRoot"));

    Petals = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientPetals"));
    Leaves = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientLeaves"));
    Motes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientMotes"));
    Dust = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientDust"));
    BalloonsWarm = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientBalloonsWarm"));
    BalloonsCool = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AmbientBalloonsCool"));
    for (UInstancedStaticMeshComponent* C : {Petals.Get(), Leaves.Get(), Motes.Get(), Dust.Get(), BalloonsWarm.Get(), BalloonsCool.Get()})
    {
        C->SetupAttachment(RootComponent);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetMobility(EComponentMobility::Movable);
        C->SetCastShadow(false);
        C->SetVisibleInRayTracing(false);
    }
    BalloonsWarm->SetCullDistances(350000, 500000);
    BalloonsCool->SetCullDistances(350000, 500000);
}

void AApexAmbientScenery::BeginPlay()
{
    Super::BeginPlay();
    InitializeScenery();
}

void AApexAmbientScenery::InitializeScenery()
{
    UMaterialInterface* ParticleBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Ambient/Materials/M_ApexAmbientParticle.M_ApexAmbientParticle"));
    if (!ParticleBase) ParticleBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Materials/M_ApexProp.M_ApexProp"));
    if (ParticleBase) ParticleMaterial = UMaterialInstanceDynamic::Create(ParticleBase, this);

    UMaterialInterface* DustBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Ambient/Materials/M_ApexAmbientDust.M_ApexAmbientDust"));
    if (!DustBase) DustBase = ParticleBase;
    if (DustBase) DustMaterial = UMaterialInstanceDynamic::Create(DustBase, this);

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
    SetupParticle(Petals, PetalMesh, ParticleMaterial, PetalCount);
    SetupParticle(Leaves, LeafMesh, ParticleMaterial, LeafCount);
    SetupParticle(Motes, SphereMesh, ParticleMaterial, MoteCount);
    SetupParticle(Dust, SphereMesh, DustMaterial, DustCount);

    // Hot-air balloons use the existing tintable prop material with one dynamic
    // instance per colour slot (mesh slots: bandA, bandB, basket).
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
    switch(ApexRegions::Index(FocusX))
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
        case 4: return Motes; // reuse the small instanced spheres for winter snow
        case 2: return Leaves;
        case 3: return Dust;
        default: return nullptr;
    }
}

void AApexAmbientScenery::ActivateEffect(int32 Effect)
{
    UInstancedStaticMeshComponent* Active = ComponentForEffect(Effect);
    if (!Active) return;
    for (UInstancedStaticMeshComponent* C : {Petals.Get(), Leaves.Get(), Motes.Get(), Dust.Get()})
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
    ParticleStates.Reserve(Count);
    ParticleTransforms.SetNumUninitialized(Count, EAllowShrinking::No);
    TArray<float> Colors;
    Colors.Reserve(3 * Count);
    const float MeshScale = Effect == 0 ? PetalMeshScale : Effect == 2 ? LeafMeshScale : 1.f;
    for (int32 i = 0; i < Count; ++i)
    {
        FApexAmbientParticle P;
        P.Offset = RandomOffset();
        P.Phase = Rng.FRandRange(0.f, 6.2831853f);
        FLinearColor Color;
        if (Effect == 4)
        {
            P.Velocity = FVector(24.,-16.,Rng.FRandRange(-135.f,-75.f));
            P.SwayAmplitude = FVector(24.,36.,6.);
            P.SwayFrequency = Rng.FRandRange(.7f,1.6f);
            P.Scale = Rng.FRandRange(.015f,.031f);
            static const FLinearColor SnowColor = HexLinear(0xe7f1f8);
            Color = SnowColor;
        }
        else
        {
            const FParticleLook& L = ParticleLooks[Effect];
            P.Velocity = FVector(Draw(L.DriftXY), Draw(L.DriftXY), Draw(L.DriftZ));
            P.SwayAmplitude = FVector(Rng.FRandRange(L.SwayMin.X, L.SwayMax.X),
                Rng.FRandRange(L.SwayMin.Y, L.SwayMax.Y), Rng.FRandRange(L.SwayMin.Z, L.SwayMax.Z));
            P.SwayFrequency = Draw(L.Frequency);
            if (L.SpinPitchYaw.X > 0)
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
    FVector CarForward = Car ? Car->GetActorForwardVector() : FVector::ForwardVector;
    CarForward.Z = 0.0;
    if (!CarForward.Normalize()) CarForward = FVector::ForwardVector;
    const double CarSpeedCm = Car ? (double(Car->SpeedKmh()) / 3.6 * 100.0) : 0.0;
    const FVector RelativeWind = -CarForward * (CarSpeedCm * Follow);

    const bool bSpins = ActiveEffect == 0 || ActiveEffect == 2;
    for (int32 i = 0; i < ParticleStates.Num(); ++i)
    {
        FApexAmbientParticle& P = ParticleStates[i];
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
        // Petals pass the car with the trees. Taper them at the recycling
        // boundary rather than popping bright flecks into the windscreen.
        float Scale = P.Scale * NearFade;
        if (ActiveEffect == 0)
        {
            const double Edge = FMath::Min3(FMath::Min(P.Offset.X - AmbientMin.X, AmbientMax.X - P.Offset.X),
                AmbientMax.Y - FMath::Abs(P.Offset.Y), FMath::Min(P.Offset.Z - AmbientMin.Z, AmbientMax.Z - P.Offset.Z));
            Scale *= FMath::SmoothStep(0.f, 145.f, float(Edge));
        }
        ParticleTransforms[i] = FTransform(bSpins ? P.Rotation.Quaternion() : FQuat::Identity,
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

    const int32 Desired = ResolveEffect(Car, FocusX);
    if (Desired != ActiveEffect || ParticleStates.Num() == 0)
    {
        ActivateEffect(Desired);
    }
    UpdateParticles(Dt, BoxCenter, CamLoc, Car);
    UpdateBalloons(FocusX);
}
