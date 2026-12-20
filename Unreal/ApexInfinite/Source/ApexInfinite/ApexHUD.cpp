#include "ApexHUD.h"
#include "ApexPreferences.h"
#include "ApexSeasons.h"
#include "ApexCar.h"
#include "ApexPlayerController.h"
#include "ApexRoad.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

namespace
{
// Liang-Barsky 2D line segment clipping against an axis-aligned rectangle.
bool ClipSegment(FVector2f& A, FVector2f& B, float MinX, float MinY, float MaxX, float MaxY)
{
    const float Dx = B.X - A.X;
    const float Dy = B.Y - A.Y;
    float T0 = 0.f;
    float T1 = 1.f;

    auto Clip = [&](float P, float Q) -> bool
    {
        if (FMath::IsNearlyZero(P)) return Q >= 0.f;
        const float R = Q / P;
        if (P < 0.f)
        {
            if (R > T1) return false;
            if (R > T0) T0 = R;
        }
        else
        {
            if (R < T0) return false;
            if (R < T1) T1 = R;
        }
        return true;
    };

    if (!Clip(-Dx, A.X - MinX)) return false;
    if (!Clip(Dx, MaxX - A.X)) return false;
    if (!Clip(-Dy, A.Y - MinY)) return false;
    if (!Clip(Dy, MaxY - A.Y)) return false;

    const FVector2f OrigA = A;
    A = FVector2f(OrigA.X + T0 * Dx, OrigA.Y + T0 * Dy);
    B = FVector2f(OrigA.X + T1 * Dx, OrigA.Y + T1 * Dy);
    return true;
}
}

void AApexHUD::DrawHUD()
{
    Super::DrawHUD();

    APlayerController* OwningPC = GetOwningPlayerController();
    const AApexPlayerController* ApexPC = Cast<AApexPlayerController>(OwningPC);
    const AApexCar* Car = OwningPC ? Cast<AApexCar>(OwningPC->GetPawn()) : nullptr;
    if (!Canvas || !Car) return;

    const EApexPlayState State = ApexPC ? ApexPC->GetPlayState() : EApexPlayState::Driving;

    // Keep HUD completely clear in Garage mode.
    if (State == EApexPlayState::Garage)
    {
        return;
    }

    const float Scale = FMath::Clamp(Canvas->ClipY / 820.f, 0.65f, 1.35f);

    // Upper route preview minimap is shown in Driving only (upper HUD stays clear in Garage & Pause).
    if (State == EApexPlayState::Driving)
    {
        DrawRouteMinimap(Car, Scale);
        DrawOdometer(Car, Scale);
    }

    // Minimal right transparent gauge during Driving.
    if (State == EApexPlayState::Driving)
    {
        DrawRightGauge(Car, ApexPC, Scale);
    }
}

void AApexHUD::DrawRightGauge(const AApexCar* Car, const AApexPlayerController* PC, float Scale)
{
    const float CX = Canvas->ClipX - 118.f * Scale;
    const float CY = Canvas->ClipY - 104.f * Scale;
    const float RpmFrac = FMath::Clamp(Car->RPM() / 8700.f, 0.f, 1.f);

    // Subtle translucent ring arc guide (no opaque backing box).
    constexpr int32 ArcSegs = 40;
    constexpr float StartDeg = 140.f;
    constexpr float SweepDeg = 246.f;
    for (int32 I = 0; I < ArcSegs; ++I)
    {
        const float A0 = FMath::DegreesToRadians(StartDeg + (SweepDeg * I) / ArcSegs);
        const float A1 = FMath::DegreesToRadians(StartDeg + (SweepDeg * (I + 1)) / ArcSegs);
        const float R = 70.f * Scale;
        DrawLine(
            CX + FMath::Cos(A0) * R, CY + FMath::Sin(A0) * R,
            CX + FMath::Cos(A1) * R, CY + FMath::Sin(A1) * R,
            FLinearColor(0.06f, 0.08f, 0.12f, 0.30f), 14.f * Scale);
    }

    // Crisp segmented RPM ticks sweeping ivory -> warm amber -> redline crimson.
    for (int32 I = 0; I <= ArcSegs; ++I)
    {
        const float Frac = float(I) / float(ArcSegs);
        const float Angle = FMath::DegreesToRadians(StartDeg + SweepDeg * Frac);
        const FVector2f Dir(FMath::Cos(Angle), FMath::Sin(Angle));
        const bool bMajor = (I % 5 == 0);
        const float Inner = (bMajor ? 69.f : 74.f) * Scale;
        const float Outer = 83.f * Scale;

        FLinearColor TickCol;
        if (Frac <= RpmFrac)
        {
            if (Frac >= 0.87f)
            {
                TickCol = FLinearColor(0.98f, 0.18f, 0.16f, 0.96f);
            }
            else if (Frac >= 0.72f)
            {
                TickCol = FLinearColor(1.0f, 0.62f, 0.16f, 0.94f);
            }
            else
            {
                TickCol = FLinearColor(0.95f, 0.96f, 0.98f, 0.90f);
            }
        }
        else
        {
            TickCol = (Frac >= 0.87f)
                ? FLinearColor(0.85f, 0.20f, 0.18f, 0.26f)
                : FLinearColor(0.75f, 0.80f, 0.88f, 0.22f);
        }

        DrawLine(
            CX + Dir.X * Inner, CY + Dir.Y * Inner,
            CX + Dir.X * Outer, CY + Dir.Y * Outer,
            TickCol, (bMajor ? 2.4f : 1.7f) * Scale);
    }

    // Crisp glowing crimson RPM indicator tip.
    {
        const float NeedleAngle = FMath::DegreesToRadians(StartDeg + SweepDeg * RpmFrac);
        const FVector2f NDir(FMath::Cos(NeedleAngle), FMath::Sin(NeedleAngle));
        DrawLine(
            CX + NDir.X * (62.f * Scale), CY + NDir.Y * (62.f * Scale),
            CX + NDir.X * (87.f * Scale), CY + NDir.Y * (87.f * Scale),
            FLinearColor(1.0f, 0.24f, 0.16f, 0.98f), 3.0f * Scale);
    }

    // Centered bold digital speed readout with subtle shadow for bright-sky legibility.
    const FString SpeedStr = FString::FromInt(FMath::RoundToInt32(Car->SpeedKmh()));
    float W = 0.f, H = 0.f;
    UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : nullptr;
    UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;

    if (LargeFont)
    {
        GetTextSize(SpeedStr, W, H, LargeFont, 2.05f * Scale);
        DrawText(SpeedStr, FLinearColor(0.f, 0.f, 0.f, 0.55f), CX - W * 0.5f + 1.5f, CY - H * 0.55f + 1.5f, LargeFont, 2.05f * Scale);
        DrawText(SpeedStr, FLinearColor(0.98f, 0.99f, 1.f, 0.96f), CX - W * 0.5f, CY - H * 0.55f, LargeFont, 2.05f * Scale);
    }

    if (SmallFont)
    {
        const FString GearUnit = Car->GearLabel()+TEXT("  KM/H");
        if(Car->DriftAward()>0)
        {
            const FString Award=FString::Printf(TEXT("漂移 +%d    总分 %d"),Car->DriftAward(),Car->DriftScore());
            GetTextSize(Award,W,H,SmallFont,Scale);
            DrawText(Award,FLinearColor(1.f,.84f,.48f),CX-W*.5f,CY-107.f*Scale,SmallFont,Scale);
        }
        GetTextSize(GearUnit, W, H, SmallFont, 0.95f * Scale);
        const FLinearColor GearCol = Car->IsAssisted()
            ? FLinearColor(0.35f, 0.92f, 0.65f, 0.95f)
            : FLinearColor(0.92f, 0.94f, 0.98f, 0.88f);
        DrawText(GearUnit, FLinearColor(0.f, 0.f, 0.f, 0.55f), CX - W * 0.5f + 1.f, CY + 23.f * Scale + 1.f, SmallFont, 0.95f * Scale);
        DrawText(GearUnit, GearCol, CX - W * 0.5f, CY + 23.f * Scale, SmallFont, 0.95f * Scale);

        // Ultra-subtle micro hint below gauge.
        const bool bMuted = PC && PC->IsAudioMuted();
        const FString Hint = FString(bMuted?TEXT("MUTED  |  "):TEXT(""))+GetDefault<UApexPreferences>()->KeyLabel("PauseMenu");
        GetTextSize(Hint, W, H, SmallFont, 0.72f * Scale);
        DrawText(Hint, FLinearColor(0.84f, 0.88f, 0.94f, 0.50f), CX - W * 0.5f, CY + 57.f * Scale, SmallFont, 0.72f * Scale);
    }
}

void AApexHUD::DrawOdometer(const AApexCar* Car, float Scale)
{
    // Sits to the right of the route minimap in the top-left cluster.
    const float MapW = 166.f * Scale;
    const float MapH = 166.f * Scale;
    const float OdoX = 22.f * Scale + MapW + 12.f * Scale;
    const float OdoY = 20.f * Scale;
    const float OdoW = 152.f * Scale;
    const float OdoH = 72.f * Scale;

    DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, 0.44f), OdoX, OdoY, OdoW, OdoH);

    const FLinearColor BorderCol(1.f, 1.f, 1.f, 0.18f);
    DrawLine(OdoX, OdoY, OdoX + OdoW, OdoY, BorderCol, 1.f * Scale);
    DrawLine(OdoX + OdoW, OdoY, OdoX + OdoW, OdoY + OdoH, BorderCol, 1.f * Scale);
    DrawLine(OdoX + OdoW, OdoY + OdoH, OdoX, OdoY + OdoH, BorderCol, 1.f * Scale);
    DrawLine(OdoX, OdoY + OdoH, OdoX, OdoY, BorderCol, 1.f * Scale);

    const FLinearColor Accent(1.f, 0.58f, 0.16f, 0.82f);
    DrawLine(OdoX, OdoY + OdoH, OdoX, OdoY + OdoH - 10.f * Scale, Accent, 2.f * Scale);
    DrawLine(OdoX, OdoY + OdoH, OdoX + 10.f * Scale, OdoY + OdoH, Accent, 2.f * Scale);

    UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;
    UFont* LargeFont = GEngine ? GEngine->GetLargeFont() : nullptr;

    if (SmallFont)
    {
        const FString Label = TEXT("TOTAL  \u603B\u91CC\u7A0B");
        DrawText(Label, FLinearColor(0.88f, 0.92f, 0.97f, 0.78f), OdoX + 9.f * Scale, OdoY + 6.f * Scale, SmallFont, 0.72f * Scale);
    }

    const FString OdoStr = FString::Printf(TEXT("%.2f KM"), Car->TotalKm());
    if (LargeFont)
    {
        float W = 0.f, H = 0.f;
        GetTextSize(OdoStr, W, H, LargeFont, 1.25f * Scale);
        DrawText(OdoStr, FLinearColor(0.f, 0.f, 0.f, 0.55f), OdoX + 9.f * Scale + 1.5f, OdoY + 25.f * Scale + 1.5f, LargeFont, 1.25f * Scale);
        DrawText(OdoStr, FLinearColor(1.0f, 0.64f, 0.18f, 0.98f), OdoX + 9.f * Scale, OdoY + 25.f * Scale, LargeFont, 1.25f * Scale);
    }
}

void AApexHUD::DrawRouteMinimap(const AApexCar* Car, float Scale)
{
    const float MapX = 22.f * Scale;
    const float MapY = 20.f * Scale;
    const float MapW = 166.f * Scale;
    const float MapH = 166.f * Scale;

    // Compact translucent radar glass backdrop + crisp hairline frame.
    DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, 0.44f), MapX, MapY, MapW, MapH);

    const FLinearColor BorderCol(1.f, 1.f, 1.f, 0.18f);
    DrawLine(MapX, MapY, MapX + MapW, MapY, BorderCol, 1.f * Scale);
    DrawLine(MapX + MapW, MapY, MapX + MapW, MapY + MapH, BorderCol, 1.f * Scale);
    DrawLine(MapX + MapW, MapY + MapH, MapX, MapY + MapH, BorderCol, 1.f * Scale);
    DrawLine(MapX, MapY + MapH, MapX, MapY, BorderCol, 1.f * Scale);

    // Subtle amber corner accents.
    const float Corner = 10.f * Scale;
    const FLinearColor Accent(1.f, 0.58f, 0.16f, 0.82f);
    DrawLine(MapX, MapY, MapX + Corner, MapY, Accent, 2.f * Scale);
    DrawLine(MapX, MapY, MapX, MapY + Corner, Accent, 2.f * Scale);
    DrawLine(MapX + MapW - Corner, MapY + MapH, MapX + MapW, MapY + MapH, Accent, 2.f * Scale);
    DrawLine(MapX + MapW, MapY + MapH - Corner, MapX + MapW, MapY + MapH, Accent, 2.f * Scale);

    // Minimal header strip inside top of minimap card.
    UFont* SmallFont = GEngine ? GEngine->GetSmallFont() : nullptr;
    if (SmallFont)
    {
        static const TCHAR* Seasons[ApexSeasons::Count] = { TEXT("SPRING"), TEXT("SUMMER"), TEXT("AUTUMN"), TEXT("WINTER") };
        const int32 SeasonIdx = ApexSeasons::Clamp(Car->CurrentSeason());
        const FString Header = FString::Printf(TEXT("ROUTE  |  %s"), Seasons[SeasonIdx]);
        DrawText(Header, FLinearColor(0.88f, 0.92f, 0.97f, 0.78f), MapX + 9.f * Scale, MapY + 6.f * Scale, SmallFont, 0.72f * Scale);
    }

    // Sample by distance along the route so both legs of a hairpin are visible.
    const FVector CarLoc = Car->GetActorLocation();
    const FVector Fwd3D = Car->GetActorForwardVector();
    FVector2D Fwd(Fwd3D.X, Fwd3D.Y);
    if (!Fwd.Normalize()) Fwd = FVector2D(1.f, 0.f);
    const FVector2D Right(-Fwd.Y, Fwd.X);

    const float OriginX = MapX + MapW * 0.5f;
    const float OriginY = MapY + MapH * 0.73f;
    const float CmToPx = (MapH * 0.62f) / 37000.f;

    const float ClipMinX = MapX + 8.f * Scale;
    const float ClipMaxX = MapX + MapW - 8.f * Scale;
    const float ClipMinY = MapY + 24.f * Scale;
    const float ClipMaxY = MapY + MapH - 8.f * Scale;

    constexpr int32 Samples = 72;
    constexpr double BackDistCm = -9000.0;
    constexpr double AheadDistCm = 52000.0;

    TArray<FVector2f> ScreenPts;
    TArray<float> Curvatures;
    ScreenPts.Reserve(Samples + 1);
    Curvatures.Reserve(Samples + 1);

    for (int32 I = 0; I <= Samples; ++I)
    {
        const double T = double(I) / double(Samples);
        const double Station = Car->RoadStation() + FMath::Lerp(BackDistCm, AheadDistCm, T);
        const FVector Offset = AApexRoad::RoadPointAt(Station) - CarLoc;
        const double Dx = Offset.X;
        const double Dy = Offset.Y;
        const double ForwardCm = Dx * Fwd.X + Dy * Fwd.Y;
        const double RightCm = Dx * Right.X + Dy * Right.Y;

        ScreenPts.Add(FVector2f(
            OriginX + float(RightCm) * CmToPx,
            OriginY - float(ForwardCm) * CmToPx));

        const float Bend = FMath::Clamp(float(FMath::Abs(AApexRoad::CurvatureAt(Station))*5500.), 0.f, 1.f);
        Curvatures.Add(Bend);
    }

    // Collect all clipped route segments first so we render in two clean passes:
    // Pass 1 draws the full dark casing underneath, Pass 2 draws the continuous
    // luminous road ribbon on top (preventing segment overdraw / dotted gaps).
    struct FRouteSeg
    {
        FVector2f A;
        FVector2f B;
        float Fade;
        float Bend;
    };
    TArray<FRouteSeg> Segs;
    Segs.Reserve(Samples);

    for (int32 I = 0; I < Samples; ++I)
    {
        FVector2f A = ScreenPts[I];
        FVector2f B = ScreenPts[I + 1];
        if (!ClipSegment(A, B, ClipMinX, ClipMinY, ClipMaxX, ClipMaxY)) continue;

        const float Progress = float(I) / float(Samples);
        const float Fade = 1.f - FMath::Square(FMath::Max(0.f, (Progress - 0.55f) / 0.45f)) * 0.60f;
        Segs.Add({ A, B, Fade, Curvatures[I] });
    }

    // Pass 1: continuous dark outer road casing.
    for (const FRouteSeg& Seg : Segs)
    {
        DrawLine(Seg.A.X, Seg.A.Y, Seg.B.X, Seg.B.Y,
            FLinearColor(0.04f, 0.06f, 0.10f, 0.68f * Seg.Fade), 6.2f * Scale);
    }

    // Pass 2: continuous colored road course on top of the casing.
    for (const FRouteSeg& Seg : Segs)
    {
        const FLinearColor RoadCol = FMath::Lerp(
            FLinearColor(0.90f, 0.94f, 0.99f, 0.92f * Seg.Fade),
            FLinearColor(1.0f, 0.60f, 0.16f, 0.98f * Seg.Fade),
            Seg.Bend * 0.85f);
        DrawLine(Seg.A.X, Seg.A.Y, Seg.B.X, Seg.B.Y, RoadCol, 3.0f * Scale);
    }

    // Crisp upward-pointing driver chevron marker at (OriginX, OriginY).
    const FVector2f Nose(OriginX, OriginY - 7.5f * Scale);
    const FVector2f LeftWing(OriginX - 5.5f * Scale, OriginY + 5.0f * Scale);
    const FVector2f RightWing(OriginX + 5.5f * Scale, OriginY + 5.0f * Scale);
    const FVector2f Tail(OriginX, OriginY + 2.2f * Scale);
    const FLinearColor MarkerCol(1.0f, 0.64f, 0.18f, 1.f);
    DrawLine(LeftWing.X, LeftWing.Y, Nose.X, Nose.Y, MarkerCol, 2.4f * Scale);
    DrawLine(Nose.X, Nose.Y, RightWing.X, RightWing.Y, MarkerCol, 2.4f * Scale);
    DrawLine(LeftWing.X, LeftWing.Y, Tail.X, Tail.Y, FLinearColor(0.98f, 0.99f, 1.f, 0.95f), 1.8f * Scale);
    DrawLine(RightWing.X, RightWing.Y, Tail.X, Tail.Y, FLinearColor(0.98f, 0.99f, 1.f, 0.95f), 1.8f * Scale);

    // Subtle car model caption directly beneath minimap (only in Driving).
    if (SmallFont)
    {
        const FString Caption = Car->ModelName().ToUpper();
        DrawText(Caption, FLinearColor(0.f, 0.f, 0.f, 0.55f), MapX + 3.f * Scale, MapY + MapH + 7.f * Scale, SmallFont, 0.78f * Scale);
        DrawText(Caption, FLinearColor(0.92f, 0.95f, 0.99f, 0.78f), MapX + 2.f * Scale, MapY + MapH + 6.f * Scale, SmallFont, 0.78f * Scale);
        if (Car->IsFallback())
        {
            DrawText(TEXT("Vehicle mesh missing"), FLinearColor::Yellow, MapX + 2.f * Scale, MapY + MapH + 22.f * Scale, SmallFont, 0.80f * Scale);
        }
    }
}
