# 학생회 초청전 미술 크레딧

## 출전자 세 종류의 몸체

붉은 망토 뿔말에 쓰인 황소, 사바나 얼룩마의 얼룩말, 말가면 코끼리의 아프리카코끼리는 Wildfire Games와 0 A.D. 기여자가 제작했다. codepawl이 원 배우·텍스처·동작을 GLB로 변환했다. 원본 및 이 프로젝트의 파생 몸체·뼈대·피부 무늬·동작은 **Creative Commons Attribution-ShareAlike 3.0 Unported**다. 재배포 시 원작자, 수정 이력, 라이선스를 함께 표시하고 파생물도 같은 조건으로 제공한다. [Wildfire Games](https://wildfiregames.com/) · [원본 미술 라이선스](https://github.com/0ad/0ad/blob/61a3b9507d974084e6badb88a0826bd89a6d5b8b/binaries/data/mods/public/art/LICENSE.txt) · [변환 출처](https://huggingface.co/datasets/codepawl/0ad-art-glb) · [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/)

| 게임 유형 | 원본 파일 | UE 메시·동작 접두어 |
|---|---|---|
| 붉은 망토 뿔말 | `Source/bull.glb` | `Bell` |
| 사바나 얼룩마 | `Source/zebra-2.glb` | `Tempo` |
| 말가면 코끼리 | `Source/elephant-african-bush.glb` | `Tuba` |

원본 파일을 확보해 해시를 확인한 후 경기장 좌표와 실제 크기에 맞추었다. 대기·달리기의 원본 동작을 구워 내고 안장·코·발 네 곳의 기준점과 접지 위상을 추가했다. 코끼리 코 끝의 말 얼굴은 테살리아 말에서 따로 편집한 메시다. [모델별 원본·다운로드·파일 크기·SHA-256](species.json) · [말과 기수 원형](../RigLab/LICENSE.md) · [체형 변형과 말가면](../FestivalHorses/LICENSE.md)

## 행사 소품과 경기장

두 사람 종이말과 드럼통 종이말의 종이 얼굴, 천 덮개, 바지, 운동화와 드럼통, 경기 번호판, 붉은 천, 장미 장비, 리젠트 갈기와 핸들, 꽃잎과 터보 장비를 이 프로젝트에서 제작했다. 이 소품의 정점·UV·면·재질은 `Geometry`에 있다. 잔디 주로와 천막·화단·깃발에는 기존 경기장의 표면 스캔과 행사 소품을 결합했다. [경기장 표면 출처](../Ground/sources.json)

편집 프로젝트의 `Scripts/build_event_species.py`와 `fit_event_tack.py`는 원본에서 세 모델 및 안장 기준점을 다시 만든다. `make_horse_props.py`, `make_derby_tack.py`, `make_event_scenery.py`에서 소품과 경기장을 편집한다. UE 에디터에서 `import_event_field.py`, `import_festival_horses.py`, `bind_event_park.py`가 실제 임포트와 배치를 담당한다.
