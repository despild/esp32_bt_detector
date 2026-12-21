# 블루투스 탐지기 · Android

[버전 1.0.1 다운로드](https://github.com/despild/esp32_bt_detector/releases/tag/android-v1.0.1)에서 `BT-Detector-1.0.1.apk`를 설치합니다. Android 8.0 이상과 BLE가 필요합니다. ESP32 없이 휴대폰 자체의 블루투스를 사용합니다. 분리형 보드의 ESP-NOW 수신 및 원격 재검색은 C3 표시기에서 계속 사용하세요.

## 어떤 신호가 잡히나요?

이번 검색에서 Android가 전달한 BLE 광고와 블루투스 검색 응답만 집계합니다. 페어링 기록, 현재 연결 목록, 오디오 출력 목록은 조회하지 않습니다. 어느 휴대폰에 연결되어 있든 검색 중 수신한 신호가 있으면 집계합니다.

음악을 듣고 있어도 이어폰이 광고를 멈추고 검색에 응답하지 않으면 표시되지 않습니다. 일반 Android 검색 API는 다른 기기끼리 주고받는 통화나 음악 데이터를 제공하지 않습니다. **0개는 수신한 주소가 없다는 뜻입니다.** 기기가 있어도 종류 정보가 없으면 미분류로 표시됩니다. 검색 결과로 연결 상대, 착용자, 사용 여부, 촬영 여부는 알 수 없습니다.

## 검색하기

1. 블루투스를 켜고 **권한 허용하고 검색**을 누릅니다. Android 12 이상에서는 근처 기기 권한을 사용합니다. Android 8~11에서는 스캔을 위해 위치 권한과 위치 서비스가 필요합니다. 권한이 있고 블루투스가 켜져 있으면 앱을 새로 열 때 자동으로 검색합니다.
2. 기본 **BLE + Classic**은 BLE를 12초간 검색한 뒤 Android 시스템 검색이 끝날 때까지 최대 18초 더 기다립니다. 시스템 검색 중 들어온 BLE 응답도 포함합니다. **BLE만**은 6초간 빠르게 확인합니다. 지원하는 휴대폰에서는 BLE 확장 광고를 포함합니다.
3. 수신 주소와 안경류 숫자를 확인합니다. **시계**와 **오디오 전체** 필터로 결과를 좁힐 수 있습니다. 오디오 전체에는 이어폰, 헤드셋, 헤드폰, 스피커와 기타 오디오가 포함됩니다. 버튼을 옆으로 밀면 세부 종류가 보입니다. 기기 행을 누르면 이름, 주소, 최대 RSSI, 수신 횟수와 분류 코드를 봅니다. RSSI가 없으면 대시를 표시합니다. 막대 경계는 −85, −70, −55 dBm입니다.
4. 같은 방식으로 **다시 검색**하면 직전 완료 결과와 비교해 새 주소와 사라진 주소를 표시합니다. 시스템 검색을 시작하지 못했거나 시간이 초과되면 수신한 내용은 **부분 결과**로 보여 주고 비교 기준은 유지합니다. 256개를 넘으면 256+로 표시하고 해당 결과를 비교에서 제외합니다.

제조사나 이름만으로는 안경류로 분류하지 않습니다. [보드의 판별 기준](../src/device_type.h)에 따라 BLE Appearance 0x01C0~0x01FF 또는 Classic 기기 클래스의 대분류 7과 소분류 5를 안경류로 셉니다. Android 버전에서는 좌우 이어버드(0x0945, 0x0946)도 이어폰으로 분류합니다. 구체적인 종류 정보 없이 LE Audio 서비스 UUID(0x184E, 0x1850, 0x1853)만 광고하면 기타 오디오로 표시합니다. [Bluetooth SIG 표준 번호](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Assigned_Numbers/out/en/index-en.html)를 참고하세요.

Android와 보드의 수신 결과가 다를 수 있습니다. Android 12 이상에서 위치를 추론하지 않는 앱으로 선언해 일부 비콘이 제외될 수 있습니다. 안드로이드 버전에 따라 Classic 검색에서 BLE와 듀얼 모드 기기를 완벽히 구분하기 어렵습니다. 주소가 바뀌면 같은 기기도 새 주소로 잡힙니다. 앱은 검색 결과를 메모리에만 보관합니다. 인터넷 권한이나 백그라운드 검색 서비스는 사용하지 않습니다.

[Android 블루투스 권한](https://developer.android.com/develop/connectivity/bluetooth/bt-permissions) · [BLE 검색 설정](https://developer.android.com/reference/android/bluetooth/le/ScanSettings.Builder) · [Android 기기 검색 결과](https://developer.android.com/reference/android/bluetooth/BluetoothDevice#ACTION_FOUND)

## 개발 및 검증

Android Studio에서 이 폴더를 엽니다. JDK 17 또는 21, Android SDK 36, Build Tools 36.0.0을 사용합니다. 앱 실행 시 별도 라이브러리가 필요하지 않습니다. 첫 빌드와 테스트에는 인터넷 연결이 필요합니다.

저장소 루트에서 Windows PowerShell로 실행합니다.

```powershell
./tools/android.ps1
```

또는 이 폴더에서 `./gradlew testDebugUnitTest lintDebug assembleDebug`를 실행합니다. 디버그 APK는 `app/build/outputs/apk/debug/`에 생성됩니다. JUnit과 Robolectric으로 분류, 주소 합치기, 비교, 권한, 검색 중단 및 결과 화면을 검사합니다. 실제 무선 수신은 휴대폰에서 추가로 확인해야 합니다.

배포 서명에는 저장소 루트의 비공개 `.tools/signing/` 폴더를 사용합니다. 새 앱으로 첫 서명을 할 때만 `./tools/android.ps1 -Release -CreateKey`를 실행하고 이후에는 `./tools/android.ps1 -Release`를 사용합니다. 업데이트에는 최초 서명 키가 필요합니다. 서명 폴더 전체를 안전한 곳에 따로 백업하고 공유하지 마세요. 앱 버전은 `app/build.gradle`에서 올립니다. 서명 검증과 정렬 검사를 통과한 APK 및 SHA-256 파일은 `.tools/releases/<버전>/`에 생성됩니다.
