#include "ApexTuning.h"

#include "GenericPlatform/GenericPlatformFile.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Templates/UnrealTemplate.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#elif PLATFORM_UNIX || PLATFORM_MAC
#include <cstdio>
#endif

namespace ApexTunePrivate
{
    struct FParameter
    {
        FApexTuneSpec Spec;
        float FApexTuneProfile::*Field;
    };

    static constexpr FParameter Parameters[] = {
        {{TEXT("驱动扭矩（相对原厂 %）"), 60, 140, 100}, &FApexTuneProfile::Torque},
        {{TEXT("松手回正量（%）"), 0, 100, 14}, &FApexTuneProfile::Return},
        {{TEXT("制动力（相对原厂 %）"), 0, 140, 100}, &FApexTuneProfile::Brake},
        {{TEXT("转向响应（相对原厂 %）"), 60, 140, 100}, &FApexTuneProfile::Steering},
    };
    static_assert(UE_ARRAY_COUNT(Parameters) == static_cast<uint8>(EApexTuneParam::Count));

    static bool ValidCar(int32 Car) { return Car >= 0 && Car < ApexTune::CarCount; }
    static bool ValidSlot(int32 Slot) { return Slot >= 0 && Slot < ApexTune::SlotCount; }
    static const TCHAR* CarKeys[] = {
        TEXT("divo"), TEXT("legacy"), TEXT("amggt3"), TEXT("carrera4s"),
        TEXT("aventadorroadster"), TEXT("mclaren600lt"), TEXT("laferrari"), TEXT("utopia")
    };
    static_assert(UE_ARRAY_COUNT(CarKeys) == ApexTune::CarCount);

#if WITH_DEV_AUTOMATION_TESTS
    // Only the calling test thread sees its private child directory.
    static thread_local const FString* TestRoot = nullptr;
    void WithTestRoot(const FString& Root, TFunctionRef<void()> Run)
    {
        TGuardValue<const FString*> Guard(TestRoot, &Root);
        Run();
    }
#endif

    static FString RootDirectory()
    {
#if WITH_DEV_AUTOMATION_TESTS
        if (TestRoot) return *TestRoot;
#endif
        FString Override;
        if (FParse::Value(FCommandLine::Get(), TEXT("-ApexTuneDir="), Override, false))
            return Override.IsEmpty() ? FString() : FPaths::ConvertRelativePathToFull(Override);

        const TCHAR* UserDir = FPlatformProcess::UserSettingsDir();
        return UserDir && *UserDir ? FPaths::Combine(UserDir, TEXT("EndlessDriving")) : FString();
    }

    static FString RecordName(int32 Car, int32 Slot)
    {
        const TCHAR* Key = CarKeys[Car];
        return Slot == INDEX_NONE ? FString::Printf(TEXT("car-%s-active.tune"), Key)
                                  : FString::Printf(TEXT("car-%s-slot-%d.tune"), Key, Slot);
    }

    // v1: magic (u32), version (u16), car and slot (u8 each), payload, CRC32 (u32).
    // v2 appends the paint finish (float) after the artwork and still reads v1 records.
    // Wire slot 255 denotes a selection record, whose payload is one signed int32.
    constexpr uint32 Magic = 0x454e5554; // "TUNE" in little endian
    constexpr uint16 Version = 2;
    constexpr int32 EnvelopeBytes = 12;
    constexpr int32 MaxProfileBytes = 512 * 1024;

    static bool Header(FArchive& Ar, int32 Car, int32 Slot, uint16& FileVersion)
    {
        uint32 FileMagic = Magic;
        FileVersion = Version;
        uint8 FileCar = uint8(Car), FileSlot = uint8(Slot);
        Ar << FileMagic << FileVersion << FileCar << FileSlot;
        return !Ar.IsError() && FileMagic == Magic && (FileVersion == 1 || FileVersion == Version) &&
               FileCar == uint8(Car) && FileSlot == uint8(Slot);
    }

    static bool ReadRecord(int32 Car, int32 Slot, int32 MaxBytes, TFunctionRef<bool(FArchive&, uint16)> Payload)
    {
        const FString Root = RootDirectory();
        if (Root.IsEmpty()) return false;
        const FString Path = FPaths::Combine(Root, RecordName(Car, Slot));
        IPlatformFile& Files = IPlatformFile::GetPlatformPhysical();
        auto Opened = Files.OpenRead(*Path, IPlatformFile::EOpenReadFlags::AllowDelete);
        if (Opened.HasError()) return false;
        TUniquePtr<IFileHandle> File = Opened.StealValue();
        const int64 Size = File->Size();
        if (Size < EnvelopeBytes || Size > MaxBytes) return false;

        TArray<uint8> Bytes;
        Bytes.SetNumUninitialized(int32(Size));
        if (!File->Read(Bytes.GetData(), Size)) return false;
        File.Reset();

        FMemoryReader Reader(Bytes, true);
        const int32 Trailer = Bytes.Num() - sizeof(uint32);
        Reader.Seek(Trailer);
        uint32 Checksum = 0;
        Reader << Checksum;
        if (Reader.IsError() || Checksum != FCrc::MemCrc32(Bytes.GetData(), Trailer)) return false;
        Reader.SetLimitSize(Trailer);
        Reader.Seek(0);
        uint16 FileVersion = 0;
        return Header(Reader, Car, Slot, FileVersion) && Payload(Reader, FileVersion) &&
               !Reader.IsError() && Reader.Tell() == Trailer;
    }

    static bool ReplaceFileOnDisk(const FString& From, const FString& To)
    {
        // Both names are in the same directory. Never unlink the committed copy first.
#if PLATFORM_WINDOWS
        // A reader in another game instance can briefly prevent replacement on NTFS.
        for (int32 Attempt = 0; ; ++Attempt)
        {
            if (::MoveFileExW(*From, *To, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
            const uint32 Error = ::GetLastError();
            if (Attempt == 4 || (Error != ERROR_SHARING_VIOLATION && Error != ERROR_ACCESS_DENIED)) return false;
            FPlatformProcess::SleepNoStats(0.005f);
        }
#elif PLATFORM_UNIX || PLATFORM_MAC
        return std::rename(TCHAR_TO_UTF8(*From), TCHAR_TO_UTF8(*To)) == 0;
#else
        return false;
#endif
    }

    static bool WriteRecord(int32 Car, int32 Slot, TFunctionRef<bool(FArchive&)> Payload)
    {
        TArray<uint8> Bytes;
        FMemoryWriter Writer(Bytes, true);
        uint16 FileVersion = Version;
        if (!Header(Writer, Car, Slot, FileVersion) || !Payload(Writer) || Writer.IsError()) return false;
        uint32 Checksum = FCrc::MemCrc32(Bytes.GetData(), Bytes.Num());
        Writer << Checksum;
        if (Writer.IsError()) return false;

        const FString Root = RootDirectory();
        IPlatformFile& Files = IPlatformFile::GetPlatformPhysical();
        if (Root.IsEmpty() || !Files.CreateDirectoryTree(*Root)) return false;
        const FString Final = FPaths::Combine(Root, RecordName(Car, Slot));
        const FString Temp = Final + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
        TUniquePtr<IFileHandle> File(Files.OpenWrite(*Temp));
        if (!File) return false;
        const bool bFlushed = File->Write(Bytes.GetData(), Bytes.Num()) && File->Flush(true);
        File.Reset();
        if (bFlushed && ReplaceFileOnDisk(Temp, Final)) return true;
        Files.DeleteFile(*Temp);
        return false;
    }

    static bool UnitValue(double Value)
    {
        return FMath::IsFinite(Value) && Value >= 0 && Value <= 1;
    }

    // Never use archive-supplied lengths to allocate before checking the format limits.
    template<typename T>
    static bool ArraySize(FArchive& Ar, TArray<T>& Array, int32 Max)
    {
        int32 N = Array.Num();
        Ar << N;
        if (Ar.IsError() || N < 0 || N > Max) return false;
        if (Ar.IsLoading()) Array.SetNum(N);
        return true;
    }

    static bool ProfilePayload(FArchive& Ar, FApexTuneProfile& Profile, uint16 FileVersion)
    {
        for (const FParameter& Param : Parameters)
        {
            float& V = Profile.*Param.Field;
            Ar << V;
            if (Ar.IsError() || !FMath::IsFinite(V) || V < Param.Spec.Min || V > Param.Spec.Max) return false;
        }

        uint8 Custom = Profile.bCustomPaint ? 1 : 0;
        FLinearColor& Paint = Profile.Paint;
        Ar << Custom << Paint.R << Paint.G << Paint.B << Paint.A;
        if (Ar.IsError() || Custom > 1 || !UnitValue(Paint.R) || !UnitValue(Paint.G) ||
            !UnitValue(Paint.B) || !UnitValue(Paint.A)) return false;
        Profile.bCustomPaint = Custom != 0;

        if (!ArraySize(Ar, Profile.Strokes, ApexTune::MaxStrokes)) return false;
        for (FApexStroke& Stroke : Profile.Strokes)
        {
            Ar << Stroke.Color.R << Stroke.Color.G << Stroke.Color.B << Stroke.Color.A;
            if (!ArraySize(Ar, Stroke.Points, ApexTune::MaxPointsPerStroke)) return false;
            for (FVector2D& P : Stroke.Points)
            {
                // UE5 FVector2D coordinates are doubles. Preserve each normalized point exactly.
                Ar << P.X << P.Y;
                if (Ar.IsError() || !UnitValue(P.X) || !UnitValue(P.Y)) return false;
            }
        }
        if (FileVersion >= 2)
        {
            float Finish = Profile.Finish;
            Ar << Finish;
            if (Ar.IsError() || !UnitValue(Finish)) return false;
            Profile.Finish = Finish;
        }
        else
        {
            Profile.Finish = 0.f;
        }
        return true;
    }
}

const TCHAR* ApexTune::CarKey(int32 Car)
{
    using namespace ApexTunePrivate;
    return ValidCar(Car) ? CarKeys[Car] : TEXT("");
}

const FApexTuneSpec& ApexTune::Spec(EApexTuneParam Param)
{
    using namespace ApexTunePrivate;
    static constexpr FApexTuneSpec Invalid{TEXT("无效参数"), 0, 0, 0};
    const uint8 I = static_cast<uint8>(Param);
    return I < UE_ARRAY_COUNT(Parameters) ? Parameters[I].Spec : Invalid;
}

float FApexTuneProfile::Value(EApexTuneParam Param) const
{
    using namespace ApexTunePrivate;
    const uint8 I = static_cast<uint8>(Param);
    return I < UE_ARRAY_COUNT(Parameters) ? this->*Parameters[I].Field : 0.f;
}

void FApexTuneProfile::SetValue(EApexTuneParam Param, float Percent)
{
    using namespace ApexTunePrivate;
    const uint8 I = static_cast<uint8>(Param);
    if (I >= UE_ARRAY_COUNT(Parameters)) return;
    this->*Parameters[I].Field = Parameters[I].Spec.Clamp(Percent);
}

bool ApexTune::Load(int32 Car, int32 Slot, FApexTuneProfile& Out)
{
    using namespace ApexTunePrivate;
    if (!ValidCar(Car) || !ValidSlot(Slot)) return false;
    FApexTuneProfile Loaded;
    if (!ReadRecord(Car, Slot, MaxProfileBytes, [&](FArchive& Ar, uint16 FileVersion)
        { return ProfilePayload(Ar, Loaded, FileVersion); }))
        return false;
    Out = MoveTemp(Loaded);
    return true;
}

bool ApexTune::Save(int32 Car, int32 Slot, const FApexTuneProfile& Profile)
{
    using namespace ApexTunePrivate;
    if (!ValidCar(Car) || !ValidSlot(Slot) || Profile.Strokes.Num() > MaxStrokes) return false;
    for (const FApexStroke& Stroke : Profile.Strokes)
        if (Stroke.Points.Num() > MaxPointsPerStroke) return false;
    if (!UnitValue(Profile.Finish)) return false;

    FApexTuneProfile Snapshot = Profile;
    return WriteRecord(Car, Slot, [&](FArchive& Ar) { return ProfilePayload(Ar, Snapshot, Version); });
}

int32 ApexTune::ActiveSlot(int32 Car)
{
    using namespace ApexTunePrivate;
    int32 Active = INDEX_NONE;
    const bool bRead = ValidCar(Car) && ReadRecord(Car, INDEX_NONE, EnvelopeBytes + sizeof(Active), [&](FArchive& Ar, uint16)
    {
        Ar << Active;
        return Active == INDEX_NONE || ValidSlot(Active);
    });
    return bRead ? Active : INDEX_NONE;
}

bool ApexTune::SetActiveSlot(int32 Car, int32 Slot)
{
    using namespace ApexTunePrivate;
    if (!ValidCar(Car) || (Slot != INDEX_NONE && !ValidSlot(Slot))) return false;
    return WriteRecord(Car, INDEX_NONE, [&](FArchive& Ar) { Ar << Slot; return !Ar.IsError(); });
}
