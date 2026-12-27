#pragma once
#include "ApexRegions.h"

namespace ApexAkinaFoliage
{
// Local route metres. Alternate full arches with lighter, two-sided rows
// around the hairpins and lakeside. Keep the return from the rainforest intact.
enum class EGrove { Maple, Left, Right, Arcade, Avenue };

// Open the downhill side as the driver rounds a spur. The inside row
// remains close to the road, framing the view over the outside rail.
inline bool ValleyWindow(double M, double LatM)
{
    if (LatM > 0.)
        return (M >= 24. && M < 104.) || (M >= 188. && M < 242.) ||
               (M >= 266. && M < 333.) || (M >= 1720. && M < 1810.) ||
               (M >= 2340. && M < 2500.);
    return (M >= 390. && M < 455.) || (M >= 628. && M < 696.) ||
           (M >= 758. && M < 827.) || (M >= 957. && M < 1070.) ||
           (M >= 1170. && M < 1225.) || (M >= 1340. && M < 1450.) ||
           (M >= 1510. && M < 1570.) || (M >= 1630. && M < 1690.) ||
           (M >= 1900. && M < 1970.) || (M >= 2070. && M < 2160.);
}

inline EGrove GroveAt(double M)
{
    if (M < 0. || M * 100. >= ApexRegions::StartCm(ApexRegions::Snow)) return EGrove::Maple;
    if (ValleyWindow(M, 1.)) return EGrove::Left;
    if (ValleyWindow(M, -1.)) return EGrove::Right;
    if (M >= 550. && M < 610.) return EGrove::Right;
    if (M >= 663. && M < 690.) return EGrove::Left;
    if ((M >= 155. && M < 550.) || (M >= 830. && M < 978.) ||
        (M >= 1225. && M < 1295.) || (M >= 1738. && M < 1800.) ||
        (M >= 1910. && M < 2050.) || (M >= 2160. && M < 2330.))
        return EGrove::Arcade;
    return EGrove::Avenue;
}
}
