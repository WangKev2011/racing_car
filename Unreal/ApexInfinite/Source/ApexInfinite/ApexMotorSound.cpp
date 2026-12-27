#include "ApexMotorSound.h"
#include "Misc/ScopeLock.h"

bool UApexMotorSound::Init(int32& SampleRate)
{
    Rate=SampleRate;
    NumChannels=1;
    return true;
}

void UApexMotorSound::Drive(const FApexSoundFrame& Frame, bool bShift)
{
    FScopeLock Lock(&FrameLock);
    PendingFrame=Frame;
    bFramePending=true;
    bShiftPending|=bShift;
}

int32 UApexMotorSound::OnGenerateAudio(float* Output,int32 Count)
{
    // A busy writer can delay a control change by one block. Never stall the mixer.
    if(FrameLock.TryLock())
    {
        if(bFramePending) Target=PendingFrame;
        if(bShiftPending) Pop=1.f;
        bFramePending=bShiftPending=false;
        FrameLock.Unlock();
    }
    const float DesiredHz=Target.Rpm*Target.Cylinders/120.f;
    const float Smooth=1.f-FMath::Exp(-1.f/(.024f*Rate));
    const float Cutoff=1.f-FMath::Exp(-2.f*PI*(650.f+Target.Load*2300.f+DesiredHz)/Rate);
    const float WindFilter=1.f-FMath::Exp(-2.f*PI*(180.f+750.f*Target.Wind)/Rate);
    const float PopDecay=FMath::Exp(-1.f/(.032f*Rate));
    const float RubResponse=1.f-FMath::Exp(-1.f/(Rate*(Target.DriftRub>RubLevel?.070f:.125f)));
    const float TreadBodyRate=1.f-FMath::Exp(-2.f*PI*185.f/Rate);
    const float TreadBass=1.f-FMath::Exp(-2.f*PI*(590.f+270.f*Target.Wind)/Rate);
    const float TreadTreble=1.f-FMath::Exp(-2.f*PI*2320.f/Rate);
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
        float Fundamental,Cosine;
        FMath::SinCos(&Fundamental,&Cosine,A);
        const float Half=FMath::Sin(A*.5f), Quarter=FMath::Sin(A*.25f);
        const float Second=2.f*Fundamental*Cosine;
        const float Third=Fundamental*(3.f-4.f*Fundamental*Fundamental);
        // A locked axle unloads the drivetrain. Let the low exhaust pulses
        // come through instead of stacking the strongest firing harmonic
        // right on top of the rubber resonance.
        const float DriveTone=.48f*Fundamental+.26f*Half+.16f*Second+(.05f+.12f*Target.Load)*Third;
        const float Overrun=.12f*Fundamental+.21f*Half+.29f*Quarter+.18f*NoiseLow;
        const float Pulse=FMath::Lerp(DriveTone,Overrun,RubLevel);
        const float Rasp=Pulse*(1.f+.12f*Quarter)+.065f*Target.Load*NoiseLow;
        ExhaustLow+=(Rasp-ExhaustLow)*Cutoff;
        // Rubber against asphalt: a broadband contact patch plus a damped
        // noise-driven resonance. Its centre follows load, speed and tread
        // irregularities without locking to an oscillator or the engine.
        SlipLevel+=(Target.Slip-SlipLevel)*Smooth;
        RubLevel+=(Target.DriftRub-RubLevel)*RubResponse;
        TreadBody+=(Noise-TreadBody)*TreadBodyRate;
        TreadLow+=(Noise-TreadLow)*TreadBass;
        TreadHigh+=(Noise-TreadHigh)*TreadTreble;
        ScrubMotion+=(Noise-ScrubMotion)*(52.f/Rate);
        const float Center=675.f+325.f*RubLevel+225.f*Target.Wind+2700.f*ScrubMotion;
        const float Coeff=FMath::Clamp(2.f*PI*Center/Rate,.015f,.48f);
        ResonanceLow+=Coeff*ResonanceBand;
        ResonanceBand+=Coeff*(Noise-ResonanceLow-.24f*ResonanceBand);
        const float Texture=.52f*(TreadLow-TreadBody)+.24f*(TreadHigh-TreadLow);
        const float Tires=SlipLevel*.34f*Texture+RubLevel*(Texture+.27f*ResonanceBand)*
            FMath::Clamp(1.f+6.2f*ScrubMotion,.66f,1.33f);
        const float Air=Target.Wind*.20f*WindLow+Target.Boost*(.11f*(Noise-NoiseLow)+.045f*Half*(3.f-4.f*Half*Half));
        GravelLevel+=(Target.Gravel-GravelLevel)*Smooth;
        const float Gravel=GravelLevel*.44f*WindLow*(.6f+.4f*Quarter);
        const float Backfire=Pop*(.40f*NoiseLow+.19f*Half);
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
