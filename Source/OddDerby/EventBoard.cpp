#include "EventBoard.h"
#include "EventControl.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "ThirdParty/QrCode/qrcodegen.h"

namespace {
using EW=TSharedRef<SWidget>;
const FLinearColor Night(FColor(12,35,33)), Pine(FColor(19,56,51)), LineColor(FColor(87,112,91));
const FLinearColor Cream(FColor(250,244,224)), Gold(FColor(242,198,98)), Pale(FColor(188,210,197));
FSlateFontInfo Face(int Size){
    static TSharedPtr<const FCompositeFont> Font=MakeShared<FCompositeFont>(FName("Regular"),
        FPaths::ProjectContentDir()/TEXT("UI/DerbyKorean.ttf"),EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
    return FSlateFontInfo(Font,Size,FName("Regular"));
}
EW Txt(const FString& S,int Size=17,FLinearColor Color=Cream){
    return SNew(STextBlock).Text(FText::FromString(S)).ColorAndOpacity(Color).Font(Face(Size));
}
EW Live(TFunction<FString()> Fn,int Size=17,FLinearColor Color=Cream){
    return SNew(STextBlock).Text_Lambda([Fn=MoveTemp(Fn)](){return FText::FromString(Fn());}).ColorAndOpacity(Color).Font(Face(Size));
}
EW FitName(EW Label){
    return SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly)
        .HAlign(HAlign_Left).VAlign(VAlign_Center)[Label];
}
EW Box(EW Child,FLinearColor Color=Night,FMargin Pad=FMargin(18)){
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Color).Padding(Pad)[Child];
}
void Row(const TSharedRef<SVerticalBox>& C,EW W,float Space=6){C->AddSlot().AutoHeight().Padding(0,Space,0,0)[W];}
void Col(const TSharedRef<SHorizontalBox>& R,EW W,float Fill=1){R->AddSlot().FillWidth(Fill).Padding(0,0,5,0)[W];}

class SJoinCode final : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SJoinCode) {} SLATE_ARGUMENT(FString, Address) SLATE_END_ARGS()
    void Construct(const FArguments& Args) {
        uint8 Scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(12)];
        if (qrcodegen_encodeText(TCHAR_TO_UTF8(*Args._Address), Scratch, Matrix,
            qrcodegen_Ecc_MEDIUM, 1, 12, qrcodegen_Mask_AUTO, true))
            Side = qrcodegen_getSize(Matrix);
        SetVisibility(EVisibility::HitTestInvisible);
    }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(350,350); }
    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle&,bool) const override {
        const auto* White=FCoreStyle::Get().GetBrush("WhiteBrush");
        FSlateDrawElement::MakeBox(Elements,Layer,Geometry.ToPaintGeometry(),White,ESlateDrawEffect::None,FLinearColor::White);
        if(!Side)return Layer;
        // Four empty modules on every edge give phone cameras a quiet zone.
        const FVector2D Size=Geometry.GetLocalSize();
        const double Pitch=FMath::Min(Size.X,Size.Y)/(Side+8);
        const FVector2D Origin=(Size-FVector2D(Side*Pitch,Side*Pitch))*.5;
        for(int Y=0;Y<Side;++Y){
            for(int X=0;X<Side;){
                if(!qrcodegen_getModule(Matrix,X,Y)){++X;continue;}
                const int Begin=X;
                do{++X;}while(X<Side && qrcodegen_getModule(Matrix,X,Y));
                const FVector2D Pos=Origin+FVector2D(Begin*Pitch,Y*Pitch);
                const FVector2f Run(float((X-Begin)*Pitch),float(Pitch));
                FSlateDrawElement::MakeBox(Elements,Layer+1,Geometry.ToPaintGeometry(Run,FSlateLayoutTransform(FVector2f(Pos))),
                    White,ESlateDrawEffect::None,FLinearColor::Black);
            }
        }
        return Layer+1;
    }
private:
    uint8 Matrix[qrcodegen_BUFFER_LEN_FOR_VERSION(12)]{};
    int Side=0;
};
FString Bib(int Slot){return FString::Printf(TEXT("%02d"),Slot+1);}
FString Record(double Seconds){const int Ms=FMath::RoundToInt(Seconds*1000.);return FString::Printf(TEXT("%d:%02d.%03d"),Ms/60000,(Ms/1000)%60,Ms%1000);}
const FButtonStyle& Theme(bool Primary){
    static const auto Make=[](FColor A,FColor B,FColor D){FButtonStyle S;
        S.SetNormal(FSlateColorBrush(FLinearColor(A))).SetHovered(FSlateColorBrush(FLinearColor(B))).SetPressed(FSlateColorBrush(FLinearColor(D)))
            .SetDisabled(FSlateColorBrush(FLinearColor(FColor(46,65,60))));return S;};
    static const FButtonStyle Light=Make(FColor(242,198,98),FColor(255,221,147),FColor(204,162,75));
    static const FButtonStyle Dark=Make(FColor(33,78,68),FColor(49,100,87),FColor(23,54,48));
    return Primary?Light:Dark;
}
class SDroneTags : public SLeafWidget {
public:
    SLATE_BEGIN_ARGS(SDroneTags){} SLATE_ARGUMENT(AEventControl*,Game) SLATE_END_ARGS()
    void Construct(const FArguments& Args){Game=Args._Game;SetVisibility(EVisibility::HitTestInvisible);}
    FVector2D ComputeDesiredSize(float)const override{return FVector2D(1);}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Draw,int32 Layer,
        const FWidgetStyle&,bool)const override{
        auto* C=Game.Get();if(!C)return Layer;
        const bool Photo=C->Page==EEventPage::Photo;
        if(!Photo && (C->Page!=EEventPage::Race||C->CameraMode!=0||C->ShotName!=TEXT("홈 스트레이트")))return Layer;
        int W=0,H=0;C->GetViewportSize(W,H);if(W<1||H<1)return Layer;
        const FVector2D Size=G.GetLocalSize();const float Scale=FMath::Clamp(float(Size.X/1450.),.65f,2.f);
        if(Photo){
            if(C->LockedFinishLens()){
                const float Center=float(Size.X*.5);
                FSlateDrawElement::MakeLines(Draw,Layer+1,G.ToPaintGeometry(),
                    TArray<FVector2f>{FVector2f(Center,0),FVector2f(Center,Size.Y)},ESlateDrawEffect::None,
                    Night.CopyWithNewOpacity(.72f),true,FMath::Max(1.f,1.55f*Scale));
            }
            for(int Place=0;Place<2;++Place){
                int Slot=0;FVector2D Pixel;if(!C->FinishMarker(Place,Slot,Pixel))continue;
                const FVector2D Nose=Pixel*FVector2D(Size.X/W,Size.Y/H);
                const double Side=Place==0?-1.:1.;const FLinearColor Ink=Place==0?Gold:Cream;
                const FVector2D Tip= Nose+FVector2D(Side*110.*Scale,-95.*Scale);
                const FVector2D Card(157.*Scale,33.*Scale);
                const FVector2D Label(FMath::Clamp(Tip.X-(Place==0?Card.X:0.),4.,Size.X-Card.X-4.),FMath::Clamp(Tip.Y-Card.Y,5.,Size.Y-Card.Y-5.));
                FSlateDrawElement::MakeLines(Draw,Layer+1,G.ToPaintGeometry(),TArray<FVector2f>{FVector2f(Nose),FVector2f(Tip)},ESlateDrawEffect::None,Ink,true,2.f);
                auto White=FCoreStyle::Get().GetBrush("WhiteBrush");
                FSlateDrawElement::MakeBox(Draw,Layer+2,G.ToPaintGeometry(FVector2f(5.*Scale,5.*Scale),FSlateLayoutTransform(FVector2f(Nose)-FVector2f(2.*Scale,2.*Scale))),White,ESlateDrawEffect::None,Ink);
                FSlateDrawElement::MakeBox(Draw,Layer+2,G.ToPaintGeometry(FVector2f(Card),FSlateLayoutTransform(FVector2f(Label))),White,ESlateDrawEffect::None,Night);
                const FString TagText=FString::Printf(TEXT("%d위   %s번"),Place+1,*Bib(Slot));
                FSlateDrawElement::MakeText(Draw,Layer+3,G.ToPaintGeometry(FVector2f(Card),FSlateLayoutTransform(FVector2f(Label+FVector2D(9*Scale,0)))),TagText,Face(FMath::RoundToInt(17*Scale)),ESlateDrawEffect::None,Ink);
            }
            return Layer+3;
        }
        const float Opacity=FMath::SmoothStep(18.,44.,C->Remaining);
        if(Opacity<=0.f)return Layer;
        const FVector2D BadgeSize(28*Scale,20*Scale);
        for(int Slot=0;Slot<C->RaceKinds.Num();++Slot){
            FVector2D Screen;if(!C->NumberPosition(Slot,Screen))continue;
            const FVector2D Anchor=Screen*FVector2D(Size.X/W,Size.Y/H);
            const FVector2D Pos=Anchor-BadgeSize*.5;
            if(Pos.X<0||Pos.Y<0||Pos.X+BadgeSize.X>Size.X||Pos.Y+BadgeSize.Y>Size.Y)continue;
            FSlateDrawElement::MakeBox(Draw,Layer+2,G.ToPaintGeometry(FVector2f(BadgeSize),FSlateLayoutTransform(FVector2f(Pos))),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Night.CopyWithNewOpacity(Opacity));
            FSlateDrawElement::MakeText(Draw,Layer+3,G.ToPaintGeometry(FVector2f(BadgeSize),FSlateLayoutTransform(FVector2f(Pos+FVector2D(3*Scale,-Scale)))),Bib(Slot),Face(FMath::RoundToInt(14*Scale)),ESlateDrawEffect::None,Cream.CopyWithNewOpacity(Opacity));
        }return Layer+3;
    }
private:TWeakObjectPtr<AEventControl> Game;
};
}
void SEventBoard::Construct(const FArguments& A){
    Host=A._Host;
    if(auto* Game=Host.Get()){
        PortraitBrushes.SetNum(Game->Kinds.Num());
        for(int32 Kind=0;Kind<Game->Kinds.Num();++Kind){
            const FString File=FPaths::ProjectContentDir()/FString::Printf(TEXT("Data/FestivalPortraits/%d.jpg"),Kind);
            FImage Source,Thumb;
            if(!FImageUtils::LoadImage(*File,Source)||Source.SizeX<1||Source.SizeY<1)continue;
            const int32 Height=FMath::Max(1,FMath::RoundToInt(240.*Source.SizeY/Source.SizeX));
            FImageCore::ResizeImageAllocDest(Source,Thumb,240,Height);
            if(auto* Texture=FImageUtils::CreateTexture2DFromImage(Thumb)){
                PortraitTextures.Emplace(Texture);
                auto& Brush=PortraitBrushes[Kind];
                Brush.SetResourceObject(Texture);
                Brush.ImageSize=FVector2D(Texture->GetSizeX(),Texture->GetSizeY());
                Brush.DrawAs=ESlateBrushDrawType::Image;
            }
        }
    }
    Refresh();
}
TSharedRef<SWidget> SEventBoard::EntrantChoice(int32 Kind,bool Taken)const{
    AEventControl* Game=Host.Get();
    auto Content=SNew(SHorizontalBox);
    if(PortraitBrushes.IsValidIndex(Kind)&&PortraitBrushes[Kind].GetResourceObject()){
        Content->AddSlot().AutoWidth().Padding(0,0,8,0)[SNew(SBox).WidthOverride(78).HeightOverride(58.5f)
            [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(&PortraitBrushes[Kind])]]];
    }
    auto Label=SNew(SVerticalBox);
    Row(Label,Txt(Bib(Kind),14,Gold),0);
    Row(Label,SNew(STextBlock).Text(FText::FromString(Game->Kinds[Kind]+(Taken?TEXT(" · 선택됨"):TEXT(""))))
        .Font(Face(13)).ColorAndOpacity(Taken?Pale:Cream).AutoWrapText(true),0);
    Content->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Label];
    return SNew(SButton).ButtonStyle(&Theme(false)).IsEnabled(!Taken).ContentPadding(FMargin(4,3)).HAlign(HAlign_Fill)
        .OnHovered_Lambda([Weak=Host,Kind]{if(auto* C=Weak.Get())C->Preview=Kind;})
        .OnClicked_Lambda([Weak=Host,Kind]{if(auto* C=Weak.Get())C->Do("Choose",Kind);return FReply::Handled();})[Content];
}
TSharedRef<SWidget> SEventBoard::Control(const FString& Text,FName Action,int32 Id,bool Highlight,bool Enabled)const{
    return SNew(SButton).ButtonStyle(&Theme(Highlight)).IsEnabled(Enabled).IsFocusable(false).HAlign(HAlign_Center)
        .OnHovered_Lambda([Weak=Host,Action,Id]{if(Action=="Choose")if(auto* G=Weak.Get())if(G->Kinds.IsValidIndex(Id))G->Preview=Id;})
        .ContentPadding(FMargin(11,7)).OnClicked_Lambda([Weak=Host,Action,Id]{if(auto* G=Weak.Get())G->Do(Action,Id);return FReply::Handled();})
        [Txt(Text,16,Highlight?Night:(Enabled?Cream:Pale))];
}
TSharedRef<SWidget> SEventBoard::Numbers()const{return SNew(SDroneTags).Game(Host.Get());}
void SEventBoard::Refresh(){
    auto* G=Host.Get();if(!G)return;
    Edit.Reset();
    BroadcastBrush.SetResourceObject(G->StripTexture());BroadcastBrush.ImageSize=FVector2D(1280,224);BroadcastBrush.DrawAs=ESlateBrushDrawType::Image;
    DetailBrush.SetResourceObject(G->DetailTexture());DetailBrush.ImageSize=FVector2D(832,468);DetailBrush.DrawAs=ESlateBrushDrawType::Image;
    auto Raw=SNew(SOverlay);
    if(G->bSplit){
        auto Split=SNew(SVerticalBox);
        Split->AddSlot().FillHeight(.30f)[SNew(SImage).Image(&BroadcastBrush).Visibility(EVisibility::HitTestInvisible)];
        Split->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(3)[Box(SNullWidget::NullWidget,Gold,FMargin(0))]];
        Split->AddSlot().FillHeight(.70f)[SNullWidget::NullWidget];
        Raw->AddSlot()[Split];
    }
    Raw->AddSlot()[Numbers()];
    auto Surface=SNew(SOverlay);
    if(G->OnTrack() || G->Page==EEventPage::Results){Surface->AddSlot()[Overlay()];}
    else{Surface->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(48,20)[Menu()];}
    if((G->Page==EEventPage::Admin || G->Page==EEventPage::Home) && G->bRoomOpen && !G->Lobby.IsFrozen()){
        const FString Address=G->Lobby.JoinUrl();
        if(!Address.IsEmpty()){
            auto Panel=SNew(SVerticalBox);
            Row(Panel,Txt(TEXT("휴대폰 출전 등록"),24),0);
            Row(Panel,Txt(G->Lobby.IsOnline()?TEXT("카메라로 스캔 · LTE / 5G / Wi-Fi"):TEXT("행사 Wi-Fi 연결 후 카메라로 스캔"),17,Gold),4);
            Row(Panel,SNew(SBox).WidthOverride(350).HeightOverride(350)[SNew(SJoinCode).Address(Address)],12);
            Surface->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(48,20)[Box(Panel,Night,FMargin(18))];
        }
    }
    Raw->AddSlot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(1440).HeightOverride(810)[Surface]]];
    ChildSlot[Raw];
}
TSharedRef<SWidget> SEventBoard::Menu(){
    AEventControl* G=Host.Get();auto V=SNew(SVerticalBox);const auto P=G->Page;
    auto Title=[&](const TCHAR* S){Row(V,Txt(S,34),0);};
    auto TextLine=[&](const FString& S){Row(V,SNew(STextBlock).Text(FText::FromString(S)).Font(Face(16)).ColorAndOpacity(Pale).AutoWrapText(true),5);};
    auto Button=[&](const FString& T,FName A,bool Primary=false,bool Enabled=true){Row(V,Control(T,A,0,Primary,Enabled),7);};
    auto Pair=[&](EW A,EW B){auto R=SNew(SHorizontalBox);Col(R,A);Col(R,B);Row(V,R);};
    const auto Seats=G->Lobby.Seats();
    if(P==EEventPage::Home){
        Row(V,Txt(TEXT("학생회 연말 초청전"),17,Gold),0);Row(V,Txt(TEXT("SW Night Derby"),43),1);
        TextLine(G->bRoomOpen?FString::Printf(TEXT("등록 %d / %d팀"),Seats.Num(),G->Lobby.Capacity()):TEXT("운영진이 접수를 열면 말을 선택하세요."));
        Button(TEXT("참가자 등록"),"Join",true,G->bRoomOpen&&!G->Lobby.IsFrozen()&&Seats.Num()<G->Lobby.Capacity());
        Button(TEXT("개인 설정"),"Personal");Button(TEXT("운영진 관리"),"Admin");Button(TEXT("종료"),"Quit");
    }else if(P==EEventPage::Pin || P==EEventPage::Name){
        const bool Pin=P==EEventPage::Pin;
        Title(Pin?TEXT("운영진 인증"):TEXT("우리 말 이름 짓기"));
        TextLine(Pin?(G->HasPin()?TEXT("행사 PC의 운영 PIN을 입력하세요."):TEXT("이 PC에서 사용할 운영 PIN을 숫자 6자리로 정하세요.")):G->Kinds[G->Preview]+TEXT("  ·  선택을 예약했습니다."));
        if(!Pin && G->Bios.IsValidIndex(G->Preview))TextLine(G->Bios[G->Preview]);
        Row(V,SAssignNew(Edit,SEditableTextBox).Font(Face(20)).IsPassword(Pin)
            .HintText(FText::FromString(Pin?TEXT("숫자 6자리"):TEXT("경기에서 사용할 이름")))
            .OnTextCommitted_Lambda([Weak=Host](const FText& Value,ETextCommit::Type Why){if(Why==ETextCommit::OnEnter)if(auto* C=Weak.Get())C->Submit(Value.ToString());}),16);
        Row(V,SNew(SButton).ButtonStyle(&Theme(true)).HAlign(HAlign_Center).ContentPadding(FMargin(12,8))
            .OnClicked_Lambda([this]{if(Edit)if(auto* C=Host.Get())C->Submit(Edit->GetText().ToString());return FReply::Handled();})[Txt(Pin?TEXT("인증"):TEXT("이 이름으로 등록"),17,Night)]);
        Button(TEXT("돌아가기"),"Back");
    }else if(P==EEventPage::Join){
        Title(TEXT("출전마 선택"));TextLine(TEXT("사진을 선택한 뒤 경주에서 사용할 이름을 지어 주세요."));
        Row(V,SNew(STextBlock).Font(Face(15)).ColorAndOpacity(Gold).WrapTextAt(700)
            .Text_Lambda([G]{return FText::FromString(G->Bios.IsValidIndex(G->Preview)?G->Bios[G->Preview]:FString());}),6);
        for(int Y=0;Y<G->Kinds.Num();Y+=3){auto R=SNew(SHorizontalBox);
            for(int I=Y;I<FMath::Min(Y+3,G->Kinds.Num());++I){const bool Taken=G->Busy(I);
                Col(R,EntrantChoice(I,Taken));}
            Row(V,R,5);
        }Button(TEXT("돌아가기"),"Back");
    }else if(P==EEventPage::Admin){
        Row(V,Txt(TEXT("학생회 운영 데스크"),15,Gold),0);Title(TEXT("경기 관리"));
        if(!G->bRoomOpen){
            TextLine(TEXT("참가 팀 수를 정한 후 접수를 여세요."));
        }else TextLine(FString::Printf(TEXT("등록 %d / %d팀"),Seats.Num(),G->Lobby.Capacity()));
        auto Count=SNew(SHorizontalBox);Col(Count,Control(TEXT("−"),"Capacity",-1,false,G->DesiredPlayers>2));
        Col(Count,Box(Txt(FString::Printf(TEXT("    %d팀"),G->DesiredPlayers),18,Gold),Pine,FMargin(4)));
        Col(Count,Control(TEXT("+"),"Capacity",1,false,G->DesiredPlayers<derby::event::MaxEntrants));Row(V,Count);
        if(!G->bRoomOpen){Button(TEXT("참가 접수 열기"),"Open",true);}
        else{
            for(int Y=0;Y<Seats.Num();Y+=3){auto R=SNew(SHorizontalBox);
                for(int i=Y;i<FMath::Min(Y+3,Seats.Num());++i){
                    const auto& S=Seats[i];auto Identity=SNew(SVerticalBox);
                    Row(Identity,Txt(G->Kinds[S.Kind],12,Pale),0);
                    const FString Team=S.bConfirmed?S.HorseName:FString(TEXT("예약 중"));
                    Row(Identity,FitName(Txt(Team,16)),0);
                    auto Cell=SNew(SHorizontalBox);
                    Cell->AddSlot().FillWidth(1)[Identity];
                    Cell->AddSlot().AutoWidth().VAlign(VAlign_Center)[Txt(TEXT("×"),16,Pale)];
                    Col(R,SNew(SButton).ButtonStyle(&Theme(false)).ContentPadding(FMargin(8,3))
                        .ToolTipText(FText::FromString(G->Kinds[S.Kind]+TEXT(" · ")+Team+TEXT("  /  등록 해제")))
                        .OnClicked_Lambda([Weak=Host,K=S.Kind]{if(auto* C=Weak.Get())C->Do("Release",K);return FReply::Handled();})[Cell]);
                }
                Row(V,R,3);
            }
            if(!G->Lobby.IsOnline() && G->Lobby.JoinUrl().IsEmpty()){
                Pair(Control(TEXT("인터넷 접수 · LTE / 5G"),"Internet",0,true),Control(TEXT("행사 Wi-Fi 접수"),"Lan"));
            }else{
                if(G->Lobby.IsOnline())TextLine(G->Lobby.OnlineStatus());
                if(!G->Lobby.JoinUrl().IsEmpty())TextLine(G->Lobby.JoinUrl());
                Pair(Control(TEXT("접속 주소 복사"),"Copy",0,false,!G->Lobby.JoinUrl().IsEmpty()),Control(TEXT("휴대폰 접수 닫기"),"LanOff"));
            }
            Button(TEXT("출전자 소개 시작"),"Start",true,Seats.Num()==G->DesiredPlayers && !Seats.ContainsByPredicate([](const FEventSeat& S){return !S.bConfirmed;}));
            Pair(Control(TEXT("참가자 화면으로"),"Home"),Control(TEXT("명단 초기화"),"Reset"));
        }
        if(G->bRaceSaved)Button(TEXT("저장한 경기 열기"),"Restore");
        if(!G->bRoomOpen)Button(TEXT("돌아가기"),"Home");
    }else if(P==EEventPage::Reset){
        Title(TEXT("새 명단을 만들까요?"));TextLine(TEXT("현재 말 예약과 참가 이름을 비우고 접수를 다시 엽니다."));
        Pair(Control(TEXT("기존 명단 유지"),"Back"),Control(TEXT("비우고 다시 열기"),"Clear",0,true));
    }else if(P==EEventPage::Personal){
        Title(TEXT("개인 설정"));
        auto Step=[&](const FString& T,FName A,int V0){auto R=SNew(SHorizontalBox);Col(R,Txt(FString::Printf(TEXT("%s  %d"),*T,V0),16),2.3f);Col(R,Control(TEXT("−"),A,-1));Col(R,Control(TEXT("+"),A,1));Row(V,R,9);};
        Step(TEXT("음악 음량"),"Music",FMath::RoundToInt(100*G->MusicGain));Step(TEXT("효과음 음량"),"Fx",FMath::RoundToInt(100*G->EffectsGain));
        Step(TEXT("추적 시야각"),"Fov",FMath::RoundToInt(G->Fov));Button(G->bMuted?TEXT("음소거 해제"):TEXT("음소거"),"Mute");
        auto* Settings=GEngine?GEngine->GetGameUserSettings():nullptr;
        if(Settings){
            Button(TEXT("이 화면에 맞춰 전체 화면"),"FitDisplay");
            auto Size=Settings->GetScreenResolution();Pair(Control(FString::Printf(TEXT("%d × %d"),Size.X,Size.Y),"ScreenRes"),Control(Settings->GetFullscreenMode()==EWindowMode::Windowed?TEXT("창모드"):TEXT("전체 화면"),"FullScreen"));
            int Level=Settings->GetOverallScalabilityLevel();const TCHAR* Labels[]={TEXT("낮음"),TEXT("중간"),TEXT("높음"),TEXT("최고")};
            Pair(Control(FString(TEXT("품질 · "))+(Level>=0&&Level<4?Labels[Level]:TEXT("사용자")),"Quality"),Control(Settings->IsVSyncEnabled()?TEXT("수직 동기화 켜짐"):TEXT("수직 동기화 꺼짐"),"VSync"));
        }
        Pair(Control(G->CameraShake>.5f?TEXT("카메라 흔들림 켜짐"):TEXT("카메라 흔들림 꺼짐"),"Shake"),Control(G->bBlur?TEXT("동작 흐림 켜짐"):TEXT("동작 흐림 꺼짐"),"Blur"));
        Button(TEXT("돌아가기"),"Back",true);
    }
    Row(V,Live([Weak=Host]{auto* C=Weak.Get();return C?C->Notice:FString();},14,Gold),5);
    const float MenuWidth=P==EEventPage::Admin?790.f:P==EEventPage::Join?768.f:P==EEventPage::Home?509.f:440.f;
    return SNew(SBox).WidthOverride(MenuWidth)[Box(V,Night,FMargin(23,19))];
}
TSharedRef<SWidget> SEventBoard::Overlay(){
    auto* G=Host.Get();auto Stage=SNew(SOverlay);
    const bool Result=G->Page==EEventPage::Results,Intro=G->Page==EEventPage::Intro,Photo=G->Page==EEventPage::Photo;
    auto Mark=SNew(SVerticalBox);Row(Mark,Txt(TEXT("SW Night Derby   /   연말 초청전"),14,Gold),0);
    Row(Mark,Live([G,Intro,Photo,Result]{
        if(Result)return FString(TEXT("공식 기록"));
        if(Intro)return FString::Printf(TEXT("출전자 소개    %02d / %02d"),G->IntroSlot+1,G->RaceKinds.Num());
        if(Photo)return FString(TEXT("사진 판정    ×0.18"));
        const int Metres=FMath::Max(0,FMath::CeilToInt(G->Remaining));
        if(G->RaceLength()>derby::CourseLength)
            return FString::Printf(TEXT("%s  ·  %d/2바퀴  ·  잔여 %d m"),*G->ShotName,G->Remaining>derby::CourseLength?1:2,Metres);
        return FString::Printf(TEXT("%s    ·    잔여 %d m"),*G->ShotName,Metres);},17),3);
    Stage->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(23,18)[Box(Mark,Night,FMargin(14,8))];
    if(Result){
        auto V=SNew(SVerticalBox);Row(V,Txt(TEXT("공식 순위"),33),0);
        Row(V,Txt(FString::Printf(TEXT("1·2위 차이   %.3f초"),G->FinishGap),16,Gold),1);
        bool HasLongName=false;
        for(int i=0;i<G->Order.Num();++i){const int Slot=G->Order[i];auto R=SNew(SHorizontalBox);
            HasLongName|=G->NameAt(Slot).Len()>10;
            Col(R,Txt(FString::Printf(TEXT("%d위"),i+1),15,i==0?Gold:Pale),.5);
            Col(R,FitName(Txt(Bib(Slot)+TEXT("   ")+G->NameAt(Slot),16)),2.25);
            Col(R,Txt(Record(G->FinishAt(Slot)),15),1.15);Row(V,R,4);
        }
        Row(V,Control(TEXT("결승 장면 다시 보기"),"Photo",0,true),12);
        auto R=SNew(SHorizontalBox);Col(R,Control(TEXT("경기 전체 다시 보기"),"Replay"));Col(R,Control(TEXT("운영 데스크"),"Admin"));Row(V,R);
        Stage->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(27,15)[SNew(SBox).WidthOverride(HasLongName?695.f:450.f)[Box(V,Night,FMargin(20))]];
    }else if(Intro){
        auto Lower=SNew(SHorizontalBox);
        Lower->AddSlot().AutoWidth().Padding(0,0,5,0)[Box(Live([G]{return Bib(G->IntroSlot);},40,Night),Gold,FMargin(15,2))];
        auto Id=SNew(SVerticalBox);
        Row(Id,FitName(Live([G]{return G->NameAt(G->IntroSlot);},29)),0);Row(Id,Live([G]{int K=G->KindAt(G->IntroSlot);return G->Kinds.IsValidIndex(K)?G->Kinds[K]:FString();},16,Pale),0);
        Col(Lower,Box(Id,Night,FMargin(16,3)),2.8);
        Stage->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(34,38)[SNew(SBox).WidthOverride_Lambda([G]{return FOptionalSize(G->NameAt(G->IntroSlot).Len()>10?750.f:468.f);})[Lower]];
    }else{
        if(G->bSplit){
            Stage->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(23,261,0,0)[Box(Live([G]{
                int S=G->Order.IsValidIndex(G->ScanRank)?G->Order[G->ScanRank]:0;
                return FString::Printf(TEXT("%d위   %s   %s"),G->ScanRank+1,*Bib(S),*G->NameAt(S));},17),Night,FMargin(12,5))];
        }
        const bool AtStripe=!Photo && !G->Arrivals.IsEmpty();
        if(AtStripe){
            const int Count=G->RaceKinds.Num();
            const int Rows=(Count+2)/3;
            auto Panel=SNew(SVerticalBox);
            const FString Heading=G->Arrivals.Num()==Count?TEXT("전원 완주"):TEXT("결승선 통과");
            Row(Panel,Txt(FString::Printf(TEXT("%s    %d / %d팀"),*Heading,G->Arrivals.Num(),Count),20,Gold),0);
            auto Columns=SNew(SHorizontalBox);
            for(int Start=0;Start<Count;Start+=Rows){
                auto Column=SNew(SVerticalBox);
                for(int Rank=Start;Rank<FMath::Min(Start+Rows,Count);++Rank){
                    auto Line=SNew(SHorizontalBox);
                    Line->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(55)[Txt(FString::Printf(TEXT("%d위"),Rank+1),18,Rank==0?Gold:Pale)]];
                    if(G->Arrivals.IsValidIndex(Rank)){
                        const int Slot=G->Arrivals[Rank];
                        Line->AddSlot().FillWidth(1.f)[FitName(Txt(Bib(Slot)+TEXT("번   ")+G->NameAt(Slot),18))];
                    }else{
                        Line->AddSlot().AutoWidth()[Txt(TEXT("—"),18,LineColor)];
                    }
                    Row(Column,Line,1);
                }
                Col(Columns,Column);
            }
            Row(Panel,Columns,3);
            Stage->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(12,0,12,66)[
                SNew(SBox).WidthOverride(Count==2?760.f:1320.f)[Box(Panel,Night.CopyWithNewOpacity(.92f),FMargin(19,8))]];
        }
        if(!Photo && !AtStripe && !G->bSplit && G->CameraMode==0){
            auto Ranking=Live([G]{
                FString Line=TEXT("현재 순위   ");
                for(int Rank=0;Rank<G->Order.Num();++Rank){
                    if(Rank>0)Line+=TEXT("  ›  ");
                    Line+=Bib(G->Order[Rank]);
                }
                return Line;
            },15);
            Stage->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(22,18)[Box(Ranking,Night,FMargin(12,7))];
            if(G->IncidentSlot!=INDEX_NONE && !G->bRearReaction){
                auto Detail=SNew(SVerticalBox);
                const float Width=G->bActionMain?315.f:540.f;
                const FString Label=G->bActionMain?TEXT("전체 대열"):
                    Bib(G->IncidentSlot)+TEXT("번   ")+G->NameAt(G->IncidentSlot);
                Detail->AddSlot().AutoHeight()[Box(Txt(Label,14,Gold),Night,FMargin(8,2))];
                Detail->AddSlot().AutoHeight()[SNew(SBox).WidthOverride(Width).HeightOverride(Width*9.f/16.f)[SNew(SImage).Image(&DetailBrush)]];
                if(G->bActionMain)
                    Stage->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(18,15)[Box(Detail,Gold,FMargin(2))];
                else
                    Stage->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(G->ActionInsetOrigin.X,G->ActionInsetOrigin.Y,0,0)[Box(Detail,Gold,FMargin(2))];
            }
        }
        if(Photo && G->IncidentSlot!=INDEX_NONE){
            auto Jump=SNew(SVerticalBox);
            Jump->AddSlot().AutoHeight()[Box(Txt(Bib(G->IncidentSlot)+TEXT("번  /  결승 도약"),14,Gold),Night,FMargin(8,2))];
            Jump->AddSlot().AutoHeight()[SNew(SBox).WidthOverride(440.f).HeightOverride(247.5f)[SNew(SImage).Image(&DetailBrush)]];
            Stage->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(18,18)[Box(Jump,Gold,FMargin(2))];
        }
        if(Photo){auto V=SNew(SVerticalBox);Row(V,Txt(TEXT("FINISH   /   결승선"),24,Gold),0);
            Row(V,Live([G]{return FString::Printf(TEXT("경기 시각   %s"),*Record(G->Clock));},16),0);
            Stage->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(22,25)[Box(V,Night,FMargin(14,8))];}
        auto R=SNew(SHorizontalBox);
        if(!Photo){Col(R,Control(TEXT("방송"),"Cam",0,G->CameraMode==0));Col(R,Control(TEXT("추적"),"Cam",1,G->CameraMode==1));
            Col(R,Control(TEXT("기수"),"Cam",2,G->CameraMode==2));Col(R,Control(TEXT("◀"),"Target",-1));Col(R,Control(TEXT("▶"),"Target",1));}
        Col(R,Control(G->bPaused?TEXT("재개"):TEXT("일시정지"),"Pause"));
        if(Photo)Col(R,Control(TEXT("결과"),"Results"));
        Stage->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(14,18)[SNew(SBox).WidthOverride(Photo?260:720)[R]];
    }
    if(G->bPaused){
        auto V=SNew(SVerticalBox);Row(V,Txt(TEXT("일시정지"),29),0);
        Row(V,Control(TEXT("경기 계속"),"Pause",0,true));Row(V,Control(TEXT("개인 설정"),"Personal"));Row(V,Control(TEXT("저장 후 타이틀로"),"Leave"));
        Stage->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(330)[Box(V)]];
    }
    return Stage;
}
