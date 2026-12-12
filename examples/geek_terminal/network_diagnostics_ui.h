#pragma once

#include "network_diagnostics.h"
#include <atomic>

lv_obj_t *diagScreen;
lv_obj_t *diagTitle;
lv_obj_t *diagBody;
lv_obj_t *diagStatus;

DiagnosticResult diagResult;

std::atomic<bool> diagRunning{false};
std::atomic<bool> diagReady{false};

bool diagHasResult = false;
bool diagIpPage = false;

void createDiagnosticsUI()
{
    diagScreen = createPage();

    diagTitle = makeLabel(
        diagScreen, "NETWORK DIAGNOSTICS",
        6, 3, 308,
        &lv_font_montserrat_14,
        COLOR_GREEN
    );

    diagBody = makeLabel(
        diagScreen, "Press BOOT to run tests",
        6, 23, 308,
        &lv_font_montserrat_12,
        COLOR_WHITE
    );

    lv_label_set_long_mode(
        diagBody, LV_LABEL_LONG_WRAP
    );

    diagStatus = makeLabel(
        diagScreen, "READY",
        6, 136, 308,
        &lv_font_montserrat_12,
        COLOR_CYAN
    );

    makeLabel(
        diagScreen,
        "BTN0:Page BOOT:Run Hold0:Back",
        6, 153, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );
}

String formatDiagPing(const PingResult &p)
{
    if (!p.completed || !p.sent)
        return "ERROR";

    if (!p.received)
        return "No reply (100% loss)";

    return String(p.averageMs) +
           "ms / " +
           String(p.lossPercent()) +
           "% loss";
}

void renderDiagnostics()
{
    if (!diagHasResult)
        return;

    if (!diagResult.connected)
    {
        lv_label_set_text(
            diagBody,
            "WiFi / DHCP: FAIL\n"
            "Check SSID, password and AP."
        );

        return;
    }

    if (diagIpPage)
    {
        lv_label_set_text(
            diagTitle, "IP CONFIGURATION"
        );

        lv_label_set_text_fmt(
            diagBody,
            "SSID: %s\n"
            "IP: %s\n"
            "Gateway: %s\n"
            "Subnet: %s\n"
            "DNS: %s\n"
            "RSSI: %d dBm",
            diagResult.ssid,
            diagResult.ip,
            diagResult.gateway,
            diagResult.subnet,
            diagResult.dns,
            (int)diagResult.rssi
        );
    }
    else
    {
        lv_label_set_text(
            diagTitle, "NETWORK DIAGNOSTICS"
        );

        String gateway =
            formatDiagPing(
                diagResult.gatewayPing
            );

        String internet =
            formatDiagPing(
                diagResult.internetPing
            );

        lv_label_set_text_fmt(
            diagBody,
            "WiFi/DHCP: OK (%lu ms)\n"
            "Gateway: %s\n"
            "Internet: %s\n"
            "DNS: %s (%lu ms)\n"
            "TCP: %s (%lu ms)",
            (unsigned long)diagResult.connectMs,
            gateway.c_str(),
            internet.c_str(),
            diagResult.dnsOk ? "OK" : "FAIL",
            (unsigned long)diagResult.dnsMs,
            diagResult.tcpOk ? "OK" : "FAIL",
            (unsigned long)diagResult.tcpMs
        );
    }
}

void diagnosticsWorker(void *args)
{
    diagResult = runNetworkDiagnostics();

    diagReady.store(true);

    vTaskDelete(nullptr);
}

void startDiagnostics()
{
    if (diagRunning.load())
        return;

    if (scanning ||
        trackerScanning ||
        trackerActive ||
        frameMonitor.active())
    {
        lv_label_set_text(
            diagStatus, "Radio busy - retry"
        );

        return;
    }

    diagReady.store(false);
    diagRunning.store(true);

    diagHasResult = false;
    diagIpPage = false;

    lv_label_set_text(
        diagTitle, "NETWORK DIAGNOSTICS"
    );

    lv_label_set_text(
        diagBody,
        "Running WiFi / DHCP / Ping\n"
        "DNS / TCP connectivity tests..."
    );

    lv_label_set_text(
        diagStatus, "RUNNING..."
    );

    BaseType_t status = xTaskCreate(
        diagnosticsWorker,
        "network_diag",
        8192,
        nullptr,
        1,
        nullptr
    );

    if (status != pdPASS)
    {
        diagRunning.store(false);

        lv_label_set_text(
            diagStatus, "Task creation failed"
        );
    }
}

void showDiagnostics()
{
    currentPage = Page::Diagnostics;

    lv_screen_load(diagScreen);

    if (!diagRunning.load())
        renderDiagnostics();
}

void toggleDiagnosticsPage()
{
    if (diagRunning.load())
        return;

    diagIpPage = !diagIpPage;

    renderDiagnostics();
}

void updateDiagnostics()
{
    if (!diagReady.exchange(false))
        return;

    diagHasResult = true;

    diagRunning.store(false);

    renderDiagnostics();

    lv_label_set_text(
        diagStatus,
        diagResult.connected
            ? "DONE / WiFi disconnected"
            : "CONNECTION FAILED"
    );

    Serial.printf(
        "[Diag] WiFi=%d IP=%s RSSI=%d\n",
        diagResult.connected,
        diagResult.ip,
        (int)diagResult.rssi
    );

    Serial.printf(
        "[Diag] Gateway: %s\n",
        formatDiagPing(
            diagResult.gatewayPing
        ).c_str()
    );

    Serial.printf(
        "[Diag] Internet: %s\n",
        formatDiagPing(
            diagResult.internetPing
        ).c_str()
    );

    Serial.printf(
        "[Diag] DNS=%d IP=%s time=%lu ms\n",
        diagResult.dnsOk,
        diagResult.resolvedIp,
        (unsigned long)diagResult.dnsMs
    );

    Serial.printf(
        "[Diag] TCP=%d time=%lu ms\n",
        diagResult.tcpOk,
        (unsigned long)diagResult.tcpMs
    );
}
