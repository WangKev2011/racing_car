#pragma once

#include "Components/ActorComponent.h"
#include "ApexLiveryComponent.generated.h"

struct FApexStroke;
class UProceduralMeshComponent;
class UStaticMeshComponent;

// The owner supplies the selected car's saved strokes after changing its body or editing the canvas.
UCLASS()
class UApexLiveryComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UApexLiveryComponent();
    void Apply(UStaticMeshComponent* Body, int32 CarIndex, const TArray<FApexStroke>& Strokes);

protected:
    virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
    UPROPERTY(Transient)
    TObjectPtr<UProceduralMeshComponent> InkMesh;
};
