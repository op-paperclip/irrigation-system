#include <Arduino.h>
#include <BLEDevice.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <lvgl.h>
#include <Preferences.h>
//#include <ESP.h>
#include <cstring>

// =====================================================
// DISPLAY CONFIGURATION
// =====================================================

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240
#define TFT_BACKLIGHT 21

TFT_eSPI tft = TFT_eSPI();

static lv_display_t *display;
static uint8_t draw_buf[SCREEN_WIDTH * 10 * 2];

// =====================================================
// TOUCHSCREEN CONFIGURATION
// =====================================================

#define TOUCH_CS 33
#define TOUCH_IRQ 36
#define TOUCH_MOSI 32
#define TOUCH_MISO 39
#define TOUCH_CLK 25

#define TS_MINX 200
#define TS_MAXX 3900
#define TS_MINY 200
#define TS_MAXY 3900

SPIClass touchSPI(VSPI);
XPT2046_Touchscreen ts(TOUCH_CS, TOUCH_IRQ);

// =====================================================
// LVGL OBJECTS
// =====================================================

lv_obj_t *tabview;
lv_obj_t *tabMain;
lv_obj_t *tabSettings;

lv_obj_t *mainDataLabel;

lv_obj_t *slider1;
lv_obj_t *slider2;

lv_obj_t *slider1Value;
lv_obj_t *slider2Value;

// =====================================================
// BLE VARIABLES
// =====================================================

static BLEUUID serviceAdvertisementUUID(
    "0000fe95-0000-1000-8000-00805f9b34fb"
);

static BLEUUID serviceBatteryFirmwareRealTimeDataUUID(
    "00001204-0000-1000-8000-00805f9b34fb"
);

uint8_t CMD_REAL_TIME_READ_INIT[2] = {0xA0, 0x1F};

static BLEUUID characteristicReadRequestToRealTimeDataUUID(
    "00001a00-0000-1000-8000-00805f9b34fb"
);

static BLEUUID characteristicRealTimeDataUUID(
    "00001a01-0000-1000-8000-00805f9b34fb"
);

static BLEUUID characteristicFirmwareAndBatteryUUID(
    "00001a02-0000-1000-8000-00805f9b34fb"
);

static BLEAdvertisedDevice *myDevice = nullptr;
static BLEClient *pClient = nullptr;

static bool connected = false;

// =====================================================
// REAL TIME DATA
// =====================================================

class RealTimeEntry {

public:

    RealTimeEntry(std::string value) {

        if (value.length() < 10) {
            temperature = 0;
            brightness = 0;
            moisture = 0;
            conductivity = 0;
            return;
        }

        memcpy(&temperature, value.data(), 2);
        memcpy(&brightness, value.data() + 3, 4);

        moisture = (uint8_t)value[7];

        memcpy(&conductivity, value.data() + 8, 2);
    }

    std::string toString() {

        char buffer[160];

        snprintf(
            buffer,
            sizeof(buffer),
            "Temperature: %.1f C\n"
            "Brightness: %lu lux\n"
            "Soil moisture: %u %%\n"
            "Conductivity: %u uS/cm",
            temperature / 10.0,
            (unsigned long)brightness,
            moisture,
            conductivity
        );

        return std::string(buffer);
    }

    int16_t temperature;
    uint32_t brightness;
    uint8_t moisture;
    uint16_t conductivity;
};

// =====================================================
// BLE CALLBACKS
// =====================================================

class MyAdvertisedDeviceCallbacks :
    public BLEAdvertisedDeviceCallbacks {

    void onResult(BLEAdvertisedDevice advertisedDevice) {

        Serial.printf(
            "[BLE SCAN] Device found: %s\n",
            advertisedDevice.toString().c_str()
        );

        bool hasService = advertisedDevice.haveServiceUUID();

        bool matchesService = false;

        if (hasService) {
            matchesService =
                advertisedDevice.isAdvertisingService(
                    serviceAdvertisementUUID
                );
        }

        Serial.printf(
            "[BLE SCAN] Service UUID present: %s\n",
            hasService ? "YES" : "NO"
        );

        Serial.printf(
            "[BLE SCAN] Flower Care match: %s\n",
            matchesService ? "YES" : "NO"
        );

        if (matchesService && myDevice == nullptr) {

            Serial.println(
                "[BLE SCAN] Flower Care sensor identified!"
            );

            myDevice = new BLEAdvertisedDevice(advertisedDevice);

            BLEDevice::getScan()->stop();
        }
    }
};


class MyClientCallback : public BLEClientCallbacks {

    void onConnect(BLEClient *pclient) {

        connected = true;

        Serial.println("BLE connected.");
    }

    void onDisconnect(BLEClient *pclient) {

        connected = false;

        Serial.println("BLE disconnected.");
    }
};

// =====================================================
// FLOWER CARE CLASS
// =====================================================

class FlowerCare {

public:

    FlowerCare() {
        BLEDevice::init("");
        scanBLE();
    }

    void scanBLE() {
        Serial.println("Scanning for Flower Care...");
        myDevice = nullptr;

        BLEScan *pBLEScan = BLEDevice::getScan();
        static MyAdvertisedDeviceCallbacks callbacks;
        pBLEScan->setAdvertisedDeviceCallbacks(&callbacks);
        pBLEScan->setInterval(1349);
        pBLEScan->setWindow(449);
        pBLEScan->setActiveScan(true);
        pBLEScan->start(5, false);
        pBLEScan->clearResults();

        if (myDevice != nullptr) {
            _name = myDevice->haveName()
                ? myDevice->getName().c_str()
                : "Unnamed";
            _macAddress = myDevice->getAddress().toString().c_str();
            Serial.println("Flower Care device found.");
        } else {
            _name = "Not found";
            _macAddress = "Unknown";
            Serial.println("Flower Care device not found.");
        }

        Serial.println("BLE scan finished.");
    }


    bool deviceFound() {

        return myDevice != nullptr;
    }


    bool connectToServer() {
        if (myDevice == nullptr) {
            Serial.println("[BLE] No device available.");
            return false;
        }

        // Reuse the same BLE client for every measurement cycle.
        if (pClient == nullptr) {
            Serial.println("[BLE] Creating BLE client...");
            pClient = BLEDevice::createClient();
            pClient->setClientCallbacks(new MyClientCallback());
        }

        if (pClient->isConnected()) {
            connected = true;
            return true;
        }

        connected = false;
        Serial.printf(
            "[BLE] Connecting to %s\n",
            myDevice->getAddress().toString().c_str()
        );

        bool result = pClient->connect(myDevice);
        connected = result && pClient->isConnected();

        Serial.printf(
            "[BLE] Connect result: %s\n",
            connected ? "SUCCESS" : "FAILED"
        );
        return connected;
    }


    void disconnectFromServer() {
        if (pClient != nullptr && pClient->isConnected()) {
            Serial.println("[BLE] Disconnecting after measurement...");
            pClient->disconnect();
        }
        connected = false;
    }


    std::string getMacAddress() {
        return _macAddress;
    }


    std::string getName() {
        return _name;
    }


    bool isConnected() {
        return connected;
    }


    int getBatteryLevel() {

        std::string value = readValue(
            serviceBatteryFirmwareRealTimeDataUUID,
            characteristicFirmwareAndBatteryUUID
        );

        if (value.empty()) {
            return -1;
        }

        _batteryLevel = (uint8_t)value[0];

        return _batteryLevel;
    }


    RealTimeEntry *getRealTimeData() {

        writeValue(
            serviceBatteryFirmwareRealTimeDataUUID,
            characteristicReadRequestToRealTimeDataUUID,
            CMD_REAL_TIME_READ_INIT,
            2
        );

        std::string value = readValue(
            serviceBatteryFirmwareRealTimeDataUUID,
            characteristicRealTimeDataUUID
        );

        if (value.length() < 10) {
            Serial.println("Invalid real-time data received.");
            return nullptr;
        }

        return new RealTimeEntry(value);
    }


private:

    std::string _macAddress = "Unknown";
    std::string _name;

    uint8_t _batteryLevel = 0;


    std::string readValue(
        BLEUUID serviceUUID,
        BLEUUID characteristicUUID
    ) {

        std::string value = "";

        if (pClient == nullptr || !connected) {
            return value;
        }

        BLERemoteService *pService = getService(serviceUUID);

        if (pService == nullptr) {
            return value;
        }

        BLERemoteCharacteristic *pCharacteristic =
            getCharacteristic(pService, characteristicUUID);

        if (pCharacteristic == nullptr) {
            return value;
        }

        try {

            String rawValue = pCharacteristic->readValue();
            value.assign(rawValue.c_str(), rawValue.length());

        } catch (...) {

            Serial.println(
                "ERROR: Failed reading BLE characteristic."
            );
        }

        return value;
    }


    BLERemoteService *getService(BLEUUID serviceUUID) {

        BLERemoteService *pService =
            pClient->getService(serviceUUID);

        if (pService == nullptr) {

            Serial.printf(
                "ERROR: Failed to get service UUID: %s\n",
                serviceUUID.toString().c_str()
            );
        }

        return pService;
    }


    BLERemoteCharacteristic *getCharacteristic(
        BLERemoteService *pService,
        BLEUUID characteristicUUID
    ) {

        BLERemoteCharacteristic *pCharacteristic =
            pService->getCharacteristic(characteristicUUID);

        if (pCharacteristic == nullptr) {

            Serial.printf(
                "ERROR: Failed to get characteristic UUID: %s\n",
                characteristicUUID.toString().c_str()
            );
        }

        return pCharacteristic;
    }


    void writeValue(
        BLEUUID serviceUUID,
        BLEUUID characteristicUUID,
        uint8_t *pCMD,
        int cmdLength
    ) {

        if (pClient == nullptr || !connected) {
            return;
        }

        BLERemoteService *pService = getService(serviceUUID);

        if (pService == nullptr) {
            return;
        }

        BLERemoteCharacteristic *pCharacteristic =
            getCharacteristic(pService, characteristicUUID);

        if (pCharacteristic == nullptr) {
            return;
        }

        pCharacteristic->writeValue(
            pCMD,
            cmdLength,
            true
        );
    }
};


// =====================================================
// GLOBAL FLOWER CARE OBJECT
// =====================================================

static FlowerCare *flowerCare = nullptr;

// Flower Care is read only once every 10 minutes.
static const unsigned long MEASUREMENT_INTERVAL = 10UL * 60UL * 1000UL;

// Cached values remain visible between BLE measurements.
static bool hasValidReading = false;
static int cachedBattery = -1;
static float cachedTemperature = 0.0f;
static uint32_t cachedBrightness = 0;
static uint8_t cachedMoisture = 0;
static uint16_t cachedConductivity = 0;
static unsigned long lastSuccessfulRead = 0;

// =====================================================
// RELAY CONTROL
// =====================================================

static const int RELAY_PIN = 22;
static int moistureThreshold = 18;       // Start watering at or below 18 %
static int relayDurationSeconds = 23;    // Keep relay on for 23 seconds

// ESP32 non-volatile storage for slider settings.
static Preferences settingsPreferences;
static bool settingsDirty = false;
static unsigned long settingsChangedAt = 0;
static const unsigned long SETTINGS_SAVE_DELAY = 1000UL;
static bool relayActive = false;
static unsigned long relayStartedAt = 0;
static unsigned long activeRelayDuration = 0;



// =====================================================
// LVGL DISPLAY CALLBACKS
// =====================================================

static uint32_t my_tick_cb() {

    return millis();
}


static void my_disp_flush(
    lv_display_t *disp,
    const lv_area_t *area,
    uint8_t *px_map
) {

    uint32_t width = area->x2 - area->x1 + 1;
    uint32_t height = area->y2 - area->y1 + 1;

    tft.startWrite();

    tft.setAddrWindow(
        area->x1,
        area->y1,
        width,
        height
    );

    tft.pushColors(
        (uint16_t *)px_map,
        width * height,
        true
    );

    tft.endWrite();

    lv_display_flush_ready(disp);
}


// =====================================================
// TOUCHSCREEN CALLBACK
// =====================================================

static void my_touchpad_read(
    lv_indev_t *indev,
    lv_indev_data_t *data
) {

    if (ts.touched()) {

        TS_Point p = ts.getPoint();

        int x = map(
            p.x,
            TS_MINX,
            TS_MAXX,
            0,
            SCREEN_WIDTH
        );

        int y = map(
            p.y,
            TS_MINY,
            TS_MAXY,
            0,
            SCREEN_HEIGHT
        );

        x = constrain(x, 0, SCREEN_WIDTH - 1);
        y = constrain(y, 0, SCREEN_HEIGHT - 1);

        data->state = LV_INDEV_STATE_PRESSED;

        data->point.x = x;
        data->point.y = y;

    } else {

        data->state = LV_INDEV_STATE_RELEASED;
    }
}


// =====================================================
// PERSISTENT SETTINGS (ESP32 NVS)
// =====================================================

void loadSettings() {
    settingsPreferences.begin("irrigation", false);

    moistureThreshold = settingsPreferences.getInt("moisture", 18);
    relayDurationSeconds = settingsPreferences.getInt("duration", 23);

    // Keep stored values within the sliders' supported ranges.
    moistureThreshold = constrain(moistureThreshold, 0, 100);
    relayDurationSeconds = constrain(relayDurationSeconds, 0, 60);

    Serial.printf(
        "[SETTINGS] Loaded: moisture threshold=%d %%, relay duration=%d seconds\n",
        moistureThreshold,
        relayDurationSeconds
    );
}


void saveSettings() {
    settingsPreferences.putInt("moisture", moistureThreshold);
    settingsPreferences.putInt("duration", relayDurationSeconds);
    settingsDirty = false;

    Serial.printf(
        "[SETTINGS] Saved: moisture threshold=%d %%, relay duration=%d seconds\n",
        moistureThreshold,
        relayDurationSeconds
    );
}


// =====================================================
// SLIDER CALLBACK
// =====================================================

static void slider_event_cb(lv_event_t *e) {

    lv_obj_t *slider =
        (lv_obj_t *)lv_event_get_target(e);

    lv_obj_t *valueLabel =
        (lv_obj_t *)lv_event_get_user_data(e);

    int value = lv_slider_get_value(slider);

    // Store the setting so the relay controller can use the latest value.
    if (slider == slider1) {
        moistureThreshold = value;
    } else if (slider == slider2) {
        relayDurationSeconds = value;
    }

    // Save shortly after the user stops moving the slider, avoiding
    // unnecessary flash writes while the slider is being dragged.
    settingsDirty = true;
    settingsChangedAt = millis();

    lv_label_set_text_fmt(
        valueLabel,
        "%d",
        value
    );
}


// =====================================================
// CREATE LVGL USER INTERFACE
// =====================================================

void createUI() {

    lv_obj_set_style_bg_color(
        lv_screen_active(),
        lv_color_white(),
        LV_PART_MAIN
    );

    lv_obj_set_style_bg_opa(
        lv_screen_active(),
        LV_OPA_COVER,
        LV_PART_MAIN
    );


    // ---------------------------------------------
    // TAB VIEW
    // ---------------------------------------------

    tabview = lv_tabview_create(lv_screen_active());

    lv_obj_set_size(
        tabview,
        SCREEN_WIDTH,
        SCREEN_HEIGHT
    );

    lv_obj_set_pos(tabview, 0, 0);

    lv_tabview_set_tab_bar_position(
        tabview,
        LV_DIR_TOP
    );

    lv_tabview_set_tab_bar_size(
        tabview,
        40
    );


    tabMain = lv_tabview_add_tab(
        tabview,
        "Main"
    );

    tabSettings = lv_tabview_add_tab(
        tabview,
        "Settings"
    );


    // ---------------------------------------------
    // MAIN TAB
    // ---------------------------------------------

    mainDataLabel = lv_label_create(tabMain);

    lv_obj_set_pos(
        mainDataLabel,
        12,
        12
    );

    lv_obj_set_width(
        mainDataLabel,
        290
    );

    lv_label_set_long_mode(
        mainDataLabel,
        LV_LABEL_LONG_WRAP
    );

    lv_label_set_text(
        mainDataLabel,
        "Waiting for Flower Care..."
    );


    // ---------------------------------------------
    // SETTINGS TAB
    // ---------------------------------------------

    // Slider 1: 0-100

    lv_obj_t *label1 = lv_label_create(tabSettings);

    lv_label_set_text(
        label1,
        "Moisture threshold (%)"
    );

    lv_obj_set_pos(
        label1,
        20,
        20
    );


    slider1Value = lv_label_create(tabSettings);

    lv_label_set_text_fmt(
        slider1Value,
        "%d",
        moistureThreshold
    );

    lv_obj_align(
        slider1Value,
        LV_ALIGN_TOP_RIGHT,
        -20,
        20
    );


    slider1 = lv_slider_create(tabSettings);

    lv_obj_set_width(
        slider1,
        260
    );

    lv_obj_set_pos(
        slider1,
        20,
        50
    );

    lv_slider_set_range(
        slider1,
        0,
        100
    );

    lv_slider_set_value(
        slider1,
        moistureThreshold,
        LV_ANIM_OFF
    );

    lv_obj_add_event_cb(
        slider1,
        slider_event_cb,
        LV_EVENT_VALUE_CHANGED,
        slider1Value
    );


    // Slider 2: 0-60

    lv_obj_t *label2 = lv_label_create(tabSettings);

    lv_label_set_text(
        label2,
        "Relay duration (seconds)"
    );

    lv_obj_set_pos(
        label2,
        20,
        100
    );


    slider2Value = lv_label_create(tabSettings);

    lv_label_set_text_fmt(
        slider2Value,
        "%d",
        relayDurationSeconds
    );

    lv_obj_align(
        slider2Value,
        LV_ALIGN_TOP_RIGHT,
        -20,
        100
    );


    slider2 = lv_slider_create(tabSettings);

    lv_obj_set_width(
        slider2,
        260
    );

    lv_obj_set_pos(
        slider2,
        20,
        130
    );

    lv_slider_set_range(
        slider2,
        0,
        60
    );

    lv_slider_set_value(
        slider2,
        relayDurationSeconds,
        LV_ANIM_OFF
    );

    lv_obj_add_event_cb(
        slider2,
        slider_event_cb,
        LV_EVENT_VALUE_CHANGED,
        slider2Value
    );
}


// =====================================================
// SETUP
// =====================================================

void setup() {

    Serial.begin(115200);

    delay(300);

    Serial.println();
    Serial.println("Starting Flower Care LVGL application");

    // Relay is active HIGH; ensure it starts switched off.
    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, LOW);


    // ---------------------------------------------
    // TFT INITIALIZATION
    // ---------------------------------------------

    pinMode(TFT_BACKLIGHT, OUTPUT);

    digitalWrite(TFT_BACKLIGHT, HIGH);

    tft.init();

    tft.setRotation(1);

    tft.fillScreen(TFT_WHITE);

    Serial.println("TFT initialized.");


    // ---------------------------------------------
    // TOUCHSCREEN INITIALIZATION
    // ---------------------------------------------

    touchSPI.begin(
        TOUCH_CLK,
        TOUCH_MISO,
        TOUCH_MOSI,
        TOUCH_CS
    );

    ts.begin(touchSPI);

    ts.setRotation(1);

    Serial.println("Touchscreen initialized.");


    // ---------------------------------------------
    // LVGL INITIALIZATION
    // ---------------------------------------------

    lv_init();

    lv_tick_set_cb(my_tick_cb);

    display = lv_display_create(
        SCREEN_WIDTH,
        SCREEN_HEIGHT
    );

    lv_display_set_color_format(
        display,
        LV_COLOR_FORMAT_RGB565
    );

    lv_display_set_buffers(
        display,
        draw_buf,
        NULL,
        sizeof(draw_buf),
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );

    lv_display_set_flush_cb(
        display,
        my_disp_flush
    );


    lv_indev_t *indev = lv_indev_create();

    lv_indev_set_type(
        indev,
        LV_INDEV_TYPE_POINTER
    );

    lv_indev_set_read_cb(
        indev,
        my_touchpad_read
    );


    // ---------------------------------------------
    // LOAD SAVED SETTINGS
    // ---------------------------------------------

    loadSettings();


    // ---------------------------------------------
    // CREATE USER INTERFACE
    // ---------------------------------------------

    createUI();

    Serial.println("LVGL initialized.");


    // ---------------------------------------------
    // FLOWER CARE BLE INITIALIZATION
    // ---------------------------------------------

    Serial.println("Initializing Flower Care BLE...");

    flowerCare = new FlowerCare();

    if (flowerCare->deviceFound()) {
        Serial.println("Flower Care device found.");
    } else {
        Serial.println("Flower Care device not found yet.");
        lv_label_set_text(
            mainDataLabel,
            "Waiting for Flower Care...\n"
            "No successful measurement yet."
        );
    }
}


// =====================================================
// UPDATE MAIN TAB FROM CACHED VALUES
// =====================================================

void updateMainDisplay() {
    if (!hasValidReading) {
        return;
    }

    unsigned long ageSeconds =
        (millis() - lastSuccessfulRead) / 1000UL;

    char ageText[40];
    if (ageSeconds < 60) {
        snprintf(ageText, sizeof(ageText), "just now");
    } else {
        snprintf(ageText, sizeof(ageText), "%lu min ago", ageSeconds / 60UL);
    }

    char displayText[360];
    snprintf(
        displayText,
        sizeof(displayText),
        "Flower Care\n\n"
        "Name: %s\n"
        "MAC: %s\n"
        "Battery: %d %%\n\n"
        "Temperature: %.1f C\n"
        "Brightness: %lu lux\n"
        "Soil moisture: %u %%\n"
        "Conductivity: %u uS/cm\n\n"
        "Last update: %s",
        flowerCare->getName().c_str(),
        flowerCare->getMacAddress().c_str(),
        cachedBattery,
        cachedTemperature,
        (unsigned long)cachedBrightness,
        cachedMoisture,
        cachedConductivity,
        ageText
    );

    lv_label_set_text(mainDataLabel, displayText);
}


// =====================================================
// RELAY CONTROL
// =====================================================

void startRelay() {
    if (relayDurationSeconds <= 0) {
        Serial.println("[RELAY] Duration is 0 seconds; relay remains OFF.");
        return;
    }

    if (relayActive) {
        Serial.println("[RELAY] Already active; no new activation.");
        return;
    }

    activeRelayDuration = (unsigned long)relayDurationSeconds * 1000UL;
    relayStartedAt = millis();
    relayActive = true;
    digitalWrite(RELAY_PIN, HIGH);

    Serial.printf(
        "[RELAY] ON: soil moisture is %u %% (threshold %d %%), duration %d seconds.\n",
        cachedMoisture,
        moistureThreshold,
        relayDurationSeconds
    );
}


void updateRelay() {
    if (
        relayActive &&
        millis() - relayStartedAt >= activeRelayDuration
    ) {
        digitalWrite(RELAY_PIN, LOW);
        relayActive = false;
        Serial.println("[RELAY] OFF: configured watering duration reached.");
    }
}


// =====================================================
// LOOP
// =====================================================

void loop() {
    static unsigned long lastMeasurement = 0;
    static unsigned long lastDisplayRefresh = 0;
    static bool firstMeasurement = true;

    // First measurement immediately, then one measurement every 10 minutes.
    if (
        firstMeasurement ||
        millis() - lastMeasurement >= MEASUREMENT_INTERVAL
    ) {
        firstMeasurement = false;
        lastMeasurement = millis();

        Serial.println();
        Serial.println("======================================");
        Serial.println("Starting 10-minute Flower Care cycle...");
        Serial.println("======================================");

        // Retry scanning if the sensor was not found previously.
        if (flowerCare != nullptr && !flowerCare->deviceFound()) {
            flowerCare->scanBLE();
        }

        if (
            flowerCare != nullptr &&
            flowerCare->deviceFound() &&
            flowerCare->connectToServer()
        ) {
            Serial.println("Reading Flower Care data...");

            int battery = flowerCare->getBatteryLevel();
            RealTimeEntry *data = flowerCare->getRealTimeData();

            if (data != nullptr) {
                // Cache the latest successful measurement in ESP32 RAM.
                cachedBattery = battery;
                cachedTemperature = data->temperature / 10.0f;
                cachedBrightness = data->brightness;
                cachedMoisture = data->moisture;
                cachedConductivity = data->conductivity;
                lastSuccessfulRead = millis();
                hasValidReading = true;

                Serial.printf("Name: %s\n", flowerCare->getName().c_str());
                Serial.printf("MAC address: %s\n", flowerCare->getMacAddress().c_str());
                Serial.printf("Battery level: %d %%\n", cachedBattery);
                Serial.println(data->toString().c_str());

                updateMainDisplay();

                // Evaluate the threshold only after a fresh, successful reading.
                if (cachedMoisture <= moistureThreshold) {
                    startRelay();
                } else {
                    Serial.printf(
                        "[RELAY] OFF: soil moisture %u %% is above threshold %d %%\n",
                        cachedMoisture,
                        moistureThreshold
                    );
                }

                delete data;
            } else {
                Serial.println(
                    "Could not read Flower Care data. Keeping previous values."
                );
            }

            // Disconnect immediately after reading.
            flowerCare->disconnectFromServer();
        } else {
            Serial.println(
                "Flower Care connection failed. Keeping previous values."
            );
        }
    }

    // Switch the relay off when its configured duration has elapsed.
    // This is non-blocking, so LVGL and touchscreen handling continue normally.
    updateRelay();

    // Refresh the age indicator once per minute; cached sensor values stay unchanged.
    if (
        hasValidReading &&
        millis() - lastDisplayRefresh >= 60000UL
    ) {
        lastDisplayRefresh = millis();
        updateMainDisplay();
    }

    // Persist slider changes once the user has stopped adjusting them.
    if (
        settingsDirty &&
        millis() - settingsChangedAt >= SETTINGS_SAVE_DELAY
    ) {
        saveSettings();
    }

    lv_timer_handler();
    delay(5);
}
