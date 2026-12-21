# ESP32 휴대용 블루투스 탐지기

**Android 8.0 이상**에서는 [서명된 APK](https://github.com/despild/esp32_bt_detector/releases/download/android-v1.0.1/BT-Detector-1.0.1.apk)를 설치해 휴대폰으로 직접 검색할 수 있습니다. 앱은 수신한 BLE 광고와 시스템 검색 응답만 집계합니다. [앱 사용법과 빌드](android/README.md) · [ESP32-CAM USB–UART 배선 및 업로드](CAM-UPLOAD.md)

## ESP32 버전

보드에서 직접 수신한 신호로 주변 기기의 주소와 종류를 집계합니다. 전원만 있으면 동작하며 PC, 휴대폰 앱, 페어링이 필요 없습니다. 스마트글래스 탐지 실험을 위해 안경류는 따로 집계합니다.

**[다른 PC에서 이어서 작업하기](HANDOFF.md)** 문서에 실물 테스트 결과와 기존 표시기에 ESP32-CAM을 연결하는 방법을 정리했습니다.

## ESP-NOW로 표시기와 검색기 나누기

0.42인치 OLED가 있는 C3 한 대와 검색기 한 대를 켜세요. 검색기가 블루투스를 검색하고 표시기가 ESP-NOW로 결과를 받아 보여 줍니다. Windows 검색 결과는 사용하지 않습니다. 같은 묶음으로 빌드한 보드끼리는 공유기 없이 자동으로 연결됩니다.

| 빌드 | 보드와 역할 | 짧게 누르기 | 길게 누르기 |
| --- | --- | --- | --- |
| `display` | ESP32-C3 OLED 표시기, SDA GPIO5 / SCL GPIO6 | BOOT으로 요약과 목록 순환 | BOOT 1.2초로 검색기에 재검색 요청 |
| `mini` | ESP32-C3 Mini 검색기, BLE 일반·확장 광고 6초 | BOOT(GPIO9)으로 재검색 | 동작 없음 |
| `cam` | AI-Thinker ESP32-CAM 검색기, BLE 6초 후 Classic 약 6.4초 | 선택 버튼(GPIO13과 GND 사이)으로 재검색 | 동작 없음 |

검색기는 전원을 켜면 한 번 검색합니다. 전용 버튼이 없어도 표시기에서 재검색할 수 있습니다. CAM은 일반 ESP32 칩을 사용하며 카메라와 microSD를 사용하지 않습니다. GPIO0은 다운로드 모드 진입에 사용합니다. CAM의 RST는 재부팅 버튼입니다.

- 표시기는 연결 전 `WAIT DETECTOR`를 표시합니다. 먼저 응답한 검색기 한 대를 사용하고, 결과 표시 중 5초간 응답이 없으면 대기 상태로 돌아갑니다. 검색 중에는 BLE와 Classic 검색 시간을 더 기다립니다. 다른 검색기로 바꾸려면 기존 검색기의 전원을 끄세요.
- 검색을 마친 뒤 표시기를 켜도 마지막 결과를 받습니다. 목록 왼쪽 위의 `MINI` 또는 `CAM`으로 출처를 확인하세요. 새 검색이 끝나면 첫 화면으로 돌아갑니다.
- 표시기는 [ESP-NOW](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/network/esp_now.html) 채널 6에서 암호화된 유니캐스트로 최대 4개 주소씩 요청합니다. 응답이 없으면 같은 위치를 다시 요청합니다. 한 검색의 목록을 전부 받은 뒤에만 요약을 표시합니다.

## 단독 검색 버전

| 보드 | 단독 검색 방식 | OLED SDA / SCL | BOOT |
| --- | --- | --- | --- |
| ESP32-C3, HW-675 계열 | BLE 일반·확장 광고 6초, LE 1M 및 Coded PHY | GPIO5 / GPIO6 | GPIO9 |
| 일반 ESP32, ESP32-WROOM-32E 등 | BLE 일반 광고 6초 후 Classic 기기 검색 약 6.4초 | GPIO21 / GPIO22 | GPIO0 |

ESP32-C3와 ESP32-S3는 BLE만 지원합니다. 일반 ESP32의 Classic 검색은 주변 기기가 검색 요청에 응답해야 합니다. [Espressif 칩별 지원 표](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/bt-architecture/overview.html)와 [Classic 검색 API](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_gap_bt.html)를 참고하세요. 이 프로젝트에는 C3와 일반 ESP32용 빌드가 있습니다.

### 단독 검색 조작

| 조작 | 화면 |
| --- | --- |
| 전원 켜기 또는 RST | 자동 검색을 시작합니다. 검색 방식, 수신한 주소 수와 진행 막대가 표시됩니다. |
| 검색 완료 | 첫 화면에 전체 주소 수와 안경류 개수, 종류별 개수를 표시합니다. |
| BOOT 짧게 | 요약 → 목록 1쪽 → 다음 쪽 → 마지막 쪽 → 요약 순서로 이동합니다. 0개면 요약에 머뭅니다. |
| BOOT 1.2초 누르기 | 새로 검색해 직전 완료 결과와 비교합니다. 계속 누르고 있어도 한 번만 실행됩니다. |

## 첫 화면 읽기

상단의 `ALL`은 전체 주소 수, `GLS`는 그중 안경류 개수입니다. 아래 두 열에 종류별 개수가 나타납니다. 이어폰과 모니터는 0개일 때도 표시합니다. 종류가 여섯 개를 넘으면 상단은 고정하고 아래쪽만 3초마다 넘깁니다.

| 표시 | 종류 | 표시 | 종류 |
| --- | --- | --- | --- |
| GLS | 안경류 | UNK | 분류 정보 부족 |
| BUD | 이어폰 | MON | 모니터 |
| HST | 헤드셋 | HP | 헤드폰 |
| SPK | 스피커 | AUD | 기타 오디오 |
| TV | 텔레비전 | DSP | 기타 디스플레이 |
| PHN | 휴대폰 | PC | 컴퓨터 |
| WCH | 시계 | CAM | 카메라 |
| KEY | 키보드 | MSE | 마우스·포인팅 장치 |
| PAD | 게임패드·조이스틱 | REM | 리모컨 |
| SNS | 센서 | TAG | 태그 |

두 번째 검색부터 `+2 NEW -2 MISS`는 직전 결과와 비교해 주소 2개가 새로 잡히고 2개가 이번에 보이지 않았다는 뜻입니다. 합계가 같아도 구성은 바뀔 수 있습니다. 부분 검색을 중단해도 직전 완료 결과는 그대로 유지합니다.

## 목록과 판별 기준

목록에는 신호가 강한 순서로 한 쪽에 2개씩 표시합니다. 윗줄은 기기 종류와 신호 막대, 아랫줄은 주소 12자리와 신호 강도입니다. `+` 표시는 새 주소, `BT`는 Classic에서도 검색된 주소입니다.

- RSSI는 검색 중 그 주소에서 받은 가장 강한 값입니다. −45 dBm은 −80 dBm보다 강합니다. 다시 검색하면 값이 갱신됩니다.
- 신호 막대는 1칸부터 시작해 −85, −70, −55 dBm에 도달할 때마다 한 칸씩 늘어납니다. 거리를 나타내지는 않습니다.
- Classic에서 신호 강도를 받지 못하면 `--`로 표시합니다. 분류 정보가 없으면 목록에 이름, 제조사 코드, `No name` 순으로 표시 가능한 정보를 사용합니다.
- [Bluetooth SIG Assigned Numbers](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Assigned_Numbers/out/en/index-en.html)의 BLE Appearance와 Classic Class of Device를 기준으로 한 주소당 한 종류만 집계합니다. BLE의 안경류 범위는 `0x01C0~0x01FF`, Classic은 대분류 7과 소분류 5입니다. 해당 코드는 목록에서 `GLASSES`로 표시합니다.
- 안경류 코드는 스마트 기능이나 카메라 탑재·녹화 여부를 알려 주지 않습니다. 제조사나 신호 세기만으로는 제품 종류를 확정할 수 없습니다. 안경도 해당 코드를 송신하지 않으면 `UNK`나 다른 종류로 표시될 수 있습니다.

검색 중 BLE 광고를 보내지 않거나 Classic 검색에 응답하지 않는 기기는 탐지할 수 없습니다. 페어링 없이도 수신할 수 있는 신호가 있어야 합니다. 같은 주소는 한 번만 세며, 주소가 바뀌거나 두 방식에서 다른 주소를 쓰는 기기는 여러 개로 보일 수 있습니다. 최대 256개까지 RAM에 담고, 초과하면 `256+`로 표시하고 해당 검색의 증감 비교를 생략합니다. 전원을 끄면 모두 사라집니다.

## 보드

| 항목 | 설정 |
| --- | --- |
| 플래시 | 4 MB, DIO 40 MHz |
| 디스플레이 | SSD1306 72×40, 0.42인치, I²C 0x3C 또는 0x3D |
| BOOT | 눌렀을 때 LOW |
| 시리얼 | 115200 baud, C3는 USB CDC |

[src/config.h](src/config.h)에서 핀, 검색 시간, 길게 누르는 시간을 조정할 수 있습니다. OLED 주소를 확인한 뒤 U8g2 소프트웨어 I²C로 화면을 구동합니다. OLED가 응답하지 않으면 3초마다 다시 확인합니다.

## 빌드 및 업로드

데이터 전송용 USB 케이블을 연결하고 아래 예시의 `COM7`을 실제 포트로 바꾸세요. 업로드하면 기존 펌웨어가 교체됩니다.

### 분리형의 통신 설정

두 보드를 **한 작업 폴더에서** 빌드하세요. PowerShell의 `./tools/init-pair.ps1`이 통신 주소와 키를 `src/pair_local.h`에 한 번 생성합니다. 이 값은 펌웨어가 실행되는 동안만 칩의 기본 주소를 대체합니다. Arduino CLI 빌드 스크립트는 이 단계를 자동 실행합니다. PlatformIO 사용 시에는 먼저 직접 실행하세요.

`src/pair_local.h`와 통신 키가 포함된 펌웨어는 공개 저장소에 올리지 마세요. 다른 PC에서 새로 생성한 키로는 기존 표시기에 연결되지 않습니다. 기존 작업 폴더에서 만든 CAM용 통합 이미지를 가져가거나, 원래 설정 파일을 안전하게 복사해서 빌드하세요. 키를 잃어버리면 새 설정으로 두 보드를 모두 다시 올려야 합니다.

### PlatformIO

```powershell
./tools/init-pair.ps1
pio run -e display -t upload --upload-port COM7
pio run -e mini -t upload --upload-port COM4
pio run -e cam
```

단독 검색 버전은 다음과 같이 빌드합니다.

```powershell
pio run -e esp32c3
pio run -e esp32c3 -t upload --upload-port COM7
pio device monitor -p COM7 -b 115200
```

일반 ESP32는 `-e esp32`를 사용합니다. 일반 ESP32용 설정은 4 MB 플래시의 `huge_app` 파티션을 사용하며 OTA 슬롯이 없습니다.

### Arduino CLI와 PowerShell

Windows에서는 Arduino IDE 2에 포함된 CLI도 사용할 수 있습니다. 프로젝트 폴더에서 아래 두 명령을 실행하면 지정된 코어와 라이브러리가 이 프로젝트의 `.tools/arduino`에 설치되고 C3 단독 버전이 빌드됩니다. `local.ps1`은 긴 경로 때문에 컴파일이 실패하지 않도록 실행 중에만 임시 드라이브 문자를 사용합니다. 이후에는 설치 단계를 생략합니다.

```powershell
./tools/local.ps1 -Setup
./tools/local.ps1 -Board esp32c3
```

일반 ESP32는 `-Board esp32`를 사용하세요. 기존 표시기와 함께 쓰는 경우 `-Board cam`을 실행하기 전 [기존 통신 설정 확인](CAM-UPLOAD.md)부터 진행하세요.

Arduino CLI를 PATH에 추가하고 [Espressif 보드 패키지](https://espressif.github.io/arduino-esp32/package_esp32_index.json)에서 `esp32:esp32@2.0.17`과 라이브러리 `U8g2@2.36.5`를 설치합니다.

분리형은 표시기와 사용할 검색기에 각각 업로드합니다. 아래 마지막 빌드 명령은 CAM용 파일만 만듭니다.

```powershell
./tools/build.ps1 -Board display -Upload -Port COM7
./tools/build.ps1 -Board mini -Upload -Port COM4
./tools/build.ps1 -Board cam
```

세 역할을 빌드한 뒤 `./tools/package.ps1`을 실행하면 `.tools/BT-detector-kit.zip`에 보드별 통합 이미지, SHA-256 목록과 [설치 안내](tools/kit-guide.txt)가 들어갑니다. 필요하면 `-Esptool`과 `-BootApp`에 Arduino ESP32 패키지의 esptool 4.5.1 실행 파일과 boot_app0.bin 경로를 지정하세요. 통합 이미지는 [esptool](https://docs.espressif.com/projects/esptool/en/release-v4/esp32/esptool/basic-commands.html)로 시작 주소 `0x0`에 기록합니다. 기존 설정 영역도 덮어쓰므로 먼저 백업하세요. CAM에서 수동으로 [다운로드 모드](https://docs.espressif.com/projects/esptool/en/release-v4/esp32/advanced-topics/boot-mode-selection.html)에 진입할 때는 GPIO0을 GND에 연결하고 RST를 누르세요. 업로드 후 연결을 풀고 RST를 다시 누르세요.

단독 검색용 명령은 다음과 같습니다.

```powershell
./tools/build.ps1
./tools/build.ps1 -Upload -Port COM7
./tools/build.ps1 -Board esp32
```

기본 보드는 C3입니다. 일반 ESP32에 업로드할 때는 `-Board esp32 -Upload -Port COM번호`를 지정합니다. 별도 설치 경로는 `-Cli`와 `-Config`로 지정합니다. 빌드 산출물은 각각 `.tools/firmware/`와 `.tools/esp32/firmware/`에 저장됩니다.

## 테스트

시리얼은 선택 사항입니다. Mini와 CAM에서 `?`를 보내면 `queries`는 표시기의 누적 요청 횟수, `delivered=1`은 현재 결과의 마지막 위치까지 표시기가 확인한 상태, `remote`는 표시기가 요청한 재검색 횟수입니다. `state=4`는 검색 완료입니다.

분리형에서 `p`는 통신 진단입니다. 검색기는 표시기로 1바이트를 시험 송신하고 표시기는 두 검색기와의 마지막 송신 상태를 출력합니다. `tx`, `miniTx`, `camTx` 값은 0이면 무선 응답 성공, 1이면 실패, −1이면 아직 송신 결과가 없다는 뜻입니다. 꺼 둔 검색기의 송신 실패는 정상입니다.

OLED 보드에서 `?`는 상태 확인, `n`은 다음 화면, `r`은 재검색입니다. 검색 완료 후 `l`(영문 소문자 L)은 주소별 RSSI, `i`는 주소를 제외한 종류와 분류 코드, `v`는 OLED 화면 버퍼를 출력합니다. 모니터를 닫고 아래 명령으로 검색 완료, 종류별 집계, OLED의 I²C 응답과 화면 버퍼, 주소 중복 여부, RSSI 정렬, 목록 순환을 확인할 수 있습니다.

```powershell
./tools/check.ps1 -Port COM7
./tools/check.ps1 -Port COM7 -Current -ShowSummary
```

두 번째 명령은 요약 화면에서 재검색 없이 현재 결과를 확인합니다. 버튼 처리, 주소 비교, BLE·Classic 분류, 종류별 집계와 페이지 순환은 C++11 이상 컴파일러로 테스트할 수 있습니다.

```sh
c++ -std=c++11 tests/detector_test.cpp -o detector_test
./detector_test
c++ -std=c++11 tests/transfer_test.cpp -o transfer_test
./transfer_test
```

정상 부팅 시에는 BOOT을 누르지 마세요. 포트가 나타나지 않으면 데이터 케이블을 확인하고 BOOT을 누른 채 RST를 한 번 누른 다음 BOOT을 놓아 다운로드 모드로 진입하세요.
