#include "my_wifi_configuration_ap.h"
#include "wifi_config_html.h"
#include "custom_background.h"
#include "my_music_player.h"
#include <settings.h>

#include <cstdio>
#include <cstring>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <lwip/ip_addr.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <cJSON.h>
#include <ssid_manager.h>

#define TAG "MyWifiConfigAp"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

MyWifiConfigurationAp& MyWifiConfigurationAp::GetInstance() {
    static MyWifiConfigurationAp instance;
    return instance;
}

MyWifiConfigurationAp::MyWifiConfigurationAp() {
    event_group_ = xEventGroupCreate();
}

MyWifiConfigurationAp::~MyWifiConfigurationAp() {
    Stop();
    if (event_group_) {
        vEventGroupDelete(event_group_);
        event_group_ = nullptr;
    }
}

std::string MyWifiConfigurationAp::GetSsid() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    char ssid[32];
    snprintf(ssid, sizeof(ssid), "Xiaozhi-%02X%02X", mac[4], mac[5]);
    return std::string(ssid);
}

std::string MyWifiConfigurationAp::GetWebServerUrl() {
    return "http://192.168.4.1";
}

void MyWifiConfigurationAp::Start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (is_running_) return;

    ESP_LOGI(TAG, "Starting MyWifiConfigurationAp...");

    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        &MyWifiConfigurationAp::WifiEventHandler, this, &instance_any_id_));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        &MyWifiConfigurationAp::IpEventHandler, this, &instance_got_ip_));

    StartAccessPoint();
    StartWebServer();

    // Start scanning
    esp_wifi_scan_start(nullptr, false);

    esp_timer_create_args_t timer_args = {
        .callback = [](void* arg) {
            auto* self = static_cast<MyWifiConfigurationAp*>(arg);
            if (!self->is_connecting_) {
                esp_wifi_scan_start(nullptr, false);
            }
        },
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "my_wifi_scan_timer",
        .skip_unhandled_events = false
    };
    esp_timer_create(&timer_args, &scan_timer_);

    is_running_ = true;
    ESP_LOGI(TAG, "MyWifiConfigurationAp started successfully");
}

void MyWifiConfigurationAp::StartAccessPoint() {
    ap_netif_ = esp_netif_create_default_wifi_ap();

    esp_netif_ip_info_t ip_info;
    IP4_ADDR(&ip_info.ip, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.gw, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
    esp_netif_dhcps_stop(ap_netif_);
    esp_netif_set_ip_info(ap_netif_, &ip_info);
    esp_netif_dhcps_start(ap_netif_);

    dns_server_ = std::make_unique<DnsServer>();
    dns_server_->Start(ip_info.gw);

    std::string ssid = GetSsid();
    wifi_config_t wifi_config = {};
    strlcpy((char*)wifi_config.ap.ssid, ssid.c_str(), sizeof(wifi_config.ap.ssid));
    wifi_config.ap.ssid_len = ssid.length();
    wifi_config.ap.max_connection = 4;
    wifi_config.ap.authmode = WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_start());

#ifdef CONFIG_SOC_WIFI_SUPPORT_5G
    ESP_ERROR_CHECK(esp_wifi_set_band_mode(WIFI_BAND_MODE_AUTO));
#else
    ESP_ERROR_CHECK(esp_wifi_set_band_mode(WIFI_BAND_MODE_2G_ONLY));
#endif

    ESP_LOGI(TAG, "Access Point started: SSID=%s", ssid.c_str());

    // Load advanced configs from NVS
    nvs_handle_t nvs;
    if (nvs_open("wifi", NVS_READONLY, &nvs) == ESP_OK) {
        char ota_buf[256] = {0};
        size_t ota_len = sizeof(ota_buf);
        if (nvs_get_str(nvs, "ota_url", ota_buf, &ota_len) == ESP_OK) {
            ota_url_ = ota_buf;
        }
        nvs_get_i8(nvs, "max_tx_power", &max_tx_power_);
        uint8_t rem = 0, slp = 1;
        if (nvs_get_u8(nvs, "remember_bssid", &rem) == ESP_OK) remember_bssid_ = (rem != 0);
        if (nvs_get_u8(nvs, "sleep_mode", &slp) == ESP_OK) sleep_mode_ = (slp != 0);
        nvs_close(nvs);
    }
}

void MyWifiConfigurationAp::StartWebServer() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 32;
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.recv_wait_timeout = 15;
    config.send_wait_timeout = 15;
    ESP_ERROR_CHECK(httpd_start(&server_, &config));

    // 1. GET / - Index HTML
    httpd_uri_t index_html = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            httpd_resp_set_type(req, "text/html; charset=utf-8");
            httpd_resp_set_hdr(req, "Connection", "close");
            httpd_resp_send(req, kConfigHtml, strlen(kConfigHtml));
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server_, &index_html);

    // 2. GET /scan
    httpd_uri_t scan_uri = {
        .uri = "/scan",
        .method = HTTP_GET,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            auto* self = static_cast<MyWifiConfigurationAp*>(req->user_ctx);
            std::lock_guard<std::mutex> lock(self->mutex_);

            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            httpd_resp_sendstr_chunk(req, "{\"support_5g\":false,\"aps\":[");
            for (size_t i = 0; i < self->ap_records_.size(); i++) {
                char buf[128];
                snprintf(buf, sizeof(buf), "{\"ssid\":\"%s\",\"rssi\":%d,\"authmode\":%d}",
                         (char*)self->ap_records_[i].ssid, self->ap_records_[i].rssi, self->ap_records_[i].authmode);
                httpd_resp_sendstr_chunk(req, buf);
                if (i < self->ap_records_.size() - 1) {
                    httpd_resp_sendstr_chunk(req, ",");
                }
            }
            httpd_resp_sendstr_chunk(req, "]}");
            httpd_resp_sendstr_chunk(req, nullptr);
            return ESP_OK;
        },
        .user_ctx = this
    };
    httpd_register_uri_handler(server_, &scan_uri);

    // 3. POST /submit
    httpd_uri_t submit_uri = {
        .uri = "/submit",
        .method = HTTP_POST,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            auto* self = static_cast<MyWifiConfigurationAp*>(req->user_ctx);
            size_t len = req->content_len;
            if (len > 1024) {
                httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Payload too large");
                return ESP_FAIL;
            }
            char buf[1025];
            int ret = httpd_req_recv(req, buf, len);
            if (ret <= 0) {
                httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Recv failed");
                return ESP_FAIL;
            }
            buf[ret] = '\0';

            cJSON* json = cJSON_Parse(buf);
            if (!json) {
                httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
                return ESP_FAIL;
            }

            cJSON* ssid_item = cJSON_GetObjectItem(json, "ssid");
            cJSON* pwd_item = cJSON_GetObjectItem(json, "password");
            if (!cJSON_IsString(ssid_item) || !ssid_item->valuestring || strlen(ssid_item->valuestring) == 0) {
                cJSON_Delete(json);
                httpd_resp_send(req, "{\"success\":false,\"error\":\"Invalid SSID\"}", HTTPD_RESP_USE_STRLEN);
                return ESP_OK;
            }

            std::string ssid = ssid_item->valuestring;
            std::string pwd = (cJSON_IsString(pwd_item) && pwd_item->valuestring) ? pwd_item->valuestring : "";
            cJSON_Delete(json);

            if (!self->ConnectToWifi(ssid, pwd)) {
                httpd_resp_send(req, "{\"success\":false,\"error\":\"Failed to connect to Wi-Fi\"}", HTTPD_RESP_USE_STRLEN);
                return ESP_OK;
            }

            self->Save(ssid, pwd);
            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            httpd_resp_send(req, "{\"success\":true}", HTTPD_RESP_USE_STRLEN);

            // Schedule exit config mode
            xTaskCreate([](void* ctx) {
                vTaskDelay(pdMS_TO_TICKS(1000));
                auto* s = static_cast<MyWifiConfigurationAp*>(ctx);
                s->Stop();
                if (s->on_exit_requested_) {
                    s->on_exit_requested_();
                }
                vTaskDelete(NULL);
            }, "cfg_exit", 4096, self, 5, NULL);

            return ESP_OK;
        },
        .user_ctx = this
    };
    httpd_register_uri_handler(server_, &submit_uri);

    // 4. GET /saved/list
    httpd_uri_t saved_list_uri = {
        .uri = "/saved/list",
        .method = HTTP_GET,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            auto list = SsidManager::GetInstance().GetSsidList();
            std::string json_str = "[";
            for (const auto& item : list) {
                json_str += "\"" + item.ssid + "\",";
            }
            if (json_str.length() > 1) json_str.pop_back();
            json_str += "]";
            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            httpd_resp_send(req, json_str.c_str(), HTTPD_RESP_USE_STRLEN);
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server_, &saved_list_uri);

    // 5. GET /saved/delete
    httpd_uri_t saved_del_uri = {
        .uri = "/saved/delete",
        .method = HTTP_GET,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            std::string uri = req->uri;
            auto pos = uri.find("?index=");
            if (pos != std::string::npos) {
                int idx = -1;
                sscanf(&req->uri[pos + 7], "%d", &idx);
                if (idx >= 0) SsidManager::GetInstance().RemoveSsid(idx);
            }
            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            httpd_resp_send(req, "{\"success\":true}", HTTPD_RESP_USE_STRLEN);
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server_, &saved_del_uri);

    // 6. POST /exit
    httpd_uri_t exit_uri = {
        .uri = "/exit",
        .method = HTTP_POST,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            auto* self = static_cast<MyWifiConfigurationAp*>(req->user_ctx);
            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            httpd_resp_send(req, "{\"success\":true}", HTTPD_RESP_USE_STRLEN);

            xTaskCreate([](void* ctx) {
                vTaskDelay(pdMS_TO_TICKS(500));
                auto* s = static_cast<MyWifiConfigurationAp*>(ctx);
                s->Stop();
                if (s->on_exit_requested_) {
                    s->on_exit_requested_();
                }
                vTaskDelete(NULL);
            }, "exit_t", 4096, self, 5, NULL);
            return ESP_OK;
        },
        .user_ctx = this
    };
    httpd_register_uri_handler(server_, &exit_uri);

    // 7. GET /music/server
    httpd_uri_t get_music_server_uri = {
        .uri = "/music/server",
        .method = HTTP_GET,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            Settings settings("music", true);
            std::string url = settings.GetString("server_url", DEFAULT_MUSIC_SERVER_URL);
            std::string online_url =
                settings.GetString("online_url", DEFAULT_ONLINE_MUSIC_SERVER_URL);

            cJSON* root = cJSON_CreateObject();
            cJSON_AddStringToObject(root, "url", url.c_str());
            cJSON_AddStringToObject(root, "online_url", online_url.c_str());
            char* json_str = cJSON_PrintUnformatted(root);
            cJSON_Delete(root);

            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            if (json_str) {
                httpd_resp_send(req, json_str, HTTPD_RESP_USE_STRLEN);
                cJSON_free(json_str);
            } else {
                httpd_resp_send(req, "{\"url\":\"\",\"online_url\":\"\"}", HTTPD_RESP_USE_STRLEN);
            }
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server_, &get_music_server_uri);

    // 8. POST /music/server
    httpd_uri_t set_music_server_uri = {
        .uri = "/music/server",
        .method = HTTP_POST,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            size_t len = req->content_len;
            if (len > 1024) {
                httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Payload too large");
                return ESP_FAIL;
            }
            char buf[1025];
            int ret = httpd_req_recv(req, buf, len);
            if (ret <= 0) {
                httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Recv failed");
                return ESP_FAIL;
            }
            buf[ret] = '\0';
            cJSON* json = cJSON_Parse(buf);
            if (json) {
                Settings settings("music", true);
                auto trim_url = [](std::string val) {
                    while (!val.empty() && (val.back() == '/' || val.back() == ' ')) {
                        val.pop_back();
                    }
                    return val;
                };

                cJSON* item = cJSON_GetObjectItem(json, "url");
                if (cJSON_IsString(item) && item->valuestring) {
                    std::string url = trim_url(item->valuestring);
                    settings.SetString("server_url", url);
                    ESP_LOGI(TAG, "Saved local music server URL: %s", url.c_str());
                }

                cJSON* online_item = cJSON_GetObjectItem(json, "online_url");
                if (cJSON_IsString(online_item) && online_item->valuestring) {
                    std::string online_url = trim_url(online_item->valuestring);
                    settings.SetString("online_url", online_url);
                    ESP_LOGI(TAG, "Saved online music server URL: %s", online_url.c_str());
                }
                cJSON_Delete(json);
            }
            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            httpd_resp_send(req, "{\"success\":true}", HTTPD_RESP_USE_STRLEN);
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server_, &set_music_server_uri);

    // 7. Captive portal detection redirects
    const char* captive_urls[] = {
        "/hotspot-detect.html", "/generate_204*", "/mobile/status.php",
        "/check_network_status.txt", "/ncsi.txt", "/fwlink/",
        "/connectivity-check.html", "/success.txt", "/portal.html",
        "/library/test/success.html"
    };
    for (const auto* url : captive_urls) {
        httpd_uri_t redir = {
            .uri = url,
            .method = HTTP_GET,
            .handler = [](httpd_req_t* req) -> esp_err_t {
                httpd_resp_set_type(req, "text/html");
                httpd_resp_set_status(req, "302 Found");
                httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
                httpd_resp_set_hdr(req, "Connection", "close");
                httpd_resp_send(req, NULL, 0);
                return ESP_OK;
            },
            .user_ctx = nullptr
        };
        httpd_register_uri_handler(server_, &redir);
    }

    // 8. Register custom background endpoints!
    CustomBackground::GetInstance().RegisterHttpRoutes(server_);

    ESP_LOGI(TAG, "Web server started on port 80");
}

bool MyWifiConfigurationAp::ConnectToWifi(const std::string& ssid, const std::string& password) {
    if (ssid.empty()) return false;
    is_connecting_ = true;

    constexpr int kMaxAttempts = 2;
    bool connected = false;

    for (int attempt = 1; attempt <= kMaxAttempts && !connected; ++attempt) {
        if (attempt > 1) {
            vTaskDelay(pdMS_TO_TICKS(2000));
        }

        xEventGroupClearBits(event_group_, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);
        esp_wifi_scan_stop();

        wifi_config_t wifi_config = {};
        strlcpy((char*)wifi_config.sta.ssid, ssid.c_str(), 32);
        strlcpy((char*)wifi_config.sta.password, password.c_str(), 64);
        wifi_config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        wifi_config.sta.failure_retry_cnt = 1;

        esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
        auto ret = esp_wifi_connect();
        if (ret != ESP_OK) {
            continue;
        }

        EventBits_t bits = xEventGroupWaitBits(
            event_group_,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            pdMS_TO_TICKS(10000)
        );

        if (bits & WIFI_CONNECTED_BIT) {
            connected = true;
        } else {
            esp_wifi_disconnect();
        }
    }

    is_connecting_ = false;

    if (connected) {
        ESP_LOGI(TAG, "Connected to WiFi %s successfully", ssid.c_str());
        esp_wifi_disconnect();
        return true;
    }
    return false;
}

void MyWifiConfigurationAp::Save(const std::string& ssid, const std::string& password) {
    SsidManager::GetInstance().AddSsid(ssid, password);
}

void MyWifiConfigurationAp::WifiEventHandler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) {
    auto* self = static_cast<MyWifiConfigurationAp*>(arg);
    if (event_id == WIFI_EVENT_STA_CONNECTED) {
        xEventGroupSetBits(self->event_group_, WIFI_CONNECTED_BIT);
    } else if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupSetBits(self->event_group_, WIFI_FAIL_BIT);
    } else if (event_id == WIFI_EVENT_SCAN_DONE) {
        std::lock_guard<std::mutex> lock(self->mutex_);
        uint16_t ap_num = 0;
        esp_wifi_scan_get_ap_num(&ap_num);
        self->ap_records_.resize(ap_num);
        esp_wifi_scan_get_ap_records(&ap_num, self->ap_records_.data());
        esp_timer_start_once(self->scan_timer_, 10 * 1000000);
    }
}

void MyWifiConfigurationAp::IpEventHandler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) {
    auto* self = static_cast<MyWifiConfigurationAp*>(arg);
    if (event_id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(self->event_group_, WIFI_CONNECTED_BIT);
    }
}

void MyWifiConfigurationAp::Stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!is_running_) return;

    ESP_LOGI(TAG, "Stopping MyWifiConfigurationAp...");

    if (scan_timer_) {
        esp_timer_stop(scan_timer_);
        esp_timer_delete(scan_timer_);
        scan_timer_ = nullptr;
    }

    if (server_) {
        httpd_stop(server_);
        server_ = nullptr;
    }

    if (dns_server_) {
        dns_server_->Stop();
        dns_server_.reset();
    }

    if (instance_any_id_) {
        esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, instance_any_id_);
        instance_any_id_ = nullptr;
    }
    if (instance_got_ip_) {
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, instance_got_ip_);
        instance_got_ip_ = nullptr;
    }

    esp_wifi_stop();

    if (ap_netif_) {
        esp_netif_destroy_default_wifi(ap_netif_);
        ap_netif_ = nullptr;
    }

    is_running_ = false;
    ESP_LOGI(TAG, "MyWifiConfigurationAp stopped");
}
