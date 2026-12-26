#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ApexCar.h"
#include "ApexRoad.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexSkidpadTest,"ApexInfinite.Handling.Skidpad50m",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexSkidpadTest::RunTest(const FString&)
{
    UWorld* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.World() && Context.World()->IsGameWorld()) { World=Context.World(); break; }
    if(!TestNotNull(TEXT("Running game world"),World)) return false;
    AApexCar* Car=World->SpawnActor<AApexCar>();
    if(!TestNotNull(TEXT("Independent skidpad car"),Car)) return false;
    ON_SCOPE_EXIT { Car->Destroy(); };
    if(!TestNotNull(TEXT("Road surface"),Car->Road.Get())) return false;
    Car->SetDrivingEnabled(false);

    constexpr double H=1./90., RadiusCm=5000., Station=2000.;
    const FVector Anchor=AApexRoad::RoadPointAt(Station)+FVector(0,0,2);
    double LapSpeeds[2]{};
    for(int32 Side:{-1,1})
    {
        Car->SetLeft(Side<0);
        Car->SetRight(Side>0);
        auto StartAtSpeed=[&](double TargetKmh)
        {
            Car->ResetAtStation(Station);
            Car->Speed=TargetKmh/.036;
            Car->Velocity=Car->GetActorForwardVector().GetSafeNormal2D()*Car->Speed;
        };
        auto Advance=[&](double TargetKmh)
        {
            // Tile a patch of straight pavement by translation. Yaw, velocity, tire
            // state and every XY displacement come from the normal driving step.
            Car->SetActorLocation(Anchor);
            Car->StationCm=Station;
            Car->SetThrottle(FMath::Clamp(.35+TargetKmh-Car->SpeedKmh(),0.,1.));
            Car->Step(H);
            return Car->GetActorLocation()-Anchor;
        };
        // Find the full-lock speed at which the measured steady arc has a 50 m radius.
        double Low=60., High=210.;
        for(int32 Trial=0;Trial<10;++Trial)
        {
            const double Target=(Low+High)*.5;
            StartAtSpeed(Target);
            for(int32 I=0;I<135;++I) Advance(Target);
            const double StartYaw=Car->TravelYaw;
            double ArcCm=0.;
            for(int32 I=0;I<45;++I) ArcCm+=Advance(Target).Size2D();
            const double TurnRad=Side*FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(StartYaw,Car->TravelYaw));
            if(!TestTrue(TEXT("Full lock turns in the requested direction"),TurnRad>0.)) return false;
            if(ArcCm/TurnRad<RadiusCm) Low=Target;
            else High=Target;
        }

        const double Target=(Low+High)*.5;
        StartAtSpeed(Target);
        for(int32 I=0;I<180;++I) Advance(Target);
        const FVector Inward=FRotator(0,Car->TravelYaw+Side*90.,0).Vector();
        const FVector Center=Inward*RadiusCm;
        FVector Position=FVector::ZeroVector;
        double Angle=0., Seconds=0., Distance=0., LateralImpulse=0., WorstError=0.;
        for(int32 I=0;I<3600 && Angle<360.;++I)
        {
            const double PreviousYaw=Car->TravelYaw;
            const FVector Delta=Advance(Target);
            const double Turn=Side*FMath::FindDeltaAngleDegrees(PreviousYaw,Car->TravelYaw);
            if(Turn<=0.) { AddError(TEXT("Lost the full-lock turn during the timed lap")); return false; }
            const double Fraction=FMath::Min(1.,(360.-Angle)/Turn);
            Position+=Delta*Fraction;
            Angle+=Turn*Fraction;
            Seconds+=H*Fraction;
            Distance+=Delta.Size2D()*Fraction;
            LateralImpulse+=Delta.Size2D()/H*FMath::DegreesToRadians(Turn*Fraction);
            WorstError=FMath::Max(WorstError,FMath::Abs(FVector::Dist2D(Position,Center)-RadiusCm));
        }
        const double Kmh=.036*Distance/Seconds, G=LateralImpulse/(980.665*Seconds);
        LapSpeeds[(Side+1)/2]=Kmh;
        AddInfo(FString::Printf(TEXT("50 m radius, %s full-lock lap: %.2f s, %.2f km/h, %.2f lateral g, max radius error %.2f m"),
            Side<0?TEXT("left"):TEXT("right"),Seconds,Kmh,G,WorstError*.01));
        TestTrue(TEXT("One closed grip lap within 1 m of the 50 m circle"),
            Angle>=359.99 && Position.Size2D()<100. && WorstError<100. && Car->Slide==AApexCar::ESlide::Grip);
        TestTrue(TEXT("Full-lock speed lies inside the search range"),Kmh>60.5 && Kmh<209.5 && G>0.);
    }
    TestTrue(TEXT("Left and right mean speeds agree within 1 km/h"),FMath::Abs(LapSpeeds[0]-LapSpeeds[1])<1.);
    return true;
}
#endif
