#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "StadiumWorkshop.generated.h"
class UStaticMesh;

UCLASS()
class DERBYWORKSHOP_API UStadiumWorkshop : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="SW Night Derby")
    static UStaticMesh* ImportParkMesh(const FString& SourceFile, const FString& PackageName);
};
