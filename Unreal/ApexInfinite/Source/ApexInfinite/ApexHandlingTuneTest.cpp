#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "ApexCar.h"
#include "ApexRoad.h"
#include "ApexTuning.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexHandlingTuneTest,"ApexInfinite.Handling.Tuning",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexHandlingTuneTest::RunTest(const FString&)
{
    UWorld* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.World() && Context.World()->IsGameWorld()) { World=Context.World(); break; }
    if(!TestNotNull(TEXT("Running game world"),World)) return false;
    auto* Car=World->SpawnActor<AApexCar>();
    if(!TestNotNull(TEXT("Independent tuning test car"),Car)) return false;
    ON_SCOPE_EXIT { Car->Destroy(); };
    if(!TestNotNull(TEXT("Road surface"),Car->Road.Get())) return false;
    Car->SetDrivingEnabled(false);

    const FApexTuneProfile Factory;
    auto Start=[&](const FApexTuneProfile& Tune,double Kmh)
    {
        Car->SetHandlingTuning(Tune);
        Car->SetLeft(0); Car->SetRight(0); Car->SetThrottle(0); Car->SetBrake(0);
        Car->ResetAtStation(2000.);
        Car->Speed=Kmh/.036;
        Car->Velocity=Car->GetActorForwardVector()*Car->Speed;
    };
    auto Advance=[&](int32 Steps){ for(int32 I=0;I<Steps;++I) Car->Step(1./90.); };
    auto Launch=[&](const FApexTuneProfile& Tune)
    {
        Start(Tune,0.);
        Car->SetThrottle(1);
        Advance(90);
        return Car->SpeedKmh();
    };
    auto BrakeFrom80=[&](const FApexTuneProfile& Tune)
    {
        Start(Tune,80.);
        Car->SetBrake(1);
        Advance(45);
        return Car->SpeedKmh();
    };
    auto TurnIn=[&](const FApexTuneProfile& Tune)
    {
        Start(Tune,60.);
        const double Entry=Car->TravelYaw;
        Car->SetRight(1);
        Advance(18);
        return FMath::FindDeltaAngleDegrees(Entry,Car->TravelYaw);
    };

    FApexTuneProfile Tune=Factory;
    const double FactoryLaunch=Launch(Factory), FactoryBrake=BrakeFrom80(Factory), FactoryTurn=TurnIn(Factory);
    Tune.Torque=ApexTune::Spec(EApexTuneParam::Torque).Max;
    TestTrue(TEXT("More torque raises speed after one second of throttle"),Launch(Tune)>FactoryLaunch+1.);
    Tune=Factory;
    Tune.Brake=ApexTune::Spec(EApexTuneParam::Brake).Max;
    TestTrue(TEXT("Stronger brakes remove more speed from 80 km/h"),BrakeFrom80(Tune)<FactoryBrake-1.);
    Tune.Brake=0;
    const double ZeroBrake=BrakeFrom80(Tune);
    Start(Tune,80.);
    Advance(45);
    TestTrue(TEXT("At zero brake force the pedal coasts from 80 km/h"),
        ZeroBrake>FactoryBrake+1. && FMath::IsNearlyEqual(ZeroBrake,Car->SpeedKmh(),.01));
    Tune=Factory;
    Tune.Steering=ApexTune::Spec(EApexTuneParam::Steering).Max;
    TestTrue(TEXT("Faster steering turns the actual trajectory sooner"),TurnIn(Tune)>FactoryTurn+.05);

    Start(Factory,0.);
    Car->SetLeft(1);
    Advance(12);
    const double Held=Car->Steering;
    Car->SetLeft(0);
    Advance(90);
    TestTrue(TEXT("Factory key release retains 86 percent of the signed lock"),
        Held<-.2 && FMath::IsNearlyEqual(Car->Steering,Held*.86,1.e-6));
    Tune=Factory;
    Tune.Return=100;
    Start(Tune,0.);
    Car->SetLeft(1);
    Advance(12);
    Car->SetLeft(0);
    Advance(180);
    TestTrue(TEXT("100 percent return centers the wheel with both keys released"),FMath::IsNearlyZero(Car->Steering));
    Tune.Return=0;
    Car->SetHandlingTuning(Tune);
    Advance(30);
    TestTrue(TEXT("A slider change with hands off keeps the wheel centered"),FMath::IsNearlyZero(Car->Steering));
    Car->SetRight(1);
    Advance(12);
    const double RightLock=Car->Steering;
    Car->SetRight(0);
    Advance(180);
    TestTrue(TEXT("Zero return retains the entire right lock"),RightLock>.2 && FMath::IsNearlyEqual(Car->Steering,RightLock));

    const FName BaseColor(TEXT("BaseColorFactor"));
    auto HoodDrawing=[Car]() -> UProceduralMeshComponent*
    {
        for(USceneComponent* Child:Car->Body->GetAttachChildren())
            if(auto* Mesh=Cast<UProceduralMeshComponent>(Child); Mesh && Mesh->GetNumSections()>0) return Mesh;
        return nullptr;
    };
    for(int32 Model=0;Model<ApexTune::CarCount;++Model)
    {
        Car->SelectCar(Model);
        if(!TestTrue(TEXT("Model has editable paint"),!Car->PaintMaterials.IsEmpty())) return false;
        const auto FactorySlots=Car->Body->GetMaterials();
        TArray<FLinearColor> FactoryColors;
        for(const auto& Material:Car->PaintMaterials) FactoryColors.Add(Material->K2_GetVectorParameterValue(BaseColor));
        Tune=Factory;
        Tune.bCustomPaint=true;
        Tune.Paint=FLinearColor(.123f,.456f,.789f);
        Tune.Finish=.4f;
        Tune.Strokes.AddDefaulted_GetRef().Points={FVector2D(.4,.5),FVector2D(.6,.5)};
        Car->ApplyTuning(Tune);
        auto* Drawing=HoodDrawing();
        TestNotNull(TEXT("The full profile draws on this model's hood"),Drawing);
        Car->SetHandlingTuning(Factory);
        TestTrue(TEXT("Handling update keeps the hood drawing"),Drawing && HoodDrawing()==Drawing);
        for(const auto& Material:Car->PaintMaterials)
            TestTrue(TEXT("Handling-only update preserves custom RGB"),Material->K2_GetVectorParameterValue(BaseColor).Equals(Tune.Paint));
        for(const auto& Material:Car->PaintMaterials)
            TestTrue(TEXT("Handling-only update preserves paint finish"),FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Finish")),.4f,.001f));
        for(const auto& Material:Car->SecondaryPaintMaterials)
            TestTrue(TEXT("Handling-only update preserves stripe paint finish"),FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Finish")),.4f,.001f));
        Car->ApplyTuning(Factory);
        TestNull(TEXT("Factory restore clears the hood drawing"),HoodDrawing());
        TestTrue(TEXT("Factory restore preserves every body material slot"),Car->Body->GetMaterials()==FactorySlots);
        for(int32 I=0;I<Car->PaintMaterials.Num();++I)
            TestTrue(TEXT("Body and wing paint slots recover their individual factory colors"),
                Car->PaintMaterials[I]->K2_GetVectorParameterValue(BaseColor)==FactoryColors[I]);
        Tune=Factory;
        Tune.Finish=.8f;
        Car->ApplyTuning(Tune);
        for(const auto& Material:Car->PaintMaterials)
            TestTrue(TEXT("Matte finish reaches every paint slot"),
                FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Finish")),.8f,.001f));
        Car->ApplyTuning(Factory);
        for(const auto& Material:Car->PaintMaterials)
            TestTrue(TEXT("Factory restore returns gloss finish"),
                FMath::IsNearlyZero(Material->K2_GetScalarParameterValue(TEXT("Finish")),.001f));
        for(const auto& Material:Car->SecondaryPaintMaterials)
            TestTrue(TEXT("Factory restore returns gloss finish on secondary paint slots"),
                FMath::IsNearlyZero(Material->K2_GetScalarParameterValue(TEXT("Finish")),.001f));
    }
    return true;
}
#endif
