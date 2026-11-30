# 공용 경주마와 기수

이 폴더의 FBX는 RigLab의 말·기수 모델을 SW Night Derby에서 수정한 판이다. 기존의 0 A.D. 작가 표기와 CC BY-SA 3.0 조건이 적용된다. 원본 경로, 제작자, 라이선스와 게임 자체 마구의 제작 내역은 [원본 크레디트](../RigLab/LICENSE.md)에 있다.

말은 앞다리와 뒷다리 좌우 네 곳씩, 기수는 어깨·팔꿈치·무릎의 좌우에 보조 관절이 있다. 각 관절은 양쪽 뼈 사이 각도의 절반으로 회전하며 관절 주변 정점의 무게를 나눠 받는다. 말 몸통, 기수 얼굴과 옷의 거친 모서리를 나누고, UV 이음부에서 양쪽이 같은 위치를 쓰도록 표면을 보정했다. 전용 골격을 쓰는 동물과 조립마는 각각 자체 메시를 사용한다.

프로젝트 루트에서 Blender로 `Scripts/build_track_skins.py`를 실행하면 두 모델과 네 동작을 재생성한다. 이어 UE 5.6.1의 에디터 Python으로 `Scripts/import_track_skins.py`를 실행한다. 에디터는 기존 애니메이션 골격과 재질의 연결을 검사한 뒤 결과를 `/Game/Characters/TrackSkins`에 저장한다. 다시 가져온 FBX의 접지·눈 위치와 보조 관절 회전은 Blender에서 `Tests/CheckTrackSkins.py`로 검사할 수 있다.
