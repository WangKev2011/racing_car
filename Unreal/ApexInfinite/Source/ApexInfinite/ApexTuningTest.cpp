#if WITH_DEV_AUTOMATION_TESTS

#include "ApexTuning.h"
#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"
#include <limits>

namespace ApexTunePrivate
{
    void WithTestRoot(const FString& Root, TFunctionRef<void()> Run);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FApexTuningPersistenceTest, "ApexInfinite.Tuning.Persistence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FApexTuningPersistenceTest::RunTest(const FString&)
{
    FString Parent;
    if (!FParse::Value(FCommandLine::Get(), TEXT("-ApexTuneDir="), Parent, false))
        Parent = FPlatformProcess::UserTempDir();
    if (!TestFalse(TEXT("Test parent is available"), Parent.IsEmpty())) return false;
    // Always create an owned child, even if the supplied parent already contains saves.
    const FString Root = FPaths::Combine(FPaths::ConvertRelativePathToFull(Parent),
        TEXT("ApexTuneTest-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
    IPlatformFile& Files = IPlatformFile::GetPlatformPhysical();
    if (Files.DirectoryExists(*Root) || !TestTrue(TEXT("Create private fixture"), Files.CreateDirectoryTree(*Root)))
        return false;
    ON_SCOPE_EXIT { Files.DeleteDirectoryRecursively(*Root); };

    ApexTunePrivate::WithTestRoot(Root, [&]
    {
        TestEqual(TEXT("Eight playable cars"), ApexTune::CarCount, 8);
        TestEqual(TEXT("First car key"), FString(ApexTune::CarKey(0)), FString(TEXT("divo")));
        TestEqual(TEXT("Fourth car key retained"), FString(ApexTune::CarKey(3)), FString(TEXT("carrera4s")));
        TestEqual(TEXT("Last car key"), FString(ApexTune::CarKey(ApexTune::CarCount-1)), FString(TEXT("utopia")));
        TestTrue(TEXT("Out-of-range car has no key"), FString(ApexTune::CarKey(ApexTune::CarCount)).IsEmpty());
        FApexTuneProfile Profile;
        for (int32 I = 0; I < int32(EApexTuneParam::Count); ++I)
        {
            const auto Param = static_cast<EApexTuneParam>(I);
            const auto& Spec = ApexTune::Spec(Param);
            TestEqual(TEXT("Factory recommendation"), Profile.Value(Param), Spec.Recommended);
            Profile.SetValue(Param, Spec.Max + 1.f);
            TestEqual(TEXT("Slider maximum"), Profile.Value(Param), Spec.Max);
            Profile.SetValue(Param, Spec.Min - 1.f);
            TestEqual(TEXT("Slider minimum"), Profile.Value(Param), Spec.Min);
            Profile.SetValue(Param, std::numeric_limits<float>::quiet_NaN());
            TestEqual(TEXT("Finite fallback"), Profile.Value(Param), Spec.Recommended);
        }
        TestEqual(TEXT("Fresh active selection"), ApexTune::ActiveSlot(0), INDEX_NONE);
        TestFalse(TEXT("Missing slot"), ApexTune::Load(0, 1, Profile));
        Profile.bCustomPaint = true;
        Profile.Paint = FLinearColor(.1f, .35f, .65f, .9f);
        Profile.Finish = 0.35f;
        Profile.Strokes.SetNum(ApexTune::MaxStrokes);
        for (FApexStroke& Stroke : Profile.Strokes)
        {
            Stroke.Color = FColor(40, 120, 200, 80);
            for (int32 I = 0; I < ApexTune::MaxPointsPerStroke; ++I)
                Stroke.Points.Emplace(double(I) / 255., 1. - double(I) / 255.);
        }

        if (!TestTrue(TEXT("Save full-size artwork"), ApexTune::Save(0, 1, Profile))) return;
        Profile.Torque = 115.5f;
        if (!TestTrue(TEXT("Replace existing slot"), ApexTune::Save(0, 1, Profile))) return;
        FApexTuneProfile Loaded;
        if (!TestTrue(TEXT("Reload committed slot"), ApexTune::Load(0, 1, Loaded))) return;
        TestEqual(TEXT("Fractional percent"), Loaded.Torque, Profile.Torque);
        TestTrue(TEXT("Linear paint round trip"), Loaded.bCustomPaint && Loaded.Paint == Profile.Paint);
        TestEqual(TEXT("Paint finish round trip"), Loaded.Finish, Profile.Finish);
        if (!TestEqual(TEXT("Stroke count"), Loaded.Strokes.Num(), Profile.Strokes.Num())) return;
        for (int32 I = 0; I < Profile.Strokes.Num(); ++I)
        {
            const auto& A = Loaded.Strokes[I];
            const auto& B = Profile.Strokes[I];
            if (!TestTrue(TEXT("Stroke color and exact points"), A.Color == B.Color && A.Points == B.Points)) return;
        }
        Profile.Strokes[0].Points.Add(FVector2D::ZeroVector);
        TestFalse(TEXT("Excess points rejected"), ApexTune::Save(0, 1, Profile));
        Profile.Strokes.AddDefaulted();
        TestFalse(TEXT("Excess strokes rejected"), ApexTune::Save(0, 1, Profile));
        Profile.Strokes.Reset();
        Profile.Brake = std::numeric_limits<float>::infinity();
        TestFalse(TEXT("Nonfinite percent rejected"), ApexTune::Save(0, 1, Profile));
        TestTrue(TEXT("Rejected writes preserve prior file"), ApexTune::Load(0, 1, Profile) &&
            Profile.Torque == 115.5f && Profile.Strokes.Num() == ApexTune::MaxStrokes);

        FApexTuneProfile Other;
        Other.Return = 72.f;
        TestTrue(TEXT("Independent slot"), ApexTune::Save(0, 4, Other));
        TestTrue(TEXT("Independent car"), ApexTune::Save(1, 1, Other));
        TestTrue(TEXT("Commit car 0 selection"), ApexTune::SetActiveSlot(0, 4));
        TestTrue(TEXT("Commit car 1 selection"), ApexTune::SetActiveSlot(1, 1));
        TestFalse(TEXT("Invalid slot rejected"), ApexTune::SetActiveSlot(0, ApexTune::SlotCount));
        TestFalse(TEXT("Invalid car rejected"), ApexTune::Save(ApexTune::CarCount, 0, Other));
        TestEqual(TEXT("Reload selection"), ApexTune::ActiveSlot(0), 4);
        TestTrue(TEXT("Return to factory"), ApexTune::SetActiveSlot(0, INDEX_NONE));
        TestEqual(TEXT("Factory selection persists"), ApexTune::ActiveSlot(0), INDEX_NONE);
        TestEqual(TEXT("Other car selection persists"), ApexTune::ActiveSlot(1), 1);

        const FString Path = FPaths::Combine(Root, TEXT("car-divo-slot-1.tune"));
        ApexTunePrivate::WithTestRoot(Path, [&]
        {
            TestFalse(TEXT("Unwritable destination fails save"), ApexTune::Save(0, 0, Other));
            TestFalse(TEXT("Unwritable destination fails selection"), ApexTune::SetActiveSlot(0, 0));
        });
        TArray<uint8> Bytes;
        {
            TUniquePtr<IFileHandle> File(Files.OpenRead(*Path));
            if (!TestTrue(TEXT("Open fixture for corruption checks"), File.IsValid())) return;
            Bytes.SetNumUninitialized(int32(File->Size()));
            if (!TestTrue(TEXT("Read fixture"), File->Read(Bytes.GetData(), Bytes.Num()))) return;
        }
        const auto ExpectRejected = [&](const TCHAR* Case, const TArray<uint8>& Data)
        {
            TUniquePtr<IFileHandle> File(Files.OpenWrite(*Path));
            if (!TestTrue(TEXT("Write damaged fixture"), File && File->Write(Data.GetData(), Data.Num()))) return;
            File.Reset();
            TestFalse(Case, ApexTune::Load(0, 1, Other));
            TestEqual(TEXT("Failed read preserves caller output"), Other.Return, 72.f);
        };
        Bytes[8] ^= 1;
        ExpectRejected(TEXT("Checksum mismatch"), Bytes);
        // Keep the CRC valid to exercise the version and count checks themselves.
        const auto RefreshCRC = [&]
        {
            const int32 End = Bytes.Num() - sizeof(uint32);
            uint32 CRC = FCrc::MemCrc32(Bytes.GetData(), End);
            FMemoryWriter Writer(Bytes, true);
            Writer.Seek(End);
            Writer << CRC;
        };
        Bytes[8] ^= 1;
        Bytes[4] = 3;
        RefreshCRC();
        ExpectRejected(TEXT("Unknown version"), Bytes);
        Bytes[4] = 2;
        // v2: 8-byte header, four floats, paint flag, four paint channels, strokes, then the finish float.
        FMemoryWriter Writer(Bytes, true);
        Writer.Seek(8 + 4 * sizeof(float) + 1 + 4 * sizeof(float));
        int32 Excess = ApexTune::MaxStrokes + 1;
        Writer << Excess;
        RefreshCRC();
        ExpectRejected(TEXT("Untrusted count"), Bytes);
        Bytes.SetNum(9);
        ExpectRejected(TEXT("Truncated record"), Bytes);
        Bytes.SetNumZeroed(512 * 1024 + 1);
        ExpectRejected(TEXT("Oversize record"), Bytes);
        TestTrue(TEXT("Other slot survives damage"), ApexTune::Load(0, 4, Loaded) && Loaded.Return == 72.f);
        TestTrue(TEXT("Other car survives damage"), ApexTune::Load(1, 1, Loaded) && Loaded.Return == 72.f);
        // The fourth replacement car uses the same record format and stable-id file name.
        FApexTuneProfile NewCar;
        NewCar.Torque = 112.f;
        NewCar.Return = 63.f;
        NewCar.Finish = .25f;
        TestTrue(TEXT("Fourth car slot saves"), ApexTune::Save(3, 3, NewCar));
        TestTrue(TEXT("Fourth car active slot commits"), ApexTune::SetActiveSlot(3, 3));
        FApexTuneProfile NewLoaded;
        TestTrue(TEXT("Fourth car slot reloads"), ApexTune::Load(3, 3, NewLoaded) &&
            NewLoaded.Torque == 112.f && NewLoaded.Return == 63.f &&
            FMath::IsNearlyEqual(NewLoaded.Finish, .25f, 1e-4f));
        TestEqual(TEXT("Fourth car selection persists"), ApexTune::ActiveSlot(3), 3);
        TestFalse(TEXT("Car index past the roster rejected"), ApexTune::Save(ApexTune::CarCount, 0, Other));
        TestTrue(TEXT("Fourth car record uses its stable id file"),
            Files.FileExists(*FPaths::Combine(Root, TEXT("car-carrera4s-slot-3.tune"))));
        TestTrue(TEXT("Fourth car selection uses its stable id file"),
            Files.FileExists(*FPaths::Combine(Root, TEXT("car-carrera4s-active.tune"))));

        // Saves created by the removed six-car lineup remain on disk untouched, but their
        // numeric file names must never select or load into the new cars.
        const auto WriteLegacyRecord = [&](const FString& Name, uint8 Car, uint8 Slot, int32 ActiveValue)
        {
            TArray<uint8> LegacyBytes;
            FMemoryWriter LegacyWriter(LegacyBytes, true);
            uint32 Magic = 0x454e5554;
            uint16 Version = 2;
            LegacyWriter << Magic << Version << Car << Slot;
            if (Slot == 255)
            {
                int32 Value = ActiveValue;
                LegacyWriter << Value;
            }
            else
            {
                for (float Value : {100.f, 14.f, 100.f, 100.f}) LegacyWriter << Value;
                uint8 Custom = 0;
                float Paint[4] = {1.f, 1.f, 1.f, 1.f};
                int32 StrokeCount = 0;
                float Finish = 0.f;
                LegacyWriter << Custom << Paint[0] << Paint[1] << Paint[2] << Paint[3];
                LegacyWriter << StrokeCount << Finish;
            }
            uint32 CRC = FCrc::MemCrc32(LegacyBytes.GetData(), LegacyBytes.Num());
            LegacyWriter << CRC;
            TUniquePtr<IFileHandle> Out(Files.OpenWrite(*FPaths::Combine(Root, Name)));
            if (Out) Out->Write(LegacyBytes.GetData(), LegacyBytes.Num());
        };
        WriteLegacyRecord(TEXT("car-2-slot-2.tune"), 2, 2, 0);
        WriteLegacyRecord(TEXT("car-2-active.tune"), 2, 255, 1);
        FApexTuneProfile Leaked;
        TestFalse(TEXT("Removed-car numeric slot save is ignored"), ApexTune::Load(2, 2, Leaked));
        TestEqual(TEXT("Removed-car numeric active save is ignored"), ApexTune::ActiveSlot(2), INDEX_NONE);
        WriteLegacyRecord(TEXT("car-5-slot-3.tune"), 5, 3, 0);
        TestFalse(TEXT("Out-of-range legacy car save is ignored"), ApexTune::Load(5, 3, Leaked));

        // Version 1 records (no finish field) must still load and default to gloss.
        FApexTuneProfile BadFinish = Other;
        BadFinish.Finish = 1.5f;
        TestFalse(TEXT("Out-of-range finish rejected"), ApexTune::Save(0, 2, BadFinish));
        BadFinish.Finish = std::numeric_limits<float>::quiet_NaN();
        TestFalse(TEXT("Nonfinite finish rejected"), ApexTune::Save(0, 2, BadFinish));
        TestTrue(TEXT("Fresh version 2 save"), ApexTune::Save(0, 2, Other));
        const FString V2Path = FPaths::Combine(Root, TEXT("car-divo-slot-2.tune"));
        TUniquePtr<IFileHandle> V2File(Files.OpenRead(*V2Path));
        TArray<uint8> V2Bytes;
        if (TestTrue(TEXT("Read v2 fixture"), V2File.IsValid()))
        {
            V2Bytes.SetNumUninitialized(int32(V2File->Size()));
            TestTrue(TEXT("Read v2 bytes"), V2File->Read(V2Bytes.GetData(), V2Bytes.Num()));
            V2File.Reset();
            const int32 V1Size = V2Bytes.Num() - 4; // Drop the trailing finish float.
            TArray<uint8> V1;
            V1.SetNumZeroed(V1Size);
            FMemory::Memcpy(V1.GetData(), V2Bytes.GetData(), V1Size - sizeof(uint32));
            V1[4] = 1; V1[5] = 0; V1[7] = 3; // Version 1 record targeting slot 3.
            const uint32 V1Crc = FCrc::MemCrc32(V1.GetData(), V1Size - sizeof(uint32));
            FMemory::Memcpy(V1.GetData() + V1Size - sizeof(uint32), &V1Crc, sizeof(uint32));
            const FString V1Path = FPaths::Combine(Root, TEXT("car-divo-slot-3.tune"));
            TUniquePtr<IFileHandle> V1File(Files.OpenWrite(*V1Path));
            TestTrue(TEXT("Write v1 fixture"), V1File.IsValid() && V1File->Write(V1.GetData(), V1.Num()));
            V1File.Reset();
            {
                TUniquePtr<IFileHandle> Check(Files.OpenRead(*V1Path));
                TArray<uint8> Back;
                Back.SetNumUninitialized(Check.IsValid() ? int32(Check->Size()) : 0);
                if (Check.IsValid()) Check->Read(Back.GetData(), Back.Num());
                AddInfo(FString::Printf(TEXT("V2=%d V1=%d readback=%d equal=%d ver=%d,%d"),
                    V2Bytes.Num(), V1.Num(), Back.Num(), Back == V1 ? 1 : 0, Back.Num() > 5 ? Back[4] : -1, Back.Num() > 5 ? Back[5] : -1));
            }
            FApexTuneProfile Legacy;
            TestTrue(TEXT("Version 1 saves still load"), ApexTune::Load(0, 3, Legacy));
            TestEqual(TEXT("Version 1 defaults to gloss finish"), Legacy.Finish, 0.f);
            TestEqual(TEXT("Version 1 keeps handling values"), Legacy.Return, Other.Return);
        }
    });
    return !HasAnyErrors();
}
#endif
