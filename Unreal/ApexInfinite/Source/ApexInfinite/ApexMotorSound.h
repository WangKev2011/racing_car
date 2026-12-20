#pragma once
#include "Components/SynthComponent.h"
#include "ApexPreferences.h"
#include "ApexMotorSound.generated.h"

struct FApexSoundFrame
{
    float Rpm=900, Load=0, Wind=0, Slip=0, Boost=0, Gravel=0, DriftRub=0;
    int32 Cylinders=12;
    FApexMix Mix;
};

UCLASS()
class UApexMotorSound : public USynthComponent
{
    GENERATED_BODY()
public:
    void Drive(const FApexSoundFrame& Frame, bool bShift);
protected:
    virtual bool Init(int32& SampleRate) override;
    virtual int32 OnGenerateAudio(float* Output, int32 Count) override;
private:
    friend class FApexAudioTest;
    FApexSoundFrame Target;
    FApexMix CurrentMix;
    float Rate=48000, Frequency=45, Phase=0, NoiseLow=0, ExhaustLow=0, WindLow=0;
    float TirePhase=0, Pop=0, Level=0;
    float RubLevel=0, RubPhase=0, RubPitch=0, TreadLow=0, TreadHigh=0;
    uint32 NoiseState=731;
};
