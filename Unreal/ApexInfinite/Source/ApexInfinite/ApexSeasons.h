#pragma once
#include "CoreMinimal.h"

namespace ApexSeasons
{
inline constexpr int32 Winter = 3;
inline constexpr const TCHAR* Names[] = { TEXT("春"), TEXT("夏"), TEXT("秋"), TEXT("冬") };
inline constexpr int32 Count = UE_ARRAY_COUNT(Names);
inline int32 Wrap(int32 Index) { return (Index % Count + Count) % Count; }
inline int32 Clamp(int32 Index) { return FMath::Clamp(Index, 0, Count - 1); }
}
