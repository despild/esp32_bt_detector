# 블루투스 탐지기 · Android

[버전 1.0.0 다운로드](https://github.com/despild/esp32_bt_detector/releases/tag/android-v1.0.0)에서 `BT-Detector-1.0.0.apk`를 설치합니다. Android 8.0 이상과 BLE가 필요합니다. ESP32 없이 휴대폰 자체의 블루투스를 사용합니다. 분리형 보드의 ESP-NOW 수신 및 원격 재검색은 C3 표시기에서 계속 사용하세요.

## 검색하기

1. 블루투스를 켜고 **권한 허용하고 검색**을 누릅니다. Android 12 이상에서는 근처 기기 권한을 사용합니다. Android 8~11에서는 스캔을 위해 위치 권한과 위치 서비스가 필요합니다. 권한이 있고 블루투스가 켜져 있으면 앱을 새로 열 때 자동으로 검색합니다.
2. 오른쪽 위에서 **BLE + Classic** 또는 **BLE만**을 선택합니다. BLE는 6초간 검색하며 지원하는 휴대폰에서 확장 광고를 포함합니다. Classic은 시스템 검색을 약 6.4초 동안 실행합니다. Classic 기기를 시험할 때는 대상 기기를 검색 가능한 상태로 두세요.
3. 전체와 안경류 숫자를 확인합니다. 종류별 버튼을 옆으로 밀어 필터를 선택하고 기기 행을 눌러 이름, 주소, 최대 RSSI, 수신 횟수와 분류 코드를 봅니다. RSSI가 없으면 대시를 표시합니다. 막대 경계는 −85, −70, −55 dBm입니다.
4. 같은 방식으로 **다시 검색**하면 직전 완료 결과와 비교해 새 주소와 사라진 주소를 표시합니다. 중단하거나 앱을 벗어나면 직전 완료 결과가 유지됩니다. 256개를 넘으면 256+로 표시하고 해당 결과를 비교에서 제외합니다.

제조사나 이름만으로는 안경류로 분류하지 않습니다. [보드와 동일한 판정 순서](../src/device_type.h)를 적용합니다. BLE Appearance 0x01C0~0x01FF 또는 Classic 기기 클래스의 대분류 7과 소분류 5가 안경류 기준입니다. 스마트 기능, 카메라 탑재, 녹화 여부는 알 수 없습니다. 광고를 보내지 않거나 분류 코드를 제공하지 않는 기기는 누락되거나 미분류로 표시될 수 있습니다.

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
