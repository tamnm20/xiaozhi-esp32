#ifndef MY_WIFI_CONFIGURATION_AP_H
#define MY_WIFI_CONFIGURATION_AP_H

#include <string>
#include <vector>
#include <mutex>
#include <memory>
#include <functional>

#include <esp_http_server.h>
#include <esp_event.h>
#include <esp_timer.h>
#include <esp_netif.h>
#include <esp_wifi_types_generic.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>

#include <dns_server.h>

class MyWifiConfigurationAp {
public:
    static MyWifiConfigurationAp& GetInstance();

    void Start();
    void Stop();
    bool IsRunning() const { return is_running_; }

    std::string GetSsid();
    std::string GetWebServerUrl();

    void SetOnExitRequested(std::function<void()> callback) {
        on_exit_requested_ = std::move(callback);
    }

private:
    MyWifiConfigurationAp();
    ~MyWifiConfigurationAp();

    MyWifiConfigurationAp(const MyWifiConfigurationAp&) = delete;
    MyWifiConfigurationAp& operator=(const MyWifiConfigurationAp&) = delete;

    void StartAccessPoint();
    void StartWebServer();
    bool ConnectToWifi(const std::string& ssid, const std::string& password);
    void Save(const std::string& ssid, const std::string& password);

    static void WifiEventHandler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data);
    static void IpEventHandler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data);

    std::mutex mutex_;
    std::unique_ptr<DnsServer> dns_server_;
    httpd_handle_t server_ = nullptr;
    EventGroupHandle_t event_group_ = nullptr;
    esp_netif_t* ap_netif_ = nullptr;

    esp_event_handler_instance_t instance_any_id_ = nullptr;
    esp_event_handler_instance_t instance_got_ip_ = nullptr;
    esp_timer_handle_t scan_timer_ = nullptr;

    std::vector<wifi_ap_record_t> ap_records_;
    bool is_connecting_ = false;
    bool is_running_ = false;

    // Advanced configs
    std::string ota_url_;
    int8_t max_tx_power_ = 0;
    bool remember_bssid_ = false;
    bool sleep_mode_ = true;

    std::function<void()> on_exit_requested_;
};

#endif // MY_WIFI_CONFIGURATION_AP_H
