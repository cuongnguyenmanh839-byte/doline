#include "ble_cal.h"

#include "app.h"
#include "line_sensor.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "BLE_CAL";
static const char *DEVICE_NAME = "DOLINE_C3";

static const ble_uuid128_t s_nus_svc_uuid = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e);
static const ble_uuid128_t s_nus_rx_uuid = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e);
static const ble_uuid128_t s_nus_tx_uuid = BLE_UUID128_INIT(
    0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
    0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x40, 0x6e);

static uint8_t s_own_addr_type;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_tx_val_handle = 0;
static bool s_notify_enabled = false;

static void ble_cal_advertise(void);

static void ble_cal_send_str(const char *msg) {
  if (!s_notify_enabled || s_conn_handle == BLE_HS_CONN_HANDLE_NONE || !msg) {
    return;
  }
  size_t total = strlen(msg);
  uint16_t mtu = ble_att_mtu(s_conn_handle);
  size_t chunk = (mtu > 3) ? (size_t)(mtu - 3) : 20;
  size_t off = 0;
  while (off < total) {
    size_t n = total - off;
    if (n > chunk) n = chunk;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(msg + off, n);
    if (om == NULL) return;
    if (ble_gatts_notify_custom(s_conn_handle, s_tx_val_handle, om) != 0) return;
    off += n;
  }
}

/*
 * Goi telemetry 22 truong:
 * D,r1,r2,r3,r4,t1,t2,t3,t4,bits,state,calMask,speed,pos,found,kp,ki,kd,smooth,wstop,calPhase,secLeft
 */
static void ble_cal_send_telemetry(void) {
  if (!s_notify_enabled || s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
    return;
  }
  line_sensor_data_t line;
  line_cal_t cal;
  line_cal_phase_t phase = CAL_PHASE_IDLE;
  uint8_t sec_left = 0;
  float kp, ki, kd;
  app_get_line_sensor_data(&line);
  line_sensor_get_cal_status(&cal, &phase, &sec_left);
  app_get_pid(&kp, &ki, &kd);

  unsigned cal_mask = (cal.has_black ? 1u : 0u) | (cal.has_white ? 2u : 0u) |
                      (cal.calibrated ? 4u : 0u);

  char buf[196];
  snprintf(buf, sizeof(buf),
           "D,%d,%d,%d,%d,%u,%u,%u,%u,%d%d%d%d,%s,%u,%d,%d,%u,%d,%d,%d,%u,%u,%u,%u\n",
           line.mattrai_1, line.mattrai_2, line.matphai_2, line.matphai_1,
           (unsigned)cal.threshold[0], (unsigned)cal.threshold[1],
           (unsigned)cal.threshold[2], (unsigned)cal.threshold[3],
           line.mattrai_1_color == BLACK ? 1 : 0,
           line.mattrai_2_color == BLACK ? 1 : 0,
           line.matphai_2_color == BLACK ? 1 : 0,
           line.matphai_1_color == BLACK ? 1 : 0,
           app_state_name(app_get_state()), cal_mask, (int)app_get_base_speed(),
           (int)line.position, (unsigned)line.line_found,
           (int)(kp * 1000.0f + 0.5f), (int)(ki * 1000.0f + 0.5f),
           (int)(kd * 1000.0f + 0.5f), (unsigned)app_get_smooth(),
           (unsigned)(app_get_white_stop() ? 1 : 0), (unsigned)phase,
           (unsigned)sec_left);
  ble_cal_send_str(buf);
}

static void ble_cal_handle_cmd(const char *cmd) {
  ESP_LOGI(TAG, "Nhan lenh BLE: %s", cmd);

  if (strcmp(cmd, "CAL_BLACK_START") == 0) {
    app_set_state(CAL);
    line_sensor_cal_start_black_5s();
    ble_cal_send_str("OK,CAL_BLACK_5S\n");
  } else if (strcmp(cmd, "CAL_BLACK_SAVE") == 0) {
    line_sensor_cal_save_black();
    app_set_state(STOP);
    ble_cal_send_str("OK,BLACK_SAVED\n");
  } else if (strcmp(cmd, "CAL_WHITE_START") == 0) {
    app_set_state(CAL);
    line_sensor_cal_start_white_5s();
    ble_cal_send_str("OK,CAL_WHITE_5S\n");
  } else if (strcmp(cmd, "CAL_WHITE_SAVE") == 0) {
    line_sensor_cal_save_white();
    app_set_state(STOP);
    line_cal_t cal;
    line_sensor_get_cal_status(&cal, NULL, NULL);
    ble_cal_send_str(cal.calibrated ? "OK,WHITE_SAVED\n"
                                    : "WARN,CAL_LOW_DIFF\n");
  } else if (strcmp(cmd, "CAL_RESET") == 0) {
    app_set_state(STOP);
    line_sensor_cal_reset();
    ble_cal_send_str("OK,CAL_RESET\n");
  } else if (strcmp(cmd, "RUN") == 0) {
    app_set_state(RUN);
    ble_cal_send_str("OK,RUN\n");
  } else if (strcmp(cmd, "STOP") == 0) {
    app_set_state(STOP);
    ble_cal_send_str("OK,STOP\n");
  } else if (strncmp(cmd, "SPEED ", 6) == 0) {
    app_set_base_speed((int16_t)atoi(cmd + 6));
    ble_cal_send_str("OK,SPEED\n");
  } else if (strncmp(cmd, "KP ", 3) == 0) {
    app_set_kp((float)atof(cmd + 3));
    ble_cal_send_str("OK,KP\n");
  } else if (strncmp(cmd, "KI ", 3) == 0) {
    app_set_ki((float)atof(cmd + 3));
    ble_cal_send_str("OK,KI\n");
  } else if (strncmp(cmd, "KD ", 3) == 0) {
    app_set_kd((float)atof(cmd + 3));
    ble_cal_send_str("OK,KD\n");
  } else if (strncmp(cmd, "SMOOTH ", 7) == 0) {
    app_set_smooth((uint8_t)atoi(cmd + 7));
    ble_cal_send_str("OK,SMOOTH\n");
  } else if (strncmp(cmd, "WSTOP ", 6) == 0) {
    app_set_white_stop(atoi(cmd + 6) != 0);
    ble_cal_send_str("OK,WSTOP\n");
  } else if (strcmp(cmd, "PID_SAVE") == 0) {
    ble_cal_send_str(app_pid_save() == ESP_OK ? "OK,PID_SAVED\n"
                                              : "ERR,PID_SAVE\n");
  } else if (strcmp(cmd, "STATUS") == 0) {
    ble_cal_send_telemetry();
  } else {
    ble_cal_send_str("ERR,UNKNOWN_CMD\n");
  }
}

static int gatt_nus_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg) {
  (void)conn_handle;
  (void)attr_handle;
  (void)arg;
  if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
    char cmd[64];
    uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
    if (len >= sizeof(cmd)) len = sizeof(cmd) - 1;
    ble_hs_mbuf_to_flat(ctxt->om, cmd, len, NULL);
    cmd[len] = '\0';
    while (len > 0 && (cmd[len - 1] == '\r' || cmd[len - 1] == '\n' ||
                       cmd[len - 1] == ' ')) {
      cmd[--len] = '\0';
    }
    if (len > 0) ble_cal_handle_cmd(cmd);
    return 0;
  }
  return 0;
}

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_nus_svc_uuid.u,
        .characteristics =
            (struct ble_gatt_chr_def[]){
                {
                    .uuid = &s_nus_rx_uuid.u,
                    .access_cb = gatt_nus_access_cb,
                    .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
                },
                {
                    .uuid = &s_nus_tx_uuid.u,
                    .access_cb = gatt_nus_access_cb,
                    .val_handle = &s_tx_val_handle,
                    .flags = BLE_GATT_CHR_F_NOTIFY,
                },
                {0},
            },
    },
    {0},
};

static int ble_cal_gap_event(struct ble_gap_event *event, void *arg) {
  (void)arg;
  switch (event->type) {
  case BLE_GAP_EVENT_CONNECT:
    if (event->connect.status == 0) {
      s_conn_handle = event->connect.conn_handle;
      s_notify_enabled = false;
    } else {
      ble_cal_advertise();
    }
    return 0;
  case BLE_GAP_EVENT_DISCONNECT:
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    s_notify_enabled = false;
    ble_cal_advertise();
    return 0;
  case BLE_GAP_EVENT_SUBSCRIBE:
    if (event->subscribe.attr_handle == s_tx_val_handle) {
      s_notify_enabled = event->subscribe.cur_notify;
    }
    return 0;
  case BLE_GAP_EVENT_ADV_COMPLETE:
    ble_cal_advertise();
    return 0;
  default:
    return 0;
  }
}

static void ble_cal_advertise(void) {
  struct ble_hs_adv_fields fields;
  memset(&fields, 0, sizeof(fields));
  fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
  fields.name = (uint8_t *)DEVICE_NAME;
  fields.name_len = strlen(DEVICE_NAME);
  fields.name_is_complete = 1;
  ble_gap_adv_set_fields(&fields);

  struct ble_hs_adv_fields rsp_fields;
  memset(&rsp_fields, 0, sizeof(rsp_fields));
  rsp_fields.uuids128 = (ble_uuid128_t *)&s_nus_svc_uuid;
  rsp_fields.num_uuids128 = 1;
  rsp_fields.uuids128_is_complete = 1;
  ble_gap_adv_rsp_set_fields(&rsp_fields);

  struct ble_gap_adv_params adv_params;
  memset(&adv_params, 0, sizeof(adv_params));
  adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
  adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
  ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &adv_params,
                    ble_cal_gap_event, NULL);
}

static void ble_cal_on_sync(void) {
  ble_hs_util_ensure_addr(0);
  ble_hs_id_infer_auto(0, &s_own_addr_type);
  ble_cal_advertise();
  ESP_LOGI(TAG, "BLE dang phat quang ba ten: %s", DEVICE_NAME);
}

static void ble_host_task(void *param) {
  (void)param;
  nimble_port_run();
  nimble_port_freertos_deinit();
}

static void ble_telemetry_task(void *param) {
  (void)param;
  while (true) {
    ble_cal_send_telemetry();
    vTaskDelay(pdMS_TO_TICKS(150));
  }
}

esp_err_t ble_cal_init(void) {
  esp_err_t ret = nimble_port_init();
  if (ret != ESP_OK) return ret;

  ble_hs_cfg.sync_cb = ble_cal_on_sync;
  ble_svc_gap_init();
  ble_svc_gatt_init();
  ble_gatts_count_cfg(s_gatt_svcs);
  ble_gatts_add_svcs(s_gatt_svcs);
  ble_svc_gap_device_name_set(DEVICE_NAME);

  nimble_port_freertos_init(ble_host_task);
  xTaskCreate(ble_telemetry_task, "ble_tx", 2560, NULL, 3, NULL);
  return ESP_OK;
}
