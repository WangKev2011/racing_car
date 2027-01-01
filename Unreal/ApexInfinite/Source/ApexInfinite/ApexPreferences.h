#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "ApexPreferences.generated.h"

class UPlayerInput;
class FConfigFile;

USTRUCT()
struct FApexMix
{
    GENERATED_BODY()
    UPROPERTY() float Master=1.f;
    UPROPERTY() float Motor=1.f;
    UPROPERTY() float Tires=1.f;
    UPROPERTY() float Wind=1.f;
    UPROPERTY() float Road=1.f;
};

struct FApexBinding
{
    FName Name;
    const TCHAR* Label;
    FKey DefaultKey;
    bool bAxis;
};

// All artist-facing lighting controls. Saved to GameUserSettings.ini as one config struct.
// Defaults reproduce the optimised baseline: physical sky + volumetric clouds, legacy
// seasonal values kept as the baseline for sun/fog/post process, SSGI + SSR.
USTRUCT()
struct FApexLightingPreferences
{
    GENERATED_BODY()
    // Sky & sun
    UPROPERTY() int32 SkyMode = 0; // 0 physical sky + volumetric clouds, 1 physical sky + legacy HDRI
    UPROPERTY() bool bManualTime = true; // manual time of day: no time progression, no day/night cycle
    UPROPERTY() float TimeOfDay = 12.f; // hours 0..24, changed only by the manual slider
    UPROPERTY() bool bVolumetricClouds = true;
    UPROPERTY() float SunAzimuthOffset = 0.f;
    UPROPERTY() float SunElevationOffset = 0.f;
    UPROPERTY() float SunIntensityScale = 1.f;
    UPROPERTY() FLinearColor SunTint = FLinearColor(1.f, 1.f, 1.f, 1.f);
    UPROPERTY() float SunSourceAngle = 0.72f;
    UPROPERTY() float ContactShadowLength = 14.f;
    UPROPERTY() float ContactShadowIntensity = 0.45f;
    UPROPERTY() float SkyLightIntensityScale = 1.f;
    UPROPERTY() FLinearColor SkyLightTint = FLinearColor(1.f, 1.f, 1.f, 1.f);
    UPROPERTY() bool bSkyLightRealTimeCapture = true;
    // Sky atmosphere (absolute physical values; engine defaults for UE 5.9)
    UPROPERTY() float RayleighScatteringScale = 0.0331f;
    UPROPERTY() float RayleighExponentialDistribution = 8.f;
    UPROPERTY() float MieScatteringScale = 0.003996f;
    UPROPERTY() float MieAbsorptionScale = 0.000444f;
    UPROPERTY() float MieExponentialDistribution = 1.2f;
    UPROPERTY() float MieAnisotropy = 0.8f;
    UPROPERTY() float OtherAbsorptionScale = 0.001881f;
    UPROPERTY() float MultiScatteringFactor = 1.f;
    UPROPERTY() FLinearColor SkyLuminanceTint = FLinearColor(1.f, 1.f, 1.f, 1.f);
    UPROPERTY() float AerialPerspectiveViewDistanceScale = 1.f;
    UPROPERTY() float HeightFogContribution = 1.f;
    // Volumetric cloud material parameters
    UPROPERTY() float CloudCoverage = 0.40f; // 0..1 mapped to Cloud_GlobalCoverage -1..1
    UPROPERTY() float CloudDensity = 0.008f;
    UPROPERTY() float CloudWindSpeed = 0.5f;
    UPROPERTY() float CloudWindDirection = 45.f;
    UPROPERTY() FLinearColor CloudAlbedo = FLinearColor(0.98f, 0.98f, 0.98f, 1.f);
    UPROPERTY() float CloudLayerBottomAltitude = 5.f;
    UPROPERTY() float CloudLayerHeight = 10.f;
    UPROPERTY() float CloudShadowStrength = 0.f;
    UPROPERTY() float CloudScatterContribution = 0.6667f;
    UPROPERTY() float CloudPhaseBlend = 0.8f;
    UPROPERTY() float CloudDetailStrength = 0.8f;
    UPROPERTY() float CloudSampleScale = 1.f;
    // Height fog
    UPROPERTY() float FogDensityScale = 1.f;
    UPROPERTY() float FogHeightFalloffScale = 1.f;
    UPROPERTY() float FogStartDistanceScale = 1.f;
    UPROPERTY() float FogMaxOpacity = 0.84f;
    UPROPERTY() FLinearColor FogInscatteringTint = FLinearColor(1.f, 1.f, 1.f, 1.f);
    UPROPERTY() float DirectionalInscatteringExponent = 8.f;
    UPROPERTY() float DirectionalInscatteringStartDistance = 6000.f;
    UPROPERTY() bool bVolumetricFog = true;
    UPROPERTY() float VolumetricFogScatteringDistribution = 0.53f;
    UPROPERTY() float VolumetricFogExtinctionScale = 1.f;
    UPROPERTY() float VolumetricFogDistance = 15000.f;
    // Post process
    UPROPERTY() float ExposureBias = 0.f;
    UPROPERTY() float WhiteTempOffset = 0.f;
    UPROPERTY() float WhiteTintOffset = 0.f;
    UPROPERTY() float BloomIntensityScale = 1.f;
    UPROPERTY() float BloomThreshold = 1.1f;
    UPROPERTY() float SaturationScale = 1.f;
    UPROPERTY() float VignetteIntensity = 0.16f;
    UPROPERTY() float AmbientOcclusionIntensity = 0.78f;
    UPROPERTY() float AmbientOcclusionRadius = 62.f;
    UPROPERTY() float Sharpness = 0.30f;
    // Water material M_ApexWater
    UPROPERTY() FLinearColor WaterColor = FLinearColor(0.025f, 0.16f, 0.19f, 1.f);
    UPROPERTY() float WaterRoughness = 0.075f;
    UPROPERTY() float WaterSpecular = 0.58f;
    UPROPERTY() float WaveStrength = 1.f;
    UPROPERTY() float WaveScale = 1.f;
    UPROPERTY() float WaveSpeed = 1.f;
    UPROPERTY() float RippleStrength = 1.f;
    UPROPERTY() float RippleScale = 1.f;
    UPROPERTY() float WaterFresnelPower = 4.4f;
    UPROPERTY() float WaterIOR = 1.333f;
    UPROPERTY() float RefractionStrength = 1.f;
    UPROPERTY() float WaterOpacity = 0.9f;
    UPROPERTY() float DepthFadeDistance = 200.f;
    // Renderer
    UPROPERTY() int32 GiMethod = 1; // 0 off, 1 SSGI, 2 Lumen
    UPROPERTY() int32 GiQuality = 2; // 1..4
    UPROPERTY() int32 ReflectionMethod = 0; // 0 SSR, 1 Lumen, 2 off
    UPROPERTY() float SsrIntensity = 78.f;
    UPROPERTY() int32 SsrQuality = 2; // 1..4
    UPROPERTY() float SsrMaxRoughness = 0.43f;
    UPROPERTY() float ShadowDistance = 14500.f;
    UPROPERTY() int32 ShadowCascades = 2;
    void ResetDefaults() { *this = FApexLightingPreferences(); }
};

UCLASS(Config=GameUserSettings)
class UApexPreferences : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config) FApexMix Mix;
    UPROPERTY(Config) bool bMuted=false;
    UPROPERTY(Config) bool bSunShadows=true;
    // Both keys are saved explicitly. A legacy profile only has bRayReflections.
    UPROPERTY(Config) bool bRayReflections=false;
    UPROPERTY(Config) bool bRayLighting=false;
    UPROPERTY(Config) TMap<FName,FKey> KeyOverrides;
    UPROPERTY(Config) FApexLightingPreferences Lighting;
    void ResetLightingDefaults() { Lighting.ResetDefaults(); }

    static TConstArrayView<FApexBinding> Bindings();
    virtual void PostInitProperties() override;
    void LoadRayTracingPreference(const FConfigFile& Config);
    FKey KeyFor(FName Name) const;
    FString KeyLabel(FName Name) const;
    bool AssignKey(FName Name,FKey Key,FString& Error);
    void ApplyKeys(UPlayerInput* Input) const;
};
