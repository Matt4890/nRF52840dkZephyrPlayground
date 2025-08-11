/* IMPORTS -------------------------------------------------------------------------------------- */

#include <lvgl.h>
#include <lvgl_input_device.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>

/* MACROS --------------------------------------------------------------------------------------- */

#define LOG_LEVEL CONFIG_LOG_DEFAULT_LEVEL
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(app);

#define BT_UUID_CUSTOM_SERVICE_VAL \
  BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef0)

#define VND_MAX_LEN 20

/* PROTOTYPES ----------------------------------------------------------------------------------- */

static ssize_t read_vnd(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                        uint16_t len, uint16_t offset);
static ssize_t write_vnd(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
                         uint16_t len, uint16_t offset, uint8_t flags);

/* VARIABLES ------------------------------------------------------------------------------------ */

static uint32_t count;

static const struct gpio_dt_spec leds[4] = {
    GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios), GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios),
    GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios), GPIO_DT_SPEC_GET(DT_ALIAS(led3), gpios)};

static struct gpio_dt_spec button_gpio = GPIO_DT_SPEC_GET_OR(DT_ALIAS(sw0), gpios, {0});
static struct gpio_callback button_callback;

static const struct bt_uuid_128 vnd_uuid = BT_UUID_INIT_128(BT_UUID_CUSTOM_SERVICE_VAL);

static const struct bt_uuid_128 vnd_auth_uuid =
    BT_UUID_INIT_128(BT_UUID_128_ENCODE(0x12345678, 0x1234, 0x5678, 0x1234, 0x56789abcdef2));

static const struct bt_data ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_CUSTOM_SERVICE_VAL),
};

static const struct bt_data sd[] = {
    BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

lv_obj_t *ble_label;

static uint8_t vnd_auth_value[VND_MAX_LEN + 1] = {'V', 'e', 'n', 'd', 'o', 'r'};

/* BLE SERVICE SETUP ---------------------------------------------------------------------------- */

BT_GATT_SERVICE_DEFINE(
    vnd_svc, BT_GATT_PRIMARY_SERVICE(&vnd_uuid),
    // BT_GATT_CHARACTERISTIC(&vnd_enc_uuid.uuid,
    //            BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE |
    //            BT_GATT_CHRC_INDICATE,
    //            BT_GATT_PERM_READ_ENCRYPT |
    //            BT_GATT_PERM_WRITE_ENCRYPT,
    //            read_vnd, write_vnd, vnd_value),
    // BT_GATT_CCC(vnd_ccc_cfg_changed,
    //       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE_ENCRYPT),
    BT_GATT_CHARACTERISTIC(&vnd_auth_uuid.uuid, BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
                           // BT_GATT_PERM_READ_AUTHEN | BT_GATT_PERM_WRITE_AUTHEN,
                           BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, read_vnd, write_vnd,
                           vnd_auth_value),
    // BT_GATT_CHARACTERISTIC(&vnd_long_uuid.uuid, BT_GATT_CHRC_READ |
    //            BT_GATT_CHRC_WRITE | BT_GATT_CHRC_EXT_PROP,
    //            BT_GATT_PERM_READ | BT_GATT_PERM_WRITE |
    //            BT_GATT_PERM_PREPARE_WRITE,
    //            read_vnd, write_long_vnd, &vnd_long_value),
    // BT_GATT_CEP(&vnd_long_cep),
    // BT_GATT_CHARACTERISTIC(&vnd_signed_uuid.uuid, BT_GATT_CHRC_READ |
    //            BT_GATT_CHRC_WRITE | BT_GATT_CHRC_AUTH,
    //            BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
    //            read_signed, write_signed, &signed_value),
    // BT_GATT_CHARACTERISTIC(&vnd_write_cmd_uuid.uuid,
    //            BT_GATT_CHRC_WRITE_WITHOUT_RESP,
    //            BT_GATT_PERM_WRITE, NULL,
    //            write_without_rsp_vnd, &vnd_wwr_value),
);

/* FUNCTIONS ------------------------------------------------------------------------------------ */

static void button_isr_callback(const struct device *port, struct gpio_callback *cb,
                                uint32_t pins) {
  ARG_UNUSED(port);
  ARG_UNUSED(cb);
  ARG_UNUSED(pins);

  count = 0;
}

static void lv_btn_click_callback(lv_event_t *e) { gpio_pin_toggle_dt(lv_event_get_user_data(e)); }

static ssize_t read_vnd(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                        uint16_t len, uint16_t offset) {
  const char *value = attr->user_data;

  return bt_gatt_attr_read(conn, attr, buf, len, offset, value, strlen(value));
}

static ssize_t write_vnd(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
                         uint16_t len, uint16_t offset, uint8_t flags) {
  uint8_t *value = attr->user_data;

  if (offset + len > VND_MAX_LEN) {
    printk("[BLE] write_vnd: Bad offset %d\n", offset + len);
    return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
  }

  memcpy(value + offset, buf, len);
  value[offset + len] = 0;

  printk("[BLE] write_vnd (%d, %d):", offset, len);
  for (uint16_t i = 0; i < len; i++) {
    printk("%s %02X '%c'", i == 0 ? "" : ",", value[offset + i], value[offset + i]);
  }
  printk("\n");

  lv_label_set_text(ble_label, &value[offset]);

  return len;
}

/* MAIN ----------------------------------------------------------------------------------------- */

int main(void) {
  char count_str[11] = {0};
  const struct device *display_dev;
  lv_obj_t *ui_btn_labels[4];
  lv_obj_t *count_label;

  display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
  if (!device_is_ready(display_dev)) {
    LOG_ERR("Device not ready, aborting test");
    return 0;
  }

  if (gpio_is_ready_dt(&button_gpio)) {
    int err;

    err = gpio_pin_configure_dt(&button_gpio, GPIO_INPUT);
    if (err) {
      LOG_ERR("failed to configure button gpio: %d", err);
      return 0;
    }

    gpio_init_callback(&button_callback, button_isr_callback, BIT(button_gpio.pin));

    err = gpio_add_callback(button_gpio.port, &button_callback);
    if (err) {
      LOG_ERR("failed to add button callback: %d", err);
      return 0;
    }

    err = gpio_pin_interrupt_configure_dt(&button_gpio, GPIO_INT_EDGE_TO_ACTIVE);
    if (err) {
      LOG_ERR("failed to enable button callback: %d", err);
      return 0;
    }
  }

  for (uint8_t i = 0; i < 4; i++) {
    if (!gpio_is_ready_dt(&leds[i])) {
      return 0;
    } else if (gpio_pin_configure_dt(&leds[i], GPIO_OUTPUT_ACTIVE) < 0) {
      return 0;
    }
  }

  int err = bt_enable(NULL);
  if (err) {
    printk("Bluetooth init failed (err %d)\n", err);
    return 0;
  } else {
    printk("Bluetooth initialized!\n");
  }

  if (IS_ENABLED(CONFIG_LV_Z_POINTER_INPUT)) {
    for (uint8_t i = 0; i < 4; i++) {
      lv_obj_t *ui_btn = lv_button_create(lv_screen_active());
      lv_obj_align(ui_btn, LV_ALIGN_CENTER, 50 * (i % 2 ? 1 : -1), 20 * (i < 2 ? -1 : 1));
      lv_obj_add_event_cb(ui_btn, lv_btn_click_callback, LV_EVENT_CLICKED, (void *)&leds[i]);
      ui_btn_labels[i] = lv_label_create(ui_btn);

      uint8_t btn_txt[10];
      memset(btn_txt, 0, sizeof(btn_txt));
      snprintf(btn_txt, sizeof(btn_txt) - 1, "Button %i", i + 1);
      lv_label_set_text(ui_btn_labels[i], btn_txt);
      lv_obj_align(ui_btn_labels[i], LV_ALIGN_CENTER, 0, 0);
    }
  } else {
    ui_btn_labels[0] = lv_label_create(lv_screen_active());
  }

  count_label = lv_label_create(lv_screen_active());
  lv_obj_align(count_label, LV_ALIGN_BOTTOM_MID, 0, 0);

  ble_label = lv_label_create(lv_screen_active());
  lv_obj_align(ble_label, LV_ALIGN_TOP_MID, 0, 0);

  lv_timer_handler();
  display_blanking_off(display_dev);

  if (IS_ENABLED(CONFIG_SETTINGS)) {
    settings_load();
  }

  err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
  if (err) {
    printk("Advertising failed to start (err %d)\n", err);
    return 0;
  }

  while (1) {
    if ((count % 100) == 0U) {
      sprintf(count_str, "%d", count / 100U);
      lv_label_set_text(count_label, count_str);
    }
    lv_timer_handler();
    ++count;
    k_sleep(K_MSEC(10));
  }
}
