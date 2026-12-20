#include "ApexAmbientScenery.h"
#include "ApexSeasons.h"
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
#include "ApexRoad.h"

namespace
{
constexpr double AmbientZoneCm = 100000.0; // 1 km
constexpr double AmbientCycleCm = 900000.0; // 9 km route cycle
constexpr int32 PetalCount = 100;
constexpr int32 MoteCount = 120;
constexpr int32 LeafCount = 85;
constexpr int32 DustCount = 90;

const FVector AmbientMin(-2200.0, -1600.0, -240.0);
const FVector AmbientMax(1800.0, 1600.0, 620.0);

const uint32 PetalColors[] = {0xff9cc8, 0xffdcea, 0xfff3f8, 0xffb7d5, 0xffc9e0};
const uint32 MoteColors[] = {0xfff0a0, 0xffd860, 0xfff6c8, 0xffe6b0};
const uint32 LeafColors[] = {0xff8428, 0xe0401f, 0xffb83f, 0xd9371f, 0xc86a2a};
const uint32 DustColors[] = {0xeec78a, 0xdfa860, 0xf2d6a5, 0xd8b07a};

FLinearColor HexLinear(uint32 H)
{
    return FLinearColor::FromSRGBColor(FColor(uint8((H >> 16) & 255), uint8((H >> 8) & 255), uint8(H & 255), 255));
}

double WrapRange(double Value, double Min, double Max)
{
    const double Span = Max - Min;
    double V = FMath::Fmod(Value - Min, Span);
    if (V < 0.0) V += Span;
    return V + Min;
}

float WrapAngle(float Angle)
{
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
        C->ClearInstances();
        const FTransform Zero(FRotator::ZeroRotator, FVector::ZeroVector, FVector(1.0, 1.0, 1.0));
        for (int32 i = 0; i < Count; ++i) C->AddInstance(Zero, false);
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
    UMaterialInstanceDynamic* WarmBandA = MakeTint(0xf1ead8);
    UMaterialInstanceDynamic* WarmBandB = MakeTint(0xbf4a32);
    UMaterialInstanceDynamic* WarmBasket = MakeTint(0x4a3525);
    UMaterialInstanceDynamic* CoolBandA = MakeTint(0xe9f1ea);
    UMaterialInstanceDynamic* CoolBandB = MakeTint(0x2f6f9f);
    UMaterialInstanceDynamic* CoolBasket = MakeTint(0x44382e);

    UStaticMesh* BalloonMesh = LoadMesh(TEXT("/Game/World/Blender/SM_ApexBalloon.SM_ApexBalloon"), TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto SetupBalloon = [&](UInstancedStaticMeshComponent* C, UMaterialInstanceDynamic* A, UMaterialInstanceDynamic* B, UMaterialInstanceDynamic* Basket)
    {
        if (!C) return;
        if (BalloonMesh) C->SetStaticMesh(BalloonMesh);
        if (A) C->SetMaterial(0, A);
        const int32 Slots = C->GetNumMaterials();
        if (B && Slots > 1) C->SetMaterial(1, B);
        if (Basket && Slots > 2) C->SetMaterial(2, Basket);
        C->ClearInstances();
        const FTransform Zero(FRotator::ZeroRotator, FVector::ZeroVector, FVector(1.0, 1.0, 1.0));
        for (int32 i = 0; i < 3; ++i) C->AddInstance(Zero, false);
        C->SetVisibility(true);
    };
    SetupBalloon(BalloonsWarm, WarmBandA, WarmBandB, WarmBasket);
    SetupBalloon(BalloonsCool, CoolBandA, CoolBandB, CoolBasket);

    BalloonSlots.Reset();
    auto AddBalloon = [&](int32 Component, int32 Instance, int32 Zone, double LocalX, double Lateral, double Altitude, double Scale, double Phase, double YawPhase)
    {
        FApexAmbientBalloonSlot S;
        S.Component = Component;
        S.Instance = Instance;
        S.Zone = Zone;
        S.LocalX = LocalX;
        S.Lateral = Lateral;
        S.Altitude = Altitude;
        S.Scale = Scale;
        S.Phase = Phase;
        S.YawPhase = YawPhase;
        BalloonSlots.Add(S);
    };
    // Three balloons over each desert zone (zones 5 and 8 of the 9 km route).
    AddBalloon(0, 0, 5, 30000.0, -42000.0, 26000.0, 5.2, 0.7, 25.0);
    AddBalloon(0, 1, 5, 72000.0, 52000.0, 32000.0, 4.3, 2.1, 140.0);
    AddBalloon(0, 2, 8, 42000.0, -56000.0, 29000.0, 5.8, 4.3, 250.0);
    AddBalloon(1, 0, 5, 52000.0, 62000.0, 36000.0, 4.6, 1.4, 75.0);
    AddBalloon(1, 1, 8, 26000.0, 48000.0, 31000.0, 5.4, 3.2, 190.0);
    AddBalloon(1, 2, 8, 74000.0, -40000.0, 27000.0, 4.9, 5.1, 310.0);

    bReady = true;
}

AApexCar* AApexAmbientScenery::ResolveCar()
{
    if (AApexCar* Existing = Cast<AApexCar>(CachedPawn.Get())) return Existing;
    if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
    {
        if (AApexCar* Car = Cast<AApexCar>(Pawn))
        {
            CachedPawn = Car;
            return Car;
        }
    }
    return nullptr;
}

int32 AApexAmbientScenery::ResolveEffect(const AApexCar* Car, double FocusX) const
{
    const double SM = FocusX * 0.01;
    int32 Zone = FMath::FloorToInt(SM / 1000.0) % 9;
    if (Zone < 0) Zone += 9;
    if (Car && Car->CurrentSeason()==ApexSeasons::Winter) return 4;
    if (Zone == 5 || Zone == 8) return 3; // desert dust in the two desert zones
    if (!Car) return 0;
    return FMath::Clamp(Car->CurrentSeason(), 0, 2); // 0 petals, 1 motes, 2 leaves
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

void AApexAmbientScenery::ActivateEffect(int32 Effect, const FVector& BoxCenter)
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
    auto MakeColor = [&](const uint32* Colors, int32 ColorCount, float MinBright, float MaxBright) -> FLinearColor
    {
        FLinearColor C = HexLinear(Colors[Rng.RandRange(0, ColorCount - 1)]);
        const float B = Rng.FRandRange(MinBright, MaxBright);
        C.R *= B;
        C.G *= B;
        C.B *= B;
        C.A = 1.f;
        return C;
    };
    auto RandomOffset = [&]()
    {
        return FVector(
            Rng.FRandRange(float(AmbientMin.X), float(AmbientMax.X)),
            Rng.FRandRange(float(AmbientMin.Y), float(AmbientMax.Y)),
            Rng.FRandRange(float(AmbientMin.Z), float(AmbientMax.Z)));
    };

    int32 Count = 0;
    if (Effect == 0) Count = PetalCount;
    else if (Effect == 1 || Effect == 4) Count = MoteCount;
    else if (Effect == 2) Count = LeafCount;
    else Count = DustCount;
    ParticleStates.Reserve(Count);
    for (int32 i = 0; i < Count; ++i)
    {
        FApexAmbientParticle P;
        P.Offset = RandomOffset();
        P.Phase = Rng.FRandRange(0.f, 6.2831853f);
        if (Effect == 0) // spring petals
        {
            P.Velocity = FVector(Rng.FRandRange(-55.f, 55.f), Rng.FRandRange(-55.f, 55.f), Rng.FRandRange(-75.f, -32.f));
            P.SwayAmplitude = FVector(Rng.FRandRange(45.f, 110.f), Rng.FRandRange(35.f, 85.f), Rng.FRandRange(20.f, 55.f));
            P.SwayFrequency = Rng.FRandRange(0.7f, 1.4f);
            P.Rotation = FRotator(Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f));
            P.RotationRate = FRotator(Rng.FRandRange(-110.f, 110.f), Rng.FRandRange(-90.f, 90.f), Rng.FRandRange(-110.f, 110.f));
            P.Scale = Rng.FRandRange(0.70f, 1.25f) * PetalMeshScale;
            P.Color = MakeColor(PetalColors, UE_ARRAY_COUNT(PetalColors), 0.72f, 0.98f);
        }
        else if (Effect == 1) // summer motes
        {
            P.Velocity = FVector(Rng.FRandRange(-15.f, 25.f), Rng.FRandRange(-15.f, 25.f), Rng.FRandRange(-5.f, 18.f));
            P.SwayAmplitude = FVector(Rng.FRandRange(25.f, 60.f), Rng.FRandRange(20.f, 45.f), Rng.FRandRange(12.f, 28.f));
            P.SwayFrequency = Rng.FRandRange(0.5f, 1.1f);
            P.Rotation = FRotator::ZeroRotator;
            P.RotationRate = FRotator::ZeroRotator;
            P.Scale = Rng.FRandRange(0.018f, 0.044f);
            P.Color = MakeColor(MoteColors, UE_ARRAY_COUNT(MoteColors), 0.55f, 0.86f);
        }
        else if (Effect == 2) // autumn leaves
        {
            P.Velocity = FVector(Rng.FRandRange(-70.f, 70.f), Rng.FRandRange(-70.f, 70.f), Rng.FRandRange(-88.f, -42.f));
            P.SwayAmplitude = FVector(Rng.FRandRange(80.f, 150.f), Rng.FRandRange(50.f, 110.f), Rng.FRandRange(40.f, 80.f));
            P.SwayFrequency = Rng.FRandRange(0.55f, 1.2f);
            P.Rotation = FRotator(Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(0.f, 360.f));
            P.RotationRate = FRotator(Rng.FRandRange(-150.f, 150.f), Rng.FRandRange(-120.f, 120.f), Rng.FRandRange(-150.f, 150.f));
            P.Scale = Rng.FRandRange(0.65f, 1.15f) * LeafMeshScale;
            P.Color = MakeColor(LeafColors, UE_ARRAY_COUNT(LeafColors), 0.70f, 0.98f);
        }
        else if (Effect == 4)
        {
            P.Velocity = FVector(24.,-16.,Rng.FRandRange(-135.f,-75.f));
            P.SwayAmplitude = FVector(24.,36.,6.);
            P.SwayFrequency = Rng.FRandRange(.7f,1.6f);
            P.Scale = Rng.FRandRange(.015f,.031f);
            P.Color = HexLinear(0xe7f1f8);
        }
        else // desert dust
        {
            P.Velocity = FVector(Rng.FRandRange(-45.f, 45.f), Rng.FRandRange(-45.f, 45.f), Rng.FRandRange(-8.f, 12.f));
            P.SwayAmplitude = FVector(Rng.FRandRange(35.f, 75.f), Rng.FRandRange(25.f, 55.f), Rng.FRandRange(10.f, 25.f));
            P.SwayFrequency = Rng.FRandRange(0.4f, 0.9f);
            P.Rotation = FRotator::ZeroRotator;
            P.RotationRate = FRotator::ZeroRotator;
            P.Scale = Rng.FRandRange(0.025f, 0.058f);
            P.Color = MakeColor(DustColors, UE_ARRAY_COUNT(DustColors), 0.50f, 0.82f);
        }
        ParticleStates.Add(P);
        Active->SetCustomDataValue(i, 0, P.Color.R, false);
        Active->SetCustomDataValue(i, 1, P.Color.G, false);
        Active->SetCustomDataValue(i, 2, P.Color.B, false);
    }
    Active->MarkRenderStateDirty();
    UpdateParticles(0.f, BoxCenter, nullptr);
}

void AApexAmbientScenery::UpdateParticles(float Dt, const FVector& BoxCenter, const AApexCar* Car)
{
    if (ActiveEffect < 0 || ParticleStates.Num() == 0) return;
    UInstancedStaticMeshComponent* Comp = ComponentForEffect(ActiveEffect);
    if (!Comp) return;

    double Follow = 0.10;
    if (ActiveEffect == 1) Follow = 0.04;
    else if (ActiveEffect == 2) Follow = 0.12;
    else if (ActiveEffect == 3) Follow = 0.16;
    FVector CarForward = Car ? Car->GetActorForwardVector() : FVector::ForwardVector;
    CarForward.Z = 0.0;
    if (!CarForward.Normalize()) CarForward = FVector::ForwardVector;
    const double CarSpeedCm = Car ? (double(Car->SpeedKmh()) / 3.6 * 100.0) : 0.0;
    const FVector RelativeWind = -CarForward * (CarSpeedCm * Follow);

    TArray<FTransform> Transforms;
    Transforms.SetNumUninitialized(ParticleStates.Num());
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
            P.Rotation.Pitch = WrapAngle(P.Rotation.Pitch + P.RotationRate.Pitch * Dt);
            P.Rotation.Yaw = WrapAngle(P.Rotation.Yaw + P.RotationRate.Yaw * Dt);
            P.Rotation.Roll = WrapAngle(P.Rotation.Roll + P.RotationRate.Roll * Dt);
        }
        Transforms[i] = FTransform(P.Rotation, BoxCenter + P.Offset, FVector(P.Scale, P.Scale, P.Scale));
    }
    Comp->BatchUpdateInstancesTransforms(0, Transforms, false, true, true);
}

void AApexAmbientScenery::UpdateBalloons(float /*Dt*/, double FocusX)
{
    if (!BalloonsWarm || !BalloonsCool || BalloonSlots.Num() == 0) return;
    const int32 Cycle = FMath::FloorToInt(FocusX / AmbientCycleCm);
    TArray<FTransform> WarmT;
    TArray<FTransform> CoolT;
    WarmT.SetNum(3);
    CoolT.SetNum(3);
    for (const FApexAmbientBalloonSlot& Slot : BalloonSlots)
    {
        double X = double(Cycle) * AmbientCycleCm + double(Slot.Zone) * AmbientZoneCm + Slot.LocalX;
        while (X < FocusX - 120000.0) X += AmbientCycleCm;
        const double SwayX = FMath::Sin(ElapsedTime * 0.07f + float(Slot.Phase)) * 420.0;
        const double SwayY = FMath::Sin(ElapsedTime * 0.09f + float(Slot.Phase) * 1.7f) * 260.0;
        const double Bob = FMath::Sin(ElapsedTime * 0.18f + float(Slot.Phase) * 2.1f) * 150.0;
        const FVector Location=AApexRoad::RoadPointAt(X+SwayX,Slot.Lateral+SwayY)+FVector(0,0,Slot.Altitude+Bob);
        const double Yaw = Slot.YawPhase + double(ElapsedTime) * 2.0;
        const FTransform T(FRotator(0.0, float(Yaw), 0.0), Location, FVector(Slot.Scale, Slot.Scale, Slot.Scale));
        if (Slot.Component == 0)
        {
            if (WarmT.IsValidIndex(Slot.Instance)) WarmT[Slot.Instance] = T;
        }
        else
        {
            if (CoolT.IsValidIndex(Slot.Instance)) CoolT[Slot.Instance] = T;
        }
    }
    BalloonsWarm->BatchUpdateInstancesTransforms(0, WarmT, false, true, true);
    BalloonsCool->BatchUpdateInstancesTransforms(0, CoolT, false, true, true);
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
    bool bHasCam = false;
    if (APlayerController* PC = World->GetFirstPlayerController())
    {
        if (PC->PlayerCameraManager)
        {
            CamLoc = PC->PlayerCameraManager->GetCameraLocation();
            CamRot = PC->PlayerCameraManager->GetCameraRotation();
            bHasCam = true;
        }
    }
    if (!bHasCam)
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
        ActivateEffect(Desired, BoxCenter);
    }
    UpdateParticles(Dt, BoxCenter, Car);
    UpdateBalloons(Dt, FocusX);
}
