#if WITH_DEV_AUTOMATION_TESTS

#include "ApexCar.h"
#include "ApexPlayerController.h"
#include "ApexTuning.h"
#include "Camera/CameraComponent.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "TextureResource.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/PlatformProcess.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Guid.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"

namespace ApexTunePrivate
{
    void WithTestRoot(const FString& Root, TFunctionRef<void()> Run);
}

namespace
{
const TCHAR* ReplacementIds[] = {TEXT("divo"), TEXT("legacy"), TEXT("amggt3"), TEXT("carrera4s"),
    TEXT("aventadorroadster"), TEXT("mclaren600lt"), TEXT("laferrari"), TEXT("utopia")};
const TCHAR* ReplacementFullNames[] = {
    TEXT("Bugatti Divo"), TEXT("Lamborghini V12 Vision Gran Turismo"),
    TEXT("Mercedes-AMG GT3"), TEXT("Porsche 911 Carrera 4S"),
    TEXT("Lamborghini Aventador Roadster"), TEXT("McLaren 600LT"), TEXT("Ferrari LaFerrari"), TEXT("Pagani Utopia")
};
const TCHAR* ReplacementBrands[] = {
    TEXT("Bugatti"), TEXT("Lamborghini"), TEXT("Mercedes-AMG"), TEXT("Porsche"),
    TEXT("Lamborghini"), TEXT("McLaren"), TEXT("Ferrari"), TEXT("Pagani")
};
const TCHAR* ReplacementModels[] = {
    TEXT("Divo"), TEXT("V12 Vision Gran Turismo"), TEXT("GT3"), TEXT("911 Carrera 4S"),
    TEXT("Aventador Roadster"), TEXT("600LT"), TEXT("LaFerrari"), TEXT("Utopia")
};
static_assert(UE_ARRAY_COUNT(ReplacementIds)==ApexTune::CarCount &&
    UE_ARRAY_COUNT(ReplacementFullNames)==ApexTune::CarCount &&
    UE_ARRAY_COUNT(ReplacementBrands)==ApexTune::CarCount &&
    UE_ARRAY_COUNT(ReplacementModels)==ApexTune::CarCount);
const TCHAR* RemovedIds[] = {
    TEXT("aventador"), TEXT("huayra"), TEXT("veyron"),
    TEXT("ridgeline"), TEXT("widebody"), TEXT("gt3")
};

AApexPlayerController* FindGameController()
{
    if (!GEngine) return nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
        if (Context.World() && Context.World()->IsGameWorld())
            if (AApexPlayerController* PC = Cast<AApexPlayerController>(Context.World()->GetFirstPlayerController()))
                return PC;
    return nullptr;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexNewCarsGarageTest, "ApexInfinite.NewCars.Garage",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FApexNewCarsGarageTest::RunTest(const FString&)
{
    AApexPlayerController* PC = FindGameController();
    if (!TestNotNull(TEXT("Local controller"), PC)) return false;
    AApexCar* Car = PC->GetActiveCar();
    if (!TestNotNull(TEXT("Active car"), Car)) return false;
    PC->EnterGarage(false);

    TestEqual(TEXT("Desktop garage exposes only the eight supplied cars"), PC->GetCatalog().Num(), 8);
    TestEqual(TEXT("Tuning car table matches the garage"), ApexTune::CarCount, 8);
    for (int32 I = 0; I < ApexTune::CarCount; ++I)
    {
        TestEqual(FString::Printf(TEXT("Car %d stable key"), I),
            FString(ApexTune::CarKey(I)), FString(ReplacementIds[I]));
        PC->SelectCar(I);
        TestEqual(FString::Printf(TEXT("Car %d selected in garage"), I), PC->GetSelectedCarIndex(), I);
        TestEqual(FString::Printf(TEXT("Car %d active pawn index"), I), Car->CurrentCarIndex(), I);
        TestEqual(FString::Printf(TEXT("Car %d display name"), I), Car->ModelName(), FString(ReplacementFullNames[I]));
        TestEqual(FString::Printf(TEXT("Car %d catalog brand"), I),
            PC->GetCatalog()[I].Brand.ToString(), FString(ReplacementBrands[I]));
        TestEqual(FString::Printf(TEXT("Car %d catalog model"), I),
            PC->GetCatalog()[I].Model.ToString(), FString(ReplacementModels[I]));
        TestFalse(Car->ModelName() + TEXT(" is a real supplied mesh"), Car->IsFallback());
        if (TestTrue(FString::Printf(TEXT("Car %d has paint swatches"), I),
            PC->GetCatalog().IsValidIndex(I) && !PC->GetCatalog()[I].Paints.IsEmpty()))
        {
            TestTrue(FString::Printf(TEXT("Car %d has a distinct brand/model label"), I),
                !PC->GetCatalog()[I].Brand.ToString().IsEmpty() &&
                !PC->GetCatalog()[I].Model.ToString().IsEmpty());
        }
    }
    // Selecting past the end wraps inside the roster; nothing removed can be selected.
    PC->SelectCar(ApexTune::CarCount);
    TestEqual(TEXT("Selecting past the end wraps to the first supplied car"), PC->GetSelectedCarIndex(), 0);
    TestEqual(TEXT("Wrapped car is the Bugatti Divo"), Car->ModelName(), FString(TEXT("Bugatti Divo")));

    const TCHAR* RemovedWords[] = {
        TEXT("huayra"), TEXT("veyron"),
        TEXT("ridgeline"), TEXT("widebody"), TEXT("nordschleife")
    };
    for (const FApexCarInfo& Info : PC->GetCatalog())
    {
        const FString Label = (Info.Brand.ToString() + TEXT(" ") + Info.Model.ToString()).ToLower();
        TestFalse(TEXT("The retired coupe cannot replace the new Roadster"), Label == TEXT("lamborghini aventador"));
        for (const TCHAR* Word : RemovedWords)
            TestFalse(Label + TEXT(" must not mention removed vehicle ") + Word, Label.Contains(Word));
    }
    // Removed vehicles must not remain reachable through their old asset paths.
    for (const TCHAR* Id : RemovedIds)
    {
        const FString Combined = FString::Printf(TEXT("/Game/Cars/%s/SM_%s.SM_%s"), Id, Id, Id);
        const FString Shell = FString::Printf(TEXT("/Game/Cars/Blender/SM_%s_shell.SM_%s_shell"), Id, Id);
        const FString RigBody = FString::Printf(TEXT("/Game/Cars/Rig/%s/Body.Body"), Id);
        // Check both memory and disk without raising an asset-load warning
        // for each of the 18 intentionally removed packages.
        for (const FString& Path : {Combined, Shell, RigBody})
        {
            TestNull(TEXT("Retired mesh absent from memory ") + Path,
                FindObject<UStaticMesh>(nullptr, *Path));
            TestFalse(TEXT("Retired package absent from disk ") + Path,
                FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)));
        }
    }
    PC->SelectCar(0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexNewCarsVisualTest, "ApexInfinite.NewCars.Visual",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FApexNewCarsVisualTest::RunTest(const FString&)
{
    UWorld* World = nullptr;
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    if (!TestNotNull(TEXT("Running game world"), World)) return false;
    AApexCar* Car = World->SpawnActor<AApexCar>();
    if (!TestNotNull(TEXT("Independent supplied-car test vehicle"), Car)) return false;
    ON_SCOPE_EXIT { Car->Destroy(); };
    Car->SetDrivingEnabled(false);
    const FApexTuneProfile Factory;

    for (int32 I = 0; I < ApexTune::CarCount; ++I)
    {
        Car->SelectCar(I);
        Car->ApplyTuning(Factory);
        TestFalse(FString::Printf(TEXT("%s loaded"), ReplacementFullNames[I]), Car->IsFallback());
        UStaticMesh* Shell = Car->Body ? Car->Body->GetStaticMesh() : nullptr;
        if (!TestNotNull(TEXT("Visible body shell"), Shell)) continue;
        const FString ExpectedShell = FString::Printf(TEXT("/Game/Cars/Blender/SM_%s_shell"), ReplacementIds[I]);
        TestTrue(FString::Printf(TEXT("%s uses its imported close-view shell"), ReplacementFullNames[I]),
            Shell->GetPathName().StartsWith(ExpectedShell));
        const FBox PawnBox = Shell->GetBoundingBox().TransformBy(Car->Body->GetRelativeTransform().ToMatrixWithScale());
        const FVector Size = PawnBox.GetSize();
        UStaticMesh* Combined = LoadObject<UStaticMesh>(nullptr,
            *FString::Printf(TEXT("/Game/Cars/%s/SM_%s.SM_%s"), ReplacementIds[I], ReplacementIds[I], ReplacementIds[I]));
        const FBox CarBox = Combined ? Combined->GetBoundingBox().TransformBy(Car->Body->GetRelativeTransform().ToMatrixWithScale()) : FBox(ForceInit);
        TestTrue(FString::Printf(TEXT("%s sits on the ground and faces +X (size %.1f x %.1f x %.1f)"),
            ReplacementFullNames[I], Size.X, Size.Y, Size.Z),
            Size.X > 380. && Size.X < 560. && Size.Y > 150. && Size.Y < 260. &&
            Size.Z > 65. && Size.Z < 190. && Combined && FMath::Abs(CarBox.Min.Z) < 5.);

        TestTrue(FString::Printf(TEXT("%s has four imported wheel meshes"), ReplacementFullNames[I]),
            Car->HasWheel(0) && Car->HasWheel(1) && Car->HasWheel(2) && Car->HasWheel(3));
        const FTransform BodyXf = Car->Body->GetRelativeTransform();
        for (int32 W = 0; W < 4 && Car->HasWheel(W); ++W)
        {
            UStaticMeshComponent* Wheel = Car->Rig.Wheels[W];
            UStaticMesh* WheelMesh = Wheel->GetStaticMesh();
            if (!TestNotNull(TEXT("Wheel mesh"), WheelMesh)) continue;
            const FBox WheelBounds = WheelMesh->GetBoundingBox();
            TestTrue(FString::Printf(TEXT("%s wheel %d mesh pivots at its own center"), ReplacementFullNames[I], W),
                WheelBounds.GetCenter().Size() < 12. && WheelBounds.GetSize().Z > 45.);
            const FVector Hub = BodyXf.TransformPosition(Wheel->GetRelativeLocation());
            const bool bFront = W < 2, bLeft = (W % 2) == 0;
            TestTrue(FString::Printf(TEXT("%s wheel %d at proper center (%.1f, %.1f, %.1f)"),
                ReplacementFullNames[I], W, Hub.X, Hub.Y, Hub.Z),
                (bFront ? Hub.X > 60. : Hub.X < -60.) &&
                (bLeft ? Hub.Y < -55. : Hub.Y > 55.) &&
                Hub.Z > 18. && Hub.Z < 70.);
        }
        TestTrue(FString::Printf(TEXT("%s front and rear axles are apart and wheelbase contacts match"),
            ReplacementFullNames[I]),
            Car->FrontAxleX() > 60. && Car->RearAxleX() < -60. &&
            Car->FrontAxleX() - Car->RearAxleX() > 190. &&
            Car->FrontHalfTrack() > 55. && Car->RearHalfTrack() > 55. &&
            Car->WheelRadius() > 18.f && Car->WheelRadius() < 70.f);

        TestTrue(FString::Printf(TEXT("%s has a dynamic BodyPaint material"), ReplacementFullNames[I]),
            !Car->PaintMaterials.IsEmpty());
        for (UMaterialInstanceDynamic* Paint : Car->PaintMaterials)
        {
            TestNotNull(TEXT("Paint material loaded"), Paint);
            if (!Paint) continue;
            if (I >= 4)
            {
                const auto& FirstSwatch = GetDefault<AApexPlayerController>()->GetCatalog()[I].Paints[0];
                TestTrue(TEXT("New cars start with the selected factory swatch"),
                    Paint->K2_GetVectorParameterValue(TEXT("BaseColorFactor")).Equals(FirstSwatch.LinearColor, .001f));
            }
            TestTrue(TEXT("BodyPaint uses the clear-coat car paint master"),
                Paint->GetBaseMaterial() &&
                Paint->GetBaseMaterial()->GetPathName().StartsWith(TEXT("/Game/Cars/Materials/M_ApexCarPaint")));
        }
        TestTrue(FString::Printf(TEXT("%s keeps authored non-paint material slots"), ReplacementFullNames[I]),
            Car->Body->GetNumMaterials() >= 2);
        for (int32 Slot = 0; Slot < Car->Body->GetNumMaterials(); ++Slot)
            TestNotNull(FString::Printf(TEXT("%s body slot %d material"), ReplacementFullNames[I], Slot),
                Car->Body->GetMaterial(Slot));

        for (int32 View = 0; View < 4; ++View)
        {
            Car->SetCameraView(View);
            const float Arm = Car->Arm ? Car->Arm->TargetArmLength : -1.f;
            const float Fov = Car->Camera ? Car->Camera->FieldOfView : 0.f;
            TestTrue(FString::Printf(TEXT("%s view %d has a valid camera setup"), ReplacementFullNames[I], View),
                Fov > 60.f && Fov < 96.f &&
                (View == 0 ? Arm > 500.f : (View == 3 ? Arm > 800.f : Arm == 0.f)));
        }
        Car->SetCameraView(0);
        Car->SetDrivingEnabled(true);
        Car->CycleView();
        TestEqual(TEXT("CycleView moves to cockpit view"), Car->CurrentCameraIndex(), 1);
        Car->SetDrivingEnabled(false);
        Car->SetCameraView(0);

        // Front wheels steer and wheels roll around their own centers.
        Car->SetDrivingEnabled(true);
        Car->SetCameraView(1);
        Car->Steering = .5;
        Car->Speed = 1200.;
        Car->Animate(.05f);
        TestTrue(TEXT("The cockpit has a live dashboard surface"),
            Car->InstrumentTexture && Car->InstrumentPanel->IsVisible() && Car->InstrumentPanel->GetMaterial(0));
        TestTrue(TEXT("Instrument cluster uses a high resolution render target"),
            Car->InstrumentTexture && Car->InstrumentTexture->SizeX>=1024 && Car->InstrumentTexture->SizeY>=512);
        if (Car->InstrumentTexture && FApp::CanEverRender())
        {
            // Check the actual pixels at 43 km/h in first and 105 km/h in second.
            // Draw only the instruments so the wheel travel check below stays independent.
            TArray<FColor> Pixels;
            auto* Target=Car->InstrumentTexture->GameThread_GetRenderTargetResource();
            const int32 W=Car->InstrumentTexture->SizeX, H=Car->InstrumentTexture->SizeY;
            if (TestTrue(TEXT("Read instrument surface"),Target && Target->ReadPixels(Pixels) && Pixels.Num()==W*H))
            {
                const double SavedSpeed=Car->Speed;
                const float FirstRPM=Car->RPM();
                TestEqual(TEXT("Cluster starts in first gear"),Car->Gear(),1);
                Car->Speed=105./.036;
                TestEqual(TEXT("Cluster shifts to second gear"),Car->Gear(),2);
                TestTrue(TEXT("Second sample is near the car's redline"),
                    Car->RPM()>FirstRPM && Car->RPM()>.94f*Car->RedlineRPM());
                Car->AnimateCockpit(0.f);
                TArray<FColor> Fast;
                const bool bRead=Target->ReadPixels(Fast) && Fast.Num()==W*H;
                Car->Speed=SavedSpeed;
                Car->AnimateCockpit(0.f);
                if (TestTrue(TEXT("Read second instrument sample"),bRead))
                {
                    const bool bBar=I==1 || I==2 || I==5;
                    const int32 GearX=bBar ? W/2 : W*8/10;
                    int32 SpeedInk=0, SpeedChange=0, GearChange=0, Lamps=0;
                    for (int32 Y=H/16; Y<H*65/100; ++Y)
                    {
                        for (int32 X=W/10; X<W*95/100; ++X)
                        {
                            const FColor A=Pixels[Y*W+X], B=Fast[Y*W+X];
                            if (Y<H/4 && X>W*65/100 && B.R>175 && B.G<125 && A.R<130) ++Lamps;
                            if (Y<H/3) continue;
                            const bool bChanged=FMath::Abs(int32(A.B)-int32(B.B))>95;
                            if (X<W*36/100)
                            {
                                if (FMath::Min3(A.R,A.G,A.B)>160) ++SpeedInk;
                                if (bChanged) ++SpeedChange;
                            }
                            if (FMath::Abs(X-GearX)<W/14 && bChanged) ++GearChange;
                        }
                    }
                    TestTrue(TEXT("Speed digits are bright and update"),SpeedInk>1000 && SpeedChange>800);
                    TestTrue(TEXT("Gear numeral updates"),GearChange>300);
                    // Sample the first red lamp on each physical layout as well
                    // as checking the area. A white highlight is not a red LED.
                    const float LampU=I==1 ? .165f+.67f*25.5f/28.f+.009f :
                        I==2 ? .075f+.85f*18.5f/20.f : I==5 ? .075f+.85f*25.5f/28.f+.0045f :
                        I==3 ? .73f+1.5f*.019f : .782f+1.5f*.027f;
                    const int32 LampIndex=int32((bBar ? .1525f : I==3 ? .237f : .181f)*H)*W+int32(LampU*W);
                    const FColor Off=Pixels[LampIndex], On=Fast[LampIndex];
                    AddInfo(FString::Printf(TEXT("%s shift LED %s -> %s, %d red pixels"),
                        ReplacementFullNames[I],*Off.ToString(),*On.ToString(),Lamps));
                    TestTrue(TEXT("Red shift lamps illuminate near redline"),
                        Lamps>100 && Off.R<130 && On.R>175 && On.G<125 && On.B<125);
                }
            }
        }
        if (I==1 || I==3)
        {
            TestTrue(TEXT("The supplementary steering wheel follows the driver"),
                Car->CabinWheel->IsVisible() && Car->CabinWheel->GetStaticMesh() && Car->CabinDash->GetStaticMesh() &&
                Car->CabinWheel->GetRelativeRotation().Quaternion().GetAngle()>.7);
        }
        else
        {
            TestTrue(TEXT("The authored steering assembly turns on its column"),
                Car->Rig.Column && Car->Rig.Column->GetRelativeRotation().Quaternion().GetAngle()>.7);
        }
        if (Car->HasWheel(0) && Car->HasWheel(2))
        {
            const double Deflection = Car->Steering * (31. - 12. * FMath::Clamp(Car->Speed / 5000., 0., 1.));
            const FQuat FrontExpected = FRotator(-Car->Spin, Deflection, 0.).Quaternion();
            const FQuat RearExpected = FRotator(-Car->RearSpin, 0., 0.).Quaternion();
            const FQuat FrontActual = Car->Rig.Wheels[0]->GetRelativeRotation().Quaternion();
            const FQuat RearActual = Car->Rig.Wheels[2]->GetRelativeRotation().Quaternion();
            TestTrue(TEXT("Front wheels steer while rear wheels stay straight"),
                FrontActual.Equals(FrontExpected, 1e-3) && RearActual.Equals(RearExpected, 1e-3));
            TestTrue(TEXT("Wheels spin around their axle"),
                FMath::Abs(Car->Spin) > 1. && FMath::Abs(Car->RearSpin) > 1.);
            // At 1200 cm/s both tires must roll 60 cm in 50 ms, even on staggered wheels.
            const double FrontZ = BodyXf.TransformPosition(Car->Rig.Wheels[0]->GetRelativeLocation()).Z;
            const double RearZ = BodyXf.TransformPosition(Car->Rig.Wheels[2]->GetRelativeLocation()).Z;
            TestTrue(FString::Printf(TEXT("%s wheel travel matches both hub heights"), ReplacementFullNames[I]),
                FMath::IsNearlyEqual(FMath::DegreesToRadians(Car->Spin)*FrontZ, 60., .05) &&
                FMath::IsNearlyEqual(FMath::DegreesToRadians(Car->RearSpin)*RearZ, 60., .05));
            Car->bReversing = true;
            Car->Animate(.05f);
            TestTrue(TEXT("Reverse cancels the same forward travel"),
                FMath::IsNearlyZero(Car->Spin, .001) && FMath::IsNearlyZero(Car->RearSpin, .001));
            Car->bReversing = false;
        }
        Car->SetCameraView(0);
        TestFalse(TEXT("Cabin inserts never protrude in exterior views"),
            Car->CabinDash->IsVisible() || Car->CabinWheel->IsVisible() || Car->InstrumentPanel->IsVisible());
        Car->ResetToRoad();
        const float RunningLight=Car->TailMaterials.IsEmpty()?0.f:
            Car->TailMaterials[0]->K2_GetScalarParameterValue(TEXT("EmissiveStrength"));
        TestTrue(TEXT("Running lights stay illuminated"), RunningLight>0.f);
        Car->SetAssisted(true);
        Car->Speed = 3800.; // Above the 112 km/h cruise limit, without brake input.
        Car->Velocity = Car->GetActorForwardVector() * Car->Speed;
        Car->Step(1./90.);
        Car->Animate(.01f);
        TestTrue(TEXT("Cruise controller requests braking with the pedal released"),
            Car->Brake == 0.f && Car->EffectiveBrake > .9f);
        TestFalse(TEXT("Car has controllable tail lights"), Car->TailMaterials.IsEmpty());
        for (const auto& Lamp : Car->TailMaterials)
            TestTrue(TEXT("Cruise braking lights the actual tail lamp"),
                Lamp && Lamp->K2_GetScalarParameterValue(TEXT("EmissiveStrength")) > RunningLight*3.f);
        Car->SetAssisted(false);
        Car->ResetToRoad();
        for (const auto& Lamp : Car->TailMaterials)
            TestTrue(TEXT("Returning to the garage releases the brake lights"),
                Lamp && FMath::IsNearlyEqual(Lamp->K2_GetScalarParameterValue(TEXT("EmissiveStrength")),RunningLight));
        Car->SetDrivingEnabled(false);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexNewCarsPersistenceTest, "ApexInfinite.NewCars.Persistence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FApexNewCarsPersistenceTest::RunTest(const FString&)
{
    FString Parent;
    if (!FParse::Value(FCommandLine::Get(), TEXT("-ApexTuneDir="), Parent, false))
        Parent = FPlatformProcess::UserTempDir();
    if (!TestFalse(TEXT("Test parent is available"), Parent.IsEmpty())) return false;
    const FString Root = FPaths::Combine(FPaths::ConvertRelativePathToFull(Parent),
        TEXT("ApexReplacementTuneTest-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
    IPlatformFile& Files = IPlatformFile::GetPlatformPhysical();
    if (Files.DirectoryExists(*Root) || !TestTrue(TEXT("Create private fixture"), Files.CreateDirectoryTree(*Root)))
        return false;
    ON_SCOPE_EXIT { Files.DeleteDirectoryRecursively(*Root); };

    TArray<uint8> LegacySlotBytes, LegacyActiveBytes;
    {
        FMemoryWriter Writer(LegacySlotBytes, true);
        uint32 Magic = 0x454e5554; uint16 Version = 2; uint8 Car = 0, Slot = 0;
        Writer << Magic << Version << Car << Slot;
        for (float Value : {100.f, 14.f, 100.f, 100.f}) Writer << Value;
        uint8 Custom = 0; float Paint[4] = {1.f, 1.f, 1.f, 1.f}; int32 Strokes = 0; float Finish = 0.f;
        Writer << Custom << Paint[0] << Paint[1] << Paint[2] << Paint[3] << Strokes << Finish;
        uint32 CRC = FCrc::MemCrc32(LegacySlotBytes.GetData(), LegacySlotBytes.Num());
        Writer << CRC;
    }
    {
        FMemoryWriter Writer(LegacyActiveBytes, true);
        uint32 Magic = 0x454e5554; uint16 Version = 2; uint8 Car = 0, Slot = 255; int32 Active = 2;
        Writer << Magic << Version << Car << Slot << Active;
        uint32 CRC = FCrc::MemCrc32(LegacyActiveBytes.GetData(), LegacyActiveBytes.Num());
        Writer << CRC;
    }
    const auto Put = [&](const FString& Name, const TArray<uint8>& Data)
    {
        TUniquePtr<IFileHandle> File(Files.OpenWrite(*FPaths::Combine(Root, Name)));
        if (File) File->Write(Data.GetData(), Data.Num());
    };
    const FString OldSlotName = TEXT("car-0-slot-0.tune");
    const FString OldActiveName = TEXT("car-0-active.tune");
    Put(OldSlotName, LegacySlotBytes);
    Put(OldActiveName, LegacyActiveBytes);

    ApexTunePrivate::WithTestRoot(Root, [&]
    {
        TestEqual(TEXT("Eight playable cars"), ApexTune::CarCount, 8);
        FApexTuneProfile Leaked;
        TestFalse(TEXT("Legacy numeric slot record for removed Aventador is ignored"),
            ApexTune::Load(0, 0, Leaked));
        TestEqual(TEXT("Legacy numeric active record for removed Aventador is ignored"),
            ApexTune::ActiveSlot(0), INDEX_NONE);

        for (int32 CarIndex = 0; CarIndex < ApexTune::CarCount; ++CarIndex)
        {
            const FString Key = ApexTune::CarKey(CarIndex);
            TestFalse(TEXT("Stable car key exists"), Key.IsEmpty());
            FApexTuneProfile Profile;
            Profile.Torque = float(108 + CarIndex * 4);
            Profile.Return = float(30 + CarIndex * 5);
            Profile.Finish = .2f + .1f * CarIndex;
            Profile.bCustomPaint = true;
            Profile.Paint = FLinearColor(.1f * (CarIndex + 1), .2f, .3f, 1.f);
            FApexStroke Stroke;
            Stroke.Color = FColor::Cyan;
            Stroke.Points = {FVector2D(.2f, .3f), FVector2D(.6f, .7f)};
            Profile.Strokes.Add(Stroke);
            const int32 Slot = CarIndex % ApexTune::SlotCount;
            TestTrue(FString::Printf(TEXT("%s slot saves"), *Key), ApexTune::Save(CarIndex, Slot, Profile));
            TestTrue(FString::Printf(TEXT("%s active slot commits"), *Key),
                ApexTune::SetActiveSlot(CarIndex, Slot));
            TestTrue(FString::Printf(TEXT("%s stable-id slot file exists"), *Key),
                Files.FileExists(*FPaths::Combine(Root, FString::Printf(TEXT("car-%s-slot-%d.tune"), *Key, Slot))));
            TestTrue(FString::Printf(TEXT("%s stable-id active file exists"), *Key),
                Files.FileExists(*FPaths::Combine(Root, FString::Printf(TEXT("car-%s-active.tune"), *Key))));
            FApexTuneProfile Loaded;
            TestTrue(FString::Printf(TEXT("%s slot reloads"), *Key),
                ApexTune::Load(CarIndex, Slot, Loaded) && Loaded.Torque == Profile.Torque &&
                Loaded.Return == Profile.Return && FMath::IsNearlyEqual(Loaded.Finish, Profile.Finish, 1e-4f) &&
                Loaded.bCustomPaint && Loaded.Paint.Equals(Profile.Paint) &&
                Loaded.Strokes.Num() == 1 && Loaded.Strokes[0].Points == Profile.Strokes[0].Points);
            TestEqual(FString::Printf(TEXT("%s active slot persists"), *Key),
                ApexTune::ActiveSlot(CarIndex), Slot);
        }

        // Version 1 files under the new stable key still load and default to gloss.
        TArray<uint8> V1;
        {
            FApexTuneProfile Profile;
            Profile.Return = 44.f;
            TestTrue(TEXT("Write source v2 record"), ApexTune::Save(0, 4, Profile));
            TUniquePtr<IFileHandle> File(Files.OpenRead(*FPaths::Combine(Root, TEXT("car-divo-slot-4.tune"))));
            if (TestTrue(TEXT("Read source v2 record"), File.IsValid()))
            {
                TArray<uint8> V2;
                V2.SetNumUninitialized(int32(File->Size()));
                File->Read(V2.GetData(), V2.Num());
                const int32 V1Size = V2.Num() - 4;
                V1.SetNumZeroed(V1Size);
                FMemory::Memcpy(V1.GetData(), V2.GetData(), V1Size - sizeof(uint32));
                V1[4] = 1; V1[5] = 0; V1[7] = 0; // Version 1, slot 0.
                const uint32 CRC = FCrc::MemCrc32(V1.GetData(), V1Size - sizeof(uint32));
                FMemory::Memcpy(V1.GetData() + V1Size - sizeof(uint32), &CRC, sizeof(uint32));
                Put(TEXT("car-divo-slot-0.tune"), V1);
            }
            TestFalse(TEXT("Legacy Aventador slot file untouched by stable-id save"),
                ApexTune::Load(0, 0, Profile) && Profile.Return == 14.f);
            FApexTuneProfile Legacy;
            TestTrue(TEXT("Version 1 stable-id record loads"), ApexTune::Load(0, 0, Legacy));
            TestEqual(TEXT("Version 1 defaults to gloss"), Legacy.Finish, 0.f);
            TestEqual(TEXT("Version 1 keeps handling value"), Legacy.Return, 44.f);
        }
        TestFalse(TEXT("Out-of-range car rejected"), ApexTune::Save(ApexTune::CarCount, 0, FApexTuneProfile{}));
        TestEqual(TEXT("Out-of-range car has no active record"), ApexTune::ActiveSlot(ApexTune::CarCount), INDEX_NONE);
    });
    // Old numeric files remain byte-for-byte intact for archival recovery.
    auto ReadAll = [&](const FString& Name)
    {
        TArray<uint8> Bytes;
        TUniquePtr<IFileHandle> File(Files.OpenRead(*FPaths::Combine(Root, Name)));
        if (File) { Bytes.SetNumUninitialized(int32(File->Size())); File->Read(Bytes.GetData(), Bytes.Num()); }
        return Bytes;
    };
    TestTrue(TEXT("Archived old slot save stays intact"), ReadAll(OldSlotName) == LegacySlotBytes);
    TestTrue(TEXT("Archived old active save stays intact"), ReadAll(OldActiveName) == LegacyActiveBytes);
    return true;
}
#endif
