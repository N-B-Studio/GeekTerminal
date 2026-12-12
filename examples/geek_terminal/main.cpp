#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <algorithm>
#include <vector>

#include "display_hw.h"
#include "button_input.h"
#include "channel_analyser.h"

// ============================================================
// Configuration
// ============================================================

constexpr uint32_t RESCAN_INTERVAL_MS = 10000;
constexpr int VISIBLE_ROWS = 4;

#define COLOR_BG     lv_color_hex(0x0D1117)
#define COLOR_CARD   lv_color_hex(0x161B22)
#define COLOR_GREEN  lv_color_hex(0x00E676)
#define COLOR_CYAN   lv_color_hex(0x00BCD4)
#define COLOR_PURPLE lv_color_hex(0x7C4DFF)
#define COLOR_YELLOW lv_color_hex(0xFFD600)
#define COLOR_RED    lv_color_hex(0xFF1744)
#define COLOR_WHITE  lv_color_hex(0xFFFFFF)
#define COLOR_GRAY   lv_color_hex(0x8B949E)

// ============================================================
// Data model
// ============================================================

struct AccessPoint
{
    String ssid;
    String bssid;
    int32_t rssi;
    int32_t channel;
    wifi_auth_mode_t auth;
};

std::vector<AccessPoint> accessPoints;

enum class Page
{
    Menu,
    Scanner,
    Detail,
    Channel,
    Tracker,
    Frame,
    Diagnostics,
    Rpc,
    Placeholder
};

Page currentPage = Page::Menu;

ButtonInput nextButton(BUTTON_PIN);
ButtonInput selectButton(BUTTON_BOOT);

int menuIndex = 0;
int selectedIndex = 0;
int pageIndex = 0;

constexpr int MENU_COUNT = 6;

const char *menuItems[MENU_COUNT] =
{
    "WiFi Scanner",
    "Channel Analyser",
    "RSSI Tracker",
    "Frame Monitor",
    "Network Diagnostics",
    "System / USB RPC"
};

lv_obj_t *menuScreen;
lv_obj_t *scannerScreen;
lv_obj_t *detailScreen;
lv_obj_t *placeholderScreen;
lv_obj_t *channelScreen;
lv_obj_t *channelBandLabel;
lv_obj_t *channelSummaryLabel;
lv_obj_t *channelStatusLabel;
lv_obj_t *channelChart;

ChannelAnalyser analyser;

bool channelBand5 = false;

void renderChannel();
void showChannel();

lv_obj_t *menuRows[MENU_COUNT];
lv_obj_t *pageLabel;
lv_obj_t *detailLabel;
lv_obj_t *placeholderLabel;

bool hasScanResults = false;
bool scanFailed = false;

void renderResults();
void startScan();
void showScanner();
void updateScanStatus();

int count24 = 0;
int count5 = 0;

bool scanning = false;

uint32_t scanStartedAt = 0;
uint32_t scanFinishedAt = 0;
uint32_t lastStatusUpdate = 0;
uint32_t lastHeartbeat = 0;

// ============================================================
// UI objects
// ============================================================

lv_obj_t *totalLabel;
lv_obj_t *band24Label;
lv_obj_t *band5Label;
lv_obj_t *statusLabel;

lv_obj_t *ssidLabels[VISIBLE_ROWS];
lv_obj_t *bandLabels[VISIBLE_ROWS];
lv_obj_t *channelLabels[VISIBLE_ROWS];
lv_obj_t *rssiLabels[VISIBLE_ROWS];

// ============================================================
// UI helpers
// ============================================================

lv_obj_t *makeLabel(
    lv_obj_t *parent,
    const char *text,
    int x,
    int y,
    int width,
    const lv_font_t *font,
    lv_color_t color)
{
    lv_obj_t *label = lv_label_create(parent);

    lv_obj_set_pos(label, x, y);
    lv_obj_set_width(label, width);

    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_label_set_text(label, text);

    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);

    return label;
}

lv_obj_t *makeCard(
    lv_obj_t *parent,
    int x,
    const char *caption,
    lv_color_t color)
{
    lv_obj_t *card = lv_obj_create(parent);

    lv_obj_set_pos(card, x, 25);
    lv_obj_set_size(card, 100, 42);

    lv_obj_set_style_bg_color(card, COLOR_CARD, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 6, 0);
    lv_obj_set_style_pad_all(card, 0, 0);

    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *value = makeLabel(
        card, "0", 7, 0, 86,
        &lv_font_montserrat_20,
        color
    );

    makeLabel(
        card, caption, 7, 24, 90,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    return value;
}

// ============================================================
// Scanner UI
// ============================================================

void createScannerUI()
{
    scannerScreen = lv_screen_active();
    lv_obj_t *screen = scannerScreen;

    lv_obj_set_style_bg_color(screen, COLOR_BG, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    lv_obj_remove_flag(
        screen,
        LV_OBJ_FLAG_SCROLLABLE
    );

    makeLabel(
        screen, "GEEK TERMINAL", 6, 3, 190,
        &lv_font_montserrat_14,
        COLOR_GREEN
    );

    makeLabel(
        screen, "WIFI SCAN", 235, 4, 85,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    totalLabel = makeCard(
        screen, 5, "TOTAL BSS", COLOR_GREEN
    );

    band24Label = makeCard(
        screen, 110, "2.4 GHz", COLOR_CYAN
    );

    band5Label = makeCard(
        screen, 215, "5 GHz", COLOR_PURPLE
    );

    makeLabel(
        screen, "SSID", 6, 71, 155,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    makeLabel(
        screen, "BAND", 166, 71, 44,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    makeLabel(
        screen, "CH", 214, 71, 30,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    makeLabel(
        screen, "RSSI", 253, 71, 65,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    for (int i = 0; i < VISIBLE_ROWS; i++)
    {
        int y = 87 + i * 15;

        ssidLabels[i] = makeLabel(
            screen, "--", 6, y, 155,
            &lv_font_montserrat_12,
            COLOR_WHITE
        );

        bandLabels[i] = makeLabel(
            screen, "--", 166, y, 44,
            &lv_font_montserrat_12,
            COLOR_CYAN
        );

        channelLabels[i] = makeLabel(
            screen, "--", 214, y, 30,
            &lv_font_montserrat_12,
            COLOR_WHITE
        );

        rssiLabels[i] = makeLabel(
            screen, "--", 253, y, 65,
            &lv_font_montserrat_12,
            COLOR_GREEN
        );
    }

    pageLabel = makeLabel(
        screen, "1/1", 267, 153, 50,
        &lv_font_montserrat_12,
        COLOR_CYAN
    );

    statusLabel = makeLabel(
        screen, "Ready",
        6, 153, 255,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );
}

// ============================================================
// Render scan results
// ============================================================

void renderResults()
{
    int total = static_cast<int>(accessPoints.size());

    if (total == 0)
        selectedIndex = 0;
    else
        selectedIndex = std::max(
            0, std::min(selectedIndex, total - 1)
        );

    pageIndex = selectedIndex / VISIBLE_ROWS;

    int pages = std::max(
        1, (total + VISIBLE_ROWS - 1) / VISIBLE_ROWS
    );

    lv_label_set_text_fmt(
        pageLabel, "%d/%d", pageIndex + 1, pages
    );

    lv_label_set_text_fmt(
        totalLabel, "%d",
        static_cast<int>(accessPoints.size())
    );

    lv_label_set_text_fmt(
        band24Label, "%d", count24
    );

    lv_label_set_text_fmt(
        band5Label, "%d", count5
    );

    for (int i = 0; i < VISIBLE_ROWS; i++)
    {
        int index = pageIndex * VISIBLE_ROWS + i;

        lv_obj_set_style_bg_opa(
            ssidLabels[i], LV_OPA_TRANSP, 0
        );

        lv_obj_set_style_text_color(
            ssidLabels[i], COLOR_WHITE, 0
        );

        if (index >= static_cast<int>(accessPoints.size()))
        {
            lv_label_set_text(ssidLabels[i], "--");
            lv_label_set_text(bandLabels[i], "--");
            lv_label_set_text(channelLabels[i], "--");
            lv_label_set_text(rssiLabels[i], "--");
            continue;
        }

        const AccessPoint &ap = accessPoints[index];

        if (index == selectedIndex)
        {
            lv_obj_set_style_bg_color(
                ssidLabels[i],
                lv_color_hex(0x17392E), 0
            );

            lv_obj_set_style_bg_opa(
                ssidLabels[i], LV_OPA_COVER, 0
            );

            lv_obj_set_style_text_color(
                ssidLabels[i], COLOR_GREEN, 0
            );
        }

        bool is5GHz = ap.channel > 14;

        lv_label_set_text(
            ssidLabels[i],
            ap.ssid.length() ? ap.ssid.c_str() : "<hidden>"
        );

        lv_label_set_text(
            bandLabels[i],
            is5GHz ? "5G" : "2.4G"
        );

        lv_obj_set_style_text_color(
            bandLabels[i],
            is5GHz ? COLOR_PURPLE : COLOR_CYAN,
            0
        );

        lv_label_set_text_fmt(
            channelLabels[i], "%d", (int)ap.channel
        );

        lv_label_set_text_fmt(
            rssiLabels[i], "%d dBm", (int)ap.rssi
        );

        lv_color_t color =
            ap.rssi >= -60 ? COLOR_GREEN :
            ap.rssi >= -75 ? COLOR_YELLOW :
                            COLOR_RED;

        lv_obj_set_style_text_color(
            rssiLabels[i], color, 0
        );
    }
}

// ============================================================
// WiFi scanner
// ============================================================


// ============================================================
// M2 Navigation
// ============================================================

lv_obj_t *createPage()
{
    lv_obj_t *screen = lv_obj_create(NULL);

    lv_obj_set_style_bg_color(screen, COLOR_BG, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);

    lv_obj_remove_flag(
        screen, LV_OBJ_FLAG_SCROLLABLE
    );

    return screen;
}

void renderMenu()
{
    for (int i = 0; i < MENU_COUNT; i++)
    {
        bool active = i == menuIndex;

        lv_obj_set_style_bg_color(
            menuRows[i],
            active ? lv_color_hex(0x17392E) : COLOR_CARD,
            0
        );

        lv_obj_set_style_text_color(
            menuRows[i],
            active ? COLOR_GREEN : COLOR_WHITE,
            0
        );

        lv_label_set_text_fmt(
            menuRows[i],
            "%s %s",
            active ? ">" : " ",
            menuItems[i]
        );
    }
}

void createMenuUI()
{
    menuScreen = createPage();

    makeLabel(
        menuScreen, "GEEK TERMINAL",
        6, 3, 200,
        &lv_font_montserrat_14,
        COLOR_GREEN
    );

    makeLabel(
        menuScreen, "MAIN MENU",
        235, 4, 85,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    for (int i = 0; i < MENU_COUNT; i++)
    {
        menuRows[i] = makeLabel(
            menuScreen,
            menuItems[i],
            6, 24 + i * 21, 308,
            &lv_font_montserrat_14,
            COLOR_WHITE
        );

        lv_obj_set_style_bg_opa(
            menuRows[i], LV_OPA_COVER, 0
        );

        lv_obj_set_style_radius(menuRows[i], 3, 0);
        lv_obj_set_style_pad_left(menuRows[i], 5, 0);
    }

    makeLabel(
        menuScreen, "BTN0: Next | BOOT: Select",
        6, 153, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    renderMenu();
}

const char *authName(wifi_auth_mode_t auth)
{
    switch (auth)
    {
        case WIFI_AUTH_OPEN:
            return "Open";
        case WIFI_AUTH_WEP:
            return "WEP";
        case WIFI_AUTH_WPA_PSK:
            return "WPA";
        case WIFI_AUTH_WPA2_PSK:
            return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK:
            return "WPA/WPA2";
        case WIFI_AUTH_WPA3_PSK:
            return "WPA3";
        case WIFI_AUTH_WPA2_WPA3_PSK:
            return "WPA2/WPA3";
        default:
            return "Other";
    }
}

void createDetailUI()
{
    detailScreen = createPage();

    makeLabel(
        detailScreen, "BSS DETAILS",
        6, 3, 308,
        &lv_font_montserrat_14,
        COLOR_GREEN
    );

    detailLabel = makeLabel(
        detailScreen, "",
        6, 26, 308,
        &lv_font_montserrat_14,
        COLOR_WHITE
    );

    lv_label_set_long_mode(
        detailLabel, LV_LABEL_LONG_WRAP
    );

    makeLabel(
        detailScreen, "Hold BTN0: Back",
        6, 153, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );
}

void createPlaceholderUI()
{
    placeholderScreen = createPage();

    placeholderLabel = makeLabel(
        placeholderScreen, "",
        6, 25, 308,
        &lv_font_montserrat_20,
        COLOR_GREEN
    );

    makeLabel(
        placeholderScreen,
        "Coming in a later milestone",
        6, 70, 308,
        &lv_font_montserrat_14,
        COLOR_GRAY
    );

    makeLabel(
        placeholderScreen,
        "Hold BTN0: Back",
        6, 153, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );
}


// ============================================================
// M3 Channel Analyser
// ============================================================

void createChannelUI()
{
    channelScreen = createPage();

    makeLabel(
        channelScreen, "CHANNEL ANALYSER",
        6, 3, 220,
        &lv_font_montserrat_14,
        COLOR_GREEN
    );

    channelBandLabel = makeLabel(
        channelScreen, "2.4 GHz",
        245, 4, 75,
        &lv_font_montserrat_12,
        COLOR_CYAN
    );

    channelChart = lv_obj_create(channelScreen);

    lv_obj_set_pos(channelChart, 5, 23);
    lv_obj_set_size(channelChart, 310, 100);

    lv_obj_set_style_bg_color(
        channelChart, COLOR_CARD, 0
    );

    lv_obj_set_style_bg_opa(
        channelChart, LV_OPA_COVER, 0
    );

    lv_obj_set_style_border_width(
        channelChart, 0, 0
    );

    lv_obj_set_style_pad_all(
        channelChart, 0, 0
    );

    lv_obj_remove_flag(
        channelChart, LV_OBJ_FLAG_SCROLLABLE
    );

    channelSummaryLabel = makeLabel(
        channelScreen, "",
        6, 125, 308,
        &lv_font_montserrat_12,
        COLOR_WHITE
    );

    channelStatusLabel = makeLabel(
        channelScreen, "",
        6, 139, 308,
        &lv_font_montserrat_12,
        COLOR_CYAN
    );

    makeLabel(
        channelScreen,
        "BTN0:Band BOOT:Scan Hold0:Back",
        6, 154, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );
}

void renderChannel()
{
    analyser.reset();

    for (const auto &ap : accessPoints)
        analyser.add(ap.channel, ap.rssi);

    lv_label_set_text(
        channelBandLabel,
        channelBand5 ? "5 GHz" : "2.4 GHz"
    );

    lv_obj_clean(channelChart);

    std::vector<int> visibleChannels;

    if (!channelBand5)
    {
        for (int ch = 1; ch <= 13; ch++)
            visibleChannels.push_back(ch);
    }
    else
    {
        // Show detected 5 GHz primary channels.
        for (int ch = 15;
             ch <= ChannelAnalyser::MAX_CHANNEL;
             ch++)
        {
            if (analyser.channels[ch].count > 0)
                visibleChannels.push_back(ch);
        }
    }

    int maxCount = 1;

    for (int ch : visibleChannels)
    {
        maxCount = std::max(
            maxCount,
            analyser.channels[ch].count
        );
    }

    int count = visibleChannels.size();

    if (count == 0)
    {
        makeLabel(
            channelChart,
            "No detected channels",
            10, 40, 290,
            &lv_font_montserrat_14,
            COLOR_GRAY
        );
    }
    else if (count > 15)
    {
        makeLabel(
            channelChart,
            "Too many channels - see serial",
            8, 40, 294,
            &lv_font_montserrat_12,
            COLOR_GRAY
        );
    }
    else
    {
        int slot = 300 / count;

        for (int i = 0; i < count; i++)
        {
            int ch = visibleChannels[i];
            int n = analyser.channels[ch].count;

            int height = n * 64 / maxCount;

            if (height < 1)
                height = 1;

            int x = 5 + i * slot;

            lv_obj_t *bar =
                lv_obj_create(channelChart);

            lv_obj_set_pos(
                bar, x + 2, 79 - height
            );

            lv_obj_set_size(
                bar, slot - 4, height
            );

            lv_obj_set_style_bg_color(
                bar,
                n == maxCount
                    ? COLOR_YELLOW : COLOR_CYAN,
                0
            );

            lv_obj_set_style_bg_opa(
                bar, LV_OPA_COVER, 0
            );

            lv_obj_set_style_border_width(
                bar, 0, 0
            );

            lv_obj_set_style_radius(bar, 2, 0);

            lv_obj_remove_flag(
                bar, LV_OBJ_FLAG_SCROLLABLE
            );

            lv_obj_t *value = makeLabel(
                channelChart, "",
                x, 64 - height, slot,
                &lv_font_montserrat_12,
                COLOR_WHITE
            );

            lv_label_set_text_fmt(
                value, "%d", n
            );

            lv_obj_set_style_text_align(
                value, LV_TEXT_ALIGN_CENTER, 0
            );

            lv_obj_t *label = makeLabel(
                channelChart, "",
                x, 83, slot,
                &lv_font_montserrat_12,
                COLOR_GRAY
            );

            lv_label_set_text_fmt(
                label, "%d", ch
            );

            lv_obj_set_style_text_align(
                label, LV_TEXT_ALIGN_CENTER, 0
            );
        }
    }

    lv_label_set_text_fmt(
        channelSummaryLabel,
        "BSS: %d | Peak CH: %d",
        analyser.total(channelBand5),
        analyser.busiest(channelBand5)
    );

    if (scanning)
    {
        lv_label_set_text(
            channelStatusLabel, "Scanning..."
        );
    }
    else if (scanFailed)
    {
        lv_label_set_text(
            channelStatusLabel,
            "Scan failed - BOOT to retry"
        );
    }
    else if (!hasScanResults)
    {
        lv_label_set_text(
            channelStatusLabel, "No scan results"
        );
    }
    else if (!channelBand5 &&
             analyser.total(false) > 0)
    {
        lv_label_set_text_fmt(
            channelStatusLabel,
            "Low overlap candidate: CH %d",
            analyser.preferredChannel24()
        );
    }
    else
    {
        lv_label_set_text(
            channelStatusLabel,
            "BSS count, not airtime"
        );
    }

    Serial.printf(
        "\n[Channel] Band: %s\n",
        channelBand5 ? "5 GHz" : "2.4 GHz"
    );

    Serial.println("CH | BSS | Strongest RSSI");

    for (int ch : visibleChannels)
    {
        const auto &stats = analyser.channels[ch];

        if (stats.count == 0)
            Serial.printf("%3d | 0 | N/A\n", ch);
        else
            Serial.printf(
                "%3d | %d | %d dBm\n",
                ch,
                stats.count,
                stats.strongestRssi
            );
    }

    if (!channelBand5)
    {
        for (int ch : {1, 6, 11})
        {
            Serial.printf(
                "CH %d overlap score: %.2f\n",
                ch,
                analyser.overlapScore24(ch)
            );
        }
    }
}

void showChannel()
{
    currentPage = Page::Channel;

    renderChannel();

    lv_screen_load(channelScreen);

    if (!hasScanResults && !scanning)
        startScan();
}


void showMenu()
{
    currentPage = Page::Menu;
    renderMenu();
    lv_screen_load(menuScreen);
}

void showScanner()
{
    currentPage = Page::Scanner;

    renderResults();
    updateScanStatus();

    lv_screen_load(scannerScreen);
}

void showDetail()
{
    if (accessPoints.empty())
        return;

    if (selectedIndex >=
        static_cast<int>(accessPoints.size()))
        return;

    const AccessPoint &ap =
        accessPoints[selectedIndex];

    lv_label_set_text_fmt(
        detailLabel,
        "SSID: %s\n"
        "BSSID: %s\n"
        "Band: %s\n"
        "Channel: %d\n"
        "RSSI: %d dBm\n"
        "Auth: %s (%d)",
        ap.ssid.length()
            ? ap.ssid.c_str() : "<hidden>",
        ap.bssid.c_str(),
        ap.channel > 14 ? "5 GHz" : "2.4 GHz",
        (int)ap.channel,
        (int)ap.rssi,
        authName(ap.auth),
        (int)ap.auth
    );

    currentPage = Page::Detail;
    lv_screen_load(detailScreen);
}

#include "rssi_tracker_ui.h"
#include "frame_monitor_ui.h"
#include "network_diagnostics_ui.h"
#include "usb_rpc.h"

bool trackerSelectionMode = false;

void handleNext(ButtonEvent event)
{
    if (event == ButtonEvent::None)
        return;

    Serial.printf(
        "[BTN0] %s\n",
        event == ButtonEvent::ShortPress
            ? "Short" : "Long"
    );

    if (event == ButtonEvent::LongPress)
    {
        if (currentPage == Page::Diagnostics)
        {
            if (!diagRunning.load())
                showMenu();
            else
                lv_label_set_text(
                    diagStatus,
                    "Wait for tests to finish"
                );
        }
        else if (currentPage == Page::Frame)
        {
            if (stopFrameMonitor())
                showMenu();
        }
        else if (currentPage == Page::Tracker)
        {
            stopTracker();
            trackerSelectionMode = false;
            showMenu();
        }
        else if (currentPage == Page::Detail)
        {
            showScanner();
        }
        else
        {
            trackerSelectionMode = false;
            showMenu();
        }

        return;
    }

    if (currentPage == Page::Menu)
    {
        menuIndex = (menuIndex + 1) % MENU_COUNT;
        renderMenu();
    }
    else if (currentPage == Page::Diagnostics)
    {
        toggleDiagnosticsPage();
    }
    else if (currentPage == Page::Frame)
    {
        nextFrameChannel();
    }
    else if (currentPage == Page::Channel)
    {
        channelBand5 = !channelBand5;
        renderChannel();
    }
    else if (currentPage == Page::Scanner &&
             !accessPoints.empty())
    {
        selectedIndex =
            (selectedIndex + 1) % accessPoints.size();

        renderResults();
    }
}

void handleSelect(ButtonEvent event)
{
    if (event == ButtonEvent::None)
        return;

    Serial.printf(
        "[BOOT] %s\n",
        event == ButtonEvent::ShortPress
            ? "Short" : "Long"
    );

    if (event == ButtonEvent::LongPress)
    {
        if (currentPage == Page::Diagnostics)
        {
            startDiagnostics();
            return;
        }

        if (currentPage == Page::Frame)
        {
            toggleFrameMode();
            return;
        }

        if (currentPage == Page::Tracker)
        {
            toggleTrackerPause();
            return;
        }

        if (currentPage == Page::Channel)
        {
            startScan();
            return;
        }

        if (currentPage == Page::Scanner ||
            currentPage == Page::Detail)
        {
            showScanner();
            startScan();
        }

        return;
    }

    if (currentPage == Page::Menu)
    {
        if (menuIndex == 0)
        {
            trackerSelectionMode = false;
            showScanner();

            if (!hasScanResults && !scanning)
                startScan();
        }
        else if (menuIndex == 1)
        {
            showChannel();
        }
        else if (menuIndex == 2)
        {
            trackerSelectionMode = true;

            showScanner();

            updateScanStatus();

            if (!hasScanResults && !scanning)
                startScan();
        }
        else if (menuIndex == 3)
        {
            showFrameMonitor();
        }
        else if (menuIndex == 4)
        {
            showDiagnostics();
        }
        else if (menuIndex == 5)
        {
            showRpcUI();
        }
        else
        {
            lv_label_set_text(
                placeholderLabel,
                menuItems[menuIndex]
            );

            currentPage = Page::Placeholder;
            lv_screen_load(placeholderScreen);
        }
    }
    else if (currentPage == Page::Diagnostics)
    {
        startDiagnostics();
    }
    else if (currentPage == Page::Frame)
    {
        toggleFrameMonitor();
    }
    else if (currentPage == Page::Tracker)
    {
        toggleTrackerPause();
    }
    else if (currentPage == Page::Channel)
    {
        startScan();
    }
    else if (currentPage == Page::Scanner)
    {
        // Do not open a detail page while its
        // underlying scan results may change.
        if (!scanning && !trackerScanning)
        {
            if (trackerSelectionMode)
                showTracker();
            else
                showDetail();
        }
    }
}

void updateButtons()
{
    handleNext(nextButton.update());
    handleSelect(selectButton.update());
}


void finishScan(int16_t result)
{
    scanning = false;
    scanFinishedAt = millis();
    scanFailed = result < 0;

    if (result < 0)
    {
        Serial.printf(
            "[WiFi] Scan failed: %d\n", result
        );

        lv_label_set_text(
            statusLabel, "Failed | Hold BOOT to retry"
        );

        WiFi.scanDelete();

        if (currentPage == Page::Channel)
            renderChannel();

        return;
    }

    accessPoints.clear();

    hasScanResults = true;
    selectedIndex = 0;
    pageIndex = 0;

    count24 = 0;
    count5 = 0;

    accessPoints.reserve(result);

    for (int i = 0; i < result; i++)
    {
        AccessPoint ap;

        ap.ssid = WiFi.SSID(i);
        ap.bssid = WiFi.BSSIDstr(i);
        ap.rssi = WiFi.RSSI(i);
        ap.channel = WiFi.channel(i);
        ap.auth = WiFi.encryptionType(i);

        if (ap.channel > 14)
            count5++;
        else if (ap.channel >= 1)
            count24++;

        accessPoints.push_back(ap);
    }

    WiFi.scanDelete();

    std::sort(
        accessPoints.begin(),
        accessPoints.end(),
        [](const AccessPoint &a, const AccessPoint &b)
        {
            return a.rssi > b.rssi;
        }
    );

    Serial.printf(
        "\n[WiFi] Scan complete: %d BSS, %lu ms\n",
        result,
        (unsigned long)(scanFinishedAt - scanStartedAt)
    );

    Serial.printf(
        "[WiFi] 2.4GHz=%d 5GHz=%d\n",
        count24, count5
    );

    for (const auto &ap : accessPoints)
    {
        Serial.printf(
            "%-24s %-18s CH=%3d RSSI=%4d %s\n",
            ap.ssid.c_str(),
            ap.bssid.c_str(),
            (int)ap.channel,
            (int)ap.rssi,
            ap.channel > 14 ? "5GHz" : "2.4GHz"
        );
    }

    renderResults();

    updateScanStatus();

    if (currentPage == Page::Channel)
        renderChannel();
}

void startScan()
{
    if (scanning || trackerScanning ||
        trackerActive || frameMonitor.active() ||
        diagRunning.load())
        return;

    WiFi.scanDelete();

    scanning = true;
    scanFailed = false;
    scanStartedAt = millis();

    if (currentPage == Page::Channel)
    {
        lv_label_set_text(
            channelStatusLabel, "Scanning..."
        );
    }

    Serial.println("[WiFi] Starting async scan");

    lv_label_set_text(
        statusLabel,
        "Scanning 2.4 / 5 GHz..."
    );

    int16_t result = WiFi.scanNetworks(
        true,   // asynchronous
        true    // include hidden SSIDs
    );

    if (result != WIFI_SCAN_RUNNING)
    {
        finishScan(result);
    }
}


void updateScanStatus()
{
    if (scanning)
    {
        lv_label_set_text_fmt(
            statusLabel,
            "Scanning... %lu s",
            (unsigned long)(
                (millis() - scanStartedAt) / 1000
            )
        );
    }
    else if (scanFailed)
    {
        lv_label_set_text(
            statusLabel, "Failed | Hold BOOT to retry"
        );
    }
    else if (hasScanResults)
    {
        lv_label_set_text(
            statusLabel,
            trackerSelectionMode
                ? "BOOT: Track selected BSS"
                : "Hold BOOT: Rescan"
        );
    }
    else
    {
        lv_label_set_text(statusLabel, "Ready");
    }
}

void updateScanner()
{
    if (!scanning)
        return;

    int16_t result = WiFi.scanComplete();

    if (result != WIFI_SCAN_RUNNING)
    {
        finishScan(result);
        return;
    }

    uint32_t now = millis();

    if (now - lastStatusUpdate >= 1000)
    {
        lastStatusUpdate = now;
        updateScanStatus();

        if (currentPage == Page::Channel)
        {
            lv_label_set_text_fmt(
                channelStatusLabel,
                "Scanning... %lu s",
                (unsigned long)(
                    (now - scanStartedAt) / 1000
                )
            );
        }
    }
}

// ============================================================
// Main application
// ============================================================

void setup()
{
    Serial.begin(115200);
    delay(2000);

    Serial.println("\n==========================");
    Serial.println("GeekTerminal WiFi Scanner");
    Serial.println("==========================");

    Serial.println("[LCD] Initialising PWM");
    lcd_pwm_init();

    Serial.println("[LCD] Initialising panel");
    lcd_init();

    Serial.println("[LVGL] Initialising");
    lvgl_init();

    createScannerUI();
    createMenuUI();
    createDetailUI();
    createPlaceholderUI();
    createChannelUI();
    createTrackerUI();
    createFrameUI();
    createDiagnosticsUI();
    createRpcUI();

    nextButton.begin();
    selectButton.begin();

    showMenu();

    lv_timer_handler();

    set_lcd_brightness(255);

    Serial.println("[LCD] Scanner UI ready");

    // Display UI before starting WiFi.
    for (int i = 0; i < 20; i++)
    {
        lv_timer_handler();
        delay(5);
    }

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false, false);

    // Explicitly enable dual-band operation on ESP32-C5.
    esp_err_t err = esp_wifi_set_band_mode(
        WIFI_BAND_MODE_AUTO
    );

    Serial.printf(
        "[WiFi] Band mode: %s\n",
        esp_err_to_name(err)
    );

    delay(100);

    Serial.println("[M2] Main menu ready");
}

void loop()
{
    lv_timer_handler();

    updateScanner();
    updateTracker();
    updateFrameMonitor();
    updateDiagnostics();
    updateUsbRpc();
    updateRpcUI();
    updateButtons();

    uint32_t now = millis();

    if (now - lastHeartbeat >= 5000)
    {
        lastHeartbeat = now;

        Serial.printf(
            "[System] Uptime=%lu s Heap=%u PSRAM=%u Scan=%s\n",
            (unsigned long)(now / 1000),
            (unsigned int)ESP.getFreeHeap(),
            (unsigned int)ESP.getFreePsram(),
            scanning ? "running" : "idle"
        );
    }

    delay(5);
}
