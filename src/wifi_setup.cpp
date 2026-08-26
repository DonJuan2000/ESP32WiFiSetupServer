#include "wifi_setup.h"

wifi_setup::wifi_setup(WifiSetupConfig config)
    : config_(std::move(config)),
      server_(config_.server_port),
      networks_sse_("/networks"),
      connection_status_sse_("/connection_status") 
{
    // NVS namespace length check
    if (config_.nvs_namespace.length() > 15) {
        log("[WIFI_SETUP] ERROR: nvs_namespace is longer than 15 characters! Truncating to 15.");
        config_.nvs_namespace = config_.nvs_namespace.substr(0, 15);
    }

    // Validate AES key and IV lengths (AES-128 requires 16 bytes)
    if (config_.aes_key.length() != 16) {
        log("[WIFI_SETUP] Warning: aes_key should be 16 bytes for AES-128!");
    }
    if (config_.aes_iv.length() != 16) {
        log("[WIFI_SETUP] Warning: aes_iv should be 16 bytes!");
    }
}

wifi_setup::~wifi_setup() {
    cleanup_crypto();
}

void wifi_setup::log(const String& message) {
    if (config_.enable_logging) {
        Serial.println(message);
    }
}

void wifi_setup::setup_crypto() {
    log("Generating RSA keypair... (This takes 1-2 seconds)");
    mbedtls_entropy_init(&entropy_);
    mbedtls_ctr_drbg_init(&ctr_drbg_);
    mbedtls_pk_init(&pk_);
    // Seed the RNG
    mbedtls_ctr_drbg_seed(&ctr_drbg_, mbedtls_entropy_func, &entropy_, NULL, 0);
    // Setup RSA context
    mbedtls_pk_setup(&pk_, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA));
    // Generate Key
    mbedtls_rsa_gen_key(mbedtls_pk_rsa(pk_), mbedtls_ctr_drbg_random, &ctr_drbg_, config_.rsa_key_bits, 65537);
    // Export Public Key to PEM
    mbedtls_pk_write_pubkey_pem(&pk_, (unsigned char*)public_key_pem_, sizeof(public_key_pem_));
    log("Key generation complete!");
}

void wifi_setup::cleanup_crypto() {
    mbedtls_pk_free(&pk_);
    mbedtls_ctr_drbg_free(&ctr_drbg_);
    mbedtls_entropy_free(&entropy_);
}

String wifi_setup::apply_aes(const String& input) {
    mbedtls_aes_context aes;
    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_enc(&aes, (const unsigned char*)config_.aes_key.c_str(), 128);

    unsigned char iv_copy[16];
    memcpy(iv_copy, config_.aes_iv.c_str(), 16);

    size_t nc_off = 0;
    unsigned char stream_block[16] = {0};
    unsigned char output[128] = {0};

    // Apply AES-128-CTR
    mbedtls_aes_crypt_ctr(
        &aes,
        input.length(),
        &nc_off,
        iv_copy,
        stream_block,
        (const unsigned char*)input.c_str(),
        output
    );
    mbedtls_aes_free(&aes);
    return String((char*)output, input.length());
}

void wifi_setup::save_credentials(const String& ssid, const String& plainTextPassword) {
    preferences_.begin(config_.nvs_namespace.c_str(), false);
    String encryptedPassword = apply_aes(plainTextPassword);

    preferences_.putString("ssid", ssid);
    preferences_.putBytes("pass_aes", encryptedPassword.c_str(), encryptedPassword.length());
    preferences_.end();
    log("Credentials safely encrypted and stored!");
}

std::pair<String, String> wifi_setup::read_wifi_credentials() {
    preferences_.begin(config_.nvs_namespace.c_str(), true);
    String ssid = preferences_.getString("ssid", "");
    size_t passLen = preferences_.getBytesLength("pass_aes");

    if (ssid == "" || passLen == 0) {
        log("No saved credentials found.");
        preferences_.end();
        return std::make_pair("", "");
    }

    uint8_t buffer[128] = {0};
    preferences_.getBytes("pass_aes", buffer, passLen);
    preferences_.end();

    String encryptedPassword = String((char*)buffer, passLen);
    String decryptedPassword = apply_aes(encryptedPassword);

    return std::make_pair(ssid, decryptedPassword);
}

String wifi_setup::get_networks_json() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();

    for (const auto& net : available_networks_) {
        JsonObject obj = arr.add<JsonObject>();
        obj["SSID"]      = net.SSID;
        obj["RSSI"]      = net.RSSI;
        obj["ecnr_type"] = net.ecnr_type;
    }

    if (doc.overflowed()) {
        log("JSON overflow!");
    }

    String jsonData;
    serializeJson(doc, jsonData);
    return jsonData;
}

void wifi_setup::send_networks() {
    String data = get_networks_json();
    networks_sse_.send(data.c_str(), "networks", millis());
}

void wifi_setup::begin() {
    // Ensure LittleFS is initialized
    if (!LittleFS.begin(true)) {
        log("Failed to mount LittleFS");
    }

    WiFi.mode(WIFI_STA);
    std::tie(saved_ssid_, saved_password_) = read_wifi_credentials();

    // Attempt connection if saved credentials exist
    if (saved_ssid_.length() > 0) {
        WiFi.begin(saved_ssid_.c_str(), saved_password_.c_str());
        if (config_.enable_logging) {
            Serial.printf("Connecting to saved WiFi (%s)", saved_ssid_.c_str());
        }

        unsigned long start_time = millis();
        while (WiFi.status() != WL_CONNECTED && (millis() - start_time < config_.boot_connect_timeout_ms)) {
            delay(100);
            if (config_.enable_logging) Serial.print(".");
        }
    }

    if (WiFi.status() == WL_CONNECTED) {
        log("\nWiFi connected!");
        log("IP Address: " + WiFi.localIP().toString());
        return;
    }

    // Fallback: If connection timed out or failed, disconnect and launch the AP Server
    WiFi.disconnect();
    log("Could not connect to WiFi.");
    setup_crypto();
    log("Starting Configuration Server.");
    run_wifi_setup_server();
}

void wifi_setup::run_wifi_setup_server() {
    WiFi.disconnect();
    delay(100);
    WiFi.mode(WIFI_AP_STA);

    WiFi.softAPConfig(config_.ap_ip, config_.ap_ip, config_.ap_subnet);
    WiFi.softAP(config_.ap_ssid.c_str(), config_.ap_password.empty() ? NULL : config_.ap_password.c_str());

    dns_server_.start(53, "*", config_.ap_ip);

    // EventSource: Networks
    networks_sse_.onConnect([this](AsyncEventSourceClient *client) {
        if (client->lastId()) {
            log(String("Client reconnected! Last ID: ") + client->lastId());
        }
        String data = get_networks_json();
        client->send(data.c_str(), NULL, millis(), 1000);
    });
    server_.addHandler(&networks_sse_);

    // EventSource: Connection Status
    connection_status_sse_.onConnect([this](AsyncEventSourceClient *client) {
        if (client->lastId()) {
            log(String("Client reconnected! Last ID: ") + client->lastId());
        }
        client->send("idle", "wifi_status", millis(), 1000);
    });
    server_.addHandler(&connection_status_sse_);

    // Endpoint: Scan
    server_.on("/scan", HTTP_GET, [this](AsyncWebServerRequest *request) {
        int16_t status = WiFi.scanComplete();
        if (status != WIFI_SCAN_RUNNING) {
            WiFi.scanNetworks(true);
            request->send(200, "application/json", "{\"status\":\"scanning\"}");
            log("Scan triggered by frontend.");
        } else {
            request->send(429, "application/json", "{\"status\":\"already_scanning\"}");
        }
    });

    // Endpoint: Public Key
    server_.on("/api/pubkey", HTTP_GET, [this](AsyncWebServerRequest *request) {
        request->send(200, "text/plain", public_key_pem_);
    });

    // Endpoint: Submit Credentials
    server_.on("/submit_wifi_credentials", HTTP_POST, [this](AsyncWebServerRequest *request) {
        if (!request->hasArg("ssid") || !request->hasArg("password")) {
            request->send(400, "text/plain", "Missing ssid or password");
            return;
        }

        String ssid = request->arg("ssid");
        String encryptedPasswordB64 = request->arg("password");

        unsigned char encryptedBytes[256];
        size_t encryptedLen = 0;
        mbedtls_base64_decode(
            encryptedBytes, sizeof(encryptedBytes), &encryptedLen,
            (const unsigned char*)encryptedPasswordB64.c_str(), encryptedPasswordB64.length()
        );

        // RSA Decrypt
        unsigned char decryptedBytes[256];
        size_t decryptedLen = 0;

        int result = mbedtls_pk_decrypt(
            &pk_,
            encryptedBytes, encryptedLen,
            decryptedBytes, &decryptedLen, sizeof(decryptedBytes),
            mbedtls_ctr_drbg_random, &ctr_drbg_
        );

        if (result == 0) {
            decryptedBytes[decryptedLen] = '\0';
            const char* plainTextPassword = (const char*)decryptedBytes;

            // Stop background auto-reconnection so user credentials take priority
            is_auto_reconnecting_ = false;

            WiFi.begin(ssid.c_str(), plainTextPassword);

            is_verifying_ = true;
            connection_start_time_ = millis();
            connection_status_sse_.send("connecting", "wifi_status", millis());
            request->send(200, "application/json", "{\"status\":\"started\"}");
        } else {
            log("Decryption failed!");
            request->send(400, "application/json", "{\"status\":\"decryption_error\"}");
        }
    });

    String ipStr = config_.ap_ip.toString();
    String basePath = config_.fs_base_path.c_str();

    // Serve static frontend assets
    server_.serveStatic("/_app/", LittleFS, (basePath + "/_app/").c_str())
        .setFilter([ipStr](AsyncWebServerRequest *request) {
            return request->host().startsWith(ipStr);
        });

    server_.serveStatic("/", LittleFS, (basePath + "/").c_str())
        .setDefaultFile("index.html")
        .setFilter([ipStr](AsyncWebServerRequest *request) {
            return request->host().startsWith(ipStr);
        });

    // Common Captive Portal probe endpoints
    server_.on("/hotspot-detect.html", HTTP_ANY, [ipStr](AsyncWebServerRequest *request) {
        request->redirect("http://" + ipStr + "/");
    });
    server_.on("/generate_204", HTTP_ANY, [ipStr](AsyncWebServerRequest *request) {
        request->redirect("http://" + ipStr + "/");
    });
    server_.on("/gen_204", HTTP_ANY, [ipStr](AsyncWebServerRequest *request) {
        request->redirect("http://" + ipStr + "/");
    });
    server_.on("/connecttest.txt", HTTP_ANY, [ipStr](AsyncWebServerRequest *request) {
        request->redirect("http://" + ipStr + "/");
    });
    server_.on("/ncsi.txt", HTTP_ANY, [ipStr](AsyncWebServerRequest *request) {
        request->redirect("http://" + ipStr + "/");
    });

    // Captive Portal fallback handler
    server_.onNotFound([ipStr, basePath](AsyncWebServerRequest *request) {
        if (request->method() == HTTP_OPTIONS) {
            request->send(200);
            return;
        }

        String host = request->host();
        if (!host.startsWith(ipStr)) {
            request->redirect("http://" + ipStr + "/");
            return;
        }

        if (request->hasHeader("Accept")) {
            String accept = request->getHeader("Accept")->value();
            if (accept.indexOf("text/html") >= 0) {
                request->send(LittleFS, basePath + "/index.html", "text/html");
                return;
            }
        }
        request->send(404, "text/plain", "Not found");
    });

    server_.begin();

    last_reconnect_attempt_time_ = millis();

    // Configuration server event loop
    while (true) {
        dns_server_.processNextRequest();

        // User submitted credentials via Captive Portal
        if (is_verifying_) {
            if (WiFi.status() == WL_CONNECTED) {
                is_verifying_ = false;
                String ipAddress = WiFi.localIP().toString();
                String payload = "{\"status\":\"success\", \"ip\":\"" + ipAddress + "\"}";
                connection_status_sse_.send(payload.c_str(), "wifi_status", millis());
                save_credentials(WiFi.SSID(), WiFi.psk());
                delay(config_.restart_delay_ms);
                ESP.restart();
            } else if (millis() - connection_start_time_ > config_.verification_timeout_ms) {
                is_verifying_ = false;
                WiFi.disconnect(false); // Disconnect STA, keep AP running
                connection_status_sse_.send("failed", "wifi_status", millis());
            }
        } 
        // Periodic background reconnection to saved network
        else if (!saved_ssid_.isEmpty() && config_.reconnect_interval_ms > 0) {
            if (is_auto_reconnecting_) {
                if (WiFi.status() == WL_CONNECTED) {
                    log("Reconnected to saved WiFi in background!");
                    break;
                } else if (millis() - auto_reconnect_start_time_ > config_.boot_connect_timeout_ms) {
                    is_auto_reconnecting_ = false;
                    WiFi.disconnect(false); // Disconnect STA, keep AP running
                    last_reconnect_attempt_time_ = millis();
                    log("Periodic reconnection failed. Retrying in next interval.");
                }
            } else if (millis() - last_reconnect_attempt_time_ >= config_.reconnect_interval_ms) {
                // Ensure a network scan is not currently running before connecting
                if (WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
                    log("Periodic check: Attempting to connect to saved WiFi (" + saved_ssid_ + ")...");
                    WiFi.begin(saved_ssid_.c_str(), saved_password_.c_str());
                    is_auto_reconnecting_ = true;
                    auto_reconnect_start_time_ = millis();
                }
            }
        }

        // Process completed Wi-Fi scans
        if (!is_verifying_ && !is_auto_reconnecting_) {
            int16_t scan_result = WiFi.scanComplete();
            if (scan_result >= 0) {
                available_networks_.clear();
                for (int i = 0; i < scan_result; ++i) {
                    WifiNetwork net;
                    net.SSID = WiFi.SSID(i);
                    net.RSSI = WiFi.RSSI(i);
                    net.ecnr_type = WiFi.encryptionType(i);
                    available_networks_.push_back(net);
                }
                send_networks();
                WiFi.scanDelete();
                log("Scan complete. Pushed " + String(scan_result) + " networks to client.");
            }
        }
        delay(5);
    }
}