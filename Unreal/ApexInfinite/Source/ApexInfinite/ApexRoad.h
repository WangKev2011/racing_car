#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ApexGrassPress.h"
#include "ApexRoad.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UDirectionalLightComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UExponentialHeightFogComponent;
class UStaticMeshComponent;
class UPostProcessComponent;
class UVolumetricCloudComponent;

USTRUCT()
struct FApexRoadTile
{
    GENERATED_BODY()
    int32 Index=MIN_int32;
    TArray<double> StationRows;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Ground;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Props;
};

USTRUCT()
struct FApexTerrainGridTile
{
    GENERATED_BODY()
    int32 TileX=MIN_int32, TileY=MIN_int32;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
};

UCLASS()
class APEXINFINITE_API AApexRoad : public AActor
{
    GENERATED_BODY()
public:
    AApexRoad();
    static constexpr int32 RetainingSection = 7;
    virtual void BeginPlay() override;
    /** Arc-length road API (S = station in cm, Lat = signed lateral offset in cm, +right). */
    static FVector RoadPointAt(double S, double Lat = 0.0);
    static double StationAt(FVector World, double HintS);
    /** Nearest road branch station within the local road search radius, falling back to branch-safe StationAt off-road. */
    static double NearestStation(FVector World, double HintS);
    static double HeadingAt(double S);
    static double CurvatureAt(double S);
    static double GroundAt(double S, double Lat, int32 InSeason);
    double WheelGroundZ(const FVector& Point, double StationHint) const;
    /** Actual rendered guardrail beam segments near station S (world endpoints). */
    void GetRailSegments(double S, TArray<TPair<FVector, FVector>>& Out) const;
    /** Legacy X-parameterized wrappers kept for migration compatibility. */
    static double CenterY(double X);
    static double Elevation(double X);
    static double CenterYDerivative(double X);
    static double CenterYCurvature(double X);
    static double GroundZ(double X,double Y,int32 Season);
    void Stream(double S);
    FApexGrassPress GrassPress;
    void ConfigureLighting(int32 Quality, bool bShadows, bool bRayLighting);
    /** Re-applies all lighting preferences and forces the seasonal atmosphere to rebuild. */
    void RefreshLighting(bool bForce = true);
    /** World transforms of currently streamed chapel landmark instances and their mesh (used by tests). */
    void GetChapelInstances(TArray<FTransform>& OutTransforms, const UStaticMesh*& OutMesh) const;
    /** World transforms of streamed landmark instances for a component/asset name (e.g. "LmTorii" or "SM_ApexOasis"). */
    void GetLandmarkInstances(const FString& AssetName, TArray<FTransform>& OutTransforms) const;
    int32 GetLandmarkInstanceCount() const { return LandmarkInstanceCount; }
    // Climate at the driver only. Mesh generation always samples its own station.
    int32 Season = 2;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> SnowPeaks;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> PassDetails;
private:
    void RebuildWorld(int32 NewCell);
    void UpdateAtmosphere(double FocusX);
    void ApplyLightingSettings();
    void InitializeLandmarks();

    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Surface;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Water;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Chapels;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> LandmarkComponents;
    int32 LandmarkInstanceCount = 0;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> PropTemplates;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Horizon;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HorizonMaterial;
    UPROPERTY() TArray<FApexRoadTile> Tiles;
    UPROPERTY() TArray<FApexTerrainGridTile> TerrainTiles;

    UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> Moon;
    UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Atmosphere;
    UPROPERTY() TObjectPtr<USkyLightComponent> SkyLightComp;
    UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
    UPROPERTY() TObjectPtr<UPostProcessComponent> PostProcess;
    UPROPERTY() TObjectPtr<UVolumetricCloudComponent> Cloud;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;

    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> TerrainMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> AsphaltMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PaintMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RoadDetailMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WaterMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PropMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RockMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RailMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SignMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StemMaterial;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> PropSeasonMIDs;

    int32 AtmosSeason = -1, AtmosZoneA = -1, AtmosZoneB = -1;
    double AtmosBlend = 0.0;
    int32 Cell = MIN_int32;
    double LastFocusS = 0.0;
    bool bStarted = false;
    mutable double RailCacheHint = -1e30;
    mutable double RailCacheStart = 0.0;
    mutable double RailCacheEnd = 0.0;
    mutable TArray<TPair<FVector, FVector>> RailCache;
    int32 TerrainGridFocusX = MIN_int32;
    int32 TerrainGridFocusY = MIN_int32;
};
