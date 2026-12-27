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

UCLASS(Config=GameUserSettings)
class UApexPreferences : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config) FApexMix Mix;
    UPROPERTY(Config) bool bMuted=false;
    UPROPERTY(Config) double FavoriteStationCm=-1.;
    UPROPERTY(Config) bool bSunShadows=true;
    // Both keys are saved explicitly. A legacy profile only has bRayReflections.
    UPROPERTY(Config) bool bRayReflections=true;
    UPROPERTY(Config) bool bRayLighting=true;
    UPROPERTY(Config) TMap<FName,FKey> KeyOverrides;

    static TConstArrayView<FApexBinding> Bindings();
    virtual void PostInitProperties() override;
    void LoadRayTracingPreference(const FConfigFile& Config);
    FKey KeyFor(FName Name) const;
    FString KeyLabel(FName Name) const;
    bool AssignKey(FName Name,FKey Key,FString& Error);
    void ApplyKeys(UPlayerInput* Input) const;
};
