/* IMPORTS -------------------------------------------------------------------------------------- */

#include <lvgl.h>
#include <lvgl_input_device.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>

/* MACROS --------------------------------------------------------------------------------------- */

#define LOG_LEVEL CONFIG_LOG_DEFAULT_LEVEL
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(app);

/* VARIABLES ------------------------------------------------------------------------------------ */

static uint32_t count;

static const struct gpio_dt_spec leds[4] = {
    GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios), GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios),
    GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios), GPIO_DT_SPEC_GET(DT_ALIAS(led3), gpios)};

static struct gpio_dt_spec button_gpio = GPIO_DT_SPEC_GET_OR(DT_ALIAS(sw0), gpios, {0});
static struct gpio_callback button_callback;

/* FUNCTIONS ------------------------------------------------------------------------------------ */

static void button_isr_callback(const struct device *port, struct gpio_callback *cb,
                                uint32_t pins) {
  ARG_UNUSED(port);
  ARG_UNUSED(cb);
  ARG_UNUSED(pins);

  count = 0;
}

static void lv_btn_click_callback(lv_event_t *e) {
  gpio_pin_toggle_dt(lv_event_get_user_data(e));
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

  lv_timer_handler();
  display_blanking_off(display_dev);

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
