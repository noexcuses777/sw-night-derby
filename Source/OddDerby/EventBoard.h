#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
class UTexture2D;
class AEventControl;
class SEditableTextBox;

class SEventBoard : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SEventBoard) {}
        SLATE_ARGUMENT(AEventControl*,Host)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    void Refresh();
private:
    TWeakObjectPtr<AEventControl> Host;
    TSharedPtr<SEditableTextBox> Edit;
    FSlateBrush BroadcastBrush,DetailBrush;
    TArray<TStrongObjectPtr<UTexture2D>> PortraitTextures;
    TArray<FSlateBrush> PortraitBrushes;
    TSharedRef<SWidget> EntrantChoice(int32 Kind,bool Taken) const;
    TSharedRef<SWidget> Control(const FString& Text,FName Action,int32 Number=0,bool Highlight=false,bool Enabled=true) const;
    TSharedRef<SWidget> Menu();
    TSharedRef<SWidget> Overlay();
    TSharedRef<SWidget> Numbers() const;
};
