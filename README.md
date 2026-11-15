# SoundCompas — 64-Part GS/GM2 Sound Module

Roland SC-8850의 MIDI 구현(64파트 · 4포트 · GS/GM/GM2 · GS SysEx · NRPN)을 따르는 가상 음원 모듈입니다.
macOS(VST3 / AU / Standalone, Apple Silicon · Intel · Universal)와 Windows 10 이상(VST3 / Standalone, x64 · ARM64)을 지원합니다.
사운드는 SoundFont 2 뱅크로 재생합니다. 처음 실행할 때는 내장 GM 뱅크(코드로 합성)가 로드되며,
RSE-VST(Tablarion)의 GM 뱅크가 있으면 그것을 자동으로 사용합니다.

![panel](docs/panel.png)

## 빌드 — macOS (Xcode)

```sh
brew install cmake           # 처음 한 번
./setup.sh                   # JUCE 8.0.9를 받고 build/SoundCompas.xcodeproj 생성
open build/SoundCompas.xcodeproj
```

Run 버튼 옆의 스킴 메뉴에서 CPU를 고른 뒤 *Product › Build* 합니다.

| Xcode 스킴 | 구성 | CPU | 결과 폴더 |
|---|---|---|---|
| **SoundCompas - Apple Silicon** | `AppleSilicon` (release) | arm64 | `build/SoundCompas_artefacts/AppleSilicon/` |
| **SoundCompas - Intel** | `Intel` (release) | x86_64 | `build/SoundCompas_artefacts/Intel/` |
| **SoundCompas - Universal** | `Universal` (release) | arm64 + x86_64 (단일 바이너리) | `build/SoundCompas_artefacts/Universal/` |
| SoundCompas - Debug | `Debug` | 이 Mac의 CPU | `build/SoundCompas_artefacts/Debug/` |

각 폴더에는 `Standalone/SoundCompas.app`, `VST3/SoundCompas.vst3`, `AU/SoundCompas.component`가 생깁니다.
빌드 후 VST3/AU는 **이 Mac에서 실행 가능한 CPU일 때만** `~/Library/Audio/Plug-Ins`에 복사됩니다
(`-DSOUNDCOMPAS_INSTALL_PLUGINS=OFF`로 끌 수 있음). 프로젝트 폴더를 옮기면 `./setup.sh`를 다시 실행하세요.

명령줄 빌드:

| 명령 | 결과 |
|---|---|
| `./build.sh applesilicon` | Apple Silicon (arm64) |
| `./build.sh intel` | Intel (x86_64) |
| `./build.sh universal` | Universal (arm64 + x86_64) |
| `./build.sh all` | 위 세 가지 모두 |
| `./build.sh dist` | 세 가지 모두 빌드 후 `dist/*.zip` 생성 |

## 빌드 — Windows 10 / 11

필요한 것: Visual Studio 2022(“C++를 사용한 데스크톱 개발”), CMake 3.22+, Git

```bat
build-windows.bat          :: x64     -> dist\Windows-x64\
build-windows.bat arm64    :: ARM64   -> dist\Windows-ARM64\
build-windows.bat all      :: 둘 다
```

결과물은 `SoundCompas.vst3`(VST3 번들)와 `SoundCompas.exe`(Standalone)입니다. 정적 C++ 런타임으로 빌드하므로
VC++ 재배포 패키지 없이 실행됩니다. VST3는 `C:\Program Files\Common Files\VST3\`에 복사합니다.
설치 프로그램은 Inno Setup 6으로 `iscc Installer\Windows\SoundCompas.iss`를 실행해 만듭니다(ARM64는 `/DArch=ARM64`).

Windows PC가 없으면 GitHub에 올리기만 해도 됩니다. `.github/workflows/build.yml`이 macOS 3종과 Windows x64/ARM64
(설치 프로그램 포함)를 자동으로 빌드하고 Artifacts로 올립니다.

## 사운드 뱅크

기본 뱅크로 **GeneralUser GS 2.0.3**(S. Christian Collins)이 플러그인 번들에 들어 있습니다. 실제 악기를 녹음한
샘플로 만든 GS/SC-88 호환 뱅크이고 재배포가 허용됩니다(`Resources/SoundFonts/GeneralUser-GS-LICENSE.txt`).
시작할 때 아래 순서로 찾아 첫 번째 폴더의 `.sf2`를 로드하며, 한 폴더 안에서는 GS용 뱅크(GeneralUser GS 등)가
먼저입니다.

1. `~/Library/Application Support/SoundCompas/SoundFonts/` (Windows: `%APPDATA%\SoundCompas\SoundFonts\`)
2. 플러그인/앱 번들 안의 `Resources/SoundFonts/` (Windows는 `.exe` 옆의 `SoundFonts\`)
3. `~/Library/Application Support/Tablarion/SoundFonts/` (RSE-VST 뱅크 폴더)
4. 없으면 내장 GM 뱅크(합성 파형)

### 오버레이 뱅크(전용 피아노 등)

`SoundFonts/Overlays/` 폴더의 `.sf2`는 메인 뱅크 위에 겹쳐 로드되어, 같은 뱅크/프로그램 번호의 음색만 바꿉니다.
예를 들어 **Salamander Grand Piano**(Yamaha C5, 16단계 벨로시티 녹음, Alexander Holm, CC-BY 3.0)를 넣으면
GM 0번 Acoustic Grand Piano만 Salamander로 바뀌고 나머지는 GeneralUser GS 그대로입니다. 받는 곳은
FreePats(freepats.zenvoid.org ▸ Piano)의 `SalamanderGrandPiano-SF2-V3+20200602.tar.xz`(압축 310 MB, SF2 1.27 GB)입니다.
용량 때문에 번들에는 넣지 않았습니다. 이 뱅크로 만든 음원을 배포할 때는 CC-BY 표기(Alexander Holm)가 필요합니다.

오버레이를 합칠 때 SoundCompas는 두 가지를 자동으로 맞춥니다.

* **레벨**: 바꾸는 음색과 같은 음량이 되도록 프리셋 감쇠를 보정합니다.
* **다이내믹**: 4단계 이상 벨로시티 레이어가 있는 악기는 녹음 자체에 셈여림이 들어 있으므로 SF2 기본 벨로시티 커브를
  절반으로 줄입니다. Salamander는 pp–ff 범위가 53 dB에서 33 dB로 바뀌어 실제 그랜드 피아노 범위에 가까워집니다.

SYSTEM ▸ OVERLAY로 켜고 끌 수 있고(A/B 비교), SF2 버튼 메뉴의 *Show the overlay folder*로 폴더를 엽니다.
오버레이는 메모리에 함께 올라가므로 Salamander를 쓰면 인스턴스당 약 1.3 GB를 사용합니다.

다른 실녹음 뱅크도 이 폴더에 넣으면 SYSTEM ▸ BANK에서 고를 수 있습니다. 예를 들어 FluidR3_GM(MIT, 약 141 MB)은
GS 배리에이션 음색이 적은 대신 GM 128음색의 샘플이 더 깁니다.

패널의 **SF2** 버튼이나 드래그 앤 드롭으로 언제든 바꿀 수 있고, DAW 프로젝트에 경로가 저장됩니다.
GS 배리에이션(Bank MSB)과 드럼 세트(bank 128)는 SoundFont 프리셋 번호를 그대로 사용하며, 없는 배리에이션은
GS 규칙대로 캐피털 톤(서브 캐피털 → 0번 뱅크)으로 대체됩니다(LCD에 `*CAPITAL` 표시).

## 프런트 패널

| 컨트롤 | 동작 |
|---|---|
| **POWER** | 전원. 켜면 부팅 화면 후 GS 리셋(실기와 같음) |
| **VOLUME** | 아날로그 출력 레벨(DAW 자동화 가능, 8 = 0 dB) |
| **MIDI IN A–D / SYS** | 포트별 MIDI 수신, SysEx 디스플레이 메시지 표시 LED |
| **PART ◀ ▶** | 파트 A01–D16 선택(메뉴 페이지에서는 항목 이동) |
| **INSTRUMENT ◀ ▶** | 프로그램 변경(드럼 파트는 드럼 세트). 메뉴 페이지에서는 값 변경 |
| **LEVEL / PAN / REVERB / CHORUS / DELAY / KEY SHIFT / MIDI CH / VARIATION ◀ ▶** | 선택 파트 파라미터. 누른 항목은 **VALUE** 다이얼로도 조절 |
| **ALL** | 켜면 LEVEL·PAN·KEY SHIFT가 마스터 값, REVERB·CHORUS·DELAY가 이펙트 리턴 레벨을 조절 |
| **MUTE** | 파트 뮤트(ALL과 함께: 전체 뮤트/해제) |
| **EFX** | 선택 파트를 인서션 EFX에 할당/해제 |
| **MENU / EXIT** | REVERB → CHORUS → DELAY → EQ → EFX → SYSTEM 페이지 / PLAY 화면으로 |
| **VALUE** | 조그 다이얼(드래그 또는 휠) |
| **LIGHT** | LCD 백라이트 색(앰버 / 아이스 블루 / 그린 / 화이트) |
| **SF2 / OPEN / PLAY** | 뱅크 로드, MIDI 파일 열기, 내장 SMF 플레이어 재생/정지 |
| **PREVIEW / PANIC** | 선택 파트 미리 듣기(누르는 동안), 모든 소리 끄기 |

`.sf2`나 `.mid`를 패널에 끌어다 놓아도 됩니다. SMF의 FF 21(MIDI Port) 메타 이벤트로 포트 A–D가 지정된
SC-8850용 64파트 시퀀스도 그대로 재생합니다. 패널 조작은 모두 실제 GS SysEx로 변환해 엔진에 보내므로,
외부 시퀀서가 보낸 메시지와 똑같이 처리됩니다.

## MIDI 구현

| 분류 | 내용 |
|---|---|
| 파트 / 포트 | 64파트(A01–D16), 파트별 수신 채널(같은 채널에 여러 파트 레이어 가능). 호스트 입력은 SYSTEM › RX PORT로 지정한 포트로 들어감 |
| 채널 메시지 | Note, Poly/Channel Pressure, Pitch Bend, Program Change, Bank Select MSB/LSB |
| CC | 1, 5, 6/38, 7, 10, 11, 64, 65, 66, 67, 71–78(GM2 사운드 컨트롤), 84, 91, 93, 94, 98–101, 120–127 |
| RPN | 0 벤드 레인지, 1 파인 튠, 2 코스 튠, 5 모듈레이션 깊이(GM2) |
| NRPN (GS) | 비브라토 레이트/깊이/딜레이, TVF 컷오프/레조넌스, 엔벨로프 어택/디케이/릴리스, 드럼 악기별 피치/레벨/팬/리버브/코러스/딜레이 |
| 유니버설 SysEx | GM1 On, GM2 On, GM Off, 마스터 볼륨/밸런스/파인·코스 튜닝, GM2 글로벌 파라미터(리버브·코러스) |
| GS SysEx (DT1, 체크섬 검증) | GS 리셋, 마스터 튠/볼륨/키 시프트/팬, 리버브 40 01 30–37, 코러스 38–40, 딜레이 50–5A, EQ 40 02 xx, 인서션 EFX 40 03 xx, 파트 40 1x 00–4B(톤, 수신 채널, Rx 스위치, 모노/폴리, 드럼 사용, 키 시프트, 레벨, 벨로시티 센스, 팬, 키 레인지, 센드, 톤 수정, 스케일 튜닝), 컨트롤러 목적지 40 2x(MOD/BEND/CAf/PAf/CC1/CC2), 40 4x(톤 맵, EQ/EFX 스위치), 드럼 맵 41 mp rr. 포트 B는 50 xx xx, 포트 C/D는 디바이스 ID 11H(또는 C/D 포트 수신) |
| SC 디스플레이 SysEx | 45H 10 00 00 텍스트(32자), 10 01 00 16×16 도트 이미지 |
| 이펙트 | 리버브 8종, 코러스 8종, 딜레이 10종, 2밴드 EQ, 인서션 EFX 48종(EQ, Enhancer, Humanizer, OD/DS(4× 오버샘플링), Phaser, Auto Wah, Rotary, Flanger, Tremolo, Auto Pan, Comp/Limiter, Chorus 계열, Delay 계열, Reverb/Gate Reverb, Pitch Shifter, 3D, Lo-Fi, 직렬 조합) |

## 사실감(REALISM)

SYSTEM ▸ REALISM(OFF / LIGHT / NORMAL / RICH, 기본 NORMAL)은 SF2/GS 모델 위에 실제 악기의 성질을 더합니다.
OFF는 일반 Sound Canvas 방식과 똑같이 재생합니다. GS/GM 리셋에는 영향을 받지 않고 DAW 프로젝트에 저장됩니다.

| 기능 | 내용 |
|---|---|
| 휴머나이즈 | 노트마다 미세한 음정(±1.2 cent, 현·관악기 ±3 cent, 드럼 ±6 cent)과 레벨(±0.5 dB) 차이. 같은 음을 반복해도 기계적으로 들리지 않습니다. 한 노트의 레이어는 같은 값을 써서 위상이 어긋나지 않습니다 |
| 인토네이션 드리프트 | 현·관악기·보이스의 지속음이 0.2–0.6초 주기로 ±1.8 cent 안에서 천천히 흔들립니다(연주자의 호흡·보잉) |
| 벨로시티 음색 | 약하게 연주하면 어두워집니다(배음 기준 1차 로우패스, ff에서는 완전히 열림). 뱅크가 직접 필터/벨로시티 커브를 정의한 음색은 뱅크 설정을 그대로 씁니다 |
| 댐퍼 공명 | 어쿠스틱 피아노(0–3번)에 88현 공명기(A0–C8, 배음 손실 포함). 페달을 밟거나 건반을 누르고 있는 현이 함께 울리고, 페달을 떼면 댐퍼가 0.1초 안에 멈춥니다. 하프 페달 지원. 직접음보다 약 20 dB 낮은 수준입니다 |

## 음질 — RSE-VST와의 비교

같은 SoundFont 샘플을 두 엔진으로 재생해 측정했습니다(`EngineTest`, 44.1 kHz 소스 → 48 kHz 출력, 사인파의
신호 대 잡음+앨리어싱 비).

| 소스 / 재생 음 | RSE-VST (cubic Hermite) | SoundCompas | 차이 |
|---|---:|---:|---:|
| 1 kHz, 원음 | 88.2 dB | 91.0 dB | +2.8 dB |
| 5 kHz, 원음 | 46.5 dB | 89.2 dB | +42.7 dB |
| 8 kHz, 원음 | 33.1 dB | 90.6 dB | +57.5 dB |
| 12 kHz, 원음 | 20.9 dB | 89.1 dB | +68.2 dB |
| 8 kHz, +7 반음 | 33.1 dB | 90.3 dB | +57.2 dB |
| 3 kHz, +19 반음 | 60.5 dB | 89.1 dB | +28.6 dB |
| 6 kHz, +12 반음 | 41.4 dB | 91.5 dB | +50.1 dB |

SoundCompas 쪽 약 90 dB는 16비트 소스 샘플 자체의 양자화 한계입니다. 엔진 차이는 다음과 같습니다.

| 항목 | RSE-VST SF2 엔진 | SoundCompas |
|---|---|---|
| 보간 | 4점 cubic Hermite | 24탭 Kaiser windowed-sinc, 피치에 따라 컷오프가 내려가는 7개 대역(앨리어싱 방지) |
| 엔벨로프 / 게인 | 16샘플마다 계단식 갱신 | 32샘플 제어 + 샘플 단위 선형 램프(지퍼 노이즈 없음), 피치도 샘플 단위 보간 |
| 필터 | SVF | TPT(ZDF) SVF, 레조넌스 게인 보정 |
| SF2 모델 | 제너레이터만 | 제너레이터 + SF2 2.04 모듈레이터(디폴트/인스트루먼트/프리셋), 24비트(sm24) 샘플 |
| 보이스 | 트랙당 96, 즉시 교체 | 256 + 페이드아웃용 64, 2.5 ms 페이드 스틸링 |
| 리버브 | 8라인 FDN | 변조 8라인 FDN + Jot 흡수 필터 + 초기 반사 + 확산기, GS 8종 |
| 출력 | — | 룩어헤드 피크 리미터(64샘플) |

같은 RSE GM 뱅크(`Tablarion-GM.sf2`)를 쓰므로 음색은 그대로이고, 재생 품질만 위처럼 개선됩니다.

## 개발 도구

```sh
cmake -S . -B build-cli -DSOUNDCOMPAS_BUILD_TOOLS=ON -DSOUNDCOMPAS_INSTALL_PLUGINS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-cli -j
build-cli/EngineTest_artefacts/Release/EngineTest [bank.sf2]           # 음질 비교 + GS/GM2 구현 검사 + 렌더 속도
build-cli/RenderMidi_artefacts/Release/RenderMidi in.mid out.wav [bank.sf2]
build-cli/UISnapshot_artefacts/Release/UISnapshot out.png [bank.sf2] [page]
```

아이콘 원본은 `Resources/Icon/DrawIcon.swift`이며 `Resources/Icon/make_icons.sh`가 PNG/ICNS/ICO를 모두 다시 만듭니다.

## 라이선스와 상표

SoundCompas는 **GNU Affero General Public License v3.0 이상**으로 배포합니다(`LICENSE`). JUCE를 AGPLv3 옵션으로,
VST3 SDK를 GPLv3 옵션으로 사용하기 때문입니다. 바이너리를 배포할 때는 대응하는 전체 소스를
`SOUNDCOMPAS_SOURCE_URL`에 공개하고 `LICENSE`, `THIRD_PARTY_NOTICES.md`를 함께 배포하세요.

Roland, Sound Canvas, SC-8850, GS는 Roland Corporation의 상표입니다. 이 이름들은 호환성(따르는 MIDI 구현)을
설명하는 용도로만 쓰며, 제품명·아이콘·패널에는 해당 회사의 로고를 사용하지 않습니다. SoundCompas는 Roland와
관계가 없고 Roland의 펌웨어, ROM, 샘플 데이터를 포함하지 않습니다. 자세한 내용은 `THIRD_PARTY_NOTICES.md`를 보세요.
