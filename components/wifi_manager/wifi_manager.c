#include "wifi_manager.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#include "wifi_credentials.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_STA_TIMEOUT_MS 10000

static const char *TAG = "wifi_manager";
static EventGroupHandle_t wifi_events;
static bool station_enabled;
static bool manager_started;
static wifi_manager_mode_t current_mode = WIFI_MANAGER_MODE_NONE;

static void wifi_event_handler(void *arg,
                               esp_event_base_t event_base,
                               int32_t event_id,
                               void *event_data)
{
    (void)arg;

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        if (station_enabled) {
            esp_wifi_connect();
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);

        if (station_enabled) {
            esp_wifi_connect();
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = event_data;
        ESP_LOGI(TAG, "Koblet til Wi-Fi, IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
    }
}

static esp_err_t initialise_wifi(void)
{
    esp_err_t result = nvs_flash_init();

    if (result == ESP_ERR_NVS_NO_FREE_PAGES ||
        result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        result = nvs_flash_erase();
        if (result != ESP_OK) {
            return result;
        }

        result = nvs_flash_init();
    }

    if (result != ESP_OK) {
        return result;
    }

    result = esp_netif_init();
    if (result != ESP_OK) {
        return result;
    }

    result = esp_event_loop_create_default();
    if (result != ESP_OK) {
        return result;
    }

    if (esp_netif_create_default_wifi_sta() == NULL ||
        esp_netif_create_default_wifi_ap() == NULL) {
        return ESP_ERR_NO_MEM;
    }

    wifi_events = xEventGroupCreate();
    if (wifi_events == NULL) {
        return ESP_ERR_NO_MEM;
    }

    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    result = esp_wifi_init(&config);
    if (result != ESP_OK) {
        return result;
    }

    result = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (result != ESP_OK) {
        return result;
    }

    result = esp_event_handler_instance_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        wifi_event_handler,
        NULL,
        NULL);
    if (result != ESP_OK) {
        return result;
    }

    return esp_event_handler_instance_register(
        IP_EVENT,
        IP_EVENT_STA_GOT_IP,
        wifi_event_handler,
        NULL,
        NULL);
}

static esp_err_t try_station(void)
{
    const size_t ssid_length = strlen(WIFI_STA_SSID);
    const size_t password_length = strlen(WIFI_STA_PASSWORD);

    if (ssid_length == 0) {
        return ESP_ERR_NOT_FOUND;
    }

    if (ssid_length > sizeof(((wifi_config_t *)0)->sta.ssid) ||
        password_length >= sizeof(((wifi_config_t *)0)->sta.password)) {
        return ESP_ERR_INVALID_ARG;
    }

    wifi_config_t config = {0};
    memcpy(config.sta.ssid, WIFI_STA_SSID, ssid_length);
    memcpy(config.sta.password, WIFI_STA_PASSWORD, password_length);
    config.sta.threshold.authmode = WIFI_AUTH_OPEN;

    esp_err_t result = esp_wifi_set_mode(WIFI_MODE_STA);
    if (result != ESP_OK) {
        return result;
    }

    result = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (result != ESP_OK) {
        return result;
    }

    station_enabled = true;
    result = esp_wifi_start();
    if (result != ESP_OK) {
        station_enabled = false;
        return result;
    }

    ESP_LOGI(TAG, "Prøver å koble til '%s' i opptil 10 sekunder", WIFI_STA_SSID);

    const EventBits_t bits = xEventGroupWaitBits(
        wifi_events,
        WIFI_CONNECTED_BIT,
        pdFALSE,
        pdFALSE,
        pdMS_TO_TICKS(WIFI_STA_TIMEOUT_MS));

    if ((bits & WIFI_CONNECTED_BIT) != 0) {
        current_mode = WIFI_MANAGER_MODE_STA;
        return ESP_OK;
    }

    station_enabled = false;
    result = esp_wifi_stop();
    if (result != ESP_OK) {
        return result;
    }

    return ESP_ERR_TIMEOUT;
}

static esp_err_t start_access_point(void)
{
    const size_t ssid_length = strlen(WIFI_AP_SSID);
    const size_t password_length = strlen(WIFI_AP_PASSWORD);

    if (ssid_length == 0 ||
        ssid_length > sizeof(((wifi_config_t *)0)->ap.ssid) ||
        password_length >= sizeof(((wifi_config_t *)0)->ap.password) ||
        (password_length > 0 && password_length < 8)) {
        return ESP_ERR_INVALID_ARG;
    }

    wifi_config_t config = {0};
    memcpy(config.ap.ssid, WIFI_AP_SSID, ssid_length);
    memcpy(config.ap.password, WIFI_AP_PASSWORD, password_length);
    config.ap.ssid_len = ssid_length;
    config.ap.channel = 1;
    config.ap.max_connection = 4;
    config.ap.authmode = password_length == 0 ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;

    esp_err_t result = esp_wifi_set_mode(WIFI_MODE_AP);
    if (result != ESP_OK) {
        return result;
    }

    result = esp_wifi_set_config(WIFI_IF_AP, &config);
    if (result != ESP_OK) {
        return result;
    }

    result = esp_wifi_start();
    if (result != ESP_OK) {
        return result;
    }

    current_mode = WIFI_MANAGER_MODE_AP;
    ESP_LOGI(TAG, "Startet eget nettverk '%s'", WIFI_AP_SSID);
    ESP_LOGI(TAG, "ESP32 har normalt adressen 192.168.4.1");
    return ESP_OK;
}

esp_err_t wifi_manager_start(void)
{
    if (manager_started) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t result = initialise_wifi();
    if (result != ESP_OK) {
        return result;
    }

    result = try_station();
    if (result == ESP_OK) {
        manager_started = true;
        return ESP_OK;
    }

    if (result != ESP_ERR_NOT_FOUND && result != ESP_ERR_TIMEOUT) {
        return result;
    }

    ESP_LOGW(TAG, "Hjemmenettverk ikke tilgjengelig, starter eget nettverk");
    result = start_access_point();
    if (result == ESP_OK) {
        manager_started = true;
    }

    return result;
}

wifi_manager_mode_t wifi_manager_get_mode(void)
{
    return current_mode;
}
