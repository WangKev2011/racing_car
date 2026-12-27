#include "ApexTireTrail.h"
#include "ApexCar.h"
#include "ApexEffectGeometry.h"
#include "ApexMudTracks.h"
#include "ApexRegions.h"
#include "ApexSeasons.h"
#include "Materials/MaterialInterface.h"

void UApexTireTrail::BeginPlay()
{
    Super::BeginPlay();
    SetAbsolute(true, true, true);
    SetWorldTransform(FTransform::Identity);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCastShadow(false);
    SetVisibleInRayTracing(false);
    SetVisibility(false);
    SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Cars/Effects/M_TireMist.M_TireMist")));

    Points.SetNumZeroed(Puffs * 4);
    Colors.SetNumZeroed(Puffs * 4);
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    UV.Reserve(Puffs * 4);
    Indices.Reserve(Puffs * 6);
    for (int32 I = 0; I < Puffs * 4; I += 4)
    {
        // Slightly inset radial UVs paired with strongly elongated anisotropic quads
        // form sheared filaments rather than isolated circular blobs.
        UV.Append({FVector2D(0.06, 0.06), FVector2D(0.94, 0.06), FVector2D(0.94, 0.94), FVector2D(0.06, 0.94)});
        Indices.Append({I, I + 1, I + 2, I, I + 2, I + 3});
    }
    CreateMeshSection(0, Points, Indices, {}, UV, Colors, {}, false);
    InitializeWake();
}

void UApexTireTrail::InitializeWake()
{
    WakePoints.SetNumZeroed(WakeRibbonQuads * 4);
    WakeColors.SetNumZeroed(WakeRibbonQuads * 4);
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    UV.Reserve(WakeRibbonQuads * 4);
    Indices.Reserve(WakeRibbonQuads * 6);
    for (int32 Q = 0; Q < WakeRibbonQuads; ++Q)
    {
        const int32 Base = Q * 4;
        // V=0.5 along the continuous wake ribbon eliminates circular dots completely,
        // while U spans [0.04..0.96] across the ribbon width for smooth feathered edges.
        UV.Append({FVector2D(0.04, 0.5), FVector2D(0.96, 0.5), FVector2D(0.96, 0.5), FVector2D(0.04, 0.5)});
        Indices.Append({Base, Base + 1, Base + 2, Base, Base + 2, Base + 3});
    }
    SetMaterial(WakeSection, GetMaterial(0));
    CreateMeshSection(WakeSection, WakePoints, Indices, {}, UV, WakeColors, {}, false);
    SetMeshSectionVisible(WakeSection, false);
}

void UApexTireTrail::ResetWake()
{
    if (bHasWake) SetMeshSectionVisible(WakeSection, false);
    for (int32 W = 0; W < 2; ++W)
    {
        WakeHead[W] = 0;
        WakeCount[W] = 0;
        for (int32 I = 0; I < WakeSlices; ++I) WakeNodes[W][I].bValid = false;
    }
    bWakeSeeded = false;
    bHasWake = false;
}

void UApexTireTrail::ClearTrail()
{
    if (MudTracks) MudTracks->ResetTracks();
    Spray.Reset(*this);
    ResetWake();
    if (bHasPuffs) SetMeshSectionVisible(0, false);
    for (auto& P : Smoke) P.Age = P.Life;
    Carry = SlidingSeconds = 0.f;
    bEmitting = false;
    bHasPuffs = false;
    SetVisibility(false);
}

int32 UApexTireTrail::MudSegmentCount() const { return MudTracks ? MudTracks->SegmentCount() : 0; }
double UApexTireTrail::MudLengthCm() const { return MudTracks ? MudTracks->LengthCm() : 0.; }

void UApexTireTrail::UpdateWake(float Dt, const FVector& Left, const FVector& Right, const FVector& Forward,
    const FVector& Side, const FTransform& View, float Speed, float Density, float Load,
    bool bSnow, bool bMud, bool bDust)
{
    const FVector Patches[2] = {Left, Right};

    // Detect teleports/resets and clear stale ribbon history.
    if (bWakeSeeded && (FVector::DistSquared2D(Left, LastWakePos[0]) > 1800. * 1800.))
    {
        ResetWake();
    }

    // Continuous twin wake ribbons run for:
    // - Snow driving/sliding (real snow powder rooster-tail even at steady cruise speed!)
    // - Rainforest mud/verge driving (low, dark damp spray veil hugging the road)
    // - Sustained asphalt drift (continuous wispy tire smoke core)
    // Note: Desert dust is intentionally left on its existing behavior per user request.
    const float SpeedFactor = FMath::SmoothStep(350.f, 2400.f, Speed);
    const float SnowWake = bSnow ? FMath::Max(SpeedFactor * 0.72f, Density) : 0.f;
    const float MudWake = (bMud && (Density > 0.08f || bDust)) ? FMath::Clamp(Density * 0.75f, 0.f, 0.85f) : 0.f;
    const float DriftWake = (!bSnow && !bMud && !bDust && Load > 0.12f) ? FMath::Clamp(Density * Load, 0.f, 1.f) : 0.f;
    const float ActiveStrength = FMath::Max3(SnowWake, MudWake, DriftWake);

    const double SpacingCm = bSnow ? 52. : bMud ? 46. : 58.;

    if (ActiveStrength > 0.04f && FVector::DistSquared2D(Left, Right) > 100.)
    {
        for (int32 W = 0; W < 2; ++W)
        {
            const bool bNeedPush = !bWakeSeeded || WakeCount[W] == 0
                || FVector::Dist2D(Patches[W], LastWakePos[W]) >= SpacingCm;
            if (!bNeedPush) continue;

            const int32 Slot = WakeHead[W];
            WakeHead[W] = (WakeHead[W] + 1) % WakeSlices;
            WakeCount[W] = FMath::Min(WakeCount[W] + 1, WakeSlices);

            const FVector Outward = (W == 0) ? -Side : Side;
            const FVector Inward = -Outward;
            FWakeNode& N = WakeNodes[W][Slot];
            N.bValid = true;
            N.Age = 0.f;
            N.Right = Side;
            N.NoiseSeed = Random.FRandRange(0.f, 100.f);

            if (bSnow)
            {
                // Snow powder hugs the rear tire, swirls inward into the car's low-pressure diffuser wake,
                // and billows into a cool-shaded powdery rooster-tail plume.
                N.Position = Patches[W] - Forward * 18. + Outward * 4. + FVector::UpVector * 10.;
                N.Velocity = -Forward * (Speed * 0.08) + Inward * (28. + 55. * SpeedFactor)
                    + Outward * Random.FRandRange(-18.f, 32.f)
                    + FVector::UpVector * (24. + 48. * SnowWake);
                N.Life = Random.FRandRange(0.72f, 1.12f);
                N.HalfWidth = 17.f + 12.f * SnowWake;
                N.Height = 14.f + 16.f * SnowWake;
                N.Alpha = (0.34f + 0.30f * SnowWake) * FMath::SmoothStep(200.f, 1200.f, Speed);
                N.CrestColor = FLinearColor(0.90f, 0.95f, 1.00f);
                N.ShadowColor = FLinearColor(0.56f, 0.69f, 0.82f);
            }
            else if (bMud)
            {
                // Low, damp earthy spray ribbon below bumper height — subtle, never fuzzy brown smoke balls.
                N.Position = Patches[W] - Forward * 16. + Outward * 6. + FVector::UpVector * 6.;
                N.Velocity = -Forward * (Speed * 0.05) + Outward * (42. + 35. * MudWake)
                    + FVector::UpVector * (14. + 22. * MudWake);
                N.Life = Random.FRandRange(0.32f, 0.54f);
                N.HalfWidth = 12.f + 7.f * MudWake;
                N.Height = 9.f + 8.f * MudWake;
                N.Alpha = 0.13f + 0.10f * MudWake;
                N.CrestColor = FLinearColor(0.24f, 0.16f, 0.095f);
                N.ShadowColor = FLinearColor(0.11f, 0.072f, 0.042f);
            }
            else
            {
                // Sustained asphalt drift smoke ribbon core.
                N.Position = Patches[W] - Forward * 14. + FVector::UpVector * 12.;
                N.Velocity = Outward * (22. + 38. * Load) + FVector::UpVector * (34. + 42. * Load);
                N.Life = Random.FRandRange(0.75f, 1.15f);
                N.HalfWidth = 32.f + 29.f * Load;
                N.Height = 23.f + 24.f * Load;
                N.Alpha = 0.24f + 0.26f * DriftWake;
                N.CrestColor = FLinearColor(0.76f, 0.80f, 0.84f);
                N.ShadowColor = FLinearColor(0.45f, 0.49f, 0.54f);
            }

            LastWakePos[W] = Patches[W];
        }
        bWakeSeeded = true;
    }

    const FVector Eye = View.GetLocation();
    const FVector ViewSide = View.GetUnitAxis(EAxis::Y);
    const FVector ViewUp = View.GetUnitAxis(EAxis::Z);
    const bool bHadWake = bHasWake;
    bHasWake = false;

    int32 QuadCursor = 0;
    for (int32 W = 0; W < 2; ++W)
    {
        // Advance live wake nodes with drag + upward vortex curl.
        for (int32 I = 0; I < WakeSlices; ++I)
        {
            FWakeNode& N = WakeNodes[W][I];
            if (!N.bValid) continue;
            N.Age += Dt;
            if (N.Age >= N.Life)
            {
                N.bValid = false;
                continue;
            }
            const float DragMul = FMath::Exp(-1.85f * Dt);
            N.Velocity *= double(DragMul);
            N.Position += N.Velocity * double(Dt);
            bHasWake = true;
        }

        // Walk ring buffer from oldest to newest and emit 2 crossed ribbon layers
        // (Layer 0: ground-hugging horizontal wake sheet; Layer 1: billowing vertical plume veil).
        const int32 Oldest = (WakeHead[W] - WakeCount[W] + WakeSlices) % WakeSlices;
        for (int32 Layer = 0; Layer < 2; ++Layer)
        {
            for (int32 SIdx = 0; SIdx < WakeSlices - 1; ++SIdx)
            {
                const int32 V = QuadCursor * 4;
                ++QuadCursor;

                if (SIdx + 1 >= WakeCount[W])
                {
                    WakePoints[V] = WakePoints[V + 1] = WakePoints[V + 2] = WakePoints[V + 3] = Eye;
                    continue;
                }

                const FWakeNode& A = WakeNodes[W][(Oldest + SIdx) % WakeSlices];
                const FWakeNode& B = WakeNodes[W][(Oldest + SIdx + 1) % WakeSlices];
                if (!A.bValid || !B.bValid || FVector::DistSquared(A.Position, B.Position) > 520. * 520.)
                {
                    WakePoints[V] = WakePoints[V + 1] = WakePoints[V + 2] = WakePoints[V + 3] = Eye;
                    continue;
                }

                const float TA = FMath::Clamp(A.Age / FMath::Max(A.Life, 0.01f), 0.f, 1.f);
                const float TB = FMath::Clamp(B.Age / FMath::Max(B.Life, 0.01f), 0.f, 1.f);
                // Smooth head fade-in at the tire + organic noise-modulated tail dissipation.
                const float NoiseA = 0.72f + 0.28f * ApexFX::Fbm1D(A.NoiseSeed + TA * 2.4f);
                const float NoiseB = 0.72f + 0.28f * ApexFX::Fbm1D(B.NoiseSeed + TB * 2.4f);
                const float EnvA = FMath::SmoothStep(0.f, 0.14f, TA) * (1.f - FMath::SmoothStep(0.32f, 1.f, TA)) * NoiseA;
                const float EnvB = FMath::SmoothStep(0.f, 0.14f, TB) * (1.f - FMath::SmoothStep(0.32f, 1.f, TB)) * NoiseB;

                const double ExpandA = 1.0 + (Layer == 0 ? 2.4 : 2.9) * TA;
                const double ExpandB = 1.0 + (Layer == 0 ? 2.4 : 2.9) * TB;

                FVector SpanA, SpanB, OffA, OffB;
                if (Layer == 0)
                {
                    // Ground-hugging horizontal wake sheet fanning smoothly behind each wheel.
                    SpanA = A.Right * (double(A.HalfWidth) * ExpandA);
                    SpanB = B.Right * (double(B.HalfWidth) * ExpandB);
                    OffA = FVector::UpVector * (4. + 18. * TA);
                    OffB = FVector::UpVector * (4. + 18. * TB);
                }
                else
                {
                    // Billowing camera-angled rooster-tail veil rising into the slipstream.
                    const FVector LiftAxis = (FVector::UpVector * 0.78 + ViewUp * 0.22).GetSafeNormal();
                    const FVector SwayA = ViewSide * (FMath::Sin(A.NoiseSeed + TA * 4.2) * 14. * TA);
                    const FVector SwayB = ViewSide * (FMath::Sin(B.NoiseSeed + TB * 4.2) * 14. * TB);
                    SpanA = LiftAxis * (double(A.Height) * ExpandA);
                    SpanB = LiftAxis * (double(B.Height) * ExpandB);
                    OffA = LiftAxis * (double(A.Height) * (0.45 + 0.95 * TA)) + SwayA;
                    OffB = LiftAxis * (double(B.Height) * (0.45 + 0.95 * TB)) + SwayB;
                }

                WakePoints[V] = A.Position + OffA - SpanA;
                WakePoints[V + 1] = A.Position + OffA + SpanA;
                WakePoints[V + 2] = B.Position + OffB + SpanB;
                WakePoints[V + 3] = B.Position + OffB - SpanB;

                const float LayerMul = (Layer == 0) ? 0.92f : 0.76f;
                const float AlphaA = A.Alpha * EnvA * LayerMul;
                const float AlphaB = B.Alpha * EnvB * LayerMul;

                WakeColors[V] = ApexFX::ToTranslucentColor(A.ShadowColor, AlphaA * 0.85f);
                WakeColors[V + 1] = ApexFX::ToTranslucentColor(A.CrestColor, AlphaA);
                WakeColors[V + 2] = ApexFX::ToTranslucentColor(B.CrestColor, AlphaB);
                WakeColors[V + 3] = ApexFX::ToTranslucentColor(B.ShadowColor, AlphaB * 0.85f);
            }
        }
    }

    if (bHadWake != bHasWake) SetMeshSectionVisible(WakeSection, bHasWake);
    if (bHasWake) UpdateMeshSection(WakeSection, WakePoints, {}, {}, WakeColors, {});
}

void UApexTireTrail::Render(float Dt, FVector Left, FVector Right, const FTransform& View,
    float Slip, float Speed, bool bDust, int32 Season)
{
    const float Density = Speed > 90.f ? FMath::Max(Slip, bDust ? .52f : 0.f) : 0.f;
    const bool bSliding = !bDust && Density > .245f;
    SlidingSeconds = FMath::Clamp(SlidingSeconds + Dt * (bSliding ? 1.f : -4.f), 0.f, 2.6f);
    const float Load = bSliding ? FMath::SmoothStep(0.f, 2.6f, SlidingSeconds) : 0.f;
    bool bSnow = false, bMud = false, bDesert = false;
    FVector CarForward = FVector::ForwardVector;
    FVector CarSide = FVector::RightVector;

    // Rolling tires press wet soil even when there is no slide or smoke.
    if (const auto* Car = Cast<AApexCar>(GetOwner()))
    {
        CarForward = Car->GetActorForwardVector().GetSafeNormal2D();
        CarSide = Car->GetActorRightVector().GetSafeNormal2D();
        if (CarForward.IsNearlyZero()) CarForward = FVector::ForwardVector;
        if (CarSide.IsNearlyZero()) CarSide = FVector::RightVector;

        const double S = Car->RoadStation();
        const int32 Region = ApexRegions::Index(S);
        bSnow = Region == ApexRegions::Snow;
        bDesert = Region == ApexRegions::Desert;
        bMud = Region == ApexRegions::Rainforest && ApexRegions::Weight(ApexRegions::Rainforest, S) > .25;
        if (bMud)
        {
            if (!MudTracks)
            {
                MudTracks = NewObject<UApexMudTracks>(GetOwner(), TEXT("RainforestMudTracks"));
                MudTracks->SetupAttachment(Car->GetRootComponent());
                MudTracks->InitializeTracks();
                MudTracks->RegisterComponent();
            }
            MudTracks->Advance(Left, Right, S, Slip);
        }
        else if (MudTracks) MudTracks->ResetTracks();

        if (bMud || bSnow)
        {
            const float SnowRollKick = bSnow ? FMath::SmoothStep(280.f, 2200.f, Speed) * 0.44f : 0.f;
            const float Kick = FMath::Max(FMath::SmoothStep(.09f, .65f, Density) * (.76f + .24f * Load), SnowRollKick);
            Spray.Update(*this, *Car, Dt, Speed, Left, Right, View, bSnow, Kick);
        }
        else Spray.Reset(*this);
    }

    if (!bDesert || bHasWake)
        UpdateWake(Dt, Left, Right, CarForward, CarSide, View, Speed, Density, bDesert ? 0.f : Load, bSnow, bMud, bDust);

    // Distance-coupled boost on snow so rolling snow wisps never break into spaced polka dots,
    // while keeping exact slip-driven buildup on asphalt for ApexDriveTest.
    const float SnowBoost = bSnow ? FMath::SmoothStep(380.f, 2400.f, Speed) * 14.f : 0.f;
    const float MudScale = bMud ? 0.45f : 1.f;
    // Sample rolling rubber smoke by travel as well as slip. Leave snow,
    // mud and loose shoulder particles on their own emission curves.
    const bool bRubber = bSliding && !bSnow && !bMud;
    const float Rate = bRubber ? FMath::Min(72.f, 19.f + Density * 20.f + Load * 16.f + Speed * .007f)
        : (Density * 28.f + (bSliding ? 6.f + 16.f * Load : 0.f)) * MudScale + SnowBoost;
    const float Events = Dt * Rate;
    Carry = Rate > 0.f ? FMath::Min(Carry + Events, 10.f) : 0.f;

    const FVector FromLeft = bEmitting ? LastLeft : Left;
    const FVector FromRight = bEmitting ? LastRight : Right;
    LastLeft = Left;
    LastRight = Right;
    bEmitting = Rate > 0.f;

    if (Carry < 1.f && !bHasPuffs)
    {
        const bool bAnyVisible = Spray.Active > 0 || bHasWake;
        if (IsVisible() != bAnyVisible) SetVisibility(bAnyVisible);
        return;
    }

    while (Carry >= 1.f)
    {
        Carry -= 1.f;
        const float Fraction = FMath::Clamp(1.f - Carry / FMath::Max(Events, .001f), 0.f, 1.f);
        const FVector L = FMath::Lerp(FromLeft, Left, Fraction);
        const FVector R = FMath::Lerp(FromRight, Right, Fraction);
        const FVector Axle = (R - L).GetSafeNormal2D();
        const FVector SafeAxle = Axle.IsNearlyZero() ? CarSide : Axle;

        for (int32 Wheel = 0; Wheel < 2; ++Wheel)
        {
            FPuff& P = Smoke[Next];
            Next = (Next + 1) % Puffs;

            const FVector Outward = Wheel ? SafeAxle : -SafeAxle;
            const FVector Inward = -Outward;
            P.Position = (Wheel ? R : L)
                - CarForward * Random.FRandRange(6.f, 24.f)
                + Outward * Random.FRandRange(-8.f, 12.f)
                + FVector(0., 0., bMud ? 6. : 11.);
            P.Age = 0.f;
            P.Load = Load;
            P.Seed = Random.FRandRange(0.f, 100.f);
            P.Life = Random.FRandRange(.56f, 1.12f) + Load * .67f;

            // Default tire smoke / seasonal shoulder dust.
            const FLinearColor BaseColor = !bDust
                ? FLinearColor(.70f, .74f, .79f)
                : Season == ApexSeasons::Winter ? FLinearColor(.78f, .86f, .92f)
                : Season == 2 ? FLinearColor(.50f, .29f, .16f)
                : FLinearColor(.53f, .42f, .28f);
            P.TopTint = BaseColor * 1.06f;
            P.BottomTint = BaseColor * 0.66f;
            P.SizeScale = 1.f;
            P.Aspect = Random.FRandRange(1.75f, 2.55f);
            P.Drag = 1.45f;
            P.BaseAlpha = 0.44f + 0.24f * Load;
            P.Drift = -CarForward * (Speed * 0.08 + Random.FRandRange(20.f, 65.f))
                + Outward * (bDust ? Random.FRandRange(10.f, 35.f) : Random.FRandRange(18.f, 52.f) * (1.f + Load))
                + FVector::UpVector * Random.FRandRange(44.f, 96.f);
            P.StreakAxis = (-CarForward * 0.85 + Outward * 0.35 + FVector::UpVector * 0.32).GetSafeNormal();

            P.bRubber = bRubber;
            if (bRubber)
            {
                // Two overlapping populations: a low rolling bank and hot,
                // buoyant eddies. The source stays at the actual contact patch.
                const bool bLift = Random.FRand() < .38f;
                const float Light = bLift ? 1.06f : Random.FRandRange(.64f, .88f);
                P.TopTint = FLinearColor(.86f, .89f, .93f) * Light;
                P.BottomTint = FLinearColor(.39f, .43f, .49f) * Light;
                P.SizeScale = Random.FRandRange(1.12f, 2.05f) + Load * .4f;
                P.Aspect = Random.FRandRange(1.14f, 1.58f);
                P.Life = Random.FRandRange(1.f, 1.42f) + Load * .66f;
                P.Drag = 1.2f;
                P.BaseAlpha = .54f + .15f * Density + .11f * Load;
                // Neighbouring particles roll together. One turn per 16 pairs
                // keeps the billows continuous as frame rate and speed change.
                P.Seed = Next * (2.f * PI / 32.f) + Wheel * 2.3f;
                P.StreakAxis = Outward;
                P.Drift = -CarForward * (Speed * .045 + Random.FRandRange(12.f, 65.f))
                    + Outward * Random.FRandRange(-42.f, 118.f) * (1.f + .55f * Load)
                    + FVector::UpVector * (bLift ? Random.FRandRange(134.f, 197.f) : Random.FRandRange(48.f, 94.f));
            }
            else if (bSnow)
            {
                // Elongated wind-sheared snow-powder wisps swirling inward behind the rear wheels.
                P.TopTint = FLinearColor(0.92f, 0.96f, 1.00f);
                P.BottomTint = FLinearColor(0.54f, 0.69f, 0.83f);
                P.SizeScale = Random.FRandRange(0.8f, 1.36f);
                P.Aspect = Random.FRandRange(1.2f, 2.1f);
                P.Life = Random.FRandRange(0.48f, 0.92f) + Load * 0.28f;
                P.Drag = 2.1f;
                P.BaseAlpha = 0.26f + 0.22f * FMath::Max(Density, FMath::SmoothStep(350.f, 2200.f, Speed) * 0.55f);
                P.Drift = -CarForward * (Speed * 0.14 + Random.FRandRange(45.f, 120.f))
                    + Inward * Random.FRandRange(15.f, 75.f)
                    + Outward * Random.FRandRange(-15.f, 60.f)
                    + FVector::UpVector * Random.FRandRange(28.f, 78.f);
                P.StreakAxis = (-CarForward * 0.92 + Outward * 0.22 + FVector::UpVector * 0.26).GetSafeNormal();
            }
            else if (bMud)
            {
                // Low, tight, heavily sheared wet-earth mist streaks near the tire — zero round brown dots!
                P.TopTint = FLinearColor(0.24f, 0.16f, 0.095f);
                P.BottomTint = FLinearColor(0.09f, 0.055f, 0.028f);
                P.SizeScale = Random.FRandRange(0.26f, 0.45f);
                P.Aspect = Random.FRandRange(1.6f, 2.4f);
                P.Life *= 0.34f;
                P.Drag = 2.6f;
                P.BaseAlpha = 0.19f + 0.12f * Density;
                P.Drift = -CarForward * (Speed * 0.12 + Random.FRandRange(35.f, 95.f))
                    + Outward * Random.FRandRange(45.f, 115.f)
                    + FVector::UpVector * Random.FRandRange(18.f, 48.f);
                P.StreakAxis = (-CarForward * 0.82 + Outward * 0.45 + FVector::UpVector * 0.22).GetSafeNormal();
            }
        }
    }

    const FVector ViewForward = View.GetUnitAxis(EAxis::X);
    const FVector ViewSide = View.GetUnitAxis(EAxis::Y);
    const FVector ViewUp = View.GetUnitAxis(EAxis::Z);
    const FVector Eye = View.GetLocation();
    const bool bHadPuffs = bHasPuffs;
    bHasPuffs = false;

    for (int32 I = 0; I < Puffs; ++I)
    {
        FPuff& P = Smoke[I];
        const int32 V = 4 * I;
        P.Age = FMath::Min(P.Age + Dt, P.Life);
        if (P.Age >= P.Life)
        {
            Points[V] = Points[V + 1] = Points[V + 2] = Points[V + 3] = Eye;
            continue;
        }
        bHasPuffs = true;

        const float DragStep = FMath::Exp(-P.Drag * Dt);
        P.Drift *= double(DragStep);
        P.Position += P.Drift * double(Dt);

        const float T = P.Age / FMath::Max(P.Life, 0.01f);
        FVector Center = P.Position;
        if (P.bRubber)
        {
            float Sin, Cos;
            FMath::SinCos(&Sin, &Cos, P.Seed + 4.5f * P.Age);
            const double Curl = FMath::SmoothStep(0.f, .28f, P.Age) * (26. + 40. * T);
            Center += P.StreakAxis * (Cos * Curl);
            Center.Z += (Sin + .35) * Curl + 42. * T;
        }
        const float Spread = FMath::Clamp(P.Life - .67f * P.Load, .56f, 1.12f);
        const float Bloom = P.bRubber ? FMath::SmoothStep(0.f, .19f, P.Age) : 0.f;
        const float BaseRadius = P.SizeScale * (21.f + 20.f * Bloom + 78.f * T + P.Load * (10.f + 38.f * T)) * (.68f + .41f * Spread);

        // Project the puff's wake streak direction onto the camera plane for wind-torn filaments.
        const FVector ProjStreak = ViewSide * FVector::DotProduct(P.StreakAxis, ViewSide)
            + ViewUp * FVector::DotProduct(P.StreakAxis, ViewUp);
        const FVector Major = ProjStreak.SizeSquared() > 1e-4 ? ProjStreak.GetSafeNormal() : ViewSide;
        const FVector Minor = FVector::CrossProduct(Major, ViewForward).GetSafeNormal();

        // Elongate along wake, flatten perpendicular, and add slight organic curl wobble.
        const float Wobble = 0.88f + 0.24f * ApexFX::ValueNoise1D(P.Seed + T * 3.1f);
        const double MajorHalf = double(BaseRadius) * double(P.Aspect) * (0.62 + 0.42 * T) * Wobble;
        const double MinorHalf = double(BaseRadius) * (P.bRubber ? .74 + .21 * T : .48 + .28 * T);

        // Ensure top vertices get the brighter crest color regardless of Major sign.
        const bool bMinorUp = FVector::DotProduct(Minor, ViewUp) >= 0.0;
        const FVector UpAxis = bMinorUp ? Minor : -Minor;
        const FVector W = Major * MajorHalf;
        const FVector H = UpAxis * MinorHalf;

        Points[V] = Center - W - H;
        Points[V + 1] = Center + W - H;
        Points[V + 2] = Center + W * 0.86 + H;
        Points[V + 3] = Center - W * 1.10 + H;

        // A chasing camera can pass through its own wake. Soften only the
        // near-camera particles, keeping a dense trail from the outside.
        const float Envelope = P.bRubber
            ? (1.f - FMath::SmoothStep(.08f, 1.f, T))
                * FMath::SmoothStep(105.f, 345.f, float(FVector::DotProduct(Center - Eye, ViewForward)))
            : FMath::Square(1.f - T);
        const float Alpha = P.BaseAlpha * FMath::Min(1.f, P.Age * 18.f) * Envelope;
        const FColor CBot = ApexFX::ToTranslucentColor(P.BottomTint, Alpha * 0.82f);
        const FColor CTop = ApexFX::ToTranslucentColor(P.TopTint, Alpha);
        Colors[V] = CBot;
        Colors[V + 1] = CBot;
        Colors[V + 2] = CTop;
        Colors[V + 3] = CTop;
    }

    SetVisibility(bHasPuffs || bHasWake || Spray.Active > 0);
    if (bHadPuffs != bHasPuffs) SetMeshSectionVisible(0, bHasPuffs);
    if (bHasPuffs) UpdateMeshSection(0, Points, {}, {}, Colors, {});
}
