#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "ApexMicroProps.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class AApexRoad;

/**
 * Group-A shrine micro-props placed around the existing 9 km loop torii
 * (station 1005.6 m) and hillside shrine (station 1112.0 m). Instances are
 * derived from the already-streamed LmTorii / LmShrine landmark transforms so
 * placement repeats every 9 km cycle without touching ApexRoad.cpp.
 *
 * Layout selection keeps the landmark's own built-in dressing:
 *  - placed: ShrineSign (torii approach), ShrineSteps / Chozuya / EmaRack (shrine)
 *  - staged in /Game/World/MicroProps/Meshes but intentionally not placed:
 *    StoneLantern, StoneLanternPair, Shimenawa, OfferingBox (already present on
 *    the torii/shrine landmark meshes; avoids duplicate lanterns/rope/box).
 */
UCLASS()
class APEXINFINITE_API AApexMicroProps : public AActor
{
    GENERATED_BODY()
public:
    AApexMicroProps();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    /** World transforms of placed instances for a prop key without the SM_Micro_ prefix (e.g. "ShrineSign"). */
    bool GetInstances(const FString& PropName, TArray<FTransform>& OutTransforms) const;
    bool IsPropStaged(const FString& PropName) const;
    int32 GetPlacedInstanceCount() const;
    FString GetPlacementSummary() const;
    /** Recompute immediately (automation tests call this after AApexRoad::Stream). */
    void RefreshNow();

private:
    UPROPERTY() TObjectPtr<USceneComponent> SceneRoot;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> PropComponents;
    UPROPERTY() TObjectPtr<UStaticMesh> UnusedMeshGuard;

    TWeakObjectPtr<AApexRoad> CachedRoad;
    TArray<FTransform> CachedTorii;
    TArray<FTransform> CachedShrine;
    bool bHasPlacement = false;
    bool bLoggedFirstPlacement = false;
    int32 CachedStaticCell = -1;
    int32 CachedSeason = -1;

    void InitializeProps();
    void UpdateInstances(bool bForce);
};

/** Spawns AApexMicroProps in every game world without editing ApexRoad / ApexGameMode. */
UCLASS()
class APEXINFINITE_API UApexMicroPropsSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
    UPROPERTY() TObjectPtr<AApexMicroProps> PropsActor;
};
