# ESP32-CAM에 USB–UART로 업로드하기

대상은 AI-Thinker 배치의 일반 ESP32-CAM 4 MB입니다. 이 프로젝트의 `cam` 펌웨어는 주변 블루투스를 검색해 C3 OLED로 전달합니다. 카메라와 microSD는 사용하지 않습니다. Android 앱은 보드와 별도로 작동합니다.

## 기존 표시기가 있다면 먼저 확인하세요

| 가지고 있는 파일 | 선택할 방법 |
| --- | --- |
| 기존 보드와 같은 묶음의 `BT-detector-kit.zip` | 아래 방법 A로 기존 `cam-esp32.bin`을 기록합니다. |
| 기존 빌드의 비공개 `src/pair_local.h` | 이 프로젝트의 같은 위치에 복사한 뒤 방법 B를 사용합니다. |
| GitHub 소스만 있음 | 새로 만드는 키는 기존 표시기와 호환되지 않습니다. 기존 표시기를 유지하려면 원래 키나 ZIP을 확보하세요. 새 세트를 만들 경우 같은 폴더에서 표시기와 CAM, 계속 사용할 Mini를 모두 빌드하고 각각 다시 기록합니다. |

기존 플래시를 백업하고 통신 키와 보드 종류를 확인한 뒤에만 쓰기 단계를 실행하세요. 키, 백업, 키가 들어간 펌웨어와 ZIP은 공개하지 마세요.

## 1. 배선

전원과 USB를 빼고 작업합니다. 변환기의 핀 순서는 제품마다 다릅니다. 변환기 뒷면의 핀 이름과 제품 사양을 확인하세요. 핀 헤더가 이미 납땜돼 있으면 암–암 점퍼선으로 연결합니다.

**카메라 렌즈를 정면에서 보고 흰색 플래시 LED가 왼쪽 위, 렌즈가 아래일 때**의 위치입니다. 뒤집으면 좌우가 바뀌므로 실제 보드의 글자를 대조하세요.

| 연결할 쪽 | ESP32-CAM 핀 | 이 방향에서 위치 |
| --- | --- | --- |
| 변환기 `RXD` | `U0T` 또는 `TX0` | 왼쪽 위에서 2번째 |
| 변환기 `TXD` (3.3 V 신호) | `U0R` 또는 `RX0` | 왼쪽 위에서 3번째 |
| 변환기 `GND`와 전원 음극 | `GND` | 오른쪽 아래에서 2번째, 5V 옆 |
| 안정적인 5 V 전원 양극 | `5V` | 오른쪽 맨 아래 |
| CAM 자체의 `IO0` | 바로 옆 `GND` | 왼쪽 아래에서 3번째와 4번째를 점퍼로 연결. 업로드할 때만 사용 |

**전원 5 V와 UART 신호 3.3 V를 구분하세요.** ESP32 수신 핀에 5 V 신호를 넣으면 손상될 수 있습니다. 변환기에 3V3 출력 핀이 있다는 사실만으로 TXD 신호 전압이 확인되지는 않습니다. TXD가 5 V인 경우에는 3.3 V UART 변환기나 적합한 레벨 변환기를 사용하세요. 전원에 `VCC`나 `3V3` 핀을 대신 쓰지 마세요.

변환기가 충분한 전류를 공급하고 UART 신호가 3.3 V인 경우에는 변환기의 5V 출력으로 보드에 전원을 공급할 수 있습니다. 외부 5 V 전원을 쓰면 변환기 전원 핀들은 비워 두고 GND만 공통으로 연결합니다. 두 전원의 5V를 동시에 연결하지 마세요. 일부 보드에서 `U0T` 옆 `GND/R`은 리셋용이라 공통 접지로 쓰지 않습니다.

## 2. 다운로드 모드와 백업

1. CAM의 `IO0`과 `GND`를 점퍼로 이은 채로 전원을 연결합니다. USB 변환기를 PC에 연결하고 보드 뒤의 `RST`를 짧게 누릅니다.
2. Windows 장치 관리자에서 **포트(COM 및 LPT)** 아래 새로 나타난 포트를 확인합니다. 포트가 없으면 USB 변환기 모델을 확인한 후 해당 제조사의 드라이버를 설치합니다.
3. 시리얼 모니터를 닫고 저장소 루트에서 PowerShell을 엽니다. 아래 `COM4`를 실제 번호로 바꿉니다. 이 PC에는 프로젝트 전용 도구가 설치되어 있습니다. 새 PC에서는 Arduino IDE 2 또는 CLI 설치 후 `./tools/local.ps1 -Setup`을 먼저 실행합니다.

```powershell
$port = 'COM4'
$tool = './.tools/arduino/data/packages/esp32/tools/esptool_py/4.5.1/esptool.exe'
& $tool --chip esp32 --port $port --baud 115200 flash_id
```

일반 ESP32와 4 MB 플래시가 맞을 때 다음을 실행합니다. 명령 사이에 연결이 안 되면 `IO0` 점퍼를 유지한 채 `RST`를 다시 누릅니다. 각 명령의 성공을 확인한 다음 진행하세요.

```powershell
$backup = ".tools/cam-before-$(Get-Date -Format yyyyMMdd-HHmmss).bin"
& $tool --chip esp32 --port $port --baud 115200 read_flash 0x0 0x400000 $backup
& $tool --chip esp32 --port $port --baud 115200 verify_flash 0x0 $backup
```

## 3. 펌웨어 쓰기

### 방법 A · 기존 ZIP이 있을 때

ZIP을 `.tools/original-kit/`에 풀어 `cam-esp32.bin`과 `SHA256SUMS.txt`를 확인합니다. 이 파일은 부트로더와 파티션이 들어간 **통합 이미지**입니다. 기존 펌웨어와 설정 영역을 덮어씁니다.

```powershell
$image = '.tools/original-kit/cam-esp32.bin'
Get-FileHash -Algorithm SHA256 $image
Get-Content .tools/original-kit/SHA256SUMS.txt
```

해시가 일치할 때만 아래 명령을 실행합니다. 빌드 폴더의 `BtDetector.ino.bin`은 이 주소에 쓰지 마세요.

```powershell
& $tool --chip esp32 --port $port --baud 115200 write_flash 0x0 $image
```

### 방법 B · 소스에서 직접 빌드할 때

기존 표시기와 함께 쓸 경우 원래 `src/pair_local.h`가 있는지 확인합니다. 없으면 빌드 과정에서 새 키가 만들어집니다. 아래 명령은 컴파일한 뒤 각 파일을 필요한 위치에 기록합니다.

```powershell
./tools/local.ps1 -Board cam -Upload -Port $port
```

새 세트를 만들 때는 표시기를 USB로 연결해 실제 **표시기 포트**를 확인하고 같은 프로젝트에서 `./tools/local.ps1 -Board display -Upload -Port COM7`을 실행합니다. `COM7`은 예시입니다. 이 경우에도 표시기 백업을 먼저 확보하세요.

## 4. 실행 및 문제 해결

업로드 완료 후 `IO0–GND` 점퍼를 빼고 `RST`를 누릅니다. Mini를 끄고 OLED 표시기를 켭니다. 약 12초 후 결과 목록의 출처가 `CAM`인지 확인합니다. CAM의 115200 baud 시리얼 모니터에서 `?`를 보내면 검색 완료 시 `state=4`가 표시됩니다.

- `Connecting...`에서 멈추면 포트와 공통 GND, TX와 RX의 교차 연결을 점검합니다. 점퍼가 연결된 채로 `RST`를 짧게 누릅니다.
- 반복 재부팅이나 `Brownout` 메시지가 나오면 전원과 케이블을 확인합니다. 외부 전원을 사용하면 USB 변환기 5V는 분리합니다.
- `WAIT DETECTOR`만 나오면 같은 키로 만든 펌웨어인지 확인합니다. [기존 장비 인수인계](HANDOFF.md)에 확인 순서가 있습니다.

[Espressif의 3.3 V UART 안내](https://docs.espressif.com/projects/esptool/en/latest/esp32/esptool/serial-connection.html) · [GPIO0 부트 모드](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/boot-mode-selection.html) · [AI-Thinker 핀 배치](https://randomnerdtutorials.com/esp32-cam-ai-thinker-pinout/) · [USB–UART 배선 예시](https://randomnerdtutorials.com/program-upload-code-esp32-cam/)
