
---

# Simple ESP32 WiFi Setup Server

<p align="center">
   <img src="./img/image.png" alt="Wifi setup page" width="400"/>
</p>

A highly secure, robust, and modern WiFi provisioning library for the ESP32. It launches a Captive Portal running a **SvelteKit** frontend and handles WiFi scanning, user input, and automatic background reconnections.

Unlike many other WiFi managers, this library prioritizes **security**:
- **RSA Encryption (Over-the-air):** The ESP32 generates an RSA-2048 keypair on boot. The SvelteKit frontend fetches the public key and encrypts the user's WiFi password before sending it to the ESP32, preventing plaintext interception.
- **AES-128-CTR Encryption (Storage):** Credentials are encrypted using AES before being saved to the ESP32's Non-Volatile Storage (NVS).

## Features
- 🔘 No Physical Reset Required: If a saved WiFi network becomes unavailable (e.g., changing your home router), the ESP32 automatically falls back to hosting the setup server. No need to code a hard-reset button!
- 🔒 **End-to-End Encrypted Setup:** RSA-2048 for transmission, AES-128 for NVS storage.
- 📱 **Captive Portal with DNS:** Automatically redirects devices to the setup page.
- ⚡ **Modern UI:** Uses a fully pre-compiled SvelteKit web interface.
- 🔄 **Background Reconnections:** Periodically attempts to connect to saved networks even if the AP server is running.
- 📡 **Live Updates via SSE:** Scanned networks and connection statuses are streamed in real-time.
---

## 📂 SvelteKit Frontend & Filesystem

This library serves a static frontend built with **SvelteKit**. The compiled source files are integrated seamlessly into the ESP32 build process. 

When you run **"Build Filesystem Image"** in PlatformIO, the compiled web files are automatically copied into the `data` folder (specifically `data/wifi_server` by default) and flashed to the ESP32's LittleFS.

You can either use the pre-compiled frontend distribution or compile the SvelteKit app from source. The provided `postbuild.js` automatically copies the files to the `data` folder when running **"npm run build"**.

---

## ⚙️ PlatformIO Setup (`platformio.ini`)

Configure PlatformIO to use `LittleFS` and include this library.

```ini
[env:esp32dev]
; Your own configurations
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200

; Required to upload the SvelteKit files
board_build.filesystem = littlefs

lib_deps =
    https://github.com/DonJuan2000/ESP32WiFiSetupServer
```

---

## 🚀 Usage Example

A basic example when using the default parameters. 

```cpp
#include <Arduino.h>
#include "wifi_setup.h"

wifi_setup* wifiManager = nullptr;

void setup() {
    Serial.begin(115200);

    // Configure the WiFi Setup Manager
    WifiSetupConfig config;
    config.ap_ssid = "ESP32-Device";
    
    // ⚠️ IMPORTANT: AES keys MUST be exactly 16 bytes long!
    config.aes_key = "16ByteSecretKey!"; 
    config.aes_iv  = "16ByteSecretIV!!"; 

    wifiManager = new wifi_setup(config); // Pass the config or leave empty to use default arguments
    wifiManager->begin();
    // .begin() will attempt to connect to saved credentials.
    // If it fails, it will block and host the Captive Portal until connected.

    Serial.println("WiFi successfully connected!");
    Serial.print("Local IP: ");
    Serial.println(WiFi.localIP());
}

void loop() {
    // Your main application code goes here
}
```

When connecting to the ESP32's AP, it should automatically redirect the connecting device to the webpage. If this does not happen, manually go to the configured IP address (default `192.168.4.1`) to access the web server in your web browser.

---

## 💡 Good to Know

- **RSA Key Generation Delay:** To ensure maximum over-the-air security, the ESP32 generates a fresh RSA-2048 keypair on boot. Because the ESP32 is a microcontroller, this heavy cryptographic math may cause a brief delay (1 - 2 seconds) during startup. This is completely normal and only required if the WiFi server is starting / required.
- **Automatic LittleFS Initialization:** You do not need to call `LittleFS.begin()` in your main `setup()` function. The library safely handles filesystem initialization internally during `wifiManager->begin()`. 
- **Smart Fallback:** If the ESP32 loses its connection to the saved WiFi, it will instantly boot the Captive Portal so you can enter new credentials, but it will *also* keep trying to connect to the old network in the background (defined by `reconnect_interval_ms`). If the old router comes back online, the AP closes and normal operation resumes.

---

## 🛠️ Configuration Parameters (`WifiSetupConfig`)

You can fully customize the behavior of the setup server by modifying the `WifiSetupConfig` struct before passing it to the `wifi_setup` constructor.

### Access Point (AP) Settings
| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| `ap_ssid` | `std::string` | `"ESP32-Wifi-Setup-Server"` | The SSID broadcasted by the ESP32 in Setup Mode. |
| `ap_password` | `std::string` | `""` (Empty) | Password for the setup AP. Leave empty for an open network. |
| `ap_ip` | `IPAddress` | `192.168.4.1` | The local IP address of the ESP32 AP. |
| `ap_subnet` | `IPAddress` | `255.255.255.0` | The subnet mask of the ESP32 AP. |

### Cryptography (Security)
> **Note:** AES keys and IVs **must be exactly 16 bytes** long for `AES-128-CTR` to work correctly.

| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| `aes_key` | `std::string` | `"TSroG3O9KePVPEPX"` | 16-byte key used to encrypt the WiFi password in NVS storage. **Change this!** |
| `aes_iv` | `std::string` | `"0izZalEQWeRArh5x"` | 16-byte Initialization Vector for AES. **Change this!** |
| `rsa_key_bits` | `int` | `2048` | Size of the RSA keypair generated for frontend encryption (1024 or 2048 recommended). |

### Timeouts & Retries
| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| `boot_connect_timeout_ms`| `uint32_t` | `5000` (5s) | Max time to wait when attempting to connect to saved WiFi on boot. |
| `verification_timeout_ms`| `uint32_t` | `10000` (10s) | Max time to wait when testing new credentials submitted by the user. |
| `reconnect_interval_ms` | `uint32_t` | `30000` (30s) | Interval to quietly attempt reconnecting to saved WiFi while the AP is running. Set to `0` to disable. |
| `restart_delay_ms` | `uint32_t` | `5000` (5s) | Delay before the ESP32 reboots after successfully verifying and saving new credentials. |

### Storage & Server
| Parameter | Type | Default | Description |
|-----------|------|---------|-------------|
| `nvs_namespace` | `std::string` | `"wifi_creds"` | The NVS namespace where credentials are saved (Max 15 characters). |
| `fs_base_path` | `std::string` | `"/wifi_server"` | Folder path in LittleFS where the compiled SvelteKit files reside. |
| `server_port` | `uint16_t` | `80` | HTTP port for the web server and captive portal. |
| `enable_logging`| `bool` | `true` | Toggles Serial output debugging logs `[WIFI_SETUP]`. |