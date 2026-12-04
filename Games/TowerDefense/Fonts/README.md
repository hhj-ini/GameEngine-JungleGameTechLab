# 게임 UI 글꼴

이 폴더는 글꼴 **원본**과 굽기 설정을 둡니다. 게임이 실제로 읽는 아틀라스는 `Content/Fonts/<이름>.json`과 `.png`입니다.

| 이름 | 원본 | 역할 | 라이선스 |
| --- | --- | --- | --- |
| (비움) | 엔진 기본 Pretendard | 본문, 설명, 조작 안내 | OFL |
| `Paperlogy-ExtraBold` | 페이퍼로지 8 ExtraBold | 패널 제목, 결과 화면 | OFL |
| `Paperlogy-Black` | 페이퍼로지 9 Black | 큰 제목, 웨이브 알림 | OFL |
| `BebasNeue` | Bebas Neue | 골드, 데미지, 스코어 같은 숫자·영문 | OFL |
| `TmonMonsori` | 티몬 몬소리 | "K.O." 같은 순간 연출 | 파일 직접 추가 필요 ([TmonMonsori/README.md](TmonMonsori/README.md)) |

## 글꼴 쓰기

- **위젯 에디터:** 텍스트·버튼 위젯의 Appearance → Font 목록에서 고릅니다. 목록은 프로젝트 `Content/Fonts`에 구운 글꼴이고, Default는 기본 글꼴입니다. 에디터 미리보기는 기본 글꼴로 보이고, PIE와 게임 화면에서 바뀐 글꼴로 그려집니다.
- **Lua:** HUD 스크립트에서 `Actor:SetWidgetFont("ResultTitle", "Paperlogy-Black")`, 다른 스크립트에서 `World.GetHUD():SetWidgetFont(...)`. 버튼 이름을 넣으면 버튼 안 글자가 바뀝니다. 빈 문자열을 넣으면 기본 글꼴로 돌아갑니다. 지금 전장 HUD는 [BattlefieldHUD.lua](../Content/Scripts/BattlefieldHUD.lua)의 `widgetFonts` 표로 적용합니다.
- **C++:** `UTextBlock::SetFontName("BebasNeue")`, 또는 `FWidgetDrawList::AddText(..., FontName)`.

글꼴에 없는 문자가 문자열에 하나라도 있으면 그 문자열은 기본 글꼴로 그립니다. 예를 들어 `BebasNeue`에 `골드 120`을 넣으면 한글이 없어서 기본 글꼴로 나옵니다. 숫자 전용 글꼴은 숫자만 있는 텍스트에 쓰세요.

엔진은 프로젝트의 `Content/Fonts`를 먼저 찾고, 없으면 엔진의 `Engine/Content/Fonts`를 찾습니다. 찾지 못한 이름은 로그에 경고를 한 번 남기고 기본 글꼴을 씁니다.

## 글꼴 굽기

저장소 루트에서 실행합니다.

```powershell
powershell -ExecutionPolicy Bypass -File Scripts\BakeFonts.ps1
powershell -ExecutionPolicy Bypass -File Scripts\BakeFonts.ps1 -Only BebasNeue
```

- 처음 실행하면 msdf-atlas-gen 1.4를 공식 GitHub 릴리스에서 받아 SHA-256을 확인한 뒤 `.tools/msdf-atlas-gen/1.4`에 둡니다.
- 결과는 `Content/Fonts/<이름>.json`, `.png`이고, 라이선스는 `Content/Fonts/Licenses/<이름>.txt`로 복사돼 게임과 함께 배포됩니다.
- 실행 후 각 글꼴의 아틀라스 크기와 "글꼴에 없는 문자" 수를 출력합니다.
- 설정은 기본 글꼴과 같은 MTSDF, 거리 범위 4입니다. 한글 글꼴은 글자 크기 32, 라틴 전용 글꼴은 64로 굽습니다.

## 새 글꼴 추가

1. 원본 글꼴과 라이선스 전문을 이 폴더 아래 새 폴더에 넣습니다. 상업적 사용과 게임 임베딩이 허용되는지 먼저 확인합니다.
2. [Fonts.json](Fonts.json)에 항목을 더합니다. 이름은 영문, 숫자, `-`, `_`만 씁니다.
3. 한글이 있으면 `Charsets/KoreanUI.txt`(ASCII, 한글 호환 자모, 완성형 2,350자, HUD 기호), 숫자·영문 전용이면 `Charsets/Latin.txt`를 지정합니다.
4. 굽기 스크립트를 실행하고 `Content/Fonts`의 결과를 함께 커밋합니다.
