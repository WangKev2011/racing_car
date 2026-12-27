#include "ApexPreferences.h"
#include "GameFramework/PlayerInput.h"
#include "Misc/ConfigCacheIni.h"

void UApexPreferences::PostInitProperties()
{
    Super::PostInitProperties();
    // Migrate alongside the initial config load. UE may later reset its cached
    // GameUserSettings file if an older profile lacks an engine version.
    if (HasAnyFlags(RF_ClassDefaultObject) && GConfig && !GGameUserSettingsIni.IsEmpty())
        if (const FConfigFile* Config=GConfig->FindConfigFile(GGameUserSettingsIni))
            LoadRayTracingPreference(*Config);
}

void UApexPreferences::LoadRayTracingPreference(const FConfigFile& Config)
{
    const FString Section=GetClass()->GetPathName();
    bRayReflections=true;
    const bool bHasReflections=Config.GetBool(*Section,TEXT("bRayReflections"),bRayReflections);
    // Only new profiles default to GI. Never infer GI from a legacy opt-in to reflections.
    if(!Config.GetBool(*Section,TEXT("bRayLighting"),bRayLighting))
        bRayLighting=!bHasReflections;
}

TConstArrayView<FApexBinding> UApexPreferences::Bindings()
{
    static const FApexBinding Keys[]={
        {"Throttle",TEXT("油门"),EKeys::W,true},{"Brake",TEXT("刹车 / 倒车"),EKeys::S,true},
        {"SteerLeft",TEXT("向左转"),EKeys::A,true},{"SteerRight",TEXT("向右转"),EKeys::D,true},
        {"Handbrake",TEXT("手刹"),EKeys::SpaceBar,true},{"Boost",TEXT("高速油门"),EKeys::LeftShift,true},
        {"Camera",TEXT("切换视角"),EKeys::C,false},{"NextCar",TEXT("切换车型"),EKeys::Tab,false},
        {"AutoDrive",TEXT("智能驾驶"),EKeys::F,false},{"ResetCar",TEXT("复位车辆"),EKeys::R,false},
        {"PilotMode",TEXT("切换智驾模式"),EKeys::G,false},{"ScenicView",TEXT("隐藏 / 显示界面"),EKeys::H,false},
        {"ToggleMute",TEXT("静音"),EKeys::M,false},{"PauseMenu",TEXT("暂停 / 继续"),EKeys::Escape,false}};
    return MakeArrayView(Keys);
}

FKey UApexPreferences::KeyFor(FName Name) const
{
    // Ignore overrides for commands retired in older profiles.
    for(const auto& Binding : Bindings())
    {
        if(Binding.Name!=Name) continue;
        if(const FKey* Key=KeyOverrides.Find(Name); Key && Key->IsValid()) return *Key;
        // A previous profile may already use a newly introduced default key.
        for(const auto& Other : Bindings())
            if(const FKey* Key=KeyOverrides.Find(Other.Name); Key && *Key==Binding.DefaultKey) return EKeys::Invalid;
        return Binding.DefaultKey;
    }
    return EKeys::Invalid;
}

FString UApexPreferences::KeyLabel(FName Name) const
{
    const auto Key=KeyFor(Name);
    if(!Key.IsValid()) return TEXT("未绑定");
    if(Key==EKeys::Escape) return TEXT("Esc");
    if(Key==EKeys::SpaceBar) return TEXT("Space");
    if(Key==EKeys::LeftShift) return TEXT("L Shift");
    return Key.GetDisplayName(false).ToString();
}

bool UApexPreferences::AssignKey(FName Name,FKey Key,FString& Error)
{
    if(!Bindings().ContainsByPredicate([Name](const FApexBinding& B){return B.Name==Name;}) ||
        !Key.IsValid() || Key.IsGamepadKey() || Key.IsMouseButton() ||
        Key.IsAnalog() || Key==EKeys::Enter || Key==EKeys::Tilde || Key==EKeys::F11 ||
        (Key==EKeys::Escape && Name!=TEXT("PauseMenu")))
    {
        Error=TEXT("这个键用于菜单或系统操作，请换一个键。");
        return false;
    }
    for(const auto& Binding : Bindings())
    {
        if(Binding.Name!=Name && KeyFor(Binding.Name)==Key)
        {
            Error=FString::Printf(TEXT("此键已用于「%s」，请换一个键。"),Binding.Label);
            return false;
        }
    }
    KeyOverrides.Add(Name,Key);
    return true;
}

void UApexPreferences::ApplyKeys(UPlayerInput* Input) const
{
    if(!Input) return;
    Input->FlushPressedKeys();
    Input->ForceRebuildingKeyMaps(true);
    const auto AxisDefaults=Input->AxisMappings;
    const auto ActionDefaults=Input->ActionMappings;
    // A claimed alternate (e.g. an arrow) must not fire two different commands.
    for(const auto& Binding : Bindings())
    {
        const FKey Desired=KeyFor(Binding.Name);
        for(const auto& Axis : AxisDefaults)
            if((Axis.AxisName==Binding.Name && Axis.Key==Binding.DefaultKey) || Axis.Key==Desired)
                Input->RemoveAxisMapping(Axis);
        for(const auto& Action : ActionDefaults)
            if((Action.ActionName==Binding.Name && Action.Key==Binding.DefaultKey) || Action.Key==Desired)
                Input->RemoveActionMapping(Action);
    }
    for(const auto& Binding : Bindings())
    {
        const FKey Desired=KeyFor(Binding.Name);
        if(!Desired.IsValid()) continue;
        if(Binding.bAxis) Input->AddAxisMapping(FInputAxisKeyMapping(Binding.Name,Desired,1.f));
        else Input->AddActionMapping(FInputActionKeyMapping(Binding.Name,Desired));
    }
    Input->ForceRebuildingKeyMaps(false);
}
