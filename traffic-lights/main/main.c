
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "nvs_flash.h"

// #define WIFI_NAME "Fios-5gKG4"
// #define WIFI_PASSWORD "axe958dos635mix"
#define WIFI_NAME "ncpsp"
#define WIFI_PASSWORD "605D785001@rackID78R605"

#define MQTT_CONNECTED BIT0

static const char *TAG = "trafficlight";

static esp_mqtt_client_handle_t mqtt_client = NULL;
static EventGroupHandle_t mqtt_event_group;

static void mqtt_app_start(void);

typedef enum { LIGHT_RED, LIGHT_YELLOW, LIGHT_GREEN } light_state_t;

typedef struct {
  char green;
  char yellow;
  char red;
} timing_t;

typedef struct {
  gpio_num_t red;
  gpio_num_t yellow;
  gpio_num_t green;
  light_state_t state;
  timing_t timings;
  const char *mqtt_topic;
} traffic_light_t;

static traffic_light_t lights[] = {
    {
        .red = GPIO_NUM_4,
        .yellow = GPIO_NUM_0,
        .green = GPIO_NUM_2,
        .timings = {.red = 3, .yellow = 1, .green = 3},
        .mqtt_topic = "trafficlights/light1/state",
    },
    {
        .green = GPIO_NUM_19,
        .yellow = GPIO_NUM_18,
        .red = GPIO_NUM_5,
        .timings = {.red = 4, .yellow = 1, .green = 4},
        .mqtt_topic = "trafficlights/light2/state",
    },
};

#define NUM_LIGHTS (sizeof(lights) / sizeof(lights[0]))

static void set_light_state(traffic_light_t *light, light_state_t state) {
  light->state = state;

  gpio_set_level(light->red, state == LIGHT_RED);
  gpio_set_level(light->yellow, state == LIGHT_YELLOW);
  gpio_set_level(light->green, state == LIGHT_GREEN);

  const char *names[] = {"RED", "YELLOW", "GREEN"};

  ESP_LOGI(TAG, "%s: %s", light->mqtt_topic, names[state]);

  if (mqtt_client != NULL) {
    esp_mqtt_client_publish(mqtt_client, light->mqtt_topic, names[state], 0, 1,
                            1);
  }
}

static void mqtt_event_handler(void *args, esp_event_base_t base, int32_t id,
                               void *data) {
  switch (id) {
  case MQTT_EVENT_CONNECTED:
    ESP_LOGI(TAG, "MQTT connected!\n");
    xEventGroupSetBits(mqtt_event_group, MQTT_CONNECTED);
    break;

  case MQTT_EVENT_DISCONNECTED:
    ESP_LOGI(TAG, "MQTT disconnected\n");
    xEventGroupClearBits(mqtt_event_group, MQTT_CONNECTED);
    break;

  case MQTT_EVENT_ERROR:
    ESP_LOGI(TAG, "MQTT error\n");
    break;

  default:
    break;
  }
}

static void wifi_event_handler(void *args, esp_event_base_t base, int32_t id,
                               void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    ESP_LOGI(TAG, "WiFi started\n");
    esp_wifi_connect();
  }

  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    ESP_LOGI(TAG, "WiFi disconnected, reconnecting...\n");
    esp_wifi_connect();
  }

  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    ESP_LOGI(TAG, "WiFi connected!\n");
    mqtt_app_start();
  }
}

static void wifi_init(void) {
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_create_default_wifi_sta();

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));

  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                             wifi_event_handler, NULL));

  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                             wifi_event_handler, NULL));

  wifi_config_t wifi = {
      .sta =
          {
              .ssid = WIFI_NAME,
              .password = WIFI_PASSWORD,
          },
  };

  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi));
  ESP_ERROR_CHECK(esp_wifi_start());
}

static void mqtt_app_start(void) {
  if (mqtt_client != NULL) {
    return;
  }

  const esp_mqtt_client_config_t mqtt_cfg = {
      .broker.address.uri = "mqtt://100.101.79.125:1883",
      // .broker.address.uri = "mqtt://192.168.1.253:1883",
  };

  mqtt_client = esp_mqtt_client_init(&mqtt_cfg);

  ESP_ERROR_CHECK(esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID,
                                                 mqtt_event_handler, NULL));

  ESP_ERROR_CHECK(esp_mqtt_client_start(mqtt_client));

  ESP_LOGI(TAG, "MQTT starting...\n");
}

static void gpio_init(void) {
  uint64_t pin_mask = 0;

  for (int i = 0; i < NUM_LIGHTS; i++) {
    pin_mask |= 1ULL << lights[i].red;
    pin_mask |= 1ULL << lights[i].yellow;
    pin_mask |= 1ULL << lights[i].green;
  }

  gpio_config_t config = {
      .pin_bit_mask = pin_mask,
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };

  ESP_ERROR_CHECK(gpio_config(&config));

  for (int i = 0; i < NUM_LIGHTS; i++) {
    set_light_state(&lights[i], LIGHT_RED);
  }
}

static void traffic_light_task(void *arg) {
  traffic_light_t *light = arg;

  while (1) {
    set_light_state(light, LIGHT_GREEN);
    vTaskDelay(pdMS_TO_TICKS(1000 * light->timings.green));

    set_light_state(light, LIGHT_YELLOW);
    vTaskDelay(pdMS_TO_TICKS(1000 * light->timings.yellow));

    set_light_state(light, LIGHT_RED);
    vTaskDelay(pdMS_TO_TICKS(1000 * light->timings.red));
  }
}

void app_main(void) {
  ESP_ERROR_CHECK(nvs_flash_init());

  mqtt_event_group = xEventGroupCreate();

  gpio_init();
  wifi_init();

  xEventGroupWaitBits(mqtt_event_group, MQTT_CONNECTED, pdFALSE, pdTRUE,
                      portMAX_DELAY);

  for (int i = 0; i < NUM_LIGHTS; i++) {
    xTaskCreate(traffic_light_task, "traffic_light", 4096, &lights[i], 5, NULL);
  }
}
