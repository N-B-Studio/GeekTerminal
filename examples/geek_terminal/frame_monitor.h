#pragma once

#include <Arduino.h>
#include <esp_wifi.h>
#include <atomic>

struct FrameStats
{
    uint32_t management = 0;
    uint32_t control = 0;
    uint32_t data = 0;
    uint32_t beacon = 0;
    uint32_t retry = 0;

    uint32_t total() const
    {
        return management + control + data;
    }

    float retryPercent() const
    {
        return data
            ? 100.0f * retry / data
            : 0.0f;
    }
};

class FrameMonitor
{
private:
    inline static std::atomic<uint32_t> management{0};
    inline static std::atomic<uint32_t> control{0};
    inline static std::atomic<uint32_t> data{0};
    inline static std::atomic<uint32_t> beacon{0};
    inline static std::atomic<uint32_t> retry{0};

    inline static std::atomic<bool> accepting{false};
    inline static std::atomic<bool> labMode{false};

    bool running = false;

    static void receive(
        void *buffer,
        wifi_promiscuous_pkt_type_t type)
    {
        if (!buffer ||
            !accepting.load(std::memory_order_relaxed))
            return;

        if (type != WIFI_PKT_MGMT &&
            type != WIFI_PKT_CTRL &&
            type != WIFI_PKT_DATA)
            return;

        const auto *packet =
            static_cast<const wifi_promiscuous_pkt_t *>(
                buffer
            );

        if (packet->rx_ctrl.sig_len < 2)
            return;

        const uint8_t fc0 = packet->payload[0];
        const uint8_t fc1 = packet->payload[1];

        const bool isBeacon =
            type == WIFI_PKT_MGMT &&
            ((fc0 >> 4) & 0x0F) == 8;

        if (isBeacon)
            beacon.fetch_add(
                1, std::memory_order_relaxed
            );

        if (!labMode.load(std::memory_order_relaxed))
        {
            if (isBeacon)
                management.fetch_add(
                    1, std::memory_order_relaxed
                );

            return;
        }

        switch (type)
        {
            case WIFI_PKT_MGMT:
                management.fetch_add(
                    1, std::memory_order_relaxed
                );
                break;

            case WIFI_PKT_CTRL:
                control.fetch_add(
                    1, std::memory_order_relaxed
                );
                break;

            case WIFI_PKT_DATA:
                data.fetch_add(
                    1, std::memory_order_relaxed
                );

                if (fc1 & 0x08)
                    retry.fetch_add(
                        1, std::memory_order_relaxed
                    );
                break;

            default:
                break;
        }
    }

public:
    bool active() const
    {
        return running;
    }

    FrameStats snapshot()
    {
        FrameStats result;

        result.management = management.exchange(0);
        result.control = control.exchange(0);
        result.data = data.exchange(0);
        result.beacon = beacon.exchange(0);
        result.retry = retry.exchange(0);

        return result;
    }

    esp_err_t stop()
    {
        accepting.store(false);

        if (!running)
            return ESP_OK;

        esp_err_t err =
            esp_wifi_set_promiscuous(false);

        if (err == ESP_OK)
            running = false;

        return err;
    }

    esp_err_t start(uint8_t channel, bool lab)
    {
        esp_err_t err = stop();

        if (err != ESP_OK)
            return err;

        snapshot();

        labMode.store(lab);

        wifi_promiscuous_filter_t filter = {};

        filter.filter_mask =
            WIFI_PROMIS_FILTER_MASK_MGMT;

        if (lab)
        {
            filter.filter_mask |=
                WIFI_PROMIS_FILTER_MASK_CTRL |
                WIFI_PROMIS_FILTER_MASK_DATA;
        }

        err = esp_wifi_set_channel(
            channel, WIFI_SECOND_CHAN_NONE
        );

        if (err != ESP_OK)
            return err;

        err = esp_wifi_set_promiscuous_filter(
            &filter
        );

        if (err != ESP_OK)
            return err;

        err = esp_wifi_set_promiscuous_rx_cb(
            receive
        );

        if (err != ESP_OK)
            return err;

        accepting.store(true);

        err = esp_wifi_set_promiscuous(true);

        if (err != ESP_OK)
        {
            accepting.store(false);
            return err;
        }

        running = true;

        return ESP_OK;
    }
};
