#pragma once

class AApexRoad;

namespace ApexPassDetails
{
    /** Refresh after the road has populated its landmark instances. */
    void Update(AApexRoad& Road, double WindowStartCm, double WindowEndCm);
}
