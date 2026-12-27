#include "ApexVehicleMesh.h"
#include "PSOPrecache.h"
#include "PSOPrecacheMaterial.h"

void UApexVehicleMesh::PrecachePSOs()
{
#if UE_WITH_PSO_PRECACHING
    if (!FApp::CanEverRender() || !IsComponentPSOPrecachingEnabled() || !IsInGameThread()) return;

    FPSOPrecacheParams Params;
    SetupPrecachePSOParams(Params);
    FMaterialInterfacePSOPrecacheParamsList Materials;
    CollectPSOPrecacheData(Params, Materials);
    TArray<FMaterialPSOPrecacheRequestID> Requests;
    FGraphEventArray Compilation;
    PrecacheMaterialPSOs(Materials, Requests, Compilation);
    // Still warm the pipelines asynchronously. Only the player's rig opts
    // out of per-component proxy deferral. A first draw can wait for its PSO.
    if (!Compilation.IsEmpty()) BoostPSOPriorityOnDraw(Requests);
    SetMaterialPSOPrecacheData(Requests, FGraphEventArray{});
#endif
}
