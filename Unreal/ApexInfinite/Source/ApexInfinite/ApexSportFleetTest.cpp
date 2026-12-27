#if WITH_DEV_AUTOMATION_TESTS
#include "ApexCar.h"
#include "ApexRegions.h"
#include "ApexRoad.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexSportFleetTest,"ApexInfinite.SportFleet",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexSportFleetTest::RunTest(const FString&)
{
    UWorld* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.World() && Context.World()->IsGameWorld()) { World=Context.World(); break; }
    if(!TestNotNull(TEXT("Running game world"),World)) return false;
    AApexCar* Car=World->SpawnActor<AApexCar>();
    if(!TestNotNull(TEXT("Fleet vehicle"),Car)) return false;
    ON_SCOPE_EXIT { Car->Destroy(); };
    if(!TestNotNull(TEXT("Road surface"),Car->Road.Get())) return false;
    Car->SetDrivingEnabled(false);

    // Conservative half dimensions cover even the longest car with mirrors.
    auto BodyMargin=[Car]()
    {
        const FApexRoadFrame Frame=ApexPath::FrameAt(Car->RoadStation());
        const double Offset=FVector::DotProduct(Car->GetActorLocation()-Frame.Center,Frame.Right);
        const double Nose=FMath::Abs(FVector::DotProduct(Car->GetActorForwardVector(),Frame.Right));
        const double Side=FMath::Abs(FVector::DotProduct(Car->GetActorRightVector(),Frame.Right));
        return Car->TrackHalfWidthCm()-FMath::Abs(Offset)-Nose*241.-Side*120.;
    };
    // Include two extreme brake profiles and repeat the lap seam at race speed.
    for(int32 Pass=0;Pass<ApexTune::CarCount+2;++Pass)
    {
        const int32 Model=Pass%ApexTune::CarCount;
        Car->SelectCar(Model);
        FApexTuneProfile Tune;
        if(Pass>=ApexTune::CarCount)
        {
            Tune.Torque=140.f;
            Tune.Brake=Model==0 ? 0.f : 140.f;
        }
        Car->SetHandlingTuning(Tune);
        Car->ResetAtStation(0.);
        Car->SetAssisted(true);
        Car->ToggleSportPilot();
        const double Dt=Pass%2==0 ? 1./90. : 1./120.;
        double Elapsed=0.,Distance=0.,Peak=0.,MinMargin=1.e6,MaxImpact=0.;
        double WorstStation=0.;
        for(int32 I=0;Car->RoadStation()<915000. && Elapsed<360.;++I)
        {
            if(I%90==0) Car->Road->Stream(Car->RoadStation());
            const FVector Previous=Car->GetActorLocation();
            Car->Step(Dt);
            const double S=Car->RoadStation();
            const double Margin=BodyMargin();
            if(Margin<MinMargin) { MinMargin=Margin; WorstStation=S; }
            Peak=FMath::Max(Peak,Car->SpeedKmh());
            MaxImpact=FMath::Max(MaxImpact,FMath::Abs(Car->YawVelocity));
            Distance+=FVector::Dist2D(Previous,Car->GetActorLocation());
            Elapsed+=Dt;
        }
        AddInfo(FString::Printf(TEXT("Sport fleet %s (brake %.0f): %.1f m, mean %.1f km/h, peak %.1f, body margin %.1f cm at %.1f m, impact %.2f"),
            *Car->ModelName(),double(Tune.Brake),Car->RoadStation()*.01,Distance*.036/Elapsed,Peak,MinMargin,WorstStation*.01,MaxImpact));
        TestTrue(Car->ModelName()+TEXT(" completes full-speed lap without leaving road or touching barriers"),
            Car->RoadStation()>=915000. && MinMargin>=50. && MaxImpact<.01 && Peak>180.);
        Car->SetAssisted(false);
    }
    // Repeated live transitions, including the downhill braking zone, both
    // halves of the double switchback and the narrow rainforest hairpin.
    Car->SelectCar(0);
    Car->SetHandlingTuning(FApexTuneProfile{});
    Car->ResetAtStation(0.);
    Car->SetAssisted(true);
    const double Changes[]={25.,375.,675.,1040.,1220.,1570.,1640.,1720.,1940.,2300.,2560.,
        3110.,3750.,4020.,4300.,4550.,4920.,5460.,6010.,6450.,6710.,7040.,7250.,7630.,
        7710.,7840.,8010.,8530.,8700.,9020.};
    int32 Index=0;
    double Margin=1.e6, Tightest=0.;
    for(int32 I=0;I<45000 && Car->RoadStation()<915000.;++I)
    {
        if(Index<UE_ARRAY_COUNT(Changes) && Car->RoadStation()>=Changes[Index]*100.)
        {
            Car->ToggleSportPilot();
            ++Index;
        }
        if(I%90==0) Car->Road->Stream(Car->RoadStation());
        Car->Step(1./90.);
        const double S=Car->RoadStation();
        const double Remaining=BodyMargin();
        if(Remaining<Margin) { Margin=Remaining; Tightest=S; }
    }
    AddInfo(FString::Printf(TEXT("Sport transitions %d reached %.1f m, body margin %.1f cm at %.1f m"),
        Index,Car->RoadStation()*.01,Margin,Tightest*.01));
    TestTrue(TEXT("Repeated changes remain on the road"),Index==UE_ARRAY_COUNT(Changes) && Margin>=50. && Car->RoadStation()>=915000.);
    return true;
}
#endif
