#if !defined(BTD_DISPLAY)
#include <Arduino.h>
#include <esp32-hal-bt.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#if CONFIG_BT_CLASSIC_ENABLED
#include <esp_gap_bt_api.h>
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "scanner.h"

namespace scanner {
namespace {
enum class Kind { Configured, Started, Report, Stopped, BtReport, BtDone, Failed };
struct Event {
  Kind kind;
  uint8_t address[6];
  int8_t rssi;
  uint8_t length;
  bool extended;
  uint32_t cod;
  uint8_t data[251];  // One Bluedroid extended advertising report.
};

QueueHandle_t events;
#if CONFIG_BT_CLASSIC_ENABLED
esp_ble_scan_params_t params = {};
#else
esp_ble_ext_scan_params_t params = {};
#endif
State phase = State::Starting;
uint32_t since;
Results found;
ScanHistory history;
bool restartPending;

#if CONFIG_BT_CLASSIC_ENABLED
// The original ESP32 uses the legacy LE API and a separate BR/EDR inquiry.
void onClassic(esp_bt_gap_cb_event_t type, esp_bt_gap_cb_param_t* param) {
  Event e = {};
  if (type == ESP_BT_GAP_DISC_RES_EVT) {
    e.kind = Kind::BtReport;
    e.rssi = kNoRssi;
    const auto& result = param->disc_res;
    memcpy(e.address, result.bda, 6);
    for (int i = 0; i < result.num_prop; ++i) {
      const auto& p = result.prop[i];
      if (!p.val || p.len <= 0) continue;
      if (p.type == ESP_BT_GAP_DEV_PROP_COD && p.len >= 4) memcpy(&e.cod, p.val, 4);
      if (p.type == ESP_BT_GAP_DEV_PROP_RSSI) memcpy(&e.rssi, p.val, 1);
      if (p.type == ESP_BT_GAP_DEV_PROP_EIR) {
        e.length = std::min<size_t>(p.len, sizeof(e.data));
        memcpy(e.data, p.val, e.length);
      } else if (p.type == ESP_BT_GAP_DEV_PROP_BDNAME && !e.length) {
        const size_t n = std::min<size_t>(p.len, 29);
        e.data[0] = n + 1;
        e.data[1] = 9;
        memcpy(e.data + 2, p.val, n);
        e.length = n + 2;
      }
    }
    xQueueSend(events, &e, 0);
  } else if (type == ESP_BT_GAP_DISC_STATE_CHANGED_EVT &&
             param->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
    e.kind = Kind::BtDone;
    xQueueSend(events, &e, pdMS_TO_TICKS(100));
  }
}
#endif

// GAP runs in the Bluetooth task. Only the Arduino loop touches the results,
// button and display. Copy the short-lived GAP data before returning.
void onGap(esp_gap_ble_cb_event_t type, esp_ble_gap_cb_param_t* param) {
  Event event = {};
  switch (type) {
#if CONFIG_BT_CLASSIC_ENABLED
    case ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT:
      event.kind = param->scan_param_cmpl.status == ESP_BT_STATUS_SUCCESS
                       ? Kind::Configured : Kind::Failed;
      break;
    case ESP_GAP_BLE_SCAN_START_COMPLETE_EVT:
      event.kind = param->scan_start_cmpl.status == ESP_BT_STATUS_SUCCESS
                       ? Kind::Started : Kind::Failed;
      break;
    case ESP_GAP_BLE_SCAN_STOP_COMPLETE_EVT:
      event.kind = param->scan_stop_cmpl.status == ESP_BT_STATUS_SUCCESS
                       ? Kind::Stopped : Kind::Failed;
      break;
    case ESP_GAP_BLE_SCAN_RESULT_EVT: {
      const auto& report = param->scan_rst;
      if (report.search_evt != ESP_GAP_SEARCH_INQ_RES_EVT ||
          report.adv_data_len + report.scan_rsp_len > sizeof(report.ble_adv)) return;
      event.kind = Kind::Report;
      memcpy(event.address, report.bda, 6);
      event.rssi = report.rssi;
      event.length = report.adv_data_len;
      memcpy(event.data, report.ble_adv, event.length);
      if (report.scan_rsp_len) {
        xQueueSend(events, &event, 0);
        event.length = report.scan_rsp_len;
        memcpy(event.data, report.ble_adv + report.adv_data_len, event.length);
      }
      break;
    }
#else
    case ESP_GAP_BLE_SET_EXT_SCAN_PARAMS_COMPLETE_EVT:
      event.kind = param->set_ext_scan_params.status == ESP_BT_STATUS_SUCCESS
                       ? Kind::Configured : Kind::Failed;
      break;
    case ESP_GAP_BLE_EXT_SCAN_START_COMPLETE_EVT:
      event.kind = param->ext_scan_start.status == ESP_BT_STATUS_SUCCESS
                       ? Kind::Started : Kind::Failed;
      break;
    case ESP_GAP_BLE_EXT_SCAN_STOP_COMPLETE_EVT:
      event.kind = param->ext_scan_stop.status == ESP_BT_STATUS_SUCCESS
                       ? Kind::Stopped : Kind::Failed;
      break;
    case ESP_GAP_BLE_EXT_ADV_REPORT_EVT: {
      const auto& report = param->ext_adv_report.params;
      // Anonymous advertisements have no address to count. 127 means no RSSI.
      if (report.addr_type == 0xff || report.rssi == 127) return;
      event.kind = Kind::Report;
      memcpy(event.address, report.addr, 6);
      event.rssi = report.rssi;
      event.extended = !(report.event_type & ESP_BLE_GAP_SET_EXT_ADV_PROP_LEGACY);
      // Count incomplete reports, but never parse a partial AD field as metadata.
      if (report.data_status == ESP_BLE_GAP_EXT_ADV_DATA_COMPLETE &&
          report.adv_data_len <= sizeof(event.data)) {
        event.length = report.adv_data_len;
        memcpy(event.data, report.adv_data, event.length);
      }
      break;
    }
#endif
    default:
      return;
  }
  // Keep control events even if advertising traffic temporarily fills the queue.
  xQueueSend(events, &event, event.kind == Kind::Report ? 0 : pdMS_TO_TICKS(100));
}

void change(State next) {
  phase = next;
  since = millis();
  if (next == State::Error) Serial.println("BT error. Hold BOOT to retry.");
}

void start() {
  found.clear();
  restartPending = false;
  change(State::Starting);
  // A continuous scan lets a long press restart the time window immediately.
  // poll() explicitly stops the radio at the end of the window.
#if CONFIG_BT_CLASSIC_ENABLED
  if (esp_ble_gap_start_scanning(0) != ESP_OK) change(State::Error);
#else
  if (esp_ble_gap_start_ext_scan(0, 0) != ESP_OK) change(State::Error);
#endif
}

void finish() {
  found.sortBySignal();
  history.finish(found);
#ifdef BTD_DETECTOR
  // On the C3, an idle BLE controller can still reserve radio time and
  // prevent a disconnected Wi-Fi station from receiving ESP-NOW requests.
  if (esp_bluedroid_disable() != ESP_OK || esp_bluedroid_deinit() != ESP_OK ||
      !btStop()) {
    change(State::Error);
    return;
  }
#endif
  change(State::ResultsReady);
}
}  // namespace

void begin() {
  if (!events) events = xQueueCreate(64, sizeof(Event));
  else xQueueReset(events);
  if (!events || !btStart() || esp_bluedroid_init() != ESP_OK ||
      esp_bluedroid_enable() != ESP_OK ||
      esp_ble_gap_register_callback(onGap) != ESP_OK) {
    change(State::Error);
    return;
  }
  params.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
  params.scan_duplicate = BLE_SCAN_DUPLICATE_DISABLE;
  change(State::Starting);
#if CONFIG_BT_CLASSIC_ENABLED
  params.scan_type = BLE_SCAN_TYPE_ACTIVE;
  params.scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL;
  params.scan_interval = 160;
  params.scan_window = 144;
  if (esp_bt_gap_register_callback(onClassic) != ESP_OK ||
      esp_ble_gap_set_scan_params(&params) != ESP_OK) change(State::Error);
#else
  params.filter_policy = BLE_SCAN_FILTER_ALLOW_ALL;
  params.cfg_mask = ESP_BLE_GAP_EXT_SCAN_CFG_UNCODE_MASK | ESP_BLE_GAP_EXT_SCAN_CFG_CODE_MASK;
  // Listen for legacy and extended advertisements without connecting. An
  // active scan on 1M can also collect public scan responses (e.g. names).
  params.uncoded_cfg = {BLE_SCAN_TYPE_ACTIVE, 160, 144};
  params.coded_cfg = {BLE_SCAN_TYPE_PASSIVE, 160, 16};
  if (esp_ble_gap_set_ext_scan_params(&params) != ESP_OK) change(State::Error);
#endif
}

void poll() {
  if (phase == State::Error) return;
  Event e;
  for (unsigned i = 0; i < 96 && xQueueReceive(events, &e, 0); ++i) {
    switch (e.kind) {
      case Kind::Configured:
        start();
        break;
      case Kind::Started:
        change(State::Scanning);
        break;
      case Kind::Report:
        if (phase == State::Scanning) {
          found.record(e.address, e.rssi, e.data, e.length, e.extended);
        }
        break;
      case Kind::Stopped:
        if (restartPending) {
          start();
        } else {
#if CONFIG_BT_CLASSIC_ENABLED
          change(State::Classic);
          if (esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY,
                                         kClassicMs / 1280, 0) != ESP_OK)
            change(State::Error);
#else
          finish();
#endif
        }
        break;
      case Kind::BtReport:
        if (phase == State::Classic)
          found.recordClassic(e.address, e.cod, e.rssi, e.data, e.length);
        break;
      case Kind::BtDone:
        if (phase == State::Classic) {
          if (restartPending) start();
          else finish();
        }
        break;
      case Kind::Failed:
        change(State::Error);
        return;
    }
  }
  if (phase == State::Scanning && elapsed() >= kScanMs) {
    change(State::Stopping);
#if CONFIG_BT_CLASSIC_ENABLED
    if (esp_ble_gap_stop_scanning() != ESP_OK) change(State::Error);
  } else if (phase == State::Classic && elapsed() > kClassicMs + 15000) {
    esp_bt_gap_cancel_discovery();
    change(State::Error);
#else
    if (esp_ble_gap_stop_ext_scan() != ESP_OK) change(State::Error);
#endif
  } else if ((phase == State::Starting || phase == State::Stopping) &&
             elapsed() >= 3000) {
    change(State::Error);
  }
}

void rescan() {
  if (phase == State::ResultsReady) {
#ifdef BTD_DETECTOR
    found.clear();
    begin();
#else
    start();
#endif
  } else if (phase == State::Scanning) {
    found.clear();
    change(State::Scanning);
  } else if (phase == State::Stopping) {
    restartPending = true;
#if CONFIG_BT_CLASSIC_ENABLED
  } else if (phase == State::Classic && !restartPending) {
    restartPending = true;
    esp_bt_gap_cancel_discovery();
#endif
  } else if (phase == State::Error) {
    ESP.restart();
  }
}

State state() { return phase; }
uint32_t elapsed() { return millis() - since; }
const Results& results() { return found; }
}  // namespace scanner
#endif
