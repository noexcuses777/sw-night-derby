# SW Night Derby 음향

1.7의 출전자 소개는 말 한 팀의 2.8초 소개에 한 마디씩 맞춘 **출전 행진곡**으로 시작한다. 트럼펫이 첫 출전자와 함께 주제를 연주하고 호른이 화답한다. 후반에는 선율 아래에 호른을 한 옥타브 낮게 겹치고 바이올린을 양쪽에 배치해 합주 소리가 넓어진다. 마지막 출전자에서 음악을 줄이고 출발 신호로 이어진다.

경기와 결승 슬로모션의 음향은 발굽, 바람, 관중과 소품 효과음으로 구성했다. 중계 목소리는 모든 화면에서 제거했다. 개인 설정에서 음악과 효과음 크기를 각각 조절할 수 있다. `AudioSource/Waves`에 16비트 PCM 원본 39개가 있다. 38개가 44.1 kHz이며, 제트 분사음은 48 kHz다.

| 파일 | 소리와 역할 |
|---|---|
| Menu.wav | 메뉴 음악. 120 BPM, 24초. 약음기를 단 트럼펫과 마림바, 콘트라베이스, 짧은 현악 및 작은북으로 편성했다. |
| Parade.wav | 출전자 소개 및 다시 보기의 출전자 소개. 내림나장조, 4/4박자, 16마디, 44.8초. 트럼펫·호른의 원곡 선율을 트롬본, 바이올린 스피카토, 콘트라베이스 피치카토, 행진 타악 위에 얹었다. |
| Countdown.wav | 4초. 낮은 현악과 호른 음형 위에 작은북 강세를 올리는 출발 신호. |
| Race.wav / FinalLayer.wav / RivalFill.wav | 이전 판의 경기 음악 및 추월 강조음. 편집 프로젝트 원본에 보관돼 있다. |
| Win.wav / Loss.wav | 1위가 결정되면 6.96초 팡파르가 재생된다. 음원 모음에는 8.89초의 약음 트럼펫 종지도 보관한다. |
| Hoof01–06.wav / Breath.wav / Neigh.wav / Tack.wav | 흙 위 발굽 여섯 변형, 숨을 내쉬는 소리, 실제 말 울음 녹음, 마구 쇠소리. 각 단발음은 공간화 가능한 모노다. |
| Crowd.wav / Cheer.wav / Wind.wav | 박수 녹음을 편집한 관중 바탕음과 환호, 12초 스테레오 바람. 관중의 원 녹음 장소는 교회다. |
| Gag01–08.wav | 팡파르, 종이, 아삭거리는 소리, 천, 셔터, 쇠붙이, 깃발, 종 등의 여덟 가지 짧은 효과음을 보유한다. 열다섯 출전 유형은 사건이 발생한 선수의 월드 위치에서 이 효과음 묶음을 사용한다. |
| Gate.wav / Finish.wav / Select.wav / Confirm.wav / Cancel.wav | 출발 게이트, 결승 종, 마림바 음색으로 구별한 UI 세 동작. |
| LapBell.wav / TwinJet.wav | 한 바퀴를 남기는 종과 쌍발 제트 리젠트마의 분사음. |
| ShellSeam.wav / TurfBrace.wav / ShellGround.wav / ShellLatch.wav | 앞뒤 이음새가 열리는 소리, 잔디를 손과 무릎으로 짚는 소리, 빈 모형이 바닥에 닿는 소리, 결합쇠를 닫는 소리. 두 사람의 착지 시각을 나누어 재생한다. |

## 제작과 사용 조건

음악의 작곡·편곡 및 합성 효과음은 이 프로젝트에서 제작했다. 악기 선율과 길이, 팬, 음량, 잔향, 타악기 패턴은 `Scripts/audio_render.py`에서 편집한다.

| 원음 | 제작자 및 조건 | 포함 파일과 변형 |
|---|---|---|
| VSCO 2 Community Edition | Versilian Studios LLC, Sam Gossner 및 협력 연주자. CC0 1.0. 무료. 원 샘플과 편집본을 프로젝트·게임에 배포할 수 있다. [제작사](https://versilian-studios.com/vsco-community/) · [원본 저장소](https://github.com/sgossner/VSCO-2-CE/tree/440300901dfe9275fd84e0b7763af1f8443ae62e) | `AudioSource/Instruments`에 27개 원 WAV와 원 라이선스를 포함했다. 정확한 경로·바이트 수·Git blob SHA-1은 `Scripts/audio_samples.json`에 있다. 편곡에서는 여러 음역으로 재생하고 어택·릴리스·공간감을 조정했다. |
| Wiehern.ogg | Hü, 파일 이력상 Jonnmann 수정. 저작자의 전 세계 퍼블릭도메인 헌정 및 대체 사용 허가. 무료. [파일·허가](https://commons.wikimedia.org/wiki/File:Wiehern.ogg) | 원본 Ogg와 디코딩한 WAV는 `AudioSource/Recordings`. 레벨과 양끝을 다듬어 Neigh.wav를 만들었다. |
| Applause in a large hall or church | eXpl0it3r, CC0. 무료. [제작자와 원본](https://opengameart.org/content/applause-in-a-large-hall-or-church) | 원본 Applause.wav 및 일부를 잘라 레벨 조정한 Cheer.wav와 루프 Crowd.wav. |

행사판의 자동 중계는 카메라와 명단·등번호·도착 시각으로 경기를 전달한다. 음향은 음악, 말과 관중의 현장음, 소품 효과로 구성한다. 개인 설정에서 음악과 효과음의 크기를 따로 조절할 수 있다.

## 재현

1. 동봉 WAV를 그대로 쓸 때는 UE 에디터 임포트만 필요하다. `Scripts/audio_import.py`를 UE 5.6 에디터 Python으로 실행하면 `/Game/Audio/<이름>`에 SoundWave를 저장한다. 런타임은 에디터 Python을 호출하지 않는다. [UE 5.6 AssetImportTask](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/AssetImportTask?application_version=5.6) · [UE 5.6 SoundWave](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/SoundWave?application_version=5.6)
2. 편곡을 수정한 뒤에는 NumPy가 설치된 Python 3.12로 프로젝트 루트에서 `python Scripts/audio_render.py`를 실행한다. 이어서 `python Scripts/audio_check.py --report Docs/audio_qc.json`을 실행한다. 원본 악기가 누락됐을 때만 `python Scripts/audio_fetch_samples.py`로 잠긴 버전의 녹음을 다시 받을 수 있다.
3. `UDerbyAudio`가 상태별 BGM, 공간 효과음, 레이어, 일시정지와 음량을 관리한다. `HoofContact`는 호출자가 전달한 편자의 착지 이벤트를 사용한다. 악곡은 오디오 장치 시계로 전진한다.

## 검수 범위

- WAV 39개의 채널·샘플레이트·길이·피크·RMS를 측정하고 루프 경계를 검사했다. 소개 음악은 1,975,680 스테레오 프레임이며, 개별 샘플 피크 −2.05 dBFS, RMS −15.05 dBFS다. [파일별 측정값과 SHA-256](audio_qc.json)
- UE 5.6.1 에디터에서 소개곡을 임포트하고 별도 프로세스에서 다시 열었다. 두 번 모두 44.8초, 2채널, 반복 재생, 상주 로딩 속성을 확인했다. `Scripts/import_parade.py`로 이 음원만 임포트할 수 있으며 환경변수 `DERBY_CHECK_PARADE=1`을 주면 디스크에 저장된 음원을 다시 검사한다.

## 행사 녹화의 소리 동기

검수 녹화에서는 `GameMix.wav`에 게임의 최종 믹서를 저장한다. `audio-buffers.csv`는 각 오디오 버퍼의 첫 샘플 번호와 길이, 게임 화면과 같은 시계로 측정한 버퍼 수신 시각을 담는다. 영상 인코더는 소리 샘플을 원속으로 재생하고, 장치가 실제 샘플을 공급하지 못한 지속적인 시간 차이만 무음으로 채운다. 잠시 늦었던 버퍼가 한꺼번에 들어와 따라잡은 시간은 자동으로 제외한다. 동영상 옆 `.capture.json`의 `game_mixer_clock`에서 보정 위치와 길이를 확인할 수 있다. `Tests/test_recording_audio_clock.py`는 따라잡은 지연과 실제 누락 구간을 구별하고 원래 PCM의 양 채널 표본이 그대로 보존되는지 검사한다.
