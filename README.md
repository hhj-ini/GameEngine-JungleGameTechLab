# Krafton Jungle GameTech Lab — 게임 엔진 프로젝트 모음

크래프톤 정글 GameTech Lab에서 주차별로 팀을 바꿔 가며 만든 DirectX 11 기반 C++ 게임 엔진 프로젝트를 한 저장소에 모았습니다.
각 주차의 팀 저장소를 커밋 이력 그대로 가져와 `weekN` 브랜치에 두었습니다.

- `main` 브랜치에는 이 소개 문서와 주차별 정리 문서만 있습니다.
- 주차별 코드는 아래 표의 브랜치에서 볼 수 있습니다.
- 주차마다 제가 맡은 작업은 [WEEKLY_WORK.md](WEEKLY_WORK.md)에 정리했습니다.

## 브랜치 목록

| 주차 | 브랜치 | 주제 (제가 맡은 부분) | 원본 저장소 · 브랜치 |
| --- | --- | --- | --- |
| 2주차 | [`week2`](../../tree/week2) | D3D11 렌더러, 3D 피킹, 선택 아웃라인, 리소스 매니저 | Seokwon-Park/Techlab4_Week02_Team10 · `dev` |
| 3주차 | [`week3`](../../tree/week3) | 텍스트 렌더링(MSDF 한글 폰트), DDS 텍스처 | Kimyoungkyun-jg/week3_team9 · `main` |
| 4주차 | [`week4`](../../tree/week4) | 4분할 멀티 뷰포트, 스플리터 | tiresomenist/GameTechLabWeek4 · `Development` |
| 5주차 | [`week5`](../../tree/week5) | 프러스텀 컬링, BVH | Lemonade8080/Macaw · `master` |
| 6주차 | [`week6`](../../tree/week6) | PIE, 다중 월드, 무브먼트 컴포넌트 | hhj-ini/Newtori · `main` |
| 7주차 | [`week7`](../../tree/week7) | ImGui 서브모듈 정리 | VirtualExplorer7613/Techlab4_Week07_Team2 · `master` |
| 8주차 | [`week8`](../../tree/week8) | 섀도우 아틀라스 | 808Jade/Techlab4_Week8 · `main` |
| 9주차 | [`week9`](../../tree/week9) | 델리게이트, 로컬 멀티 화면 분할, 스프링 암, 카메라 연출 | jwinnie97/GameTechLab_W9_Team05 · `main` |
| 10주차 | [`week10`](../../tree/week10) | 스켈레탈 메시, CPU 스키닝 | Y0ngjun/GTL4_WEEK10_TEAM5 · `main` |
| 11주차 | [`week11`](../../tree/week11) | 스키닝 렌더 파이프라인, 스키닝 통계 | rurain7763/WEEK11TEAM3 · `main` |
| 12주차 | [`week12`](../../tree/week12) | 파티클 충돌·가속도 모듈, 파티클 통계 | sadoe3/TechLab_Week12_Team1 · `main` |
| 13주차 | [`week13`](../../tree/week13) | 피직스 에셋, 랙돌 | rlawhdrhs/Week13_Team5 · `main` |
| 14주차 | [`week14`](../../tree/week14) | 지형 피킹, 레벨 전환, 리소스 누수 점검 | hhj-ini/WEEK14_TEAM6 · `dev` |
| 15주차 | [`week15`](../../tree/week15) | 타워 디펜스 게임: 타워·전투·생산·리더보드, 성능 최적화 | ppika-chu/week15_team4 · `master` |

## 참고

- 브랜치의 커밋 이력에는 팀원 모두의 커밋이 들어 있습니다. 제 커밋만 보려면 아래처럼 작성자로 걸러 보면 됩니다.

  ```bash
  git log week9 --author="HYEJIN HWANG" --no-merges
  ```

- 5주차 브랜치(`week5`)에는 제 커밋이 없습니다. 5주차에 한 프러스텀 컬링·BVH 작업은 `week15` 브랜치의 이력에 들어 있습니다.
- 일부 브랜치에는 50MB가 넘는 에셋 파일이 들어 있어서 내려받는 데 시간이 걸릴 수 있습니다. `week15`는 압축한 크기만 2GB가 넘습니다.
