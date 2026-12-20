#include "ApexMotorSound.h"

bool UApexMotorSound::Init(int32& SampleRate)
{
    Rate=SampleRate;
    NumChannels=1;
    return true;
}

void UApexMotorSound::Drive(const FApexSoundFrame& Frame, bool bShift)
{
    // Update the synthesis state between audio blocks, including one-shot shift events.
    SynthCommand([this,Frame,bShift]{Target=Frame; if(bShift) Pop=1.f;});
}

int32 UApexMotorSound::OnGenerateAudio(float* Output,int32 Count)
{
    const float DesiredHz=Target.Rpm*Target.Cylinders/120.f;
    const float Smooth=1.f-FMath::Exp(-1.f/(.024f*Rate));
    const float Cutoff=1.f-FMath::Exp(-2.f*PI*(650.f+Target.Load*2300.f+DesiredHz)/Rate);
    const float WindFilter=1.f-FMath::Exp(-2.f*PI*(180.f+750.f*Target.Wind)/Rate);
    const float PopDecay=FMath::Exp(-1.f/(.032f*Rate));
    const float RubResponse=1.f-FMath::Exp(-1.f/(Rate*(Target.DriftRub>RubLevel?.070f:.125f)));
    const float TreadBass=1.f-FMath::Exp(-2.f*PI*740.f/Rate);
    const float TreadTreble=1.f-FMath::Exp(-2.f*PI*2800.f/Rate);
    for(int32 I=0;I<Count;++I)
    {
        Frequency+=(DesiredHz-Frequency)*Smooth;
        Level+=(.18f+.24f*Target.Load-Level)*Smooth;
        Phase=FMath::Fmod(Phase+Frequency/Rate,4.f);
        const float A=2.f*PI*Phase;
        NoiseState=1664525u*NoiseState+1013904223u;
        const float Noise=float(NoiseState>>8)*(2.f/16777215.f)-1.f;
        NoiseLow+=(Noise-NoiseLow)*.18f;
        WindLow+=(Noise-WindLow)*WindFilter;
        const float Pulse=.48f*FMath::Sin(A)+.26f*FMath::Sin(A*.5f)+
            .16f*FMath::Sin(A*2.f)+(.05f+.12f*Target.Load)*FMath::Sin(A*3.f);
        const float Rasp=Pulse*(1.f+.12f*FMath::Sin(A*.25f))+.065f*Target.Load*NoiseLow;
        ExhaustLow+=(Rasp-ExhaustLow)*Cutoff;
        TirePhase=FMath::Fmod(TirePhase+(650.f+260.f*Target.Slip+45.f*NoiseLow)/Rate,1.f);
        float Tires=Target.Slip*(.08f*FMath::Sin(2*PI*TirePhase)+.18f*(Noise-WindLow));
        RubLevel+=(Target.DriftRub-RubLevel)*RubResponse;
        if(RubLevel>.0001f)
        {
            TreadLow+=(Noise-TreadLow)*TreadBass;
            TreadHigh+=(Noise-TreadHigh)*TreadTreble;
            RubPitch=965.f+365.f*RubLevel+55.f*Target.Wind;
            RubPhase=FMath::Fmod(RubPhase+(RubPitch+60.f*TreadLow)/Rate,1.f);
            const float Wave=2.f*PI*RubPhase;
            const float Squeal=(.105f+.09f*TreadLow)*FMath::Sin(Wave)+.026f*FMath::Sin(2.f*Wave);
            const float Scuff=.55f*(TreadHigh-TreadLow);
            Tires=FMath::Lerp(Tires,RubLevel*(Squeal+Scuff),FMath::Min(1.f,5.f*RubLevel));
        }
        const float Air=Target.Wind*.20f*WindLow+Target.Boost*(.11f*(Noise-NoiseLow)+.045f*FMath::Sin(A*1.5f));
        const float Gravel=Target.Gravel*.44f*WindLow*(.6f+.4f*FMath::Sin(A*.25f));
        const float Backfire=Pop*(.40f*NoiseLow+.19f*FMath::Sin(A*.5f));
        Pop*=PopDecay;
        CurrentMix.Motor+=(Target.Mix.Motor-CurrentMix.Motor)*Smooth;
        CurrentMix.Tires+=(Target.Mix.Tires-CurrentMix.Tires)*Smooth;
        CurrentMix.Wind+=(Target.Mix.Wind-CurrentMix.Wind)*Smooth;
        CurrentMix.Road+=(Target.Mix.Road-CurrentMix.Road)*Smooth;
        Output[I]=FMath::Clamp(CurrentMix.Motor*(Level*ExhaustLow+Backfire)+CurrentMix.Wind*Air+
            CurrentMix.Tires*Tires+CurrentMix.Road*Gravel,-.94f,.94f);
    }
    return Count;
}
