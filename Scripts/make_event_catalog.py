"""Write editable participant choices and link each to its actual UE skin and actions."""
import json
from pathlib import Path

root=Path(__file__).resolve().parents[1]
field=root/"ArtSource/EventField"
data=root/"Content/Data"
# display type, species rig, introduction, signature, silks, rider animation, stride metres
cast=[
 ("초밥걸음 삼관마","Classic","세 번의 우승을 거둔 갈색 경주마. 뒷다리로 서면 주로가 옆걸음 무대가 된다.","옆걸음 질주","#194D8A","Celebrate",4.05),
 ("장미 가면 백마","Rose","선명한 장미 가면과 격자 다리 보호대. 옆을 흘겨보고 꽃잎 사이로 발을 바꾼다.","장미 스텝","#BB3051","Wave",4.12),
 ("리젠트 흑마","Regent","검은 갈기를 리젠트로 빗어 올렸다. 높은 핸들을 틀며 직선에서 S자로 치고 나온다.","지그재그 추격","#374556","Cape",4.21),
 ("쌍둥이 리무진마","Limo","두 기수가 차례로 안장에 올라선다. 한 발로 박자를 짚고 반대쪽 장화를 차며 서로의 춤을 받아친다.","안장 위 쌍둥이 스텝","#8E4E9F","Pedal",5.33),
 ("붉은 망토 뿔말","Bell","휘어진 두 뿔과 황동 장식 마구. 붉은 천이 펼쳐지면 머리를 낮추고 돌진한다.","망토 돌진","#BD3929","Cape",4.7),
 ("사바나 얼룩마","Tempo","짧게 선 갈기와 선명한 줄무늬. 기수의 손짓에 맞춰 무릎을 높이 올린다.","얼룩 리듬","#25726A","Wave",4.56),
 ("장대목 경주마","Tower","말 귀와 주둥이 아래로 유난히 긴 목이 이어진다. 무늬가 새겨진 목을 천천히 들어 올린다.","장대목 스윙","#99672D","Celebrate",4.46),
 ("앞뒤짝 조립마","Costume","앞사람은 말머리, 뒷사람은 꼬리. 박자가 맞으면 한 필입니다.","이음새 대소동","#A44A49","Bow",3.28),
 ("쌍발 제트 리젠트마","Gold","금빛 갈기를 낮추면 양쪽 뒷안장의 부스터가 점화된다. 두 줄기 불꽃과 함께 대열을 파고든다.","쌍발 제트 점화","#AB6B22","Flag",4.52),
 ("흉내쟁이 포니","Pony","짧고 튼튼한 다리와 큰 이마를 가진 작은 말. 앞선 팀을 흉내 낸 뒤 한 번 더 튄다.","복사 뜀뛰기","#2B8E92","Pedal",3.36),
 ("말가면 코끼리","Tuba","긴 코끝에 말 귀와 고삐를 갖춘 말머리 가면을 썼다. 코가 움직일 때마다 가면도 인사한다.","가면 코 스윙","#A66043","Flag",5.45),
 ("드럼통 종이말","Barrel","두 사람의 운동화는 땅을 딛고, 그 사이에 걸친 금속 드럼통만 한 바퀴 굴러간다.","발만 남은 드럼통","#496977","Bow",3.40),
 ("동전 태엽 목마","Clockwork","황동 열쇠를 등 뒤에 단 목마. 동전 한 닢이 들어가면 스프링이 늘어나고 흔들판이 빠르게 움직인다.","동전 한 판 더","#008782","Carrot",3.38),
 ("삼륜 변신 경주마","Cyclecar","크롬 펜더와 세 바퀴를 접어 올린 적갈색 말. 마지막 기어를 넣으면 발을 접고 바퀴로 질주한다.","삼륜 착지","#D88522","Gallop",4.39),
 ("쌍마 기수교대조","RelayPair","회색 파트너가 갈색 말 옆으로 붙는다. 기수가 손잡이와 등자를 하나씩 바꿔 짚고 달리는 안장을 갈아탄다.","달리는 안장 교대","#9B2856","Gallop",3.63)]
shape={"Limo":([47,0,145],[240,0,170],.92),"Tower":([-12,0,145],[182,0,295],.88),
       "Pony":([-8,0,102],[126,0,119],.58)}
coats=["horse_bay_02","horse_white","horse_black","horse_dark_chestnut",None,None,
       "TowerCoat",None,"horse_black","horse_skewbald",None,None,"ClockworkCoat","horse_cherrybay","horse_bay_02"]
species={x["label"]:x for x in json.loads((field/"bindings.json").read_text("utf8"))}
fits=json.loads((field/"saddle-fit.json").read_text("utf8"))
base=json.loads((root/"ArtSource/RigLab/profile.json").read_text("utf-8-sig"))
prefix="/Game/Characters/RigLab/"
art="/Game/Characters/EventField/"
track="/Game/Characters/TrackSkins/"
def obj(p,n):return p+n+"."+n
records=[];profiles=[]
for i,(title,key,intro,action,color,rider,stride) in enumerate(cast):
    records.append(dict(number=i+1,name=title,profile=intro,gag=action,call="",color=color,species=key or "Classic"))
    animal=species.get(key)
    row=dict(base)
    row.update(species=key or "Classic",strideMeters=stride,
        horse=obj(art,key) if animal else obj(track,"TrackHorse"),
        rider=obj(track,"TrackRider"),gallop=obj(art,key+"Run") if animal else obj(track,"TrackHorseGallop"),
        ride=obj(track,"TrackRiderGallop"),rest=obj(track,"TrackRiderIdle"),
        idle=obj(art,key+"Idle") if animal else obj(track,"TrackHorseIdle"),
        gagRider=obj(prefix,"Rider"+rider),gagHorse="",cuePhase=.3,
        coatSlots=[] if animal else [0],clothSlots=[] if animal else [2],silkSlots=[0],
        coatMap=obj(prefix+"Textures/","horse_brown"),entrantColor=color)
    if animal:
        row.update(hoofBones=["EventFoot"+str(j) for j in range(4)],contacts=animal["contacts"],
            speciesSeatCm=animal["seat"],speciesNoseCm=animal["nose"],noseOffsetCm=animal["nose"][0],
            riderScale=animal["riderScale"],seatSocket="EventSeat",saddleFit=fits[key])
    elif key in shape or key in ("Clockwork","RelayPair"):
        mount="Pony" if key in ("Clockwork","RelayPair") else key
        seat,nose,rs=shape[mount]
        if key=="RelayPair":rs=.85
        folder="/Game/Characters/FestivalHorses/"
        row.update(horse=obj(folder,mount),idle=obj(folder,mount+"Idle"),gallop=obj(folder,mount+"Gallop"),
                   speciesSeatCm=seat,speciesNoseCm=nose,noseOffsetCm=nose[0],riderScale=rs)
    if coats[i]:
        folder="/Game/Characters/FestivalHorses/" if key=="Tower" else prefix+"Textures/"
        if key=="Clockwork":folder="/Game/Characters/Encore/"
        row["coatMap"]=obj(folder,coats[i])
    profiles.append(row)
for name,doc in [("entrants",records),("rigs",dict(label="연말 체육제 · 열다섯 출전 유형",entrants=profiles))]:
    (data/(name+".json")).write_text(json.dumps(doc,ensure_ascii=False,indent=2)+"\n",encoding="utf8")
