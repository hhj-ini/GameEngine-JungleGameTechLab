Campus - 크래프톤 정글 캠퍼스(경기도 용인시 처인구 영문로 55) 주변 2016 x 2016 m 실측 지형

[Landscape Actor 설정]  (Scenes/Campus.scene)
  HeightmapTexture   : Terrain/Campus/H_Campus_2017_L16.png   (2017x2017, 16bit, 32x32 조각)
  CellSize           : 1        (m, 정점 간격)
  HeightScale        : 116.06   (m, 16bit 0 = 해발 68.96 m, 65535 = 해발 185.02 m)
  LandscapeMaterial  : Terrain/Campus/M_Campus.mat
  SplatMap           : 비움     (레이어 0 = 항공사진 100%)
  액터 위치          : 원점 (0, 0, 0). 머티리얼 UV가 월드 좌표 기준이라 옮기면 사진이 어긋난다

[방향]
  하이트맵·컬러맵의 북서쪽 모서리가 엔진 원점이다. 엔진 +X = 동쪽, 엔진 +Y = 남쪽
  (이미지 열 = +X, 이미지 행 = +Y, 이미지 위쪽 = 북쪽)
  북서쪽 모서리 UTM-K(EPSG:5179) = (973088.73, 1920028.07)
  중심 위경도 = (127.20784, 37.26973)

[파일]
  H_Campus_2017_L16.png : 등고선·표고점을 1 m 격자로 보간 (Setup/Tools/BuildHeightmapFromNGII.py)
  T_Campus_Color.jpg    : 항공사진 8484x8484 (0.238 m/픽셀), 하이트맵과 같은 격자로 다시 펼침 (Setup/Tools/BuildColorMap.py)
  M_Campus.mat          : Textures[0] = 항공사진, TerrainTileScale = 1/2016 (지형 전체에 한 장)
                          하이트맵은 건물 터(외곽선 안 중앙값)와 도로(폭 6 m)를 평평하게 다듬은 것
  SM_Campus_Buildings.obj : 건물 2453동 돌출 메시. 높이 = 실측 높이 > 층수 x 3.3 m > 기본값(2.5/4 m)
                          지붕 = 항공사진(지형과 같은 UV), 벽 = T_Wall*_D.png 반복. Materials/ 에 슬롯별 .mat
                          다시 만들면 Build/Cache/Meshes/.../SM_Campus_Buildings.obj.bin 을 지워야 새 OBJ를 읽는다

[원본 데이터 출처]
  - 높이: 국토지리정보원 국가기본도 등고선·표고점 (경기), 브이월드 공간정보 다운로드
  - 항공사진: 브이월드 오픈API WMTS 영상지도 (줌 19)
  이용 조건: 브이월드 저작권정책 = 공공누리 제1유형(출처표시). 상업적 이용·변경 가능, 출처 표시 필수
  출처 표기 예: "국토교통부 브이월드(www.vworld.kr), 국토지리정보원"

[다시 만들기]
  Setup/Tools/FetchVWorldSatellite.py  → 영상 타일 받기 (인증키: Setup/Tools/.vworld_key, 커밋 제외)
  Setup/Tools/BuildHeightmapFromNGII.py → 하이트맵
  Setup/Tools/BuildColorMap.py         → 컬러맵
  Setup/Tools/BuildCampusBuildings.py  → 건물·도로 평탄화 하이트맵 + 건물 메시·외벽 텍스처·머티리얼
  원본 데이터는 Setup/Tools/Raw/ (커밋 제외)
