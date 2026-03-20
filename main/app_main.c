/* MQTT (over TCP) Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include "esp_system.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "protocol_examples_common.h"
#include "esp_log.h"
#include "mqtt_client.h"

#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_random.h"
#include "rgb_led.h"



// Define the onboard LED pin for the ESP32-C6
#define BLINK_GPIO 8

// MQTT Topics
#define TOPIC_SENSOR  "iot/sensor"
#define TOPIC_CONTROL "iot/control"

static const char *TAG = "mqtt_iot";
static esp_mqtt_client_handle_t mqtt_client = NULL;

/*static void handle_control_message(const char *data, int data_len)
{
    // Null-terminate the incoming data for safe parsing
    char buf[64];
    int len = data_len < (int)sizeof(buf) - 1 ? data_len : (int)sizeof(buf) - 1;
    memcpy(buf, data, len);
    buf[len] = '\0';

    cJSON *root = cJSON_Parse(buf);
    if (root != NULL) {
        cJSON *state_item = cJSON_GetObjectItem(root, "state");
        if (state_item != NULL && cJSON_IsNumber(state_item)) {
            int state = state_item->valueint;

            if (state == 1) {
                rgb_led_set_color(255, 0, 0);   // ON (rojo)
            } else {
                rgb_led_set_color(0, 0, 0);       // OFF
            }
            
            ESP_LOGI(TAG, "Actuating Command Received. LED State: %d", state);
        }
        cJSON_Delete(root);
    }
}
*/
/*
 * @brief Event handler registered to receive MQTT events
 *
 *  This function is called by the MQTT client event loop.
 *
 * @param handler_args user data registered to the event.
 * @param base Event base for the handler(always MQTT Base in this example).
 * @param event_id The id for the received event.
 * @param event_data The data for the event, esp_mqtt_event_handle_t.
 */
static void handle_control_message(const char *data, int data_len)
{
    char buf[128];
    int len = data_len < (int)sizeof(buf) - 1 ? data_len : (int)sizeof(buf) - 1;
    memcpy(buf, data, len);
    buf[len] = '\0';

    cJSON *root = cJSON_Parse(buf);
    if (root == NULL) {
        ESP_LOGW(TAG, "Invalid control JSON: %s", buf);
        return;
    }

    cJSON *r = cJSON_GetObjectItem(root, "r");
    cJSON *g = cJSON_GetObjectItem(root, "g");
    cJSON *b = cJSON_GetObjectItem(root, "b");
    cJSON *brightness = cJSON_GetObjectItem(root, "brightness");
    cJSON *state = cJSON_GetObjectItem(root, "state");

    if (cJSON_IsNumber(r) && cJSON_IsNumber(g) && cJSON_IsNumber(b)) {
        int red = r->valueint;
        int green = g->valueint;
        int blue = b->valueint;
        int bright = 255;

        if (cJSON_IsNumber(brightness)) {
            bright = brightness->valueint;
        }

        if (bright < 0) bright = 0;
        if (bright > 255) bright = 255;

        if (bright <= 100) {
            red = (red * bright) / 100;
            green = (green * bright) / 100;
            blue = (blue * bright) / 100;
        } else {
            red = (red * bright) / 255;
            green = (green * bright) / 255;
            blue = (blue * bright) / 255;
        }

        if (red < 0) red = 0;
        if (red > 255) red = 255;
        if (green < 0) green = 0;
        if (green > 255) green = 255;
        if (blue < 0) blue = 0;
        if (blue > 255) blue = 255;

        rgb_led_set((uint8_t)red, (uint8_t)green, (uint8_t)blue);
        ESP_LOGI(TAG, "Color command -> R:%d G:%d B:%d Bright:%d", red, green, blue, bright);
    } else if (state != NULL && cJSON_IsNumber(state)) {
        int st = state->valueint;
        if (st == 1) {
            rgb_led_set(255, 255, 255);
            ESP_LOGI(TAG, "State command -> ON");
        } else {
            rgb_led_off();
            ESP_LOGI(TAG, "State command -> OFF");
        }
    } else {
        ESP_LOGW(TAG, "Control JSON no reconocido: %s", buf);
    }

    cJSON_Delete(root);
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base,
                                int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "Connected to MQTT broker");
        esp_mqtt_client_subscribe(client, TOPIC_CONTROL, 1);
        ESP_LOGI(TAG, "Subscribed to: %s", TOPIC_CONTROL);
        break;

    case MQTT_EVENT_DATA: {
        if (strncmp(event->topic, TOPIC_CONTROL, event->topic_len) == 0) {
            handle_control_message(event->data, event->data_len);
        }
        break;
    }


    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "Disconnected from MQTT broker");
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "MQTT error occurred");
        break;

    default:
        break;
    }
}

static void sensor_publish_task(void *pvParameters)
{
    while (1) {
        if (mqtt_client != NULL) {
            // Generate a dummy temperature between 20.0 and 29.9
            float temp = 20.0f + (esp_random() % 100) / 10.0f;

            char buffer[64];
            snprintf(buffer, sizeof(buffer), "{\"temperature\": %.1f}", temp);

            esp_mqtt_client_publish(mqtt_client, TOPIC_SENSOR, buffer, 0, 0, 0);
            ESP_LOGI(TAG, "Published: %s -> %s", TOPIC_SENSOR, buffer);
        }
        vTaskDelay(pdMS_TO_TICKS(2000)); // Publish every 2 seconds
    }
}


void app_main(void)
{
    ESP_LOGI(TAG, "[APP] Startup..");
    ESP_LOGI(TAG, "[APP] Free memory: %" PRIu32 " bytes", esp_get_free_heap_size());

    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // Initialize Actuator Hardware (LED) — same as Lab 0
    esp_err_t err = rgb_led_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "rgb_led_init failed: %s", esp_err_to_name(err));
    } else {
        rgb_led_set(255, 0, 0); // rojo al iniciar
    }

    // Connect to Wi-Fi — same as Lab 0
    ESP_ERROR_CHECK(example_connect());

    // Configure and start MQTT client
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = CONFIG_BROKER_URL,
    };
    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(mqtt_client);

    // Start the sensor publishing task
    xTaskCreate(sensor_publish_task, "sensor_pub", 4096, NULL, 5, NULL);
} 


