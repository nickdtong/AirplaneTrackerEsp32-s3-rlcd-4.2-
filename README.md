# AirplaneTracker

Shows aircraft flying near you on the Waveshare **ESP32-S3-RLCD-4.2** (400×300 reflective B&W LCD), using live data from the [OpenSky Network](https://opensky-network.org). You can also track specific aircraft worldwide by tail number, with a speaker alert when one lands.

## Features

- WiFi setup through a captive portal (no code changes needed)
- Location from a street address (OpenStreetMap Nominatim) or from your IP address
- **Nearby mode:** aircraft within a set radius, sorted by distance
- **Tracked mode:** up to 10 aircraft by tail number, anywhere in the world
- Landing alert through the onboard speaker when a tracked aircraft lands
- Web dashboard at `http://airplanetracker.local`, with optional password protection
- Battery level in the header

## Building

### Arduino IDE settings

| Setting | Value |
| --- | --- |
| Board | ESP32S3 Dev Module (esp32 core by Espressif, 3.x) |
| PSRAM | **OPI PSRAM** (required: the display buffers are allocated in PSRAM) |
| Partition Scheme | **Huge APP (3MB No OTA/1MB SPIFFS)**, or any scheme with a ≥ 1.5 MB app partition. The sketch is about 1.5 MB, which doesn't fit the default partition. |
| Flash Size | Match your module |

### Libraries

| Library | Tested version |
| --- | --- |
| [lvgl](https://github.com/lvgl/lvgl) | 9.2.2 (needs LVGL 9.x) |
| [ArduinoJson](https://arduinojson.org) | 7.4.2 (needs ArduinoJson 7.x) |

### `lv_conf.h`

LVGL needs an `lv_conf.h` next to the `lvgl` library folder (e.g. `~/Arduino/libraries/lv_conf.h`). Copy `lvgl/lv_conf_template.h`, then:

- change the `#if 0` at the top to `#if 1`
- keep `LV_COLOR_DEPTH 16`
- enable the fonts the UI uses: `LV_FONT_MONTSERRAT_12`, `LV_FONT_MONTSERRAT_14` and `LV_FONT_MONTSERRAT_16`

## First-time setup

1. Power on the device. It shows a WiFi setup screen with an access point name like `AirTracker_A1B2`.
2. Connect your phone to that network. The setup page should open automatically; if it doesn't, browse to `http://192.168.4.1`.
3. Pick your WiFi network, enter the password and, optionally, your street address for a precise location. Without an address, the location is estimated from your IP, which can be off by many miles.

If the saved network is unavailable at boot, for example after a power cut, the device opens the setup portal and keeps retrying the saved network every minute. It goes back to tracking by itself once the router is back.

## Using it

| Button | Action |
| --- | --- |
| KEY | Switch between Nearby and Tracked mode |
| BOOT | Refresh now |

The dashboard (`http://airplanetracker.local`, or the IP shown on screen) lets you:

- see device status and the nearby aircraft list
- add or remove tracked aircraft
- change the address, detection radius and update interval
- set an OpenSky API client and a dashboard password
- factory reset the device

### Tracking aircraft

Enter the aircraft's **tail number** (registration), e.g. `N489AM` or `G-EZAA`. The tracker looks up the aircraft's ICAO24 transponder code on [hexdb.io](https://hexdb.io) and then follows it worldwide.

Flight numbers such as `UAL1234` can't be tracked this way, because a different aircraft flies a given flight number from day to day.

### OpenSky API limits

OpenSky charges API credits per request. Each update this device makes costs 1 credit.

| Access | Credits per day | Shortest sustainable update interval |
| --- | --- | --- |
| Anonymous | 400 | about 216 s (the default is 300 s) |
| With an API client | 4,000 | about 22 s |

To use an API client, sign in at opensky-network.org, create an API client on your account page, and enter its **client ID** and **client secret** in the dashboard. OpenSky no longer accepts plain usernames and passwords.

When the credits run out, OpenSky returns HTTP 429. The device then shows "Rate limited" and pauses requests until OpenSky says to retry.

## Hardware pins

| Function | GPIO |
| --- | --- |
| LCD MOSI / SCK / DC / CS / RST | 12 / 11 / 5 / 40 / 41 |
| KEY button | 18 |
| BOOT button | 0 |
| Battery ADC | 4 (through a 1:2 divider) |
| Speaker I2S SCLK / LRCK / DOUT / MCLK | 9 / 45 / 8 / 16 |
| Speaker amp enable | 46 |
| Codec I2C SDA / SCL | 13 / 14 |
