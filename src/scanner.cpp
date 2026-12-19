#include <Arduino.h>
#include <esp32-hal-bt.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "scanner.h"

namespace scanner {
namespace {
enum class Kind { Configured, Started, Report, Stopped, Failed };
struct Event {
  Kind kind;
  uint8_t address[6];
  int8_t rssi;
  uint8_t advLength, responseLength;
  uint8_t data[ESP_BLE_ADV_DATA_LEN_MAX + ESP_BLE_SCAN_RSP_DATA_LEN_MAX];
};

QueueHandle_t events;
esp_ble_scan_params_t params = {};
State phase = State::Starting;
uint32_t since;
Results found;
bool restartPending;

// GAP runs in the Bluetooth task. Only the Arduino loop touches the results,
// button and display. Copy the short-lived GAP data before returning.
void onGap(esp_gap_ble_cb_event_t type, esp_ble_gap_cb_param_t* param) {
  Event event = {};
  switch (type) {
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
      if (report.search_evt != ESP_GAP_SEARCH_INQ_RES_EVT) return;
      const size_t size = report.adv_data_len + report.scan_rsp_len;
      if (size > sizeof(event.data)) return;
      event.kind = Kind::Report;
      memcpy(event.address, report.bda, 6);
      event.rssi = report.rssi;
      event.advLength = report.adv_data_len;
      event.responseLength = report.scan_rsp_len;
      memcpy(event.data, report.ble_adv, size);
      break;
    }
    default:
      return;
  }
  // Keep control events even if advertising traffic temporarily fills the queue.
  xQueueSend(events, &event, event.kind == Kind::Report ? 0 : pdMS_TO_TICKS(100));
}

void change(State next) {
  phase = next;
  since = millis();
  if (next == State::Error) Serial.println("BLE error. Hold BOOT to retry.");
}

void start() {
  found.clear();
  restartPending = false;
  change(State::Starting);
  // A continuous scan lets a long press restart the time window immediately.
  // poll() explicitly stops the radio at the end of the window.
  if (esp_ble_gap_start_scanning(0) != ESP_OK) change(State::Error);
}
}  // namespace

void begin() {
  events = xQueueCreate(96, sizeof(Event));
  if (!events || !btStart() || esp_bluedroid_init() != ESP_OK ||
      esp_bluedroid_enable() != ESP_OK ||
      esp_ble_gap_register_callback(onGap) != ESP_OK) {
    change(State::Error);
    return;
  }
  params.scan_type = BLE_SCAN_TYPE_ACTIVE;
  params.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
  params.scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL;
  params.scan_interval = 160;  // 100 ms, in 0.625 ms units
  params.scan_window = 144;
  params.scan_duplicate = BLE_SCAN_DUPLICATE_DISABLE;
  change(State::Starting);
  if (esp_ble_gap_set_scan_params(&params) != ESP_OK) change(State::Error);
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
          found.record(e.address, e.rssi, e.data, e.advLength, e.responseLength);
        }
        break;
      case Kind::Stopped:
        if (restartPending) {
          start();
        } else {
          found.sortBySignal();
          change(State::ResultsReady);
        }
        break;
      case Kind::Failed:
        change(State::Error);
        return;
    }
  }
  if (phase == State::Scanning && elapsed() >= kScanMs) {
    change(State::Stopping);
    if (esp_ble_gap_stop_scanning() != ESP_OK) change(State::Error);
  } else if ((phase == State::Starting || phase == State::Stopping) &&
             elapsed() >= 3000) {
    change(State::Error);
  }
}

void rescan() {
  if (phase == State::ResultsReady) {
    start();
  } else if (phase == State::Scanning) {
    found.clear();
    change(State::Scanning);
  } else if (phase == State::Stopping) {
    restartPending = true;
  } else if (phase == State::Error) {
    ESP.restart();
  }
}

State state() { return phase; }
uint32_t elapsed() { return millis() - since; }
const Results& results() { return found; }
}  // namespace scanner
