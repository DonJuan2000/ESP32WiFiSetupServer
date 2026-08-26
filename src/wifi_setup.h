#pragma once

#include <WiFi.h>
#include <AsyncTCP.h>
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include <ArduinoJson.h>

#include "mbedtls/pk.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/base64.h"
#include "mbedtls/aes.h"

#include <vector>
#include <string>

struct WifiNetwork {
    int RSSI;
    int ecnr_type;
    String SSID;
};

struct WifiSetupConfig {
    // Access Point Settings
    std::string ap_ssid = "ESP32-Wifi-Setup-Server";
    std::string ap_password = "";                      // Empty string = Open AP
    IPAddress ap_ip = IPAddress(192, 168, 4, 1);
    IPAddress ap_subnet = IPAddress(255, 255, 255, 0);

    // Cryptography (AES-128-CTR requires 16-byte keys & IVs)
    std::string aes_key = "TSroG3O9KePVPEPX";           // 16 bytes
    std::string aes_iv  = "0izZalEQWeRArh5x";           // 16 bytes
    int rsa_key_bits    = 2048;

    // Timeouts and Retries
    uint32_t boot_connect_timeout_ms = 5000;           // Timeout when booting to connect to saved WiFi
    uint32_t verification_timeout_ms = 10000;          // Timeout while testing new creds
    uint32_t reconnect_interval_ms   = 30000;          // Periodic reconnect interval in AP mode (0 to disable)
    uint32_t restart_delay_ms = 5000;                  // Delay before reboot on success

    // Storage & Filesystem
    std::string nvs_namespace = "wifi_creds";
    std::string fs_base_path  = "/wifi_server";        // Must match the path inside the data folder

    // Server
    uint16_t server_port = 80;
    bool enable_logging  = true;
};

class wifi_setup {
public:
    explicit wifi_setup(WifiSetupConfig config = {});
    ~wifi_setup();

    void begin();

private:
    WifiSetupConfig config_;

    // Server & Networking
    AsyncWebServer server_;
    AsyncEventSource networks_sse_;
    AsyncEventSource connection_status_sse_;
    DNSServer dns_server_;
    Preferences preferences_;

    // State
    std::vector<WifiNetwork> available_networks_;
    bool is_verifying_ = false;
    unsigned long connection_start_time_ = 0;

    // Cryptography
    mbedtls_pk_context pk_;
    mbedtls_entropy_context entropy_;
    mbedtls_ctr_drbg_context ctr_drbg_;
    char public_key_pem_[1000];

    // Saved credentials cache
    String saved_ssid_ = "";
    String saved_password_ = "";

    // Background reconnection tracking
    bool is_auto_reconnecting_ = false;
    unsigned long last_reconnect_attempt_time_ = 0;
    unsigned long auto_reconnect_start_time_ = 0;

private:
    void setup_crypto();
    void cleanup_crypto();
    String apply_aes(const String& input);
    void save_credentials(const String& ssid, const String& plain_text_password);
    std::pair<String, String> read_wifi_credentials();
    void run_wifi_setup_server();
    void send_networks();
    String get_networks_json();
    void log(const String& message);
};