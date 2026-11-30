# 말 몸통 털과 거칠기 재질 후보

편집 원본 `ArtSource/RigLab/RigLab.blend`의 `Tessalian_horse`와 원본 `Textures/horse_norm.png`에서 미세 노멀과 거칠기를 제작했다. 갈기와 꼬리의 별도 메시·마구·8종의 512×256 털색 이미지는 기존 자산을 사용한다. 원본 컬러 파일 8개의 SHA-256은 `bake_measurements.json`에서 확인할 수 있다.

| 파일 | 용도 및 입력 |
|---|---|
| `CoatMicroNormal_GL.png` | 2048×1024 접선 공간 +Y 노멀. 기존 굴곡과 얕은 털 다발 굴곡을 합성했다. UE에서 `TC_NORMALMAP`, sRGB 끔, 초록 채널 뒤집기 한 번, Normal 입력. |
| `CoatMicroRoughness.png` | 2048×1024 선형 거칠기. `TC_MASKS`, sRGB 끔, R 채널을 코트 슬롯의 Roughness 입력에 연결한다. |
| `ShoulderOriginal.png`, `ShoulderCandidate.png` | 동일한 갈색 말 어깨의 800×448 근접 사진. |
| `HorseOriginal.png`, `HorseCandidate.png` | 거리에서 보이는 효과를 비교하는 동일 조건 전신 사진. 이 재질 검사용 장면은 말의 몸통 메시만 표시한다. |

모든 비교 사진은 Blender 3.3.21 CPU Cycles에서 동일한 카메라·광원·48샘플·난수 시드로 렌더링했다. 원본은 노멀 원본과 거칠기 0.82, 후보는 두 새 텍스처를 사용한다. 후처리나 털색 조정은 적용하지 않았다. 게임 플레이와 GPU 압축 후 결과는 UE에서 따로 확인해야 한다.

## 제작과 측정

실제 메시의 1,682개 삼각형에서 UV와 3차원 표면 사이의 국소 변환을 계산했다. 목·어깨·볼·콧등·옆구리·뒷다리에서 털이 누울 방향을 다르게 만들고, 다리에서는 뼈 사슬을 따라 내려가게 했다. 해당 방향을 삼각형 표면과 UV 좌표로 투영했다. 물리 길이 12~22mm를 기준으로 끝이 좁고 살짝 휘는 털 다발 58,088개를 겹쳐 높이 기울기를 얻었다. 방향에 가로지르는 높이 기울기의 RMS는 따라가는 방향의 3.18배다. 기울기에서 접선 노멀을 만들고 원본 노멀 방향에 맞춰 재배향했다.

원본에서 면적이 약 71텍셀인 가장 작은 UV 섬에는 원본 굴곡과 거칠기 0.82를 유지했다. 해당 섬의 가장자리에 연결되는 콧등 거칠기도 연속되게 보정했다. 원본 텍셀 중심을 정수로 세었을 때 왼쪽 위 기준 (48.4, 63.1) 주변의 눈 타원(반지름 6.1×3.1텍셀)을 보호했다. 콧등 끝과 발굽에는 털을 감쇠했다. 영역별 거칠기 중앙값은 머리 0.651, 목 0.639, 다리 0.702, 몸통 0.694다.

저장된 PNG를 다시 읽어 물리적으로 맞닿는 UV 경계 166개를 검사했다. 양쪽 1텍셀 안쪽의 총 498쌍에서 원본 대비 노멀 방향 변화의 95백분위는 1.27도, 최대는 3.43도였다. 경계 양쪽의 거칠기 차이 95백분위는 0.0022, 최대는 0.0378이었다. 계산상 2×2 상자 필터로 세 단계 축소했을 때 원본 대비 추가 노멀 변화의 90백분위는 8.19도에서 1.12도로 줄었다. 실제 하드웨어의 밉 선택·BC 블록 압축·깜박임을 측정한 수치는 별도 UE 주행 검수가 필요하다.

8필은 재질 지도를 공유한다. 2K×1K 노멀 BC5와 같은 크기의 거칠기 BC1을 사용한다면 전체 밉을 포함한 합계 계산치는 약 4 MiB다. 실제 포맷과 스트리밍 메모리는 엔진 빌드에서 확인한다. 근접 사진에는 기존 메시의 어깨와 목 사이 삼각형 음영이 남아 있다.

## 재현

프로젝트 내 `ArtSource/RigLab/RigLab.blend`와 그 옆의 `Textures`를 함께 둔다. 아래 명령의 `$rig`에는 그 BLEND 경로를, `$art`에는 이 문서·스크립트를 둔 디렉터리를, `$blender`에는 Blender 3.3.21 실행파일 경로를 지정한다.

```powershell
& $blender -b -t 2 --disable-autoexec $rig --python-exit-code 3 -P "$art/bake_coat.py"
& $blender -b -t 1 --disable-autoexec $rig --python-exit-code 3 -P "$art/check_seams.py"
& $blender -b -t 3 --disable-autoexec $rig --python-exit-code 3 -P "$art/review_material.py"
```

재생성한 PNG 두 장은 세 스크립트와 같은 폴더에 저장된다. 프로젝트에 동봉한 게임 임포트 원본은 `ArtSource/RigLab/Textures` 아래에 있다. 새로 계산한 지도를 적용할 때 두 파일을 그곳에 복사하고 `ArtSource/RigLab/materials.json`의 `horse_brown`에 다음 두 키를 설정한다. 다른 재질 키와 기존 코트 역할·컬러는 유지한다. 기본 게임은 이 설정을 포함하며, 초기 GLB에서 `build_riglab.py`로 원본 리그를 재생성한 경우에는 이 두 키를 다시 적용한다. 기존 프로젝트의 에디터 캐릭터 임포트 절차를 실행하면 코트 재질이 갱신된다.

```json
{
  "normal": "CoatMicroNormal_GL.png",
  "roughness_map": "CoatMicroRoughness.png"
}
```

말 원형·스키닝·기존 텍스처는 Wildfire Games 및 0 A.D. 기여자가 제작했고 codepawl이 중간 GLB를 변환했다. SW Night Derby용 수정은 위에 기술한 털 다발·노멀 합성·거칠기 제작이며, 이 파생 텍스처와 캐릭터 비교 사진은 CC BY-SA 3.0으로 배포한다. 원본 자산의 고지 전문은 프로젝트의 `ArtSource/RigLab/LICENSE.md`에 있다. [Wildfire Games 원본 아트](https://gitea.wildfiregames.com/0ad/0ad/src/commit/61a3b9507d974084e6badb88a0826bd89a6d5b8b/binaries/data/mods/public/art) · [중간 GLB](https://huggingface.co/datasets/codepawl/0ad-art-glb) · [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/)
