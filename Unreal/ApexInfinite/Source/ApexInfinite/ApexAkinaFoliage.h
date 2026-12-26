#pragma once
#include "ApexRegions.h"

namespace ApexAkinaFoliage
{
// Local route metres. Alternate full arches with lighter, two-sided rows
// around the hairpins and lakeside. Keep the return from the rainforest intact.
enum class EGrove { Maple, Left, Right, Arcade, Avenue };

inline EGrove GroveAt(double M)
{
    if (M < 0. || M * 100. >= ApexRegions::StartCm(ApexRegions::Snow)) return EGrove::Maple;
    if (M >= 550. && M < 610.) return EGrove::Right;
    if (M >= 663. && M < 690.) return EGrove::Left;
    if ((M >= 155. && M < 550.) || (M >= 830. && M < 978.) ||
        (M >= 1225. && M < 1295.) || (M >= 1738. && M < 1800.) ||
        (M >= 1910. && M < 2050.) || (M >= 2160. && M < 2330.))
        return EGrove::Arcade;
    return EGrove::Avenue;
}
}
