#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AApexPlayerController;

/** Top-down livery pad. UV (0,0) is front left, (1,1) is rear right. */
class SApexGraffiti : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SApexGraffiti) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AApexPlayerController>, Controller)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);
};
