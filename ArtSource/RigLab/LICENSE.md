# RigLab 예술 자산 사용 조건

0 A.D. art © Wildfire Games. Color textures, model meshes, skeletons and animation data adapted for SW Night Derby under Creative Commons Attribution-ShareAlike 3.0 Unported. GLB conversion by codepawl. Some textures in the original collection derive from CGTextures material redistributed under permission as CC BY-SA. [Wildfire Games](https://www.wildfiregames.com/) · [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/) · [원본 아트 라이선스](https://github.com/0ad/0ad/blob/61a3b9507d974084e6badb88a0826bd89a6d5b8b/binaries/data/mods/public/art/LICENSE.txt)

이 디렉터리의 편집 원본, FBX, 이들로 만든 캐릭터 이미지와 수정된 메시·텍스처·동작 역시 CC BY-SA 3.0으로 배포한다. 원작자와 라이선스 링크 및 수정 사실을 파일이나 게임 크레딧에 유지한다.

- 원본 배우는 테살리아 말, 갈기와 꼬리, 기마 인물이다. 0 A.D. 아트 커밋은 `61a3b9507d974084e6badb88a0826bd89a6d5b8b`이다. 중간 GLB에는 여러 배우와 소품이 조립되어 있다. [원본 저장소](https://gitea.wildfiregames.com/0ad/0ad/src/commit/61a3b9507d974084e6badb88a0826bd89a6d5b8b/binaries/data/mods/public/art) · [조립된 GLB](https://huggingface.co/datasets/codepawl/0ad-art-glb/resolve/main/engine/units-athenians-cavalry-javelinist-b-m/units-athenians-cavalry-javelinist-b-m.glb)
- 당 작업에서는 고대 장비를 제외하고 리그를 말·기수 두 개로 재구성했다. 원작의 COLLADA 갤럽 전 구간을 복원해 굽혔다 펴는 자세와 지지 구간을 살렸다. 기수의 양팔과 상체를 승마 위치로 보정하고 한 손을 올렸다 되돌리는 세리머니를 제작했다. 헬멧·챙·마구와 스포츠 의상 재질을 추가했다. [갤럽 원본](https://github.com/0ad/0ad/blob/61a3b9507d974084e6badb88a0826bd89a6d5b8b/binaries/data/mods/public/art/animation/quadraped/horse_gallop.dae) · [털 무늬 원본](https://github.com/0ad/0ad/tree/61a3b9507d974084e6badb88a0826bd89a6d5b8b/binaries/data/mods/public/art/textures/skins/skeletal)
- Blender 3.3.21의 `RigLab.blend`와 `Textures`는 함께 둔다. 동봉한 `Source/Mounted.glb`의 SHA-256은 `e08558ff502ed100a788ea38004fa6e04bbede3a2117ca3e1d7fbb1078cf62d8`이다. 갤럽 원본도 `Source/horse_gallop.dae`에 포함했다. 프로젝트 루트에서 아래 명령을 실행하면 오프라인으로 리그를 다시 제작할 수 있다. Python은 Blender 내부에서 제작할 때만 사용한다.

```powershell
& $BlenderExe -b --factory-startup --python-exit-code 3 --python Scripts/build_riglab.py -- ArtSource/RigLab/Source/Mounted.glb ArtSource/RigLab
& $BlenderExe -b --factory-startup --python-exit-code 3 --python Scripts/fit_horse_eyes.py -- ArtSource/RigLab
```

두 번째 명령은 양쪽 눈을 말의 원본 UV와 얼굴 스키닝에 맞추고, 뺨끈을 눈 뒤로 돌려 `Horse.fbx`와 `RigLab.blend`에 저장한다. SW Night Derby에서 제작한 홍채 무늬, 눈꺼풀, 뺨끈 수정과 이를 포함한 말 모델에도 위 CC BY-SA 3.0을 적용한다. `DerbyIris.png`의 동공과 홍채에는 조명 반사가 그려져 있지 않다. 실행 시 볼록한 표면에 장면의 조명이 반사된다.
