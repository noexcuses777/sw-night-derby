# SW Night Derby 학생회 행사판 자산 목록

1.7의 출전자 소개곡 `Parade.wav`는 프로젝트에서 작곡·편곡했다. 동봉한 Versilian Studios의 CC0 악기 샘플로 연주한 스테레오 PCM 원본과 편곡 소스, UE SoundWave를 편집 프로젝트에 포함한다. [음원과 사용 조건](Audio.md)

1.4는 앞뒤짝 조립마의 앞·뒤 연기자 낙법 두 클립을 다시 제작했다. 이음새가 풀리고 사람과 빈 소품이 다른 시점에 잔디에 닿는 각각의 동작에 맞춰 네 가지 음원을 제작했다. 한 바퀴 통과 종과 맞대결 신호도 프로젝트에 포함한다. [연기자와 말 모형](SWNight14/Duet.md) · [음원 파일별 측정 기록](SWNight14/SourceAudio.json)

## 출전 유형

| 도감 | 경기장에서 사용할 유형 | 모델과 제작 방식 |
|---|---|---|
| 01 | 초밥걸음 삼관마 | 테살리아 말 바탕의 경주마와 스포츠 기수 |
| 02 | 장미 가면 백마 | 흰색 털의 말과 장미 가면 |
| 03 | 리젠트 흑마 | 검은 털의 말, 높이 솟은 갈기와 기수 장비 |
| 04 | 쌍둥이 리무진마 | 몸통이 긴 말과 두 탑승 위치 |
| 05 | 붉은 망토 뿔말 | 황소 골격, 기수와 붉은 천 |
| 06 | 사바나 얼룩마 | 줄무늬 얼룩말과 스포츠 기수 |
| 07 | 장대목 경주마 | 말의 얼굴과 긴 목을 지닌 경기용 체형 |
| 08 | 앞뒤짝 조립마 | 밤색 의상마 안에 든 배우 두 명, 해부학적 말 얼굴과 갈기, 등에 꿰맨 실크 기수 인형, 두 동강 나는 외피와 각각의 낙상·회복 동작. [1.6 제작 및 검증](SWNight16/Costume.md) · [원본 및 사용 조건](../ArtSource/DuetHorse/LICENSE.md) |
| 09 | 쌍발 제트 리젠트마 | 황금색 갈기와 장비를 갖춘 말 |
| 10 | 흉내쟁이 포니 | 작은 포니와 소형 승마 장비 |
| 11 | 말가면 코끼리 | 코끼리 골격에 말 얼굴 소품을 장착한 출전자 |
| 12 | 드럼통 종이말 | 드럼통 몸체와 운동화를 신은 연기자 |
| 13 | 동전 태엽 목마 | 목재 표면, 흔들 목마 받침, 스프링, 동전과 회전 열쇠 |
| 14 | 삼륜 변신 경주마 | 펼쳐지는 앞바퀴와 두 뒷바퀴, 독립 회전축과 차체 |
| 15 | 쌍마 기수교대조 | 두 소형 말과 양쪽 안장을 오가는 기수 한 명. [13~15번 제작 원본 및 사용 조건](../ArtSource/Encore/LICENSE.md) |

도감 번호는 참가자가 15종 가운데 고를 때의 번호다. 경기 등번호는 실제 등록 명단에 1번부터 새로 부여한다. 출전 이름은 참가자가 직접 입력한다. 게임에 공급하는 종류명과 소개는 `Content/Data/entrants.json`, 메시·골격·동작 연결은 `Content/Data/rigs.json`에 있다. 최종 참가 접수 사진은 이 경기의 게임용 모델을 실제 Windows 게임에서 촬영한다.

## 1.5 공용 말과 기수

SW Night Derby가 기존 0 A.D. 기반 공용 말과 기수의 주행용 메시를 다듬고, 말 다리 8개와 기수 어깨·팔꿈치·무릎 6개의 보조 관절에 표면 가중치를 배분했다. 수정 모델 및 이에 맞춰 구운 네 가지 동작은 기존 모델과 같은 CC BY-SA 3.0 조건으로 제공한다. 편집용 프로젝트에 원본과 수정 FBX, 생성 과정을 함께 제공한다. [원작자·출처·라이선스](../ArtSource/RigLab/LICENSE.md)

## 에디터 임포트 확인

1.3은 기존 말·기수 골격과 행사판 소품을 사용한다. 장대목마의 도약과 쌍둥이의 윗몸일으키기는 그 골격을 실시간으로 움직여 재생한다. 원작 경기 장면은 참고용으로만 검토했다. 잔디 세 재질, 경주마 털과 기수 옷감 세 재질, 주로의 접촉 그림자는 UE 에디터에서 수정했다. 이 변경만 다시 적용하려면 프로젝트의 `Scripts/update_broadcast_surfaces.py`를 UE 5.6.1 에디터에서 실행한다. [참고 장면](SWNight13/Reference.md)

등번호는 동봉된 Noto Sans KR로 그린 숫자와 바느질 무늬를 체형별 양면 번호천에 인쇄한다. 두 사람이 든 종이말과 드럼통은 탈의 겉면에 번호가 붙는다. 코끼리의 코와 말가면, 고삐의 연결 방식은 수정판의 측정 기록에 수록했다. [번호천과 코끼리의 연결](SWNight/Attachments.md)

UE 5.6.1 에디터가 리무진마·장대목마·포니의 스켈레탈 메시와 각 체형의 대기 2.0초·갤럽 0.583초 클립을 실제로 저장했다. 황소·얼룩말·코끼리도 각각 골격과 대기·주행 클립을 연결해 재생 시간을 읽었다. 코끼리에 쓰는 말가면은 기존 말의 머리·눈·마구에서 편집한 메시다. 에셋 검사에는 주로와 경기 소품 31개가 등록되어 있다. 보조 마구와 금속 부품의 기본 UV 경고가 남아 있어, 근접 재질 품질은 실행 화면에서 함께 평가한다. [에디터의 원본 검사 기록](Event/ReferenceCast.json) · [체형별 편집 원본과 사용 조건](../ArtSource/FestivalHorses/LICENSE.md)

1.5의 쌍발 제트 분사 효과, 금속 고정띠, 터빈 음원은 이 프로젝트에서 제작했다. 편집 프로젝트에 원본과 생성 스크립트를 함께 제공한다. 장대목 기수용 접촉점은 기존 장대목 캐릭터 메시에서 추출했다. [출전마 연출과 출처](SWNight15/Performers.md)

## 모델, 재질과 경기장

기립 자세의 앞굽·뒷굽 간 거리는 기본마 129.8cm, 리무진마 290.8cm, 포니 89.5cm로 측정했다. 장대목마의 귀 높이는 332.6cm, 포니는 159.0cm다. 코끼리용 말가면의 임포트 메시 길이는 64.86cm다. [체형별 측정값](Event/Conformations.json) · [말가면 임포트 기록](Event/ReferenceCast.json)

| 자산 | 원작자·사용 조건 | 프로젝트에서 사용하는 파일과 변경 사항 |
|---|---|---|
| 말·기수·갈기·마구 | Wildfire Games 및 0 A.D. 기여자의 모델과 갤럽을 codepawl이 GLB로 변환했다. 원본과 이 프로젝트에서 파생한 모델·이미지·텍스처·동작은 CC BY-SA 3.0이다. [원작자·수정 내역](../ArtSource/RigLab/LICENSE.md) | `ArtSource/RigLab/Source/Mounted.glb`, `horse_gallop.dae`, 말·기수의 FBX와 Blender 원본을 확보했다. 말과 기수 리그를 분리하고 스포츠 의상, 안장과 고삐, 눈·눈꺼풀, 털 재질과 근접용 표면 지도를 만들었다. |
| 뿔말·얼룩마·말가면 코끼리의 몸체 | Wildfire Games 및 0 A.D. 기여자, GLB 변환 codepawl. 세 몸체와 파생 작품도 CC BY-SA 3.0이다. [모델별 출처·해시](../ArtSource/EventField/species.json) · [라이선스](https://creativecommons.org/licenses/by-sa/3.0/) | 황소 `bull`, 얼룩말 `zebra-2`, 코끼리 `elephant-african-bush`의 스킨·골격·동작을 사용한다. 행사판 리그는 장비·안장·코 판정·굽 시점이 경기와 맞도록 조정한다. |
| 축제 의상·장비, 두 사람이 움직이는 종이말 두 종류 | 행사판용 제작. 원 모델을 편집한 부분은 해당 원작의 CC BY-SA 3.0을 유지한다. [행사판 미술 크레딧](../ArtSource/EventField/LICENSE.md) | 종이 머리·천 덮개·신발·드럼통·두 사람의 서로 다른 발동작, 큰 등번호와 주로 소품. 실제 연결 목록은 종류별 리그 파일에서 확인할 수 있다. |
| 트랙·관중석·시설 | 프로젝트용 신규 제작 | `ArtSource/Stadium`과 `ArtSource/EventField`의 정점·UV·면·재질·배치 데이터. 실제 경로를 따라 잔디 주로, 난간·게이트·거리 표지·관람 시설을 조성했다. |
| 잔디와 낮 하늘 | Poly Haven 및 ambientCG, CC0 | Charlotte Baglioni의 Leafy Grass, ambientCG Grass 005 및 Greg Zaal의 Kloppenheim 03. 2K 표면 지도와 4K HDR 등 파일별 출처는 `ArtSource/Ground/sources.json`에 있다. [잔디](https://polyhaven.com/a/leafy_grass) · [안쪽 잔디](https://ambientcg.com/view?id=Grass005) · [하늘](https://polyhaven.com/a/kloppenheim_03) |
| 수목·관목·풀 | Wildfire Games, codepawl 변환. 원본·파생 수목과 관목 CC BY-SA 3.0. 억새와 들꽃은 프로젝트용 제작 | 에디터에서 저장한 경기장에 소나무·포플러·참나무 812그루, 참나무 잎과 가지에서 편집한 낮은 관목 532개, 억새 1,150무리와 들꽃 99무리가 있다. 세 가지 신규 조경 메시는 각 3단계 거리별 모델을 쓴다. [출처와 라이선스](../ArtSource/Planting/LICENSE.md) · [모델별 해시](../ArtSource/Planting/sources.json) · [맵 재개방 검사](Event/EventPark.json) |
| 음악·효과음 | 프로젝트용 작곡·편곡, Versilian Studios VSCO 2 CE 및 녹음별 원작자 | `AudioSource/Waves`에 WAV 37개가 있다. 스포츠 중계풍 음악, 막판 추가 연주, 말 울음·발굽·군중·개그 효과의 출처와 세부 권리는 음향 문서에 있다. [음향 크레딧](Audio.md) |
| 한글 글꼴 | Noto Sans KR, SIL OFL 1.1 | `Content/UI/DerbyKorean.ttf`는 정적 Regular 400으로 만들었다. 현대 한글 완성형 11,172자를 확인했다. [원본](https://github.com/google/fonts/tree/main/ofl/notosanskr) · [동봉 고지](../Content/UI/OFL-NotoSansKR.txt) |

편집 프로젝트에서 원본·파생 모델을 다시 배포할 때 해당 미술 파일의 원작자, 수정 사실, 라이선스 고지를 함께 보존한다. 경기 화면에 표시되는 행사판 자체의 이름·메시와 음원을 사용한다. Japan World Cup은 스포츠 중계 구도와 코미디 장면 구성의 참고 자료로 검토했다.

## 모델 품질과 대안 조사

테살리아 말의 바탕 메시 몸통 1,682삼각형, 갈기 134삼각형, 꼬리 94삼각형이며 기본 기수의 몸은 932삼각형, 얼굴은 166삼각형이다. 표면 보정과 의상이 추가됐지만 모델 원형에서 오는 근접 윤곽·모발과 얼굴 디테일의 한계가 있다. 아래 자료는 별도 근접 촬영 후보의 실제 확보 상태다.

| 후보·가격 | 확인한 범위 | 실제 처리와 필요한 조치 |
|---|---|---|
| fdoss001, Horse Rigged All Gaits. 무료 공개 CC0, Blender 2.9x, 584 MB | 제작자가 갤럽, 안장·재갈·고삐·등자를 표기했다. 텍스처 채널·UV·LOD·본 계층·기수·UE 호환 및 실제 품질은 파일 확인 전이다. [모델](https://blendswap.com/blend/28627) | 후보 발견. 웹 다운로드에 계정이 필요하다. 사용자 계정에서 무료 범위로 다운로드해 .blend를 전달하면 근접 촬영 후보를 실측할 수 있다. [다운로드 절차](https://blendswap.com/about) |
| 3DBear Studio, Horse Champion Jumper. 제작사 표시 USD 64.99부터 | UE5.0–5.7 및 Blender, 스키닝된 말, 기수 동작, 인플레이스·루트 모션, 몸·마구·갈기 PBR 1K–4K, 여덟 털색. 제작사는 LOD 미포함으로 표기한다. 근접 검토에 가장 구체적인 상용 후보다. [제작사 사양](https://3dbearstudio.com/assets/horse-champion-jumper) | 후보 발견, 미구매. 실제 구매 시 Fab 라이선스 유형·가격과 스포츠 기수 모델/승마복의 포함 여부를 확인한다. 원본 전달은 해당 프로젝트에 참여하는 허가된 협업자 범위에서 진행하고 패키지 게임에 편입한다. [Fab 조건](https://www.fab.com/eula) |
| FeralMotion, Horse. 제작사 표시 USD 5.99부터 | .blend, FBX, GLB, 인플레이스 갤럽, 갈기·꼬리, 2K/1K 베이스컬러. 기수·마구와 노멀·거칠기·LOD는 확인되지 않았다. 게임에 사용할 수 있으나 원본 독립 재배포는 제한한다. [판매 및 조건](https://feralmotion.itch.io/horse) | 후보 발견, 미구매. 말 단독 후보로 별도 기수·마구 및 PBR 보완이 필요하다. |
| Sleipner 3D, Horse. 도감 모델 무료 | GLB·FBX·Blender, 리그, 갤럽 및 안장/기수 소켓. 도감의 표기는 Quaternius CC0 기반 리그와 애니메이션이다. 모델 단독 재판매·재배포 제한이 있으며 지정 조건 아래 프로젝트 내부 배포가 가능하다. [파일 및 조건](https://3d.sleipner.ai/library/horse) | 후보 발견. 이메일 코드 또는 계정 로그인이 필요하다. 파일·텍스처·LOD·근접 품질은 검증되지 않았다. |
| Lyndon Daniels·ChadM, Rigged Horse. 무료 CC0 | Blender 2.63 원본 20,194,164바이트를 Blender 3.3.21에서 열었다. 원본 몸 3,697정점/3,696면, 19본·20스킨그룹, 기존 액션 0개. 2K 몸 컬러·AO·노멀, 2K 갈기 컬러·노멀과 400px 눈이 들어 있다. [원본과 라이선스](https://opengameart.org/content/rigged-horse) | 원본 `ArtSource/HeroCandidate/RiggedHorse.blend`를 동봉했다. 별도 근접 이식 후보인 `ArtSource/HorseCoatStudy`에서는 갈기·꼬리·눈을 다시 바인딩하고 갤럽을 제작해 Blender FBX 재임포트를 확인했다. |

마지막 후보의 파생본에는 0 A.D. 갤럽을 이식했고, 몸·눈·갈기·꼬리의 스킨과 재질을 보정했다. `ArtSource/HorseCoatStudy/CoatStudyGallop.fbx`를 Blender에 재임포트해 20개 본과 5개 메시, 애니메이션과 텍스처를 확인했다. 결합된 작품은 CC BY-SA 3.0으로 동봉했다. 몸의 국소 변형·발 접지·기수 결합이 남아 있다. 세부 출처·사진·측정값은 `ArtSource/HorseCoatStudy/Study.md`에 있다.
