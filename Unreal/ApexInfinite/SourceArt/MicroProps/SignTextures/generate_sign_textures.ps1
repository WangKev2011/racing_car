# Generates original high-legibility textures for Micro_SignBlank on:
#   - SM_Micro_ShrineSign.glb    (slot 1: Micro_SignBlank, 0.90 x 0.64 m -> 1440 x 1024)
#   - SM_Micro_RouteMapBoard.glb (slot 1: Micro_SignBlank, 1.76 x 1.07 m -> 1680 x 1024)
#
# UV orientation verified directly from exported GLBs (glTF 2.0 / UE DirectX convention):
#   Top-Left = (0, 0), Top-Right = (1, 0), Bottom-Left = (0, 1), Bottom-Right = (1, 1).
#   Standard upright non-mirrored PNG; import sRGB = true, TA_CLAMP on X and Y.

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$OutDir = $PSScriptRoot
if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Path $OutDir -Force | Out-Null }

function New-Color([int]$r, [int]$g, [int]$b, [int]$a = 255) {
    return [System.Drawing.Color]::FromArgb($a, $r, $g, $b)
}

function Add-PaperGrain([System.Drawing.Bitmap]$bmp, [int]$seed, [int]$strength = 9) {
    $rng = [System.Random]::new($seed)
    $w = $bmp.Width
    $h = $bmp.Height
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    # Subtle horizontal wood/fiber grain lines
    for ($i = 0; $i -lt 260; $i++) {
        $y = $rng.Next(0, $h)
        $alpha = $rng.Next(5, $strength + 8)
        $dark = ($rng.Next(0, 2) -eq 0)
        $col = if ($dark) { New-Color 95 72 48 $alpha } else { New-Color 255 250 238 $alpha }
        $pen = [System.Drawing.Pen]::new($col, [float]($rng.NextDouble() * 2.2 + 0.6))
        $x0 = $rng.Next(-80, $w)
        $len = $rng.Next(120, 520)
        $g.DrawLine($pen, $x0, $y, $x0 + $len, $y + $rng.Next(-3, 4))
        $pen.Dispose()
    }
    # Soft edge weathering vignette (keeps text center clean)
    $edgeBrushTop = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
        [System.Drawing.Rectangle]::new(0, 0, $w, 90),
        (New-Color 62 46 30 55), (New-Color 62 46 30 0), 90.0)
    $g.FillRectangle($edgeBrushTop, 0, 0, $w, 90)
    $edgeBrushTop.Dispose()

    $edgeBrushBot = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
        [System.Drawing.Rectangle]::new(0, $h - 100, $w, 100),
        (New-Color 55 40 24 0), (New-Color 55 40 24 72), 90.0)
    $g.FillRectangle($edgeBrushBot, 0, $h - 100, $w, 100)
    $edgeBrushBot.Dispose()

    $g.Dispose()
}

function Draw-RoundedRect([System.Drawing.Graphics]$g, [System.Drawing.Brush]$fill, [System.Drawing.Pen]$pen,
                          [float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $path = [System.Drawing.Drawing2D.GraphicsPath]::new()
    $d = $r * 2.0
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    if ($null -ne $fill) { $g.FillPath($fill, $path) }
    if ($null -ne $pen)  { $g.DrawPath($pen, $path) }
    $path.Dispose()
}

function Draw-ToriiIcon([System.Drawing.Graphics]$g, [float]$cx, [float]$cy, [float]$sz, [System.Drawing.Color]$col) {
    $br = [System.Drawing.SolidBrush]::new($col)
    # Top kasagi beam (slightly wider)
    $g.FillRectangle($br, $cx - $sz * 0.56, $cy - $sz * 0.44, $sz * 1.12, $sz * 0.13)
    # Lower nuki beam
    $g.FillRectangle($br, $cx - $sz * 0.44, $cy - $sz * 0.19, $sz * 0.88, $sz * 0.09)
    # Pillars
    $g.FillRectangle($br, $cx - $sz * 0.30, $cy - $sz * 0.36, $sz * 0.11, $sz * 0.80)
    $g.FillRectangle($br, $cx + $sz * 0.19, $cy - $sz * 0.36, $sz * 0.11, $sz * 0.80)
    # Center strut
    $g.FillRectangle($br, $cx - $sz * 0.045, $cy - $sz * 0.34, $sz * 0.09, $sz * 0.18)
    $br.Dispose()
}

# =============================================================================================
# 1. T_Micro_ShrineSign.png (1440 x 1024 -> exact 0.90 x 0.64 m aspect ratio)
# =============================================================================================
function Build-ShrineSign {
    $W = 1440; $H = 1024
    $bmp = [System.Drawing.Bitmap]::new($W, $H, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit

    # Warm weathered parchment / hinoki board base
    $bgGrad = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
        [System.Drawing.Rectangle]::new(0, 0, $W, $H),
        (New-Color 239 229 205), (New-Color 225 211 182), 90.0)
    $g.FillRectangle($bgGrad, 0, 0, $W, $H)
    $bgGrad.Dispose()

    $ink       = New-Color 36 28 22
    $inkSoft   = New-Color 84 68 54
    $vermilion = New-Color 178 44 28
    $gold      = New-Color 170 132 60
    $cedar     = New-Color 112 78 48
    $panelBg   = New-Color 247 240 223 210
    $teal      = New-Color 48 106 94

    # Double traditional frame border
    $outerPen = [System.Drawing.Pen]::new($ink, 6.0)
    $innerPen = [System.Drawing.Pen]::new($vermilion, 3.0)
    $g.DrawRectangle($outerPen, 34, 34, $W - 68, $H - 68)
    $g.DrawRectangle($innerPen, 48, 48, $W - 96, $H - 96)

    # Corner square ornaments
    $bVerm = [System.Drawing.SolidBrush]::new($vermilion)
    foreach ($pt in @(@(48, 48), @(($W - 68), 48), @(48, ($H - 68)), @(($W - 68), ($H - 68)))) {
        $g.FillRectangle($bVerm, $pt[0], $pt[1], 20, 20)
    }

    # Header band
    $hdrFill = [System.Drawing.SolidBrush]::new((New-Color 42 32 26))
    $g.FillRectangle($hdrFill, 64, 66, $W - 128, 178)
    $hdrFill.Dispose()

    $goldPen = [System.Drawing.Pen]::new($gold, 3.0)
    $g.DrawRectangle($goldPen, 72, 74, $W - 144, 162)

    # Header emblem (left)
    $circBr = [System.Drawing.SolidBrush]::new((New-Color 241 232 210))
    $g.FillEllipse($circBr, 104, 96, 118, 118)
    $g.DrawEllipse($innerPen, 104, 96, 118, 118)
    Draw-ToriiIcon $g 163 155 76 $vermilion

    # Header title & subtitle
    $fTitleCJK = [System.Drawing.Font]::new('Noto Serif SC', 46, [System.Drawing.FontStyle]::Bold)
    $fTitleEN  = [System.Drawing.Font]::new('Georgia', 28, [System.Drawing.FontStyle]::Bold)
    $fSub      = [System.Drawing.Font]::new('Bahnschrift', 19, [System.Drawing.FontStyle]::Regular)
    $bCream    = [System.Drawing.SolidBrush]::new((New-Color 248 242 226))
    $bGold     = [System.Drawing.SolidBrush]::new($gold)

    $g.DrawString("雲嶺神社", $fTitleCJK, $bCream, 250, 88)
    $g.DrawString("UNREI MOUNTAIN SHRINE", $fTitleEN, $bGold, 575, 112)
    $g.DrawString("花海・雲嶺 参道ご案内   |   SCENIC PASS SHRINE APPROACH   ·   ELEV. 420 M", $fSub, $bCream, 254, 184)

    # Left column: Visitor Etiquette & Guide
    $cardBr = [System.Drawing.SolidBrush]::new($panelBg)
    $cardPen = [System.Drawing.Pen]::new((New-Color 158 136 106), 2.5)
    Draw-RoundedRect $g $cardBr $cardPen 68 272 746 612 12

    $fSecH  = [System.Drawing.Font]::new('Noto Serif SC', 26, [System.Drawing.FontStyle]::Bold)
    $fSecEN = [System.Drawing.Font]::new('Georgia', 17, [System.Drawing.FontStyle]::Bold)
    $fItemH = [System.Drawing.Font]::new('Noto Sans SC', 21, [System.Drawing.FontStyle]::Bold)
    $fBody  = [System.Drawing.Font]::new('Segoe UI', 16.5, [System.Drawing.FontStyle]::Regular)
    $bInk   = [System.Drawing.SolidBrush]::new($ink)
    $bSoft  = [System.Drawing.SolidBrush]::new($inkSoft)

    $g.DrawString("参拝のご案内", $fSecH, $bInk, 100, 294)
    $g.DrawString("VISITOR GUIDE & ETIQUETTE", $fSecEN, $bVerm, 344, 306)
    $divPen = [System.Drawing.Pen]::new($vermilion, 2.5)
    $g.DrawLine($divPen, 100, 354, 782, 354)

    $items = @(
        @("一", "鳥居・参道  TORII & LANTERN APPROACH", "Bow once at the vermilion gate and walk along the", "lantern-lined stone path toward the hillside terrace."),
        @("二", "手水舎  CHOZUYA WATER BASIN", "Purify hands with the bamboo ladle at the granite", "basin before ascending the five stone steps."),
        @("三", "奉納・絵馬  OFFERING BOX & EMA RACK", "Pause at the ribbed offering box or hang a timber", "wish plaque under the copper-roofed ema rack."),
        @("四", "安全運転祈願  SAFE PASSAGE ON THE RIDGE", "Steep mountain hairpins lie ahead beyond Emerald", "Pass. Keep clear of the verge and enjoy the view.")
    )
    $iy = 376
    foreach ($it in $items) {
        $g.FillEllipse($bVerm, 102, $iy + 6, 46, 46)
        $sfC = [System.Drawing.StringFormat]::new()
        $sfC.Alignment = [System.Drawing.StringAlignment]::Center
        $sfC.LineAlignment = [System.Drawing.StringAlignment]::Center
        $fNum = [System.Drawing.Font]::new('Noto Serif SC', 20, [System.Drawing.FontStyle]::Bold)
        $g.DrawString($it[0], $fNum, $bCream, [System.Drawing.RectangleF]::new(102, $iy + 6, 46, 46), $sfC)
        $fNum.Dispose()
        $sfC.Dispose()

        $g.DrawString($it[1], $fItemH, $bInk, 166, $iy)
        $g.DrawString($it[2], $fBody, $bSoft, 168, $iy + 40)
        $g.DrawString($it[3], $fBody, $bSoft, 168, $iy + 68)
        $iy += 122
    }

    # Right column: Precinct Mini-Map & Hanko Seal
    Draw-RoundedRect $g $cardBr $cardPen 842 272 530 612 12
    $g.DrawString("境内案内図", $fSecH, $bInk, 874, 294)
    $g.DrawString("PRECINCT MAP", $fSecEN, $bVerm, 1082, 306)
    $g.DrawLine($divPen, 874, 354, 1340, 354)

    # Precinct diagram box
    $mapBg = [System.Drawing.SolidBrush]::new((New-Color 234 227 208))
    $g.FillRectangle($mapBg, 874, 374, 466, 390)
    $g.DrawRectangle($cardPen, 874, 374, 466, 390)
    $mapBg.Dispose()

    # Scenic road along bottom of diagram (leave center gap for road label)
    $roadBr = [System.Drawing.SolidBrush]::new((New-Color 86 90 94))
    $g.FillRectangle($roadBr, 876, 698, 462, 50)
    $dashPen = [System.Drawing.Pen]::new((New-Color 242 232 188), 3.0)
    $dashPen.DashPattern = [float[]]@(12.0, 10.0)
    $g.DrawLine($dashPen, 886, 723, 982, 723)
    $g.DrawLine($dashPen, 1232, 723, 1328, 723)
    $dashPen.Dispose()
    $roadBr.Dispose()

    # Stone approach path vertically up center
    $pathBr = [System.Drawing.SolidBrush]::new((New-Color 198 190 174))
    $g.FillRectangle($pathBr, 1074, 462, 66, 236)
    $pathBr.Dispose()

    # Steps horizontal lines
    $stepPen = [System.Drawing.Pen]::new($inkSoft, 2.5)
    for ($s = 0; $s -lt 5; $s++) {
        $sy = 510 + $s * 10
        $g.DrawLine($stepPen, 1072, $sy, 1142, $sy)
    }
    $stepPen.Dispose()

    # Shrine building at top
    $roofBr = [System.Drawing.SolidBrush]::new($teal)
    $g.FillRectangle($roofBr, 1022, 398, 170, 62)
    $g.DrawRectangle($outerPen, 1022, 398, 170, 62)
    $roofBr.Dispose()

    # Torii marker on path
    $g.FillRectangle($bVerm, 1054, 646, 106, 16)

    # Lanterns (4 gold dots flanking path)
    foreach ($lp in @(@(1054, 594), @(1146, 594), @(1054, 672), @(1146, 672))) {
        $g.FillEllipse($bGold, $lp[0], $lp[1], 14, 14)
    }
    # Chozuya (left) & Ema Rack (right)
    $waterBr = [System.Drawing.SolidBrush]::new((New-Color 72 132 146))
    $g.FillRectangle($waterBr, 932, 578, 74, 42)
    $g.DrawRectangle($cardPen, 932, 578, 74, 42)
    $waterBr.Dispose()

    $emaBr = [System.Drawing.SolidBrush]::new($cedar)
    $g.FillRectangle($emaBr, 1206, 480, 72, 26)
    $emaBr.Dispose()

    # You are here dot near sign/torii
    $g.FillEllipse($bVerm, 1164, 650, 20, 20)
    $g.DrawEllipse([System.Drawing.Pen]::new((New-Color 255 255 255), 3.0), 1164, 650, 20, 20)

    # Diagram labels
    $fLbl  = [System.Drawing.Font]::new('Segoe UI', 13.5, [System.Drawing.FontStyle]::Bold)
    $fLblW = [System.Drawing.Font]::new('Segoe UI', 13.5, [System.Drawing.FontStyle]::Bold)
    $g.DrawString("MAIN SHRINE", $fLblW, $bCream, 1044, 417)
    $g.DrawString("EMA RACK", $fLbl, $bInk, 1196, 512)
    $g.DrawString("CHOZUYA", $fLbl, $bInk, 926, 626)
    $g.DrawString("STEPS", $fLbl, $bInk, 998, 520)
    $g.DrawString("TORII", $fLbl, $bVerm, 996, 643)
    $g.DrawString("YOU ARE HERE", $fLbl, $bVerm, 1190, 648)
    $g.DrawString("APEX LOOP  ·  KM 0.6", $fLblW, $bCream, 1012, 711)

    # Bottom right info + red hanko seal
    $fNote = [System.Drawing.Font]::new('Segoe UI', 13.5, [System.Drawing.FontStyle]::Regular)
    $g.DrawString("Open Dawn to Dusk · Lanterns at Sunset", $fNote, $bSoft, 874, 788)
    $g.DrawString("Please keep shrine grounds peaceful.", $fNote, $bSoft, 874, 820)

    # Vermilion hanko stamp
    $sealPen = [System.Drawing.Pen]::new($vermilion, 4.0)
    Draw-RoundedRect $g $null $sealPen 1258 780 82 82 6
    $fSeal = [System.Drawing.Font]::new('Noto Serif SC', 24, [System.Drawing.FontStyle]::Bold)
    $sfSeal = [System.Drawing.StringFormat]::new()
    $sfSeal.Alignment = [System.Drawing.StringAlignment]::Center
    $sfSeal.LineAlignment = [System.Drawing.StringAlignment]::Center
    $g.DrawString("雲嶺", $fSeal, $bVerm, [System.Drawing.RectangleF]::new(1258, 782, 82, 80), $sfSeal)
    $sealPen.Dispose(); $fSeal.Dispose(); $sfSeal.Dispose()

    # Footer bar
    $footBr = [System.Drawing.SolidBrush]::new((New-Color 64 49 36))
    $g.FillRectangle($footBr, 68, 902, $W - 136, 54)
    $footBr.Dispose()
    $fFoot = [System.Drawing.Font]::new('Bahnschrift', 18, [System.Drawing.FontStyle]::Bold)
    $g.DrawString("APEX INFINITE SCENIC LOOP    ·    ZONE 01 BLOSSOM PLAINS  →  ZONE 02 EMERALD PASS    ·    DRIVE SAFELY",
                  $fFoot, $bCream, 132, 915)

    # Clean up resources before grain pass
    foreach ($obj in @($outerPen, $innerPen, $goldPen, $divPen, $cardPen, $bVerm, $circBr, $bCream, $bGold, $cardBr, $bInk, $bSoft,
                       $fTitleCJK, $fTitleEN, $fSub, $fSecH, $fSecEN, $fItemH, $fBody, $fLbl, $fLblW, $fNote, $fFoot)) {
        $obj.Dispose()
    }
    $g.Dispose()

    Add-PaperGrain $bmp 1047 10
    $outPath = Join-Path $OutDir 'T_Micro_ShrineSign.png'
    $bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "SAVED $outPath ($W x $H)"
}

# =============================================================================================
# 2. T_Micro_RouteMapBoard.png (1680 x 1024 -> matches 1.76 x 1.07 m aspect ratio)
# =============================================================================================
function Build-RouteMapBoard {
    $W = 1680; $H = 1024
    $bmp = [System.Drawing.Bitmap]::new($W, $H, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit

    # Clean alpine park map parchment background
    $bgGrad = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
        [System.Drawing.Rectangle]::new(0, 0, $W, $H),
        (New-Color 242 235 216), (New-Color 228 220 198), 90.0)
    $g.FillRectangle($bgGrad, 0, 0, $W, $H)
    $bgGrad.Dispose()

    $slate     = New-Color 29 52 46
    $slateMid  = New-Color 48 80 70
    $ink       = New-Color 30 34 32
    $inkSoft   = New-Color 84 90 84
    $cream     = New-Color 248 244 232
    $gold      = New-Color 216 170 68
    $redPin    = New-Color 198 46 38

    # Outer border
    $framePen = [System.Drawing.Pen]::new($slate, 8.0)
    $g.DrawRectangle($framePen, 24, 24, $W - 48, $H - 48)

    # Top header banner
    $bSlate = [System.Drawing.SolidBrush]::new($slate)
    $g.FillRectangle($bSlate, 28, 28, $W - 56, 118)
    $bGold = [System.Drawing.SolidBrush]::new($gold)
    $g.FillRectangle($bGold, 28, 142, $W - 56, 6)

    $bCream = [System.Drawing.SolidBrush]::new($cream)
    $fHdrEN  = [System.Drawing.Font]::new('Bahnschrift', 36, [System.Drawing.FontStyle]::Bold)
    $fHdrCJK = [System.Drawing.Font]::new('Noto Sans SC', 28, [System.Drawing.FontStyle]::Bold)
    $fHdrSub = [System.Drawing.Font]::new('Segoe UI', 16, [System.Drawing.FontStyle]::Regular)
    $g.DrawString("APEX INFINITE SCENIC LOOP", $fHdrEN, $bCream, 60, 40)
    $g.DrawString("9.0 KM  ·  9 BIOME ZONES  ·  4 SEASONS  ·  MOUNTAIN, LAKE & DESERT CIRCUIT", $fHdrSub, $bGold, 62, 102)
    $g.DrawString("无尽驾驶 · 环线导览图", $fHdrCJK, $bCream, 1196, 56)

    # Map canvas area (left)
    $mx = 48; $my = 168; $mw = 1044; $mh = 768
    $mapCardBr = [System.Drawing.SolidBrush]::new((New-Color 234 228 208))
    $mapCardPen = [System.Drawing.Pen]::new((New-Color 146 142 126), 2.5)
    Draw-RoundedRect $g $mapCardBr $mapCardPen $mx $my $mw $mh 10

    # Subtle topographic contour ovals & biome region washes inside map
    $g.SetClip([System.Drawing.Rectangle]::new($mx + 2, $my + 2, $mw - 4, $mh - 4))
    $wash1 = [System.Drawing.SolidBrush]::new((New-Color 235 198 210 55))  # spring blossom
    $wash2 = [System.Drawing.SolidBrush]::new((New-Color 164 212 168 65))  # emerald/alpine mountain
    $wash3 = [System.Drawing.SolidBrush]::new((New-Color 140 202 214 95))  # lake
    $wash4 = [System.Drawing.SolidBrush]::new((New-Color 238 188 128 75))  # desert/gobi
    $wash5 = [System.Drawing.SolidBrush]::new((New-Color 226 156 116 65))  # autumn maple/crimson

    $g.FillEllipse($wash1, 90, 560, 420, 320)
    $g.FillEllipse($wash2, 110, 210, 440, 340)
    $g.FillEllipse($wash2, 560, 210, 420, 310)
    $g.FillEllipse($wash5, 620, 470, 440, 360)
    $g.FillEllipse($wash4, 380, 620, 520, 300)

    # Lakeside Breeze stylized lake
    $lakePts = [System.Drawing.PointF[]]@(
        [System.Drawing.PointF]::new(445, 225),
        [System.Drawing.PointF]::new(565, 200),
        [System.Drawing.PointF]::new(650, 250),
        [System.Drawing.PointF]::new(620, 330),
        [System.Drawing.PointF]::new(515, 345),
        [System.Drawing.PointF]::new(430, 295)
    )
    $g.FillClosedCurve($wash3, $lakePts)
    $lakePen = [System.Drawing.Pen]::new((New-Color 66 138 158 180), 2.5)
    $g.DrawClosedCurve($lakePen, $lakePts)
    $lakePen.Dispose()

    # Subtle contour rings on mountain regions
    $topoPen = [System.Drawing.Pen]::new((New-Color 132 126 106 72), 1.6)
    foreach ($c in @(@(245, 340, 230, 140), @(245, 340, 160, 96), @(245, 340, 92, 54),
                     @(845, 345, 210, 130), @(845, 345, 138, 86), @(845, 345, 76, 48),
                     @(840, 650, 190, 120), @(840, 650, 116, 74))) {
        $g.DrawEllipse($topoPen, $c[0] - $c[2] / 2, $c[1] - $c[3] / 2, $c[2], $c[3])
    }
    $topoPen.Dispose()

    # Subtle grid lines
    $gridPen = [System.Drawing.Pen]::new((New-Color 140 136 120 45), 1.0)
    for ($gx = $mx + 120; $gx -lt $mx + $mw; $gx += 120) { $g.DrawLine($gridPen, $gx, $my, $gx, $my + $mh) }
    for ($gy = $my + 120; $gy -lt $my + $mh; $gy += 120) { $g.DrawLine($gridPen, $mx, $gy, $mx + $mw, $gy) }
    $gridPen.Dispose()

    # 9-Zone Closed Loop waypoints (clockwise starting bottom-left -> up -> top -> right -> bottom)
    $zones = @(
        @{ id=1; km="0.0"; zh="花海平原"; en="Blossom Plains";  col=(New-Color 216 96 142);  pt=@(215, 735); lbl=@(95, 776) },
        @{ id=2; km="1.0"; zh="云岭翠谷"; en="Emerald Pass";    col=(New-Color 62 152 84);   pt=@(185, 455); lbl=@(74, 396) },
        @{ id=3; km="2.0"; zh="湖岸微风"; en="Lakeside Breeze"; col=(New-Color 40 154 148);  pt=@(425, 295); lbl=@(315, 212) },
        @{ id=4; km="3.0"; zh="金色麦浪"; en="Golden Fields";   col=(New-Color 206 154 32);  pt=@(700, 260); lbl=@(628, 192) },
        @{ id=5; km="4.0"; zh="苍翠山岳"; en="Alpine Ridge";    col=(New-Color 36 138 78);   pt=@(940, 395); lbl=@(820, 314) },
        @{ id=6; km="5.0"; zh="赤焰沙海"; en="Scorched Dunes";  col=(New-Color 218 110 38);  pt=@(955, 615); lbl=@(892, 650) },
        @{ id=7; km="6.0"; zh="枫语原野"; en="Maple Meadows";   col=(New-Color 204 86 44);   pt=@(790, 800); lbl=@(726, 840) },
        @{ id=8; km="7.0"; zh="暮色枫岭"; en="Crimson Ridge";   col=(New-Color 184 54 52);   pt=@(525, 825); lbl=@(448, 862) },
        @{ id=9; km="8.0"; zh="流金戈壁"; en="Golden Gobi";     col=(New-Color 198 134 42);  pt=@(330, 815); lbl=@(254, 858) }
    )

    # Dense smooth loop curve (with scenic mountain hairpins)
    $loopPts = [System.Drawing.PointF[]]@(
        [System.Drawing.PointF]::new(215, 735),  # Z1 start
        [System.Drawing.PointF]::new(150, 625),
        [System.Drawing.PointF]::new(225, 540),  # Z2 hairpin wiggle
        [System.Drawing.PointF]::new(165, 455),
        [System.Drawing.PointF]::new(255, 365),
        [System.Drawing.PointF]::new(425, 295),  # Z3 lakeside
        [System.Drawing.PointF]::new(565, 355),  # hugs south lake shore
        [System.Drawing.PointF]::new(700, 260),  # Z4 golden fields
        [System.Drawing.PointF]::new(855, 285),
        [System.Drawing.PointF]::new(940, 395),  # Z5 alpine ridge
        [System.Drawing.PointF]::new(880, 485),  # hairpin
        [System.Drawing.PointF]::new(975, 555),
        [System.Drawing.PointF]::new(955, 615),  # Z6 scorched dunes
        [System.Drawing.PointF]::new(925, 745),
        [System.Drawing.PointF]::new(790, 800),  # Z7 maple meadows
        [System.Drawing.PointF]::new(660, 740),  # Z8 crimson ridge climb
        [System.Drawing.PointF]::new(525, 825),
        [System.Drawing.PointF]::new(330, 815)   # Z9 golden gobi -> back to Z1
    )

    # Road casing (dark outline + warm white inner + dashed centerline)
    $roadOuter = [System.Drawing.Pen]::new((New-Color 40 44 42), 20.0)
    $roadOuter.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    $g.DrawClosedCurve($roadOuter, $loopPts, 0.45, [System.Drawing.Drawing2D.FillMode]::Alternate)

    $roadMid = [System.Drawing.Pen]::new((New-Color 248 242 222), 12.0)
    $roadMid.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    $g.DrawClosedCurve($roadMid, $loopPts, 0.45, [System.Drawing.Drawing2D.FillMode]::Alternate)

    $roadCenter = [System.Drawing.Pen]::new((New-Color 198 76 42), 3.0)
    $roadCenter.DashPattern = [float[]]@(8.0, 6.0)
    $g.DrawClosedCurve($roadCenter, $loopPts, 0.45, [System.Drawing.Drawing2D.FillMode]::Alternate)
    $roadOuter.Dispose(); $roadMid.Dispose(); $roadCenter.Dispose()

    # Draw numbered zone markers & crisp pills around loop
    $fBadge = [System.Drawing.Font]::new('Bahnschrift', 15, [System.Drawing.FontStyle]::Bold)
    $fMapLbl = [System.Drawing.Font]::new('Noto Sans SC', 14.5, [System.Drawing.FontStyle]::Bold)
    $fMapSub = [System.Drawing.Font]::new('Segoe UI', 12, [System.Drawing.FontStyle]::Bold)
    $bInk = [System.Drawing.SolidBrush]::new($ink)
    $bSoft = [System.Drawing.SolidBrush]::new($inkSoft)
    $whitePen = [System.Drawing.Pen]::new((New-Color 255 255 255), 3.0)
    $pillBg = [System.Drawing.SolidBrush]::new((New-Color 252 248 238 225))
    $pillPen = [System.Drawing.Pen]::new((New-Color 110 112 104 180), 1.5)
    $sfC = [System.Drawing.StringFormat]::new()
    $sfC.Alignment = [System.Drawing.StringAlignment]::Center
    $sfC.LineAlignment = [System.Drawing.StringAlignment]::Center

    foreach ($z in $zones) {
        $px = [float]$z.pt[0]; $py = [float]$z.pt[1]
        $lx = [float]$z.lbl[0]; $ly = [float]$z.lbl[1]
        $zBr = [System.Drawing.SolidBrush]::new($z.col)

        # Numbered circle on the road
        $g.FillEllipse($zBr, $px - 18, $py - 18, 36, 36)
        $g.DrawEllipse($whitePen, $px - 18, $py - 18, 36, 36)
        $g.DrawString("0$($z.id)", $fBadge, $bCream, [System.Drawing.RectangleF]::new($px - 18, $py - 17, 36, 36), $sfC)

        # Compact bilingual label pill
        Draw-RoundedRect $g $pillBg $pillPen $lx $ly 174 48 6
        $g.FillRectangle($zBr, $lx + 6, $ly + 8, 6, 32)
        $g.DrawString($z.zh, $fMapLbl, $bInk, $lx + 18, $ly + 4)
        $g.DrawString($z.en, $fMapSub, $bSoft, $lx + 18, $ly + 25)
        $zBr.Dispose()
    }

    # Landmark callouts inside the loop
    $fLand = [System.Drawing.Font]::new('Segoe UI', 13, [System.Drawing.FontStyle]::Bold)
    Draw-ToriiIcon $g 276 520 26 $redPin
    $g.DrawString("UNREI TORII", $fLand, $bInk, 296, 510)
    $g.DrawString("LAKESIDE", $fLand, [System.Drawing.SolidBrush]::new((New-Color 34 102 122)), 510, 268)
    $g.DrawString("LOOKOUT", $fLand, $bInk, 770, 446)
    $g.DrawString("RED ROCK ARCH", $fLand, $bInk, 686, 608)

    # "YOU ARE HERE" pin anchored right on the roadside near Zone 01 rest area
    $bRed = [System.Drawing.SolidBrush]::new($redPin)
    $pinLinePen = [System.Drawing.Pen]::new($redPin, 3.0)
    $g.DrawLine($pinLinePen, 168, 668, 232, 668)
    $pinLinePen.Dispose()
    $g.FillEllipse($bRed, 154, 655, 26, 26)
    $g.DrawEllipse($whitePen, 154, 655, 26, 26)
    Draw-RoundedRect $g $bRed $whitePen 228 650 182 38 6
    $fHere = [System.Drawing.Font]::new('Bahnschrift', 14.5, [System.Drawing.FontStyle]::Bold)
    $g.DrawString("YOU ARE HERE", $fHere, $bCream, [System.Drawing.RectangleF]::new(228, 651, 182, 36), $sfC)

    # Compass Rose (top-left of map)
    $cx = 114; $cy = 238
    $compPen = [System.Drawing.Pen]::new($slate, 2.5)
    $g.DrawEllipse($compPen, $cx - 32, $cy - 32, 64, 64)
    $northTri = [System.Drawing.PointF[]]@(
        [System.Drawing.PointF]::new($cx, $cy - 30),
        [System.Drawing.PointF]::new($cx - 9, $cy),
        [System.Drawing.PointF]::new($cx + 9, $cy)
    )
    $southTri = [System.Drawing.PointF[]]@(
        [System.Drawing.PointF]::new($cx, $cy + 30),
        [System.Drawing.PointF]::new($cx - 9, $cy),
        [System.Drawing.PointF]::new($cx + 9, $cy)
    )
    $g.FillPolygon($bRed, $northTri)
    $g.FillPolygon($bSlate, $southTri)
    $fN = [System.Drawing.Font]::new('Bahnschrift', 15, [System.Drawing.FontStyle]::Bold)
    $g.DrawString("N", $fN, $bRed, $cx - 7, $cy - 54)
    $compPen.Dispose(); $fN.Dispose()

    # Scale bar (bottom-left of map)
    $sx = 74; $sy = 900
    $g.FillRectangle($bSlate, $sx, $sy, 70, 10)
    $g.FillRectangle($bCream, $sx + 70, $sy, 70, 10)
    $g.DrawRectangle([System.Drawing.Pen]::new($slate, 1.5), $sx, $sy, 140, 10)
    $fSc = [System.Drawing.Font]::new('Segoe UI', 12, [System.Drawing.FontStyle]::Bold)
    $g.DrawString("0", $fSc, $bInk, $sx - 4, $sy - 20)
    $g.DrawString("500 m", $fSc, $bInk, $sx + 52, $sy - 20)
    $g.DrawString("1 km", $fSc, $bInk, $sx + 126, $sy - 20)
    $fSc.Dispose()

    $g.ResetClip()

    # Right sidebar: Route Legend (9 Zones) + Elevation Profile
    $rx = 1116; $ry = 168; $rw = 516; $rh = 768
    Draw-RoundedRect $g $mapCardBr $mapCardPen $rx $ry $rw $rh 10

    $g.FillRectangle($bSlate, $rx + 2, $ry + 2, $rw - 4, 52)
    $fSideH = [System.Drawing.Font]::new('Bahnschrift', 20, [System.Drawing.FontStyle]::Bold)
    $g.DrawString("ROUTE ZONES  (0 — 9 KM)", $fSideH, $bCream, $rx + 22, $ry + 14)

    $fLegZH = [System.Drawing.Font]::new('Noto Sans SC', 16, [System.Drawing.FontStyle]::Bold)
    $fLegEN = [System.Drawing.Font]::new('Segoe UI', 13, [System.Drawing.FontStyle]::Regular)
    $fLegKM = [System.Drawing.Font]::new('Consolas', 14, [System.Drawing.FontStyle]::Bold)

    $ly = $ry + 70
    foreach ($z in $zones) {
        $zBr = [System.Drawing.SolidBrush]::new($z.col)
        $g.FillEllipse($zBr, $rx + 20, $ly + 7, 26, 26)
        $g.DrawString("$($z.id)", $fLegKM, $bCream, [System.Drawing.RectangleF]::new($rx + 20, $ly + 7, 26, 26), $sfC)
        $g.DrawString($z.zh, $fLegZH, $bInk, $rx + 56, $ly + 2)
        $g.DrawString($z.en, $fLegEN, $bSoft, $rx + 186, $ly + 8)
        $g.DrawString("KM $($z.km)", $fLegKM, $bSoft, $rx + 422, $ly + 8)
        $sepPen = [System.Drawing.Pen]::new((New-Color 190 184 166), 1.0)
        $g.DrawLine($sepPen, $rx + 20, $ly + 42, $rx + $rw - 20, $ly + 42)
        $sepPen.Dispose(); $zBr.Dispose()
        $ly += 49
    }

    # Elevation Profile chart (lower-right sidebar)
    $ex = $rx + 22; $ey = $ry + 530; $ew = $rw - 44; $eh = 196
    $g.DrawString("ELEVATION PROFILE  /  海拔剖面", [System.Drawing.Font]::new('Bahnschrift', 16, [System.Drawing.FontStyle]::Bold), $bInk, $ex, $ey - 6)

    $chartY = $ey + 28; $chartH = 148
    $chartBg = [System.Drawing.SolidBrush]::new((New-Color 246 242 230))
    $g.FillRectangle($chartBg, $ex, $chartY, $ew, $chartH)
    $g.DrawRectangle($mapCardPen, $ex, $chartY, $ew, $chartH)
    $chartBg.Dispose()

    # Elevation curve (peaks at Z2 Emerald Pass, Z5 Alpine Ridge, Z8 Crimson Ridge)
    $elevVals = @(0.18, 0.25, 0.78, 0.24, 0.22, 0.86, 0.34, 0.28, 0.74, 0.30, 0.18)
    $polyPts = [System.Collections.Generic.List[System.Drawing.PointF]]::new()
    $polyPts.Add([System.Drawing.PointF]::new($ex, $chartY + $chartH))
    $linePts = [System.Collections.Generic.List[System.Drawing.PointF]]::new()
    for ($i = 0; $i -lt $elevVals.Count; $i++) {
        $px = $ex + ($ew * $i / ($elevVals.Count - 1))
        $py = $chartY + $chartH - ($elevVals[$i] * ($chartH - 18))
        $pt = [System.Drawing.PointF]::new($px, $py)
        $polyPts.Add($pt)
        $linePts.Add($pt)
    }
    $polyPts.Add([System.Drawing.PointF]::new($ex + $ew, $chartY + $chartH))

    $elevFill = [System.Drawing.SolidBrush]::new((New-Color 64 128 104 115))
    $g.FillPolygon($elevFill, $polyPts.ToArray())
    $elevPen = [System.Drawing.Pen]::new($slate, 3.5)
    $g.DrawCurve($elevPen, $linePts.ToArray(), 0.35)
    $elevFill.Dispose(); $elevPen.Dispose()

    $fAxis = [System.Drawing.Font]::new('Consolas', 11.5, [System.Drawing.FontStyle]::Bold)
    $g.DrawString("0 km", $fAxis, $bSoft, $ex, $chartY + $chartH + 4)
    $g.DrawString("3 km", $fAxis, $bSoft, $ex + $ew * 0.31, $chartY + $chartH + 4)
    $g.DrawString("6 km", $fAxis, $bSoft, $ex + $ew * 0.63, $chartY + $chartH + 4)
    $g.DrawString("9 km", $fAxis, $bSoft, $ex + $ew - 42, $chartY + $chartH + 4)
    $g.DrawString("680m", $fAxis, $bSoft, $ex + 6, $chartY + 6)
    $g.DrawString("120m", $fAxis, $bSoft, $ex + 6, $chartY + $chartH - 20)
    $fAxis.Dispose()

    # Bottom footer strip
    $g.FillRectangle($bSlate, 28, $H - 74, $W - 56, 46)
    $fFoot = [System.Drawing.Font]::new('Bahnschrift', 16.5, [System.Drawing.FontStyle]::Bold)
    $g.DrawString("SCENIC OVERLOOK & REST AREA   ·   HAIRPIN PASSES AT KM 1.5, 4.5 & 7.5   ·   KEEP RIGHT ON BLIND CRESTS",
                  $fFoot, $bCream, 295, $H - 63)

    foreach ($obj in @($framePen, $bSlate, $bGold, $bCream, $fHdrEN, $fHdrCJK, $fHdrSub, $mapCardBr, $mapCardPen,
                       $wash1, $wash2, $wash3, $wash4, $wash5, $fBadge, $fMapLbl, $fMapSub, $bInk, $bSoft,
                       $whitePen, $pillBg, $pillPen, $sfC, $fLand, $bRed, $fHere, $fSideH, $fLegZH, $fLegEN, $fLegKM, $fFoot)) {
        $obj.Dispose()
    }
    $g.Dispose()

    Add-PaperGrain $bmp 2089 8
    $outPath = Join-Path $OutDir 'T_Micro_RouteMapBoard.png'
    $bmp.Save($outPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "SAVED $outPath ($W x $H)"
}

Build-ShrineSign
Build-RouteMapBoard
