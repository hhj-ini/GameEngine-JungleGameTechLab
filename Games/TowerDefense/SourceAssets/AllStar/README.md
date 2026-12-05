# 정글 vs 빅테크 전시맵

캡처에서 고른 11종에 14주차 애니멀 히토리를 추가했다. RTX 골렘 자리에는 RTX 타워를 배치했다. TowerDefense 콘텐츠 브라우저에서 `Maps/AllStarShowcase/AllStarShowcase`를 열면 된다. [전시맵](../../Content/Maps/AllStarShowcase/AllStarShowcase.masset) · [전체 모습](Showcase.jpg)

| 캐릭터 | 메시 | FBX | Macaw에서 사용할 에셋 |
|---|---|---|---|
| SW-AI랩 교육생 | 스켈레탈 80본 | [FBX](SWAI/SWAI.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/SWAI/SWAI.masset) |
| 게임테크랩 고인물 | 스켈레탈 80본 | [FBX](TechLab/TechLab.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/TechLab/TechLab.masset) |
| 게임랩 게이머 | 스켈레탈 80본 | [FBX](GameLab/GameLab.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/GameLab/GameLab.masset) |
| 코치님 | 스켈레탈 80본 | [FBX](Coach/Coach.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/Coach/Coach.masset) |
| 봇치 | 스켈레탈 106본 | [FBX](Bocchi/Bocchi.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/Bocchi/Bocchi.masset) |
| 애니멀 히토리 | 스켈레탈 7본 | [FBX](AnimalHitori/AnimalHitori.fbx) | [메시](../../Content/Characters/PelicanValley/AnimalHitoriRig/AnimalHitoriRig.masset) |
| 크롬 공룡 | 스태틱 | [FBX](ChromeDino/ChromeDino.fbx) | [메시](../../Content/Maps/AllStarShowcase/Models/ChromeDino/ChromeDino.masset) |
| RTX 타워 | 스켈레탈 5본 | [FBX](RTXTower/RTXTower.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/RTXTower/RTXTower.masset) |
| GPT | 스태틱 | [FBX](GPT/GPT.fbx) | [메시](../../Content/Maps/AllStarShowcase/Models/GPT/GPT.masset) |
| Gemini | 스태틱 | [FBX](Gemini/Gemini.fbx) | [메시](../../Content/Maps/AllStarShowcase/Models/Gemini/Gemini.masset) |
| Claude | 스태틱 | [FBX](Claude/Claude.fbx) | [메시](../../Content/Maps/AllStarShowcase/Models/Claude/Claude.masset) |
| Santa Claus in Trouble | 스태틱 | [FBX](Santa/Santa.fbx) | [메시](../../Content/Maps/AllStarShowcase/Models/Santa/Santa.masset) |

## 캐릭터 사용 메모

- **애니멀 히토리**는 14주차 `PhysicsProj/Content/Maps/PelicanValley.masset`의 Animal Hitori 컴포넌트에서 가져왔다. 공유용 ZIP에는 원본 Macaw 에셋, 머티리얼과 셰이더, 애니메이션 6종을 포함한 FBX, 사용 안내가 들어 있다. [공유용 ZIP](AnimalHitori/AnimalHitori_Week14.zip) · [모습](AnimalHitori/Preview.jpg)
- **RTX 타워**는 171,054삼각형이다. 하부는 고정하고 `Turret` 본으로 포탑을 돌릴 수 있다. 3개의 팬 본으로 만든 회전 루프를 포함한다. 전시에는 정지 포즈를 사용했다. [모습](RTXTower/Preview.jpg) · [팬 회전 클립](../../Content/Maps/AllStarShowcase/Rigged/RTXTower/Animations/RTXTower_Anim.masset)
- **교육생·코치**는 Microsoft Rocketbox 기반이며 각 스켈레탈 에셋 폴더의 `Animations`에 호흡 루프가 있다. SW-AI랩은 초록색, 게임테크랩은 파란색, 게임랩은 하늘색 명찰줄이다. 회색 코치 후드 왼쪽 가슴에는 민트색 나침반 심벌을, 등판에는 크래프톤 정글 로고를 넣었다. [코치 앞·뒤](Coach/Hoodie.png) · [로고 출처](https://jungle.krafton.com/) · [Microsoft Rocketbox](https://github.com/microsoft/Microsoft-Rocketbox) · [라이선스](Rocketbox-LICENSE.txt)
- **봇치**는 로컬 `bocchi-the-rock-gotoh-hitori.zip`의 모델과 원본 텍스처 5장을 사용했다. **GPT·Gemini·Claude**는 LobeHub 벡터 로고를 입체 메시로 변환했다. [로고 출처](https://github.com/lobehub/lobe-icons/tree/master/packages/static-svg/icons)
- **크롬 공룡**의 걷기는 원본 GLB에 들어 있다. 제작자는 MayMax이고 원본 표시는 CC BY 4.0이다. [걷기 GLB](ChromeDino/ChromeDino.glb) · [원본](https://sketchfab.com/3d-models/3d-chrome-dino-walking-38aedc02c0b2412babdc4d0eac7c6803) · [라이선스](https://creativecommons.org/licenses/by/4.0/)
- **산타**는 2002년 PC판의 메시·텍스처를 사용했다. 원작 ANI는 별도 보관했다. [원본 파일](Santa/Original) · [PC판 배포본](https://archive.org/details/santa-claus-in-trouble-2002) · [XPK 포맷](https://github.com/AstralKitsune/Joymania)
