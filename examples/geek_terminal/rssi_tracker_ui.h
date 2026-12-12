#pragma once

#include "rssi_tracker.h"

RssiTracker tracker;

AccessPoint trackerTarget;

lv_obj_t *trackerScreen;
lv_obj_t *trackerTargetLabel;
lv_obj_t *trackerValueLabel;
lv_obj_t *trackerStatsLabel;
lv_obj_t *trackerStatusLabel;
lv_obj_t *trackerGraph;

bool trackerActive = false;
bool trackerPaused = false;
bool trackerScanning = false;

uint32_t trackerLastScan = 0;

constexpr uint32_t TRACKER_INTERVAL_MS = 1000;

void createTrackerUI()
{
    trackerScreen = createPage();

    makeLabel(
        trackerScreen, "RSSI TRACKER",
        6, 3, 200,
        &lv_font_montserrat_14,
        COLOR_GREEN
    );

    trackerTargetLabel = makeLabel(
        trackerScreen, "",
        6, 22, 308,
        &lv_font_montserrat_12,
        COLOR_WHITE
    );

    trackerValueLabel = makeLabel(
        trackerScreen, "-- dBm",
        6, 38, 308,
        &lv_font_montserrat_20,
        COLOR_GREEN
    );

    trackerGraph = lv_obj_create(trackerScreen);

    lv_obj_set_pos(trackerGraph, 5, 65);
    lv_obj_set_size(trackerGraph, 310, 60);

    lv_obj_set_style_bg_color(
        trackerGraph, COLOR_CARD, 0
    );

    lv_obj_set_style_bg_opa(
        trackerGraph, LV_OPA_COVER, 0
    );

    lv_obj_set_style_border_width(
        trackerGraph, 0, 0
    );

    lv_obj_set_style_pad_all(
        trackerGraph, 0, 0
    );

    lv_obj_remove_flag(
        trackerGraph, LV_OBJ_FLAG_SCROLLABLE
    );

    trackerStatsLabel = makeLabel(
        trackerScreen, "",
        6, 127, 308,
        &lv_font_montserrat_12,
        COLOR_WHITE
    );

    trackerStatusLabel = makeLabel(
        trackerScreen, "Waiting...",
        6, 140, 308,
        &lv_font_montserrat_12,
        COLOR_CYAN
    );

    makeLabel(
        trackerScreen,
        "BOOT:Pause Hold0:Back",
        6, 154, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );
}

void renderTracker()
{
    int current = tracker.latest();

    if (current == RssiTracker::MISSING)
    {
        lv_label_set_text(
            trackerValueLabel,
            tracker.size()
                ? "NOT FOUND" : "-- dBm"
        );

        lv_obj_set_style_text_color(
            trackerValueLabel, COLOR_GRAY, 0
        );
    }
    else
    {
        lv_label_set_text_fmt(
            trackerValueLabel,
            "%d dBm", current
        );

        lv_color_t color =
            current >= -60 ? COLOR_GREEN :
            current >= -75 ? COLOR_YELLOW :
                             COLOR_RED;

        lv_obj_set_style_text_color(
            trackerValueLabel, color, 0
        );
    }

    if (tracker.validCount())
    {
        lv_label_set_text_fmt(
            trackerStatsLabel,
            "Min:%d Avg:%d Max:%d",
            tracker.minimum(),
            (int)tracker.average(),
            tracker.maximum()
        );
    }
    else
    {
        lv_label_set_text(
            trackerStatsLabel,
            "Min:-- Avg:-- Max:--"
        );
    }

    lv_obj_clean(trackerGraph);

    // Fixed RSSI range: -100 to -30 dBm.
    for (int i = 0; i < tracker.size(); i++)
    {
        int rssi = tracker.at(i);

        if (rssi == RssiTracker::MISSING)
            continue;

        int clamped = std::max(
            -100, std::min(-30, rssi)
        );

        int height =
            1 + (clamped + 100) * 54 / 70;

        int x = 5 + i * 5;

        lv_obj_t *bar =
            lv_obj_create(trackerGraph);

        lv_obj_set_pos(
            bar, x, 57 - height
        );

        lv_obj_set_size(bar, 4, height);

        lv_obj_set_style_bg_color(
            bar,
            rssi >= -60 ? COLOR_GREEN :
            rssi >= -75 ? COLOR_YELLOW :
                          COLOR_RED,
            0
        );

        lv_obj_set_style_bg_opa(
            bar, LV_OPA_COVER, 0
        );

        lv_obj_set_style_border_width(
            bar, 0, 0
        );

        lv_obj_set_style_radius(bar, 0, 0);

        lv_obj_remove_flag(
            bar, LV_OBJ_FLAG_SCROLLABLE
        );
    }

    lv_label_set_text(
        trackerStatusLabel,
        trackerPaused ? "PAUSED" : "TRACKING"
    );
}

void showTracker()
{
    if (accessPoints.empty() ||
        scanning || trackerScanning)
        return;

    if (selectedIndex < 0 ||
        selectedIndex >= (int)accessPoints.size())
        return;

    // Copy the target, do not keep a vector reference.
    trackerTarget = accessPoints[selectedIndex];

    tracker.reset();

    trackerActive = true;
    trackerPaused = false;

    trackerLastScan =
        millis() - TRACKER_INTERVAL_MS;

    currentPage = Page::Tracker;

    lv_label_set_text_fmt(
        trackerTargetLabel,
        "%s | CH %d",
        trackerTarget.bssid.c_str(),
        (int)trackerTarget.channel
    );

    renderTracker();

    lv_screen_load(trackerScreen);

    Serial.printf(
        "[RSSI] Target=%s BSSID=%s CH=%d\n",
        trackerTarget.ssid.c_str(),
        trackerTarget.bssid.c_str(),
        (int)trackerTarget.channel
    );
}

void stopTracker()
{
    // Allow an in-flight scan to finish.
    trackerActive = false;
    trackerPaused = false;
}

void toggleTrackerPause()
{
    trackerPaused = !trackerPaused;

    renderTracker();
}

void finishTrackerScan(int16_t result)
{
    trackerScanning = false;
    trackerLastScan = millis();

    int rssi = RssiTracker::MISSING;

    if (result >= 0)
    {
        for (int i = 0; i < result; i++)
        {
            if (WiFi.BSSIDstr(i).equalsIgnoreCase(
                    trackerTarget.bssid))
            {
                rssi = WiFi.RSSI(i);
                break;
            }
        }
    }

    WiFi.scanDelete();

    if (!trackerActive || trackerPaused)
        return;

    if (result < 0)
    {
        lv_label_set_text(
            trackerStatusLabel, "SCAN ERROR"
        );

        Serial.printf(
            "[RSSI] Scan error: %d\n", result
        );

        return;
    }

    tracker.add(rssi);

    if (rssi == RssiTracker::MISSING)
    {
        Serial.printf(
            "[RSSI] t=%lu Target not found\n",
            (unsigned long)millis()
        );
    }
    else
    {
        Serial.printf(
            "[RSSI] t=%lu RSSI=%d "
            "min=%d avg=%.1f max=%d\n",
            (unsigned long)millis(),
            rssi,
            tracker.minimum(),
            tracker.average(),
            tracker.maximum()
        );
    }

    renderTracker();
}

void updateTracker()
{
    // Always finish an in-flight scan,
    // even after leaving the tracker page.
    if (trackerScanning)
    {
        int16_t result = WiFi.scanComplete();

        if (result != WIFI_SCAN_RUNNING)
            finishTrackerScan(result);

        return;
    }

    if (!trackerActive ||
        trackerPaused || scanning)
        return;

    if (millis() - trackerLastScan <
        TRACKER_INTERVAL_MS)
        return;

    WiFi.scanDelete();

    trackerScanning = true;

    int16_t result = WiFi.scanNetworks(
        true,   // Async
        true,   // Include hidden SSIDs
        true,   // Passive scan
        300,    // Max dwell time in ms
        trackerTarget.channel
    );

    if (result != WIFI_SCAN_RUNNING)
        finishTrackerScan(result);
}
