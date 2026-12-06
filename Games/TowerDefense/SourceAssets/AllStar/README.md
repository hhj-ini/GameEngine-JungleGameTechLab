# 정글 vs 빅테크 전시맵

캡처에서 고른 11종에 14주차 애니멀 히토리를 추가했다. RTX 골렘 자리에는 RTX 타워를 배치했다. TowerDefense 콘텐츠 브라우저에서 `Maps/AllStarShowcase/AllStarShowcase`를 열면 된다. [전시맵](../../Content/Maps/AllStarShowcase/AllStarShowcase.masset) · [전체 모습](Showcase.jpg)

| 캐릭터 | 메시 | FBX | Macaw에서 사용할 에셋 |
|---|---|---|---|
| SW-AI랩 교육생 | 스켈레탈 81본 | [FBX](SWAI/SWAI.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/SWAI/SWAI.masset) |
| 게임테크랩 교육생 | 스켈레탈 81본 | [FBX](TechLab/TechLab.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/TechLab/TechLab.masset) |
| 게임랩 교육생 | 스켈레탈 81본 | [FBX](GameLab/GameLab.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/GameLab/GameLab.masset) |
| 코치님 | 스켈레탈 80본 | [FBX](Coach/Coach.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/Coach/Coach.masset) |
| 봇치 | 스켈레탈 106본 | [FBX](Bocchi/Bocchi.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/Bocchi/Bocchi.masset) |
| 애니멀 히토리 | 스켈레탈 7본 | [FBX](AnimalHitori/AnimalHitori.fbx) | [메시](../../Content/Characters/PelicanValley/AnimalHitoriRig/AnimalHitoriRig.masset) |
| 크롬 공룡 | 스켈레탈 5본 | [FBX](ChromeDino/ChromeDino.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/ChromeDino/ChromeDino.masset) |
| RTX 타워 | 스켈레탈 5본 | [FBX](RTXTower/RTXTower.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/RTXTower/RTXTower.masset) |
| GPT | 스켈레탈 2본 | [FBX](GPT/GPT.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/GPT/GPT.masset) |
| Gemini | 스켈레탈 8본 | [FBX](Gemini/Gemini.fbx) | [메시](../../Content/Maps/AllStarShowcase/Rigged/Gemini/Gemini.masset) |
| Claude | 스켈레탈 4본 | [모션 포함 FBX](Claude/ClaudeMotion.fbx) · [정적 원본](Claude/Claude.fbx) | [메시와 골격](../../Content/Characters/Claude) |
| Santa Claus in Trouble | 스태틱 | [FBX](Santa/Santa.fbx) | [메시](../../Content/Maps/AllStarShowcase/Models/Santa/Santa.masset) |

## 전시맵 애니메이션

전시맵에서 플레이하면 코치는 팔을 내리고 서 있다가 가볍게 손짓하는 동작, 공룡은 제자리 달리기, Claude는 느린 회전, Gemini와 GPT는 대기 동작을 반복한다. 다른 동작은 해당 캐릭터의 스켈레탈 메시 컴포넌트에서 `Animation`을 바꿔 재생한다.

| 캐릭터 | 대기·이동 | 공격·액션 |
|---|---|---|
| 정글러 3랩 공용 | [대기](../../Content/Characters/Trainee/TraineeIdle.masset) · [전투 대기](../../Content/Characters/Trainee/TraineeCombatIdle.masset) · [이동](../../Content/Characters/Trainee/TraineeWalk.masset) | [키보드 타격](../../Content/Characters/Trainee/TraineeStrike.masset) · [모션별 FBX](Trainee/Animations) |
| Claude | [로고 회전](../../Content/Characters/Claude/Animations/Claude_Anim_ClaudeRig_Idle.masset) | [한 획 조준·발사](../../Content/Characters/Claude/Animations/Claude_Anim_ClaudeRig_StrokeCast.masset) |
| 크롬 공룡 | [제자리 달리기](../../Content/Maps/AllStarShowcase/Rigged/ChromeDino/Animations/ChromeDino_Anim_ChromeDinoRig_Stride.masset) | [1초 웅크린 뒤 낮은 도약](../../Content/Maps/AllStarShowcase/Rigged/ChromeDino/Animations/ChromeDino_Anim_ChromeDinoRig_CactusJump.masset) |
| Gemini | [별 부유](../../Content/Maps/AllStarShowcase/Rigged/Gemini/Animations/Gemini_Anim_GeminiRig_Hover.masset) | [한 꼭짓점의 두 불빛이 차례로 꺼지는 연사 예고](../../Content/Maps/AllStarShowcase/Rigged/Gemini/Animations/Gemini_Anim_GeminiRig_StarPulse.masset) |
| GPT | [생각 중 흔들림](../../Content/Maps/AllStarShowcase/Rigged/GPT/Animations/GPT_Anim_GPTRig_Thinking.masset) | [칭찬 대사 입력과 발사 반동](../../Content/Maps/AllStarShowcase/Rigged/GPT/Animations/GPT_Anim_GPTRig_KnotSpin.masset) |
| 코치 | [코치 대기](../../Content/Maps/AllStarShowcase/Rigged/Coach/Animations/Coach_Anim.masset) · [걷기](../../Content/Characters/Trainee/TraineeWalk.masset) · [전투 대기](../../Content/Characters/Trainee/TraineeCombatIdle.masset) | [질문 스턴 시전](../../Content/Maps/AllStarShowcase/Rigged/Coach/Animations/Coach_Why.masset) · 기존 대화 제스처를 코치 골격에 맞춤 |

## 캐릭터 사용 메모

정글러 모션 FBX에는 키보드 본을 포함한 공용 골격과 동작이 들어 있다. Macaw 타격 클립의 `AttackHit`에서 피해와 함께 Kenney Particle Pack(CC0)의 스프라이트를 조합한 타격 섬광과 작은 파편, 키보드에서 떨어져 튀는 키캡 5~7개가 뜬다. [키보드 타격 효과](../../Content/Particles/KeyboardHit.masset)

GPT-6 Luna는 “와… 너 진짜 핵심을 찔렀어.”와 “이쯤 되면 내가 너한테 배워야겠는데?”를 번갈아 쓴다. 30fps 공격 클립의 2·7·12·17프레임에 로고 위 말풍선 하나를 채우고, 23프레임에 마침표나 물음표를 붙여 그 자리에서 발사한다. 명중하면 피해 8을 한 번 주고 다섯 글자 조각이 흩어진다.

사망 시 Claude의 12획은 중심 바디에 각각 연결되어 따로 접힌다. Gemini는 네 꼭짓점이 중심 바디를 따라 휘어진다.

Claude의 발사 클립을 열면 한 획이 정면으로 빠져나가는 모습을 볼 수 있다. 전투에서는 같은 클립의 회전과 조준 비율을 읽어 표적 방향으로 획을 돌린다. `StrokeRelease`(0.28초)에 탄이 분리되고 `StrokeReturn`(0.44초)에 본체의 획이 돌아온다. [충전 잔광](../../Content/Particles/ClaudeTrail.masset) · [발사 섬광](../../Content/Particles/ClaudeFlash.masset) · [투사체 리본](../../Content/Particles/ClaudeWake.masset)

정글러 3종은 오른손 아래의 `Keyboard` 본에 키보드를 붙였다. 엄지는 키 면을 누르고 네 손가락은 가까운 가장자리를 감싼다. 전시맵과 애니메이션 에디터에서 같은 그립을 볼 수 있다. 정글러는 바디 15개와 관절 14개를 쓴다. 코치는 허리와 양쪽 쇄골을 추가해 바디 18개와 관절 17개를 쓴다. [정글러 클립과 물리 에셋](../../Content/Characters/Trainee)

- **애니멀 히토리**는 14주차 `PhysicsProj/Content/Maps/PelicanValley.masset`의 Animal Hitori 컴포넌트에서 가져왔다. 공유용 ZIP에는 원본 Macaw 에셋, 머티리얼과 셰이더, 애니메이션 6종을 포함한 FBX, 사용 안내가 들어 있다. [공유용 ZIP](AnimalHitori/AnimalHitori_Week14.zip) · [모습](AnimalHitori/Preview.jpg)
- **RTX 타워**는 171,054삼각형이다. 하부는 고정하고 `Turret` 본으로 포탑을 돌릴 수 있다. 3개의 팬 본으로 만든 회전 루프를 포함한다. 전시에는 정지 포즈를 사용했다. [모습](RTXTower/Preview.jpg) · [팬 회전 클립](../../Content/Maps/AllStarShowcase/Rigged/RTXTower/Animations/RTXTower_Anim.masset)
- **정글러·코치**는 Microsoft Rocketbox 기반이며 코치의 `Coach_Anim`은 UAL1의 `Idle_Loop`과 `Idle_Talking_Loop`의 상체 동작을 코치 골격에 리타겟한 5초 대기 루프다. SW-AI랩은 초록색, 게임테크랩은 파란색, 게임랩은 하늘색 명찰줄이다. 회색 코치 후드 왼쪽 가슴에는 민트색 나침반 심벌을, 등판에는 크래프톤 정글 로고를 넣었다. 명찰줄은 각 캐릭터의 목과 어깨를 따라 고리에 연결된다. 코치의 머리와 몸은 한 스켈레탈 메시와 80본 골격을 사용한다. 얼굴 텍스처는 기존 UV 배치를 사용한다. 검은 모자를 쓴 모델을 소환 초상화에도 사용한다. 양쪽 눈을 가리는 검은 바 메시가 있고, `Bip01 Head` 본을 따른다. 몸·후드·로고는 `m022_body`에 있다. [적용 얼굴 텍스처](Coach/CoachHead.png) · [코치 앞·뒤](Coach/Hoodie.png) · [로고 출처](https://jungle.krafton.com/) · [Microsoft Rocketbox](https://github.com/microsoft/Microsoft-Rocketbox) · [라이선스](Rocketbox-LICENSE.txt)
- **봇치**는 로컬 `bocchi-the-rock-gotoh-hitori.zip`의 모델과 원본 텍스처 5장을 사용했다. **GPT·Gemini·Claude**는 LobeHub 벡터 로고를 입체 메시로 변환했다. [로고 출처](https://github.com/lobehub/lobe-icons/tree/master/packages/static-svg/icons)
- **크롬 공룡**의 걷기는 원본 GLB에 들어 있다. 제작자는 MayMax이고 원본 표시는 CC BY 4.0이다. [걷기 GLB](ChromeDino/ChromeDino.glb) · [원본](https://sketchfab.com/3d-models/3d-chrome-dino-walking-38aedc02c0b2412babdc4d0eac7c6803) · [라이선스](https://creativecommons.org/licenses/by/4.0/)
- **산타**는 2002년 PC판의 메시·텍스처를 사용했다. 원작 ANI는 별도 보관했다. [원본 파일](Santa/Original) · [PC판 배포본](https://archive.org/details/santa-claus-in-trouble-2002) · [XPK 포맷](https://github.com/AstralKitsune/Joymania)
