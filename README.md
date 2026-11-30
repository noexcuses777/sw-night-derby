# SW Night Derby

2026년 11월 27일 **소융인의 밤** 레크리에이션을 위해 만든 경마 게임입니다. 2~15팀이 각자 말을 고르고 이름을 지으면, 진행자가 경기를 시작합니다. 잔디 트랙 두 바퀴를 달리는 동안 말마다 다른 기술과 돌발 행동을 보여 줍니다.

![출발선에서 8번 출전자 소개](screenshots/starting-line.png)

## 경기 진행

진행자는 Windows PC에서 접수를 열고 출전 명단을 확정합니다. 행사 Wi-Fi 접수를 쓰면 참가자는 같은 네트워크에서 휴대폰 브라우저로 말을 고를 수 있습니다. 경기는 진행자 PC에서 보고, 방송·추적·기수 시점은 1·2·3 키로 바꿉니다. 모든 팀이 결승선을 통과한 뒤 사진판정과 결과표를 보여 줍니다.

![경주 초반 분할 중계](screenshots/race-broadcast.png)
![결승선 사진판정](screenshots/photo-finish.png)

## 프로젝트 열기

Windows에서 Unreal Engine 5.6.1과 Visual Studio 2022 C++ 개발 도구를 설치한 뒤 `OddDerby.uproject`를 엽니다. 시작 맵은 `/Game/Maps/DerbyPark`입니다.

모델·음악·글꼴의 출처와 이용 조건은 [자산 목록](Docs/AssetManifest.md)에 정리했습니다.
