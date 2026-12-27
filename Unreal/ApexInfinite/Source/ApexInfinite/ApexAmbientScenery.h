#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ApexAmbientScenery.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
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
};

struct FApexLanding
{
    int32 Point = 0;
    float Age = 0.f;
    float FallTime = 1.f;
    float HoldTime = 0.f;
    float WindThreshold = 0.f;
    float Lift = 0.f;
    float Size = 0.f;
    float Spin = 0.f;
    uint32 Seed = 0;
};

/**
 * Lightweight ambient scenery: season/zone-driven recycled particle fields
 * (spring petals, summer motes, autumn leaves, winter snow, desert dust),
 * sparse body snow/petal accumulation with airflow interaction, plus
 * distant hot-air balloons. Spawn one in GameMode::InitGame.
 */
UCLASS()
class APEXINFINITE_API AApexAmbientScenery : public AActor
{
    GENERATED_BODY()
public:
    AApexAmbientScenery();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
#if WITH_DEV_AUTOMATION_TESTS
    bool IsWeatherClear() const;
    int32 LandingCount() const { return Landings.Num(); }
    int32 OccupiedBands() const;
#endif

private:
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Petals;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Leaves;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SnowFlakes;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Motes;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Dust;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BalloonsWarm;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BalloonsCool;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> WeatherOverlay;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> ParticleMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LitFoliageMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DustMaterial;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BalloonMaterials;

    TArray<FApexAmbientParticle> ParticleStates;
    TArray<FTransform> ParticleTransforms;
    TArray<FApexLanding> Landings;
    float NextLanding = 0.f;
    int32 NextBand = 0;
    TArray<FVector> WeatherSoftVerts;
    TArray<FVector2D> WeatherSoftUVs;
    TArray<FColor> WeatherSoftColors;
    TArray<int32> WeatherSoftIndices;
    TArray<FVector> WeatherLitVerts;
    TArray<FVector> WeatherLitNormals;
    TArray<FVector2D> WeatherLitUVs;
    TArray<FColor> WeatherLitColors;
    TArray<int32> WeatherLitIndices;

    FRandomStream WeatherRandom{29671};
    int32 WeatherCarIndex = INDEX_NONE;
    TWeakObjectPtr<AApexCar> CachedCar;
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
    void ActivateEffect(int32 Effect);
    void ResetLandings();
    void AdvanceLandings(float Dt, float Kmh, bool bSnow);
    void HideWeatherOverlay();
    void UpdateWeatherOverlay(float Dt, const FVector& CamLocation, const AApexCar& Car);
    void UpdateParticles(float Dt, const FVector& BoxCenter, const FVector& CamLocation, const AApexCar* Car);
    void UpdateBalloons(double FocusS);
};
