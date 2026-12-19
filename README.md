# ESP32-C3 BLE 탐지기

0.42인치 OLED가 달린 ESP32-C3로 주변의 Bluetooth Low Energy(BLE) 광고를 6초 동안 수집합니다. 스마트글래스 탐지를 위한 첫 단계로, 지금은 모든 BLE 장비를 같은 기준으로 표시합니다. 페어링하거나 장비에 연결하지 않습니다.

## 사용법

| 조작 | 화면 |
| --- | --- |
| 전원 켜기 또는 RST | 자동 검색을 시작합니다. `SCANNING` 아래에 현재 개수와 진행 막대가 표시됩니다. |
| 검색 완료 | `BLE DEVICES` 아래에 이번 검색에서 발견한 주소 수가 표시됩니다. |
| BOOT 짧게 | 개수 → 목록 1쪽 → 다음 쪽 → 마지막 쪽 → 개수 순서로 이동합니다. 0개면 개수 화면에 머뭅니다. |
| BOOT 1.2초 누르기 | 기존 결과를 지우고 즉시 6초간 다시 검색합니다. 계속 누르고 있어도 한 번만 실행됩니다. |

목록은 신호가 강한 순서로 한 쪽에 2개씩 표시합니다. 각 장비의 윗줄에는 이름과 신호 막대, 아랫줄에는 BLE 주소 12자리와 해당 주소의 신호 강도(RSSI, dBm)가 표시됩니다.

- RSSI는 검색 중 그 주소에서 받은 가장 강한 값입니다. −45 dBm은 −80 dBm보다 강합니다. 다시 검색하면 값이 갱신됩니다.
- 신호 막대는 1칸부터 시작해 −85, −70, −55 dBm에 도달할 때마다 한 칸씩 늘어납니다. 거리를 나타내지는 않습니다.
- 이름은 최대 11자로 표시합니다. 표시할 이름이 없으면 `No name`, 한글 등 기본 폰트에 없는 문자는 혼합 이름에서 `?`로 표시합니다.

같은 주소의 반복 광고는 한 번만 셉니다. 최대 256개를 보관하며, 초과하면 `256+`로 표시합니다. 목록은 다시 검색하거나 전원을 끄면 사라집니다. BLE 주소가 바뀌는 기기는 여러 번 집계될 수 있고, 검색 중 광고하지 않는 기기는 보이지 않습니다. [ESP32-C3는 Bluetooth Classic을 지원하지 않습니다.](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-guides/ble/overview.html)

## 보드

| 항목 | 설정 |
| --- | --- |
| MCU | HW-675 계열 ESP32-C3, 플래시 4 MB, DIO 40 MHz |
| 디스플레이 | SSD1306 72×40, SDA GPIO5, SCL GPIO6, I²C 0x3C 또는 0x3D |
| BOOT | GPIO9, 눌렀을 때 LOW |
| 시리얼 | USB CDC, 115200 baud |

[src/config.h](src/config.h)에서 핀, 검색 시간, 길게 누르는 시간을 조정할 수 있습니다. OLED 주소를 확인한 뒤 U8g2 소프트웨어 I²C로 화면을 구동합니다. OLED가 응답하지 않으면 3초마다 다시 확인합니다.

## 빌드 및 업로드

데이터 전송용 USB 케이블을 연결하고 아래 예시의 `COM7`을 실제 포트로 바꾸세요. 업로드하면 기존 펌웨어가 교체됩니다.

### PlatformIO

```powershell
pio run
pio run -t upload --upload-port COM7
pio device monitor -p COM7 -b 115200
```

### Arduino CLI와 PowerShell

Arduino CLI를 PATH에 추가하고 [Espressif 보드 패키지](https://espressif.github.io/arduino-esp32/package_esp32_index.json)에서 `esp32:esp32@2.0.17`과 라이브러리 `U8g2@2.36.5`를 설치합니다.

```powershell
./tools/build.ps1
./tools/build.ps1 -Upload -Port COM7
```

별도 설치 경로는 `-Cli`와 `-Config`로 지정합니다. 빌드 산출물은 `.tools/firmware/`에 저장됩니다.

## 테스트

시리얼 모니터에서 `?`는 상태 확인, `n`은 다음 화면, `r`은 재검색입니다. 검색 완료 후 `l`(영문 소문자 L)을 보내면 주소별 RSSI 목록을, `v`를 보내면 OLED 화면 버퍼를 문자로 출력합니다. 모니터를 닫고 아래 명령으로 검색 완료, OLED의 I²C 응답, 주소 중복 여부, RSSI 정렬, 목록 순환을 확인할 수 있습니다.

```powershell
./tools/check.ps1 -Port COM7
```

PC에서 버튼 디바운스, 길게 누르기, BLE 이름 처리, 중복 제거, 신호 정렬, 페이지 순환을 테스트할 수 있습니다. C++11 이상 컴파일러를 사용합니다.

```sh
c++ -std=c++11 tests/detector_test.cpp -o detector_test
./detector_test
```

정상 부팅 시에는 BOOT을 누르지 마세요. 포트가 나타나지 않으면 데이터 케이블을 확인하고 BOOT을 누른 채 RST를 한 번 누른 다음 BOOT을 놓아 다운로드 모드로 진입하세요.
