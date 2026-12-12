#pragma once

#include "frame_monitor.h"

FrameMonitor frameMonitor;

lv_obj_t *frameScreen;
lv_obj_t *frameChannelLabel;
lv_obj_t *frameModeLabel;
lv_obj_t *frameStatsLabel;
lv_obj_t *frameStatusLabel;

constexpr uint8_t FRAME_CHANNELS[] =
{
    1, 6, 11, 36, 40, 44, 48
};

constexpr int FRAME_CHANNEL_COUNT =
    sizeof(FRAME_CHANNELS) /
    sizeof(FRAME_CHANNELS[0]);

int frameChannelIndex = 0;

bool frameLabMode = false;

uint32_t frameLastUpdate = 0;

void createFrameUI()
{
    frameScreen = createPage();

    makeLabel(
        frameScreen, "FRAME MONITOR",
        6, 3, 220,
        &lv_font_montserrat_14,
        COLOR_GREEN
    );

    frameChannelLabel = makeLabel(
        frameScreen, "CH 1",
        245, 4, 70,
        &lv_font_montserrat_12,
        COLOR_CYAN
    );

    frameModeLabel = makeLabel(
        frameScreen, "SURVEY / BEACON",
        6, 23, 308,
        &lv_font_montserrat_14,
        COLOR_CYAN
    );

    frameStatsLabel = makeLabel(
        frameScreen, "Ready",
        6, 44, 308,
        &lv_font_montserrat_14,
        COLOR_WHITE
    );

    lv_label_set_long_mode(
        frameStatsLabel, LV_LABEL_LONG_WRAP
    );

    frameStatusLabel = makeLabel(
        frameScreen, "STOPPED",
        6, 126, 308,
        &lv_font_montserrat_12,
        COLOR_GREEN
    );

    makeLabel(
        frameScreen,
        "BTN0:CH BOOT:Start/Stop",
        6, 140, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );

    makeLabel(
        frameScreen,
        "Hold BOOT:Mode Hold0:Back",
        6, 154, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );
}

void renderFrameConfig()
{
    lv_label_set_text_fmt(
        frameChannelLabel,
        "CH %d",
        FRAME_CHANNELS[frameChannelIndex]
    );

    lv_label_set_text(
        frameModeLabel,
        frameLabMode
            ? "LAB / AUTHORISED ONLY"
            : "SURVEY / BEACON"
    );

    lv_label_set_text(
        frameStatusLabel,
        frameMonitor.active()
            ? "MONITORING"
            : "STOPPED"
    );
}

bool stopFrameMonitor()
{
    esp_err_t err = frameMonitor.stop();

    renderFrameConfig();

    if (err != ESP_OK)
    {
        lv_label_set_text(
            frameStatusLabel,
            esp_err_to_name(err)
        );

        return false;
    }

    Serial.println("[Frame] Stopped");

    return true;
}

void showFrameMonitor()
{
    frameLabMode = false;

    currentPage = Page::Frame;

    renderFrameConfig();

    lv_label_set_text(
        frameStatsLabel,
        "Press BOOT to start"
    );

    lv_screen_load(frameScreen);
}

void toggleFrameMonitor()
{
    if (frameMonitor.active())
    {
        stopFrameMonitor();
        return;
    }

    if (scanning ||
        trackerScanning ||
        trackerActive)
    {
        lv_label_set_text(
            frameStatusLabel,
            "Radio busy - retry"
        );

        return;
    }

    uint8_t channel =
        FRAME_CHANNELS[frameChannelIndex];

    esp_err_t err =
        frameMonitor.start(channel, frameLabMode);

    if (err != ESP_OK)
    {
        lv_label_set_text(
            frameStatusLabel,
            esp_err_to_name(err)
        );

        Serial.printf(
            "[Frame] Start failed: %s\n",
            esp_err_to_name(err)
        );

        return;
    }

    frameLastUpdate = millis();

    lv_label_set_text(
        frameStatsLabel, "Collecting..."
    );

    renderFrameConfig();

    Serial.printf(
        "[Frame] Started CH=%u mode=%s\n",
        channel,
        frameLabMode ? "LAB" : "SURVEY"
    );
}

void nextFrameChannel()
{
    if (frameMonitor.active())
    {
        if (!stopFrameMonitor())
            return;
    }

    frameChannelIndex =
        (frameChannelIndex + 1) %
        FRAME_CHANNEL_COUNT;

    lv_label_set_text(
        frameStatsLabel,
        "Press BOOT to start"
    );

    renderFrameConfig();
}

void toggleFrameMode()
{
    if (frameMonitor.active())
    {
        if (!stopFrameMonitor())
            return;
    }

    frameLabMode = !frameLabMode;

    lv_label_set_text(
        frameStatsLabel,
        frameLabMode
            ? "Use authorised lab only.\n"
              "Press BOOT to start."
            : "Beacon-only statistics.\n"
              "Press BOOT to start."
    );

    renderFrameConfig();
}

void updateFrameMonitor()
{
    if (!frameMonitor.active())
        return;

    uint32_t now = millis();

    uint32_t elapsed = now - frameLastUpdate;

    if (elapsed < 1000)
        return;

    frameLastUpdate = now;

    FrameStats stats = frameMonitor.snapshot();

    float scale = 1000.0f / elapsed;

    if (frameLabMode)
    {
        lv_label_set_text_fmt(
            frameStatsLabel,
            "Frames/s: %lu | Beacon: %lu\n"
            "Mgmt: %lu | Ctrl: %lu\n"
            "Data: %lu\n"
            "Data Retry: %d%%",
            (unsigned long)(stats.total() * scale),
            (unsigned long)(stats.beacon * scale),
            (unsigned long)(stats.management * scale),
            (unsigned long)(stats.control * scale),
            (unsigned long)(stats.data * scale),
            (int)stats.retryPercent()
        );
    }
    else
    {
        lv_label_set_text_fmt(
            frameStatsLabel,
            "Beacon/s: %lu\n"
            "Passive survey\n"
            "Channel: %d",
            (unsigned long)(stats.beacon * scale),
            FRAME_CHANNELS[frameChannelIndex]
        );
    }

    Serial.printf(
        "[Frame] CH=%u interval=%lu ms "
        "mgmt=%lu ctrl=%lu data=%lu "
        "beacon=%lu retry=%lu retry_pct=%.1f\n",
        FRAME_CHANNELS[frameChannelIndex],
        (unsigned long)elapsed,
        (unsigned long)stats.management,
        (unsigned long)stats.control,
        (unsigned long)stats.data,
        (unsigned long)stats.beacon,
        (unsigned long)stats.retry,
        stats.retryPercent()
    );
}
