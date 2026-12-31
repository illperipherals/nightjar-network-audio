// SPDX-License-Identifier: GPL-2.0-or-later
#include "Network.h"

#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>

#include <algorithm>
#include <cstring>

#if CONFIG_NIGHTJAR_EMULATED
#include <esp_eth.h>
#endif

namespace nightjar {
namespace {

esp_netif_t *gInterface;
std::atomic<uint32_t> gAddress{0};

void gotAddress(void *, esp_event_base_t, int32_t, void *data)
{
    gAddress = static_cast<ip_event_got_ip_t *>(data)->ip_info.ip.addr;
    Network::connections.fetch_add(1);
}

#if !CONFIG_NIGHTJAR_EMULATED
esp_timer_handle_t gRetry;

void onWifi(void *, esp_event_base_t, int32_t id, void *data)
{
    if (id == WIFI_EVENT_STA_START) {
        if (Network::hasWifi())
            esp_wifi_connect();
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        gAddress = 0;
        ESP_LOGW("wifi", "not connected (reason %d), trying again", static_cast<wifi_event_sta_disconnected_t *>(data)->reason);
        esp_timer_stop(gRetry);
        esp_timer_start_once(gRetry, 2000000);
    }
}
#endif

} // namespace

bool Network::hasWifi()
{
#if CONFIG_NIGHTJAR_EMULATED
    return true;
#else
    wifi_config_t config{};
    return esp_wifi_get_config(WIFI_IF_STA, &config) == ESP_OK && config.sta.ssid[0] != 0;
#endif
}

std::string Network::address()
{
    esp_ip4_addr_t ip{gAddress.load()};
    char text[16];
    return ip.addr == 0 ? std::string{} : esp_ip4addr_ntoa(&ip, text, sizeof text);
}

int Network::signal()
{
#if CONFIG_NIGHTJAR_EMULATED
    return 0;
#else
    int rssi = 0;
    return esp_wifi_sta_get_rssi(&rssi) == ESP_OK ? rssi : 0;
#endif
}

#if CONFIG_NIGHTJAR_EMULATED

bool Network::setWifi(const std::string &, const std::string &) { return false; }

void Network::start()
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    const esp_netif_config_t config = ESP_NETIF_DEFAULT_ETH();
    gInterface = esp_netif_new(&config);
    eth_mac_config_t macConfig = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phyConfig = ETH_PHY_DEFAULT_CONFIG();
    phyConfig.autonego_timeout_ms = 100;
    const esp_eth_config_t eth = ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&macConfig), esp_eth_phy_new_dp83848(&phyConfig));
    esp_eth_handle_t handle = nullptr;
    ESP_ERROR_CHECK(esp_eth_driver_install(&eth, &handle));
    ESP_ERROR_CHECK(esp_netif_attach(gInterface, esp_eth_new_netif_glue(handle)));
    esp_netif_dhcpc_stop(gInterface);
    esp_netif_ip_info_t ip{};
    ip.ip.addr = esp_ip4addr_aton("10.77.0.2");
    ip.gw.addr = esp_ip4addr_aton("10.77.0.1");
    ip.netmask.addr = esp_ip4addr_aton("255.255.255.0");
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, gotAddress, nullptr));
    ESP_ERROR_CHECK(esp_netif_set_ip_info(gInterface, &ip));
    ESP_ERROR_CHECK(esp_eth_start(handle));
}

#else

bool Network::setWifi(const std::string &name, const std::string &password)
{
    wifi_config_t config{};
    if (name.empty() || name.size() > sizeof config.sta.ssid || password.size() > sizeof config.sta.password)
        return false;
    memcpy(config.sta.ssid, name.data(), name.size());
    memcpy(config.sta.password, password.data(), password.size());
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;   // the strongest of several access points
    config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    esp_timer_stop(gRetry);
    esp_wifi_disconnect();
    esp_err_t error = ESP_FAIL;
    for (int i = 0; i < 20 && error != ESP_OK; ++i) {   // refused while it is still trying the old one
        vTaskDelay(pdMS_TO_TICKS(100));
        error = esp_wifi_set_config(WIFI_IF_STA, &config);   // the driver keeps it in flash
    }
    if (error != ESP_OK)
        return false;
    esp_timer_stop(gRetry);
    esp_timer_start_once(gRetry, 200000);
    return true;
}

void Network::start()
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    gInterface = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(gInterface, "nightjar-s3");
    esp_timer_create_args_t retry{};
    retry.callback = [](void *) { esp_wifi_connect(); };
    ESP_ERROR_CHECK(esp_timer_create(&retry, &gRetry));
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onWifi, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, gotAddress, nullptr));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));   // asleep, it would hold audio back for 100 ms and more
}

#endif

} // namespace nightjar
