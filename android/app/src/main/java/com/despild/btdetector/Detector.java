package com.despild.btdetector;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/** One in-memory search. The controller only promotes completed searches to the baseline. */
final class Detector {
    static final int CAPACITY = 256;
    static final int NO_RSSI = -128;

    enum Type {
        GLASSES("안경류"), EARBUD("이어폰"), MONITOR("모니터"), HEADSET("헤드셋"),
        HEADPHONES("헤드폰"), SPEAKER("스피커"), TV("TV"), DISPLAY("디스플레이"),
        PHONE("휴대폰"), COMPUTER("컴퓨터"), WATCH("시계"), KEYBOARD("키보드"),
        MOUSE("마우스"), CONTROLLER("게임패드"), CAMERA("카메라"), AUDIO("기타 오디오"),
        SENSOR("센서"), TAG("태그"), REMOTE("리모컨"), UNKNOWN("미분류");

        final String label;
        Type(String label) { this.label = label; }

        boolean isAudio() {
            return this == EARBUD || this == HEADSET || this == HEADPHONES
                    || this == SPEAKER || this == AUDIO;
        }

        // Firmware categories plus the assigned left/right earbud values.
        static Type classify(int appearance, int cod) {
            int major = (cod >> 8) & 31, minor = (cod >> 2) & 63;
            if ((appearance >> 6) == 7 || (major == 7 && minor == 5)) return GLASSES;
            switch (appearance) {
                case 0x0941: case 0x0945: case 0x0946: return EARBUD;
                case 0x00c0: case 0x00c1: case 0x00c2: return WATCH;
                case 0x0942: return HEADSET;
                case 0x0943: return HEADPHONES;
                case 0x0841: return SPEAKER;
                case 0x0a01: return TV;
                case 0x0a02: return MONITOR;
                case 0x03c1: return KEYBOARD;
                case 0x03c2: return MOUSE;
                case 0x03c3: case 0x03c4: return CONTROLLER;
            }
            switch (major) {
                case 1: return COMPUTER;
                case 2: return PHONE;
                case 4:
                    switch (minor) {
                        case 1: case 2: return HEADSET;
                        case 5: return SPEAKER;
                        case 6: return HEADPHONES;
                        case 7: case 8: case 10: return AUDIO;
                        case 12: case 13: return CAMERA;
                        case 14: return MONITOR;
                        case 15: return DISPLAY;
                    }
                    break;
                case 5:
                    if ((minor >> 4) == 1) return KEYBOARD;
                    if ((minor >> 4) == 2) return MOUSE;
                    if (minor == 1 || minor == 2) return CONTROLLER;
                    if (minor == 3) return REMOTE;
                    break;
                case 7: if (minor == 1) return WATCH; break;
            }
            switch (appearance >> 6) {
                case 1: return PHONE;
                case 2: return COMPUTER;
                case 3: return WATCH;
                case 5: case 0x28: return DISPLAY;
                case 6: return REMOTE;
                case 8: return TAG;
                case 0x15: return SENSOR;
                case 0x21: case 0x22: case 0x25: return AUDIO;
                default: return UNKNOWN;
            }
        }
    }

    static final class Device {
        final String address;
        int rssi = NO_RSSI, appearance, cod, reports, company = 0xffff;
        boolean ble, classic, extended, isNew, audioService;
        private boolean completeName;
        String name = "";

        Device(String address) { this.address = address; }

        Type type() {
            Type type = Type.classify(appearance, cod);
            return type == Type.UNKNOWN && audioService ? Type.AUDIO : type;
        }

        int bars() {
            if (rssi == NO_RSSI) return 0;
            return rssi >= -55 ? 4 : rssi >= -70 ? 3 : rssi >= -85 ? 2 : 1;
        }

        String signal() { return rssi == NO_RSSI ? "—" : rssi + " dBm"; }

        String source() {
            if (!ble) return classic ? "Classic" : "시스템 검색";
            String le = extended ? "확장 BLE" : "BLE";
            return classic ? le + " + Classic" : le;
        }

        String companyLabel() {
            if (company == 0xffff) return "—";
            String label = company == 0x01ab || company == 0x058e ? "Meta" :
                    company == 0x03c2 ? "Snap" : "ID";
            return String.format(Locale.ROOT, "%s %04X", label, company);
        }

        String title() {
            if (type() != Type.UNKNOWN) return type().label;
            if (!name.isEmpty()) return name;
            return company == 0xffff ? "이름 없음" : companyLabel();
        }

        void setName(String value, boolean complete) {
            if (completeName || value == null) return;
            String clean = value.replaceAll("[\\p{Cc}\\p{Cf}\\p{Zl}\\p{Zp}]", " ").trim();
            if (!clean.isEmpty()) {
                name = clean;
                completeName = complete;
            }
        }

        void parse(byte[] bytes) {
            if (bytes == null) return;
            int i = 0;
            while (i + 1 < bytes.length) {
                int len = bytes[i++] & 255;
                if (len == 0 || len > bytes.length - i) break;
                int kind = bytes[i] & 255;
                if (kind == 0xff && len >= 3) {
                    company = word(bytes, i + 1);
                } else if (kind == 0x19 && len == 3) {
                    int value = word(bytes, i + 1);
                    if (value != 0) appearance = value;
                } else if ((kind == 2 || kind == 3) && (len - 1) % 2 == 0) {
                    // Partial/complete lists of 16-bit service UUIDs.
                    for (int j = i + 1; j < i + len; j += 2)
                        audioService |= isAudioService(word(bytes, j));
                } else if (kind == 0x16 && len >= 3) {
                    // Only the first word of Service Data is a UUID.
                    audioService |= isAudioService(word(bytes, i + 1));
                } else if ((kind == 8 || kind == 9) && len > 1 && !completeName) {
                    setName(new String(bytes, i + 1, len - 1, StandardCharsets.UTF_8), kind == 9);
                }
                i += len;
            }
        }

        private static int word(byte[] bytes, int i) {
            return (bytes[i] & 255) | ((bytes[i + 1] & 255) << 8);
        }

        private static boolean isAudioService(int uuid) {
            // Bluetooth SIG ASCS, PACS, CAS. None proves a specific product or active playback.
            return uuid == 0x184e || uuid == 0x1850 || uuid == 0x1853;
        }
    }

    final boolean includeClassic;
    private final Map<String, Device> devices = new HashMap<>();
    boolean overflow, compared;
    String partialReason = "";
    int added, missing;

    Detector(boolean includeClassic) { this.includeClassic = includeClassic; }

    private Device upsert(String address, int rssi) {
        if (address == null || address.isEmpty()) return null;
        String key = address.toUpperCase(Locale.ROOT);
        Device d = devices.get(key);
        if (d == null) {
            if (size() == CAPACITY) {
                overflow = true;
                return null;
            }
            d = new Device(key);
            devices.put(key, d);
        }
        if (rssi < 127) d.rssi = Math.max(d.rssi, rssi);
        d.reports++;
        return d;
    }

    void recordBle(String address, int rssi, byte[] data, boolean extended) {
        Device d = upsert(address, rssi);
        if (d == null) return;
        d.ble = true;
        d.extended |= extended;
        d.parse(data);
    }

    void recordClassic(String address, int rssi, int cod, String name) {
        recordDiscovery(address, rssi, cod, name, false, true, 0);
    }

    void recordDiscovery(String address, int rssi, int cod, String name,
                         boolean ble, boolean classic, int appearance) {
        Device d = upsert(address, rssi);
        if (d == null) return;
        d.ble |= ble;
        d.classic |= classic;
        if (classic && cod != 0) d.cod = cod;
        if (ble && appearance > 0 && appearance <= 0xffff) d.appearance = appearance;
        d.setName(name, true);
    }

    boolean partial() { return !partialReason.isEmpty(); }

    int size() { return devices.size(); }

    int[] counts() {
        int[] totals = new int[Type.values().length];
        for (Device d : devices.values()) totals[d.type().ordinal()]++;
        return totals;
    }

    List<Device> sorted(Type filter) {
        return sorted(filter, false);
    }

    List<Device> sorted(Type filter, boolean audioOnly) {
        List<Device> result = new ArrayList<>();
        for (Device d : devices.values()) {
            if (audioOnly ? d.type().isAudio() : filter == null || d.type() == filter) result.add(d);
        }
        result.sort(Comparator.comparingInt((Device d) -> d.rssi).reversed()
                .thenComparing(d -> d.address));
        return result;
    }

    void compare(Detector previous) {
        compared = previous != null && previous.includeClassic == includeClassic
                && !overflow && !previous.overflow && !partial() && !previous.partial();
        missing = compared ? previous.size() : 0;
        added = 0;
        for (Device d : devices.values()) {
            d.isNew = compared && !previous.devices.containsKey(d.address);
            if (d.isNew) added++;
            else if (compared) missing--;
        }
    }
}
