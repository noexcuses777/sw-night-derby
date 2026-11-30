# 앞뒤짝 조립마

두 배우가 갈색 말 의상의 앞뒤에 한 명씩 들어간다. 달릴 때에는 두 사람의 상체를 연속된 외피가 가린다. 배 아래에는 앞뒤로 이어지는 출입 틈이 있고, 어긋나는 이음새는 겉에 18mm 겹쳐 놓은 띠가 가린다. 등에는 고삐를 잡은 실크 기수 인형을 꿰맸다. 몸통, 코, 눈, 갈기, 안장과 가죽 고삐를 가까이서 구분할 수 있다.

커브에서 앞사람이 발을 헛디디면 앞통은 코부터 고꾸라지고 뒷통은 기수 인형을 단 채 뒤집힌다. 두 주자의 발이 잔디를 떠난다. 앞사람은 앞으로 몸을 접고 뒷사람은 뒤꿈치를 더 높게 차올린다. 두 사람은 반대 손과 발로 착지해 한쪽 무릎을 짚는다. 손목에 걸린 회수 끈으로 탈을 끌어오고 뒤쪽 발을 몸 밑에 다시 디딘 뒤 단단한 손잡이로 손을 옮겨 이음새를 맞춘다.

## 편집과 재생성

1. Blender에서 `ArtSource/RigLab/RigLab.blend`를 열어 배우의 원본 메시와 골격을 편집한다. 프로젝트 루트에서 `blender -b -P Scripts/build_duet_performer.py`를 실행하면 사람 스켈레탈 메시와 대기·질주·앞사람 전복·뒷사람 전복 FBX를 다시 만든다.
2. `blender -b --factory-startup -P Scripts/bake_duet_cast.py`로 말머리와 실크 기수 인형의 형태·UV를 굽는다. `python Scripts/make_duet_shells.py`로 앞판과 뒷판의 편집 가능한 형상, 잔디와 접촉하는 표면 좌표를 갱신한다. NumPy와 Pillow가 있는 Python에서 `python Scripts/make_duet_paper.py`를 실행하면 1024×1024 크라프트지 색상·섬유 요철·거칠기 지도를 재생성한다. 겉쪽 밤색과 그늘진 배의 고동색 도장, 안쪽의 무도장 종이가 각각 다른 바탕색을 쓴다.
3. UE 5.6 에디터에서 `Scripts/import_duet_horse.py`를 실행한다. 전체 에디터 설정을 재생성하는 경우에도 이 단계가 실행된다. 뒤쪽 천 번호판은 `blender -b --factory-startup -P Scripts/bake_saddle_cloths.py -- --costume`로 새 곡면에 맞춘다. 메시 저장 경로는 `/Game/Characters/DuetHorse`다.

전복 동작만 편집할 때는 `Scripts/duet_fall.py`의 골반, 발끝, 손바닥 동선과 `Source/OddDerby/DerbyDuet.cpp`의 외피 회전을 조정한다. 프로젝트 루트에서 아래 순서로 실행한다. `$UnrealEditorCmd`에는 설치된 에디터 실행 파일의 경로를 지정한다.

```powershell
blender -b --factory-startup -P Scripts/build_duet_performer.py -- --falls-only
blender -b --factory-startup --python-exit-code 2 -P Tests/CheckDuetFall.py
& $UnrealEditorCmd (Resolve-Path OddDerby.uproject) /Engine/Maps/Entry -run=pythonscript "-script=$((Resolve-Path Scripts/import_duet_falls.py).Path)" -unattended -nop4 -NullRHI
```

개별 FBX 원본 동작 길이는 6.8초다. 실제 경기에서는 처음 급속 충격과 이어지는 수습을 포함해 4.95초의 경기 시간으로 재생한다. 각 배우의 동작을 초당 30프레임으로 기록해 시작과 끝을 포함해 205프레임을 저장한다. 독립 FBX 재임포트 검사는 `Saved/Workshop/duet-contact.json`, 에디터의 애니메이션 임포트 검사는 `Saved/Workshop/duet-fall.json`에 저장한다.

낙상 중 기본 FBX와 몸통 외피의 간섭은 `blender -b --factory-startup --python-exit-code 2 -P Tests/CheckDuetFallShell.py`로 재검사한다. 검수 항목과 이번 판 측정값은 [8번 낙상과 복귀](../../Docs/SWNight17/Costume.md)에 있다.

사람 모델과 동작, 종이 모형의 배포 조건은 [미술 자산 고지](LICENSE.md)에 있다.
