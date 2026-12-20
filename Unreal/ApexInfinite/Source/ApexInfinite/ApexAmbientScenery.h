#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ApexAmbientScenery.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class AApexCar;

struct FApexAmbientParticle
{
    FVector Offset = FVector::ZeroVector;
    FVector Velocity = FVector::ZeroVector;
    FVector SwayAmplitude = FVector::ZeroVector;
    float SwayFrequency = 1.f;
    float Phase = 0.f;
    FRotator Rotation = FRotator::ZeroRotator;
    FRotator RotationRate = FRotator::ZeroRotator;
    float Scale = 1.f;
    FLinearColor Color = FLinearColor::White;
};

struct FApexAmbientBalloonSlot
{
    int32 Component = 0;
    int32 Instance = 0;
    int32 Zone = 5;
    double LocalX = 0.0;
    double Lateral = 0.0;
    double Altitude = 0.0;
    double Scale = 5.0;
    double Phase = 0.0;
    double YawPhase = 0.0;
};

/**
 * Lightweight ambient scenery: season/zone-driven recycled particle fields
 * (spring petals, summer motes, autumn leaves, desert dust) plus a few distant
 * hot-air balloons over the desert zones. Spawn one in GameMode::InitGame.
 * Uses default actor ticking so it pauses naturally with the game world.
 */
UCLASS()
class APEXINFINITE_API AApexAmbientScenery : public AActor
{
    GENERATED_BODY()
public:
    AApexAmbientScenery();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Petals;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Leaves;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Motes;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Dust;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BalloonsWarm;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BalloonsCool;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ParticleMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DustMaterial;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BalloonMaterials;

    TArray<FApexAmbientParticle> ParticleStates;
    TArray<FApexAmbientBalloonSlot> BalloonSlots;
    TWeakObjectPtr<AActor> CachedPawn;
    float ElapsedTime = 0.f;
    int32 ActiveEffect = -1;
    int32 ActivationSerial = 0;
    float PetalMeshScale = 1.f;
    float LeafMeshScale = 1.f;
    bool bReady = false;

    void InitializeScenery();
    AApexCar* ResolveCar();
    int32 ResolveEffect(const AApexCar* Car, double FocusX) const;
    UInstancedStaticMeshComponent* ComponentForEffect(int32 Effect) const;
    void ActivateEffect(int32 Effect, const FVector& BoxCenter);
    void UpdateParticles(float Dt, const FVector& BoxCenter, const AApexCar* Car);
    void UpdateBalloons(float Dt, double FocusX);
};
