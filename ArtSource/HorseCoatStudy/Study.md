# 갈색 말의 갤럽 이식 실험

`CoatStudy.blend`는 2K 털 재질을 갖춘 별도의 말을 Blender 3.3.21에서 움직여 본 편집 원본이다. `CoatStudyGallop.fbx`에는 바인드 메시, 한 주기 갤럽과 텍스처가 들어 있다. `phase-01.png`와 `phase-08.png`는 각각 체중을 지지하는 자세에 가까운 프레임과 다리를 모은 부유 프레임의 **Blender Cycles 오프라인 렌더**다.

## 제작과 비교

Lyndon Daniels와 ChadM의 원본 몸은 3,697개 정점과 19개의 본을 가진다. 기존 경기 자산에서 사용한 Wildfire Games의 0 A.D. 갤럽을 이 골격의 어깨·앞무릎·무릎·비절 각도로 이식했다. 여러 뿌리 체인을 단일 `CourseOrigin` 아래 묶었고, 좌우 뒷발에 동시에 강하게 매달려 있던 골반 안쪽 가중치를 수정했다. 눈 두 개와 갈기·꼬리에 스킨을 추가했다. 원본에 UV가 없던 안구에는 눈동자 UV를 만들었다. 몸·갈기의 2K 컬러와 노멀, 400×400 눈 텍스처를 실제 재질에 연결했다.

15개 키 시각에서 기준 말의 발굽 표면 높이를 추적해 수직 움직임을 보정했다. 24 fps의 14프레임 루프를 4배 세분한 57개 자세에서, 네 발의 각 최저점은 기준 높이에서 −1.45 cm~+2.75 cm였다. 이 실험의 렌더 바닥은 가장 낮은 점보다 2 mm 아래다. 개별 발 최저점의 차이는 4.20 cm 남아 있다. `motion.json`에는 각 자세의 발별 높이와 스킨에 따른 에지 길이 변화가 있다. 길이가 6 mm를 넘는 에지 중 각 자세의 99백분위가 가장 큰 값은 1.358배, 가장 많이 늘어난 한 에지는 2.122배였다.

2K 털 무늬와 콧등·귀의 형태는 두 자세에서 읽힌다. 체형은 가슴과 다리가 굵고 갈기·꼬리 윤곽은 두껍다. 독립된 발목·발굽 관절, 주행 시 발 미끄럼 보정, 근접 털·마구·기수 결합은 추가 작업이 필요하다. 이 말에는 기수나 안장·고삐·등자를 연결하지 않았다. 기본 경기와 두 마리 검수 구간은 기존 RigLab을 사용한다.

## FBX 재임포트

빈 Blender 장면으로 FBX를 재임포트한 뒤 5개 메시, 20개 본, 단일 루트, 1~15프레임 클립, 포함 텍스처와 UV를 확인했다. 0·1·4·8·12번 원본 자세와 비교해 다섯 메시의 표면 정점 사이 양방향 최근접 거리 최댓값은 0.0017 mm 미만이었다. 수치는 `fbx-check.json`에 있다. UE 임포트·게임 실행·접지 영상 검수는 남아 있다.

프로젝트 루트에서 Blender 3.3.21로 재현한다.

```powershell
& $Blender -b --factory-startup --disable-autoexec -t 8 --python-exit-code 3 -P Scripts/build_coat_study.py
& $Blender -b --factory-startup --disable-autoexec --python-exit-code 3 -P Scripts/verify_coat_study.py
```

## 출처와 사용 조건

- 원본 말 메시·기초 재질은 Lyndon Daniels의 *Realtime Ranchers 3D Model Pack*에서, 리깅 파일은 ChadM의 *Rigged Horse*에서 왔다. 두 원본의 배포 조건은 CC0 1.0이다. 프로젝트의 `ArtSource/HeroCandidate`에 원본과 출처 기록이 있다. [Realtime Ranchers](https://opengameart.org/content/realtime-ranchers-3d-model-pack) · [Rigged Horse](https://opengameart.org/content/rigged-horse) · [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)
- 갤럽 원본의 제작·권리는 Wildfire Games와 0 A.D. 기여자에게 있다. SW Night Derby에서 해당 동작을 새 골격에 다시 맞추고 표면 가중치·눈 UV·재질·접지 높이·꼬리 움직임을 수정했다. 결합된 `.blend`, 갤럽 FBX, 두 렌더는 **CC BY-SA 3.0 Unported**로 제공한다. 자세한 원본 표기는 `ArtSource/RigLab/LICENSE.md`에 있다. [Wildfire Games / 0 A.D.](https://play0ad.com/) · [원본 미술 자산](https://github.com/0ad/0ad/tree/master/binaries/data/mods/public/art) · [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/)
