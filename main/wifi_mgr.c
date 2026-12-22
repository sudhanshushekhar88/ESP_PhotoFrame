#include "wifi_mgr.h"

#include "sdkconfig.h"
#ifndef CONFIG_ESP_WIFI_SOFTAP_SUPPORT
#define CONFIG_ESP_WIFI_SOFTAP_SUPPORT 1
#endif
#include "ui.h"
#include "storage_mgr.h"
#include "control.h"
#include "dpf_config.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_defaults.h"
#include "esp_wifi_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef CONFIG_WIFI_RMT_STATIC_RX_BUFFER_NUM
#define CONFIG_WIFI_RMT_STATIC_RX_BUFFER_NUM 10
#endif
#ifndef CONFIG_WIFI_RMT_DYNAMIC_RX_BUFFER_NUM
#define CONFIG_WIFI_RMT_DYNAMIC_RX_BUFFER_NUM 32
#endif
#ifndef CONFIG_WIFI_RMT_TX_BUFFER_TYPE
#define CONFIG_WIFI_RMT_TX_BUFFER_TYPE 1
#endif
#ifndef CONFIG_WIFI_RMT_DYNAMIC_RX_MGMT_BUF
#define CONFIG_WIFI_RMT_DYNAMIC_RX_MGMT_BUF 0
#endif
#ifndef CONFIG_WIFI_RMT_ESPNOW_MAX_ENCRYPT_NUM
#define CONFIG_WIFI_RMT_ESPNOW_MAX_ENCRYPT_NUM 7
#endif

const esp_netif_ip_info_t _g_esp_netif_soft_ap_ip = {
    .ip = { .addr = ESP_IP4TOADDR(192, 168, 4, 1) },
    .gw = { .addr = ESP_IP4TOADDR(192, 168, 4, 1) },
    .netmask = { .addr = ESP_IP4TOADDR(255, 255, 255, 0) },
};
const esp_netif_inherent_config_t _g_esp_netif_inherent_ap_config =
    ESP_NETIF_INHERENT_DEFAULT_WIFI_AP();
const esp_netif_inherent_config_t _g_esp_netif_inherent_sta_config =
    ESP_NETIF_INHERENT_DEFAULT_WIFI_STA();

static esp_err_t attach_wifi_netif(esp_netif_t *netif, wifi_interface_t interface)
{
    if (!netif) return ESP_ERR_INVALID_ARG;
    wifi_netif_driver_t driver = esp_wifi_create_if_driver(interface);
    if (!driver) return ESP_ERR_NOT_FOUND;
    return esp_netif_attach(netif, driver);
}

esp_err_t esp_netif_attach_wifi_ap(esp_netif_t *netif)
{
    return attach_wifi_netif(netif, WIFI_IF_AP);
}

esp_err_t esp_netif_attach_wifi_station(esp_netif_t *netif)
{
    return attach_wifi_netif(netif, WIFI_IF_STA);
}

esp_netif_t *esp_netif_create_default_wifi_ap(void)
{
    esp_netif_config_t config = ESP_NETIF_DEFAULT_WIFI_AP();
    esp_netif_t *netif = esp_netif_new(&config);
    if (netif && esp_netif_attach_wifi_ap(netif) != ESP_OK) {
        esp_netif_destroy(netif);
        return NULL;
    }
    return netif;
}

esp_netif_t *esp_netif_create_default_wifi_sta(void)
{
    esp_netif_config_t config = ESP_NETIF_DEFAULT_WIFI_STA();
    esp_netif_t *netif = esp_netif_new(&config);
    if (netif && esp_netif_attach_wifi_station(netif) != ESP_OK) {
        esp_netif_destroy(netif);
        return NULL;
    }
    return netif;
}

#define WIFI_SETUP_SSID_PREFIX "PhotoFrame-"
#define WIFI_SETUP_PASSWORD "PhotoFrame_2026"
#define WIFI_SETUP_PASSWORD_LENGTH (sizeof(WIFI_SETUP_PASSWORD) - 1)
#define WIFI_FORM_BODY_MAX 320
#define WIFI_UPLOAD_MAX_BYTES (64U * 1024U * 1024U)
#define WIFI_UPLOAD_CHUNK_SIZE 1024
#define WIFI_EVENT_GOT_IP BIT0
#define WIFI_EVENT_DISCONNECTED BIT1
#define WIFI_EVENT_NEW_CREDENTIALS BIT2
#define WIFI_EVENT_IGNORE_DISCONNECT BIT3
#define WIFI_CONNECT_RETRY_LIMIT 5

static const char *TAG = "wifi_mgr";
static const char *NVS_NAMESPACE = "wifi_setup";
static const char *NVS_SSID_KEY = "ssid";
static const char *NVS_PASSWORD_KEY = "password";
static const char *SETUP_PAGE =
    "<!doctype html><html><head><meta name=\"viewport\" "
    "content=\"width=device-width,initial-scale=1\"><title>PiFrame PhotoFrame</title>"
    "<style>body{font:18px sans-serif;max-width:40rem;margin:2rem auto;padding:0 1rem}"
    "input,button{box-sizing:border-box;font:inherit;width:100%;padding:.7rem;margin:.5rem 0}"
    "section{margin:2rem 0;padding:1rem;border:1px solid #bbb;border-radius:.5rem}"
    "</style></head><body><h1>Photo frame</h1>"
    "<section><h2>Upload photos</h2>"
    "<p>Choose JPG, JPEG, or PNG files. They are saved to the TF card's Photos folder.</p>"
    "<input id=\"photos\" type=\"file\" accept=\"image/jpeg,image/png\" multiple>"
    "<button id=\"upload\" type=\"button\">Upload selected photos</button><p id=\"status\"></p></section>"
    "<section><h2>Wi-Fi setup</h2>"
    "<form method=\"post\" action=\"/save\">"
    "<label>Wi-Fi network name (SSID)<input name=\"ssid\" maxlength=\"32\" required></label>"
    "<label>Wi-Fi password<input name=\"password\" type=\"password\" maxlength=\"64\"></label>"
    "<button type=\"submit\">Connect</button></form>"
    "<p>Leave the password empty for an open network. The PhotoFrame hotspot stays available "
    "for photo uploads after connecting.</p></section>"
    "<script>function makeFrameJpeg(file){return new Promise((resolve,reject)=>{"
    "const url=URL.createObjectURL(file),img=new Image();img.onerror=()=>{URL.revokeObjectURL(url);"
    "reject(new Error('Could not read '+file.name));};img.onload=()=>{const scale=Math.min("
    "1280/img.naturalWidth,800/img.naturalHeight,1),w=Math.max(1,Math.round(img.naturalWidth*scale)),"
    "h=Math.max(1,Math.round(img.naturalHeight*scale)),canvas=document.createElement('canvas');"
    "canvas.width=w;canvas.height=h;const ctx=canvas.getContext('2d');ctx.fillStyle='#000';"
    "ctx.fillRect(0,0,w,h);ctx.drawImage(img,0,0,w,h);canvas.toBlob(blob=>{URL.revokeObjectURL(url);"
    "if(blob)resolve(blob);else reject(new Error('Could not resize '+file.name));},'image/jpeg',0.88);};"
    "img.src=url;});}document.getElementById('upload').onclick=async()=>{const files="
    "document.getElementById('photos').files;const status=document.getElementById('status');"
    "if(!files.length){status.textContent='Choose at least one image.';return;}"
    "for(const file of files){status.textContent='Preparing '+file.name+'...';try{const blob=await makeFrameJpeg(file),"
    "dot=file.name.lastIndexOf('.'),name=(dot>0?file.name.slice(0,dot):file.name)+'.jpg';"
    "status.textContent='Uploading '+name+'...';const r=await fetch('/upload',{method:'POST',"
    "headers:{'X-Photo-Name':encodeURIComponent(name)},body:blob});if(!r.ok)throw new Error(await r.text());"
    "status.textContent=name+' uploaded.';"
    "}catch(e){status.textContent='Upload failed: '+e.message;return;}}"
    "status.textContent='All selected images uploaded.';};</script>"
    "</body></html>";

static EventGroupHandle_t s_wifi_events;
static httpd_handle_t s_http_server;
static SemaphoreHandle_t s_upload_mutex;
static esp_netif_t *s_ap_netif;
static esp_netif_t *s_sta_netif;
static char s_setup_ssid[33];
static char s_setup_password[WIFI_SETUP_PASSWORD_LENGTH + 1];
static char s_profile_ssid[33];
static char s_profile_password[65];
static bool s_profile_valid;
static bool s_setup_active;
static unsigned s_connect_retries;

static bool valid_photo_name(const char *name)
{
    if (!name || !name[0] || !strcmp(name, ".") || !strcmp(name, "..")) return false;
    for (const unsigned char *p = (const unsigned char *)name; *p; ++p) {
        if (!(isalnum(*p) || *p == '.' || *p == '_' || *p == '-' || *p == ' ')) {
            return false;
        }
    }
    const char *extension = strrchr(name, '.');
    return extension && (!strcasecmp(extension, ".jpg") ||
                         !strcasecmp(extension, ".jpeg") ||
                         !strcasecmp(extension, ".png"));
}

static esp_err_t ensure_netif_and_event_loop(void)
{
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;

    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    return ESP_OK;
}

static esp_err_t generate_setup_credentials(void)
{
    uint8_t mac[6];
    esp_err_t err = esp_efuse_mac_get_default(mac);
    if (err != ESP_OK) return err;

    int ssid_len = snprintf(s_setup_ssid, sizeof(s_setup_ssid),
                            WIFI_SETUP_SSID_PREFIX "%02X%02X", mac[4], mac[5]);
    if (ssid_len < 0 || (size_t)ssid_len >= sizeof(s_setup_ssid)) return ESP_FAIL;

    strlcpy(s_setup_password, WIFI_SETUP_PASSWORD, sizeof(s_setup_password));
    return ESP_OK;
}

static esp_err_t load_saved_profile(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_ERR_NVS_NOT_FOUND;
    if (err != ESP_OK) return err;

    size_t ssid_size = sizeof(s_profile_ssid);
    size_t password_size = sizeof(s_profile_password);
    err = nvs_get_str(nvs, NVS_SSID_KEY, s_profile_ssid, &ssid_size);
    if (err == ESP_OK) {
        esp_err_t password_err =
            nvs_get_str(nvs, NVS_PASSWORD_KEY, s_profile_password, &password_size);
        if (password_err != ESP_OK) err = password_err;
    }
    nvs_close(nvs);

    if (err != ESP_OK) return err;
    s_profile_valid = s_profile_ssid[0] != '\0';
    return s_profile_valid ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}

static esp_err_t save_profile(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;

    err = nvs_set_str(nvs, NVS_SSID_KEY, s_profile_ssid);
    if (err == ESP_OK) err = nvs_set_str(nvs, NVS_PASSWORD_KEY, s_profile_password);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    return err;
}

static bool valid_password(const char *password)
{
    size_t len = strlen(password);
    if (len == 0) return true;
    if (len < 8 || len > 64) return false;
    if (len == 64) {
        for (size_t i = 0; i < len; ++i) {
            if (!isxdigit((unsigned char)password[i])) return false;
        }
    }
    return true;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool decode_form_value(const char *input, size_t input_len,
                              char *output, size_t output_size)
{
    size_t out_len = 0;
    for (size_t i = 0; i < input_len; ++i) {
        unsigned char value = (unsigned char)input[i];
        if (value == '+') {
            value = ' ';
        } else if (value == '%') {
            if (i + 2 >= input_len) return false;
            int high = hex_value(input[i + 1]);
            int low = hex_value(input[i + 2]);
            if (high < 0 || low < 0) return false;
            value = (unsigned char)((high << 4) | low);
            i += 2;
        }
        if (value == '\0' || value < 0x20 || value == 0x7f ||
            out_len + 1 >= output_size) return false;
        output[out_len++] = (char)value;
    }
    output[out_len] = '\0';
    return true;
}

static bool parse_form_field(const char *body, const char *key,
                             char *output, size_t output_size)
{
    const char *cursor = body;
    const char *end = body + strlen(body);
    size_t key_len = strlen(key);

    while (cursor < end) {
        const char *field_end = memchr(cursor, '&', (size_t)(end - cursor));
        if (!field_end) field_end = end;
        const char *equals = memchr(cursor, '=', (size_t)(field_end - cursor));
        if (equals && (size_t)(equals - cursor) == key_len &&
            memcmp(cursor, key, key_len) == 0) {
            return decode_form_value(equals + 1, (size_t)(field_end - equals - 1),
                                     output, output_size);
        }
        cursor = field_end + 1;
    }
    return false;
}

static esp_err_t setup_page_handler(httpd_req_t *request)
{
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    return httpd_resp_send(request, SETUP_PAGE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t send_http_error(httpd_req_t *request, const char *status,
                                 const char *message)
{
    esp_err_t err = httpd_resp_set_status(request, status);
    if (err != ESP_OK) return err;
    httpd_resp_set_type(request, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(request, message);
}

static esp_err_t save_credentials_handler(httpd_req_t *request)
{
    if (request->content_len == 0 || request->content_len > WIFI_FORM_BODY_MAX) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid form size");
        return ESP_FAIL;
    }

    char body[WIFI_FORM_BODY_MAX + 1];
    size_t received = 0;
    while (received < request->content_len) {
        int count = httpd_req_recv(request, body + received,
                                   request->content_len - received);
        if (count <= 0) {
            httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Could not read form");
            return ESP_FAIL;
        }
        received += (size_t)count;
    }
    body[received] = '\0';
    for (size_t i = 0; i < received; ++i) {
        unsigned char value = (unsigned char)body[i];
        if (value < 0x20 || value == 0x7f) {
            httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid form data");
            return ESP_FAIL;
        }
    }

    char ssid[33] = {0};
    char password[65] = {0};
    if (!parse_form_field(body, "ssid", ssid, sizeof(ssid)) ||
        !parse_form_field(body, "password", password, sizeof(password)) ||
        ssid[0] == '\0' || strlen(ssid) > 32 || !valid_password(password)) {
        memset(password, 0, sizeof(password));
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST,
                            "Enter a network name and a valid password");
        return ESP_FAIL;
    }

    memset(s_profile_ssid, 0, sizeof(s_profile_ssid));
    memset(s_profile_password, 0, sizeof(s_profile_password));
    memcpy(s_profile_ssid, ssid, strlen(ssid));
    memcpy(s_profile_password, password, strlen(password));
    s_profile_valid = true;
    s_connect_retries = 0;
    memset(password, 0, sizeof(password));
    xEventGroupSetBits(s_wifi_events, WIFI_EVENT_NEW_CREDENTIALS);

    httpd_resp_set_type(request, "text/html; charset=utf-8");
    return httpd_resp_sendstr(request,
        "<!doctype html><html><body><h1>Connecting</h1>"
        "<p>Check the photo frame display for connection status.</p></body></html>");
}

static esp_err_t upload_photo_handler(httpd_req_t *request)
{
    if (request->content_len == 0 || request->content_len > WIFI_UPLOAD_MAX_BYTES) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Invalid image size");
        return ESP_FAIL;
    }

    size_t header_len = httpd_req_get_hdr_value_len(request, "X-Photo-Name");
    if (header_len == 0 || header_len >= 192) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Missing or invalid filename");
        return ESP_FAIL;
    }
    char encoded_name[192];
    char filename[128];
    if (httpd_req_get_hdr_value_str(request, "X-Photo-Name",
                                    encoded_name, sizeof(encoded_name)) != ESP_OK ||
        !decode_form_value(encoded_name, strlen(encoded_name), filename, sizeof(filename)) ||
        !valid_photo_name(filename)) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Unsupported filename or image type");
        return ESP_FAIL;
    }

    char root[DPF_MAX_PATH];
    if (!storage_mgr_upload_root(root, sizeof(root))) {
        return send_http_error(request, "503 Service Unavailable",
                               "No mounted TF card");
    }

    if (xSemaphoreTake(s_upload_mutex, portMAX_DELAY) != pdTRUE) {
        httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Upload service unavailable");
        return ESP_FAIL;
    }

    char destination[DPF_MAX_PATH];
    char temporary[DPF_MAX_PATH];
    int dest_len = snprintf(destination, sizeof(destination), "%s/%s", root, filename);
    int temp_len = snprintf(temporary, sizeof(temporary), "%s/.%s.part", root, filename);
    struct stat existing;
    if (dest_len < 0 || (size_t)dest_len >= sizeof(destination) ||
        temp_len < 0 || (size_t)temp_len >= sizeof(temporary)) {
        xSemaphoreGive(s_upload_mutex);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Filename is too long");
        return ESP_FAIL;
    }
    if (stat(destination, &existing) == 0) {
        xSemaphoreGive(s_upload_mutex);
        return send_http_error(request, "409 Conflict",
                               "That filename already exists");
    }

    FILE *file = fopen(temporary, "wb");
    if (!file) {
        xSemaphoreGive(s_upload_mutex);
        httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not create image file");
        return ESP_FAIL;
    }

    char buffer[WIFI_UPLOAD_CHUNK_SIZE];
    size_t received = 0;
    bool write_ok = true;
    while (received < request->content_len) {
        size_t remaining = request->content_len - received;
        size_t chunk_size = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        int count = httpd_req_recv(request, buffer, chunk_size);
        if (count <= 0 || fwrite(buffer, 1, (size_t)count, file) != (size_t)count) {
            write_ok = false;
            break;
        }
        received += (size_t)count;
    }

    if (fclose(file) != 0) write_ok = false;
    if (!write_ok || received != request->content_len || rename(temporary, destination) != 0) {
        remove(temporary);
        xSemaphoreGive(s_upload_mutex);
        httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Image upload did not complete");
        return ESP_FAIL;
    }

    xSemaphoreGive(s_upload_mutex);
    ESP_LOGI(TAG, "Saved uploaded photo %s (%u bytes)", destination,
             (unsigned)received);
    control_storage_changed();
    httpd_resp_set_type(request, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(request, "Image saved");
}

static esp_err_t start_setup_server(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 5;
    config.stack_size = 6144;
    config.recv_wait_timeout = 60;
    esp_err_t err = httpd_start(&s_http_server, &config);
    if (err != ESP_OK) return err;

    const httpd_uri_t root = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = setup_page_handler,
        .user_ctx = NULL,
    };
    const httpd_uri_t save = {
        .uri = "/save",
        .method = HTTP_POST,
        .handler = save_credentials_handler,
        .user_ctx = NULL,
    };
    const httpd_uri_t upload = {
        .uri = "/upload",
        .method = HTTP_POST,
        .handler = upload_photo_handler,
        .user_ctx = NULL,
    };
    err = httpd_register_uri_handler(s_http_server, &root);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_http_server, &save);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_http_server, &upload);
    if (err != ESP_OK) {
        httpd_stop(s_http_server);
        s_http_server = NULL;
    }
    return err;
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_data;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupSetBits(s_wifi_events, WIFI_EVENT_DISCONNECTED);
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(s_wifi_events, WIFI_EVENT_GOT_IP);
    }
}

static esp_err_t connect_to_profile(void)
{
    wifi_config_t station_config = {0};
    size_t ssid_len = strlen(s_profile_ssid);
    size_t password_len = strlen(s_profile_password);
    if (ssid_len == 0 || ssid_len > sizeof(station_config.sta.ssid) ||
        password_len > sizeof(station_config.sta.password)) {
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(station_config.sta.ssid, s_profile_ssid, ssid_len);
    memcpy(station_config.sta.password, s_profile_password, password_len);
    station_config.sta.threshold.authmode = WIFI_AUTH_OPEN;
    station_config.sta.pmf_cfg.capable = true;
    station_config.sta.pmf_cfg.required = false;

    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &station_config);
    if (err == ESP_OK) err = esp_wifi_connect();
    return err;
}

static void wifi_manager_task(void *arg)
{
    (void)arg;
    const EventBits_t wait_mask = WIFI_EVENT_GOT_IP | WIFI_EVENT_DISCONNECTED |
                                  WIFI_EVENT_NEW_CREDENTIALS;
    while (true) {
        EventBits_t bits = xEventGroupWaitBits(s_wifi_events, wait_mask,
                                               pdTRUE, pdFALSE, portMAX_DELAY);
        if (bits & WIFI_EVENT_NEW_CREDENTIALS) {
            s_connect_retries = 0;
            ui_set_wifi_setup_status("Connecting to your Wi-Fi network...");
            xEventGroupClearBits(s_wifi_events, WIFI_EVENT_DISCONNECTED);
            xEventGroupSetBits(s_wifi_events, WIFI_EVENT_IGNORE_DISCONNECT);
            esp_err_t err = esp_wifi_disconnect();
            if (err != ESP_OK) {
                xEventGroupClearBits(s_wifi_events, WIFI_EVENT_IGNORE_DISCONNECT);
            }
            err = connect_to_profile();
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "Could not start Wi-Fi connection: %s", esp_err_to_name(err));
                ui_set_wifi_setup_status("Could not start connection. Please try again.");
            }
            bits &= ~WIFI_EVENT_DISCONNECTED;
        }

        if (bits & WIFI_EVENT_GOT_IP) {
            esp_err_t err = save_profile();
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "Could not save Wi-Fi credentials: %s", esp_err_to_name(err));
                ui_set_wifi_setup_status("Connected, but credentials could not be saved.");
                continue;
            }
            s_connect_retries = 0;
            s_setup_active = false;
            err = esp_wifi_set_mode(WIFI_MODE_APSTA);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "Could not keep photo portal hotspot active: %s",
                         esp_err_to_name(err));
                ui_set_wifi_setup_status("Connected, but photo hotspot could not be kept active.");
                continue;
            }
            ESP_LOGI(TAG, "Connected to Wi-Fi network '%s'", s_profile_ssid);
            ui_show_upload_portal(s_setup_ssid, s_setup_password);
            memset(s_profile_password, 0, sizeof(s_profile_password));
        }

        if (bits & WIFI_EVENT_DISCONNECTED) {
            EventBits_t current = xEventGroupGetBits(s_wifi_events);
            if (current & WIFI_EVENT_IGNORE_DISCONNECT) {
                xEventGroupClearBits(s_wifi_events, WIFI_EVENT_IGNORE_DISCONNECT);
                continue;
            }
            if (!s_profile_valid) continue;

            if (s_connect_retries < WIFI_CONNECT_RETRY_LIMIT) {
                ++s_connect_retries;
                esp_err_t err = esp_wifi_connect();
                if (err != ESP_OK) {
                    ESP_LOGW(TAG, "Wi-Fi retry %u failed to start: %s",
                             s_connect_retries, esp_err_to_name(err));
                }
            } else if (s_setup_active) {
                ESP_LOGW(TAG, "Wi-Fi connection attempts exhausted; setup hotspot remains active");
                s_profile_valid = false;
                memset(s_profile_password, 0, sizeof(s_profile_password));
                ui_set_wifi_setup_status("Connection failed. Re-enter your Wi-Fi details.");
            } else {
                ui_set_wifi_status("Wi-Fi disconnected; reconnecting...");
                s_connect_retries = 0;
                esp_err_t err = esp_wifi_connect();
                if (err != ESP_OK) {
                    ESP_LOGW(TAG, "Wi-Fi reconnect failed to start: %s", esp_err_to_name(err));
                }
            }
        }
    }
}

esp_err_t wifi_mgr_start(void)
{
    esp_err_t err = ensure_netif_and_event_loop();
    if (err != ESP_OK) return err;

    s_wifi_events = xEventGroupCreate();
    if (!s_wifi_events) return ESP_ERR_NO_MEM;
    s_upload_mutex = xSemaphoreCreateMutex();
    if (!s_upload_mutex) return ESP_ERR_NO_MEM;

    s_ap_netif = esp_netif_create_default_wifi_ap();
    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (!s_ap_netif || !s_sta_netif) return ESP_ERR_NO_MEM;

    wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&wifi_init_config);
    if (err != ESP_OK) return err;

    err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                     wifi_event_handler, NULL);
    if (err == ESP_OK) {
        err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                         wifi_event_handler, NULL);
    }
    if (err != ESP_OK) return err;

    err = generate_setup_credentials();
    if (err != ESP_OK) return err;

    wifi_config_t ap_config = {0};
    size_t ap_ssid_len = strlen(s_setup_ssid);
    memcpy(ap_config.ap.ssid, s_setup_ssid, ap_ssid_len);
    ap_config.ap.ssid_len = ap_ssid_len;
    memcpy(ap_config.ap.password, s_setup_password, strlen(s_setup_password));
    ap_config.ap.channel = 1;
    ap_config.ap.max_connection = 4;
    ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap_config.ap.pmf_cfg.required = false;

    err = load_saved_profile();
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGI(TAG, "No saved Wi-Fi network; setup hotspot will be available");
        err = ESP_OK;
    } else if (err != ESP_OK) {
        ESP_LOGW(TAG, "Could not load saved Wi-Fi credentials: %s", esp_err_to_name(err));
        memset(s_profile_ssid, 0, sizeof(s_profile_ssid));
        memset(s_profile_password, 0, sizeof(s_profile_password));
        s_profile_valid = false;
        err = ESP_OK;
    }

    err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap_config);
    if (err == ESP_OK) err = esp_wifi_start();
    if (err != ESP_OK) return err;

    err = start_setup_server();
    if (err != ESP_OK) return err;
    s_setup_active = true;
    err = xTaskCreate(wifi_manager_task, "wifi_manager", 4096, NULL, 5, NULL) == pdPASS
              ? ESP_OK
              : ESP_ERR_NO_MEM;
    if (err != ESP_OK) return err;

    ui_show_wifi_setup(s_setup_ssid, s_setup_password);
    ESP_LOGI(TAG, "Setup hotspot '%s' is ready at http://192.168.4.1", s_setup_ssid);
    if (s_profile_valid) {
        xEventGroupSetBits(s_wifi_events, WIFI_EVENT_NEW_CREDENTIALS);
    }
    return ESP_OK;
}
