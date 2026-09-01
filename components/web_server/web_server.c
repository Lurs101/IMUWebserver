#include "web_server.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_http_server.h"
#include "esp_log.h"

#include "imu_task.h"

#define WEBSOCKET_SEND_PERIOD_MS 50

static const char *TAG = "web_server";
static httpd_handle_t server;
static SemaphoreHandle_t websocket_client_mutex;
static int websocket_client_fd = -1;

extern const char index_html_start[] asm("_binary_index_html_start");
extern const char style_css_start[] asm("_binary_style_css_start");
extern const char app_js_start[] asm("_binary_app_js_start");

static esp_err_t send_file(httpd_req_t *request,
                           const char *content_type,
                           const char *contents)
{
    esp_err_t result = httpd_resp_set_type(request, content_type);
    if (result != ESP_OK) {
        return result;
    }

    return httpd_resp_sendstr(request, contents);
}

static esp_err_t index_handler(httpd_req_t *request)
{
    return send_file(request, "text/html", index_html_start);
}

static esp_err_t style_handler(httpd_req_t *request)
{
    return send_file(request, "text/css", style_css_start);
}

static esp_err_t script_handler(httpd_req_t *request)
{
    return send_file(request, "application/javascript", app_js_start);
}

static void set_websocket_client(int socket_fd)
{
    xSemaphoreTake(websocket_client_mutex, portMAX_DELAY);
    websocket_client_fd = socket_fd;
    xSemaphoreGive(websocket_client_mutex);
}

static int get_websocket_client(void)
{
    xSemaphoreTake(websocket_client_mutex, portMAX_DELAY);
    const int socket_fd = websocket_client_fd;
    xSemaphoreGive(websocket_client_mutex);
    return socket_fd;
}

static void clear_websocket_client(int socket_fd)
{
    xSemaphoreTake(websocket_client_mutex, portMAX_DELAY);

    if (websocket_client_fd == socket_fd) {
        websocket_client_fd = -1;
    }

    xSemaphoreGive(websocket_client_mutex);
}

static esp_err_t websocket_handler(httpd_req_t *request)
{
    httpd_ws_frame_t frame = {0};

    // Første kall leser bare lengden og typen.
    esp_err_t result = httpd_ws_recv_frame(request, &frame, 0);
    if (result != ESP_OK) {
        return result;
    }

    uint8_t payload[64] = {0};

    if (frame.len >= sizeof(payload)) {
        return ESP_ERR_INVALID_SIZE;
    }

    if (frame.len > 0) {
        frame.payload = payload;

        // Andre kall leser selve innholdet.
        result = httpd_ws_recv_frame(request, &frame, frame.len);
        if (result != ESP_OK) {
            return result;
        }

        if (frame.type == HTTPD_WS_TYPE_TEXT) {
            const int socket_fd = httpd_req_to_sockfd(request);
            set_websocket_client(socket_fd);
            ESP_LOGI(TAG, "WebSocket-klient registrert: %d", socket_fd);
        }
    }

    return ESP_OK;
}

static void websocket_sender_task(void *parameter)
{
    (void)parameter;

    TickType_t last_wake_time = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(WEBSOCKET_SEND_PERIOD_MS);

    while (true) {
        xTaskDelayUntil(&last_wake_time, period);

        const int socket_fd = get_websocket_client();
        if (socket_fd < 0) {
            continue;
        }

        if (httpd_ws_get_fd_info(server, socket_fd) !=
            HTTPD_WS_CLIENT_WEBSOCKET) {
            clear_websocket_client(socket_fd);
            continue;
        }

        orientation_snapshot_t snapshot;
        esp_err_t result = imu_task_get_latest_orientation(&snapshot);
        if (result != ESP_OK) {
            continue;
        }

        char json[128];
        const int json_length = snprintf(
            json,
            sizeof(json),
            "{\"w\":%.6f,\"x\":%.6f,\"y\":%.6f,\"z\":%.6f}",
            snapshot.quaternion.w,
            snapshot.quaternion.x,
            snapshot.quaternion.y,
            snapshot.quaternion.z
        );

        if (json_length < 0 || json_length >= sizeof(json)) {
            ESP_LOGE(TAG, "Quaternion-JSON fikk ugyldig lengde");
            continue;
        }

        httpd_ws_frame_t frame = {
            .type = HTTPD_WS_TYPE_TEXT,
            .payload = (uint8_t *)json,
            .len = (size_t)json_length,
        };

        result = httpd_ws_send_data(server, socket_fd, &frame);
        if (result != ESP_OK) {
            ESP_LOGW(TAG, "WebSocket-klienten ble frakoblet");
            clear_websocket_client(socket_fd);
        }
    }
}

esp_err_t web_server_start(void)
{
    if (server != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    websocket_client_mutex = xSemaphoreCreateMutex();
    if (websocket_client_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;

    esp_err_t result = httpd_start(&server, &config);
    if (result != ESP_OK) {
        vSemaphoreDelete(websocket_client_mutex);
        websocket_client_mutex = NULL;
        return result;
    }

    const httpd_uri_t index_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = index_handler,
    };

    const httpd_uri_t style_uri = {
        .uri = "/style.css",
        .method = HTTP_GET,
        .handler = style_handler,
    };

    const httpd_uri_t websocket_uri = {
        .uri = "/ws",
        .method = HTTP_GET,
        .handler = websocket_handler,
        .is_websocket = true,
    };

    const httpd_uri_t script_uri = {
        .uri = "/app.js",
        .method = HTTP_GET,
        .handler = script_handler,
    };

    result = httpd_register_uri_handler(server, &index_uri);
    if (result == ESP_OK) {
        result = httpd_register_uri_handler(server, &style_uri);
    }
    if (result == ESP_OK) {
        result = httpd_register_uri_handler(server, &script_uri);
    }
    if (result == ESP_OK) {
        result = httpd_register_uri_handler(server, &websocket_uri);
    }

    if (result != ESP_OK) {
        httpd_stop(server);
        server = NULL;
        vSemaphoreDelete(websocket_client_mutex);
        websocket_client_mutex = NULL;
        return result;
    }

    const BaseType_t task_result = xTaskCreate(
        websocket_sender_task,
        "websocket_sender",
        4096,
        NULL,
        4,
        NULL
    );

    if (task_result != pdPASS) {
        httpd_stop(server);
        server = NULL;
        vSemaphoreDelete(websocket_client_mutex);
        websocket_client_mutex = NULL;
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Nettsiden er tilgjengelig på port 80");
    return ESP_OK;
}
