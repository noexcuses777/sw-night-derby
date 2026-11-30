# 행사 경주마 체형과 말가면

이 폴더는 Wildfire Games와 0 A.D. 기여자의 테살리아 말 모델을 SW Night Derby에서 편집한 자산이다. 원 배우의 GLB 변환은 codepawl이 담당했다. 여기서 제작한 변형 메시, 골격, 애니메이션과 피부 무늬, 말가면 및 이들로 만든 캐릭터 이미지는 **Creative Commons Attribution-ShareAlike 3.0 Unported**로 배포한다. 재배포 시 원작자, 변환·수정 사항, 라이선스 링크를 유지한다. [원본 배우와 중간 변환본](../RigLab/LICENSE.md) · [Wildfire Games](https://wildfiregames.com/) · [라이선스 전문](https://creativecommons.org/licenses/by-sa/3.0/)

| 파일 | 수정 사항 |
|---|---|
| `Limo.fbx`, `LimoIdle.fbx`, `LimoGallop.fbx` | 기수 두 명을 태우는 장신 경주마 체형과 해당 골격의 대기·질주 |
| `Tower.fbx`, `TowerIdle.fbx`, `TowerGallop.fbx`, `TowerCoat.png` | 말의 머리·귀·주둥이를 유지한 긴 목의 체형, 피부 무늬와 동작 |
| `Pony.fbx`, `PonyIdle.fbx`, `PonyGallop.fbx` | 포니 체형의 메시와 해당 골격에 맞춘 대기·질주 |
| `TrunkHorseMask.fbx` | 원 말에서 얼굴, 귀, 눈과 마구를 추출하고 원 UV·재질을 유지해 코끼리 코 끝의 말가면으로 조립 |

프로젝트 루트에서 Blender 3.3.21로 `Scripts/build_festival_horses.py`와 `Scripts/paint_highneck.py`를 실행하면 `ArtSource/RigLab/RigLab.blend`에서 세 체형·말가면·무늬를 재생성할 수 있다. `Scripts/import_festival_horses.py`는 UE 5.6.1 에디터 안에서 해당 FBX를 임포트하고 대기·질주의 골격 일치와 재생 시간을 검사한다.
