#pragma once

#include <ArduinoJson.h>

constexpr size_t RPC_MAX_LINE = 2048;

char rpcBuffer[RPC_MAX_LINE + 1];
size_t rpcLength = 0;
bool rpcOverflow = false;

lv_obj_t *rpcScreen;
lv_obj_t *rpcStatusLabel;

uint32_t rpcRequestCount = 0;

const char *RPC_METHODS[] =
{
    "system.info",
    "system.status",
    "system.get_capabilities",
    "wifi.scan",
    "wifi.results",
    "wifi.channels",
    "rssi.start",
    "rssi.status",
    "rssi.stop",
    "diagnostics.run",
    "diagnostics.result"
};

bool rpcRadioBusy()
{
    return scanning ||
           trackerScanning ||
           trackerActive ||
           frameMonitor.active() ||
           diagRunning.load();
}

void rpcError(
    JsonDocument &response,
    int code,
    const char *message)
{
    response.remove("result");

    response["error"]["code"] = code;
    response["error"]["message"] = message;
}

void rpcWrite(JsonDocument &response)
{
    serializeJson(response, Serial);
    Serial.println();
}

void rpcPingResult(
    JsonObject obj,
    const PingResult &p)
{
    obj["completed"] = p.completed;
    obj["sent"] = p.sent;
    obj["received"] = p.received;

    if (p.received)
        obj["average_ms"] = p.averageMs;
    else
        obj["average_ms"] = nullptr;

    if (p.sent)
        obj["loss_percent"] = p.lossPercent();
    else
        obj["loss_percent"] = nullptr;
}

void dispatchRpc(
    const char *method,
    JsonVariantConst params,
    JsonDocument &response)
{
    JsonObject result =
        response["result"].to<JsonObject>();

    // System information

    if (strcmp(method, "system.info") == 0)
    {
        result["device"] = "GeekTerminal";
        result["version"] = "0.8.0";
        result["chip"] = ESP.getChipModel();
        result["cpu_mhz"] = ESP.getCpuFreqMHz();
        result["free_heap"] = ESP.getFreeHeap();
        result["free_psram"] = ESP.getFreePsram();
        result["uptime_ms"] = millis();
        return;
    }

    if (strcmp(
        method, "system.get_capabilities") == 0)
    {
        JsonArray methods =
            result["methods"].to<JsonArray>();

        for (const char *name : RPC_METHODS)
            methods.add(name);

        result["transport"] = "usb-serial";
        result["framing"] = "ndjson";
        result["protocol"] = "jsonrpc-2.0";
        return;
    }

    if (strcmp(method, "system.status") == 0)
    {
        result["radio_busy"] = rpcRadioBusy();
        result["scanning"] = scanning;
        result["scan_failed"] = scanFailed;
        result["has_scan_results"] = hasScanResults;
        result["tracker_active"] = trackerActive;
        result["tracker_scanning"] = trackerScanning;
        result["frame_active"] = frameMonitor.active();
        result["diagnostics_running"] =
            diagRunning.load();
        result["diagnostics_ready"] = diagHasResult;
        return;
    }

    // WiFi Scanner

    if (strcmp(method, "wifi.scan") == 0)
    {
        if (rpcRadioBusy())
        {
            rpcError(response, -32001, "Radio busy");
            return;
        }

        startScan();

        result["accepted"] = true;
        return;
    }

    if (strcmp(method, "wifi.results") == 0)
    {
        if (scanning || !hasScanResults || scanFailed)
        {
            rpcError(
                response, -32002,
                "No completed scan results"
            );
            return;
        }

        int offset = params["offset"] | 0;
        int limit = params["limit"] | 20;

        if (offset < 0 || limit < 1 || limit > 50)
        {
            rpcError(
                response, -32602,
                "Invalid offset or limit"
            );
            return;
        }

        result["total"] = accessPoints.size();
        result["band24"] = count24;
        result["band5"] = count5;
        result["offset"] = offset;

        JsonArray items =
            result["items"].to<JsonArray>();

        for (
            size_t i = offset;
            i < accessPoints.size() &&
            items.size() < (size_t)limit;
            i++)
        {
            const AccessPoint &ap = accessPoints[i];

            JsonObject item =
                items.add<JsonObject>();

            item["ssid"] = ap.ssid;
            item["bssid"] = ap.bssid;
            item["channel"] = ap.channel;
            item["rssi"] = ap.rssi;
            item["auth"] = authName(ap.auth);
            item["band"] =
                ap.channel > 14 ? "5GHz" : "2.4GHz";
        }

        result["returned"] = items.size();
        return;
    }

    // Channel Analyser

    if (strcmp(method, "wifi.channels") == 0)
    {
        if (scanning || !hasScanResults || scanFailed)
        {
            rpcError(
                response, -32002,
                "No completed scan results"
            );
            return;
        }

        analyser.reset();

        for (const auto &ap : accessPoints)
            analyser.add(ap.channel, ap.rssi);

        result["total24"] = analyser.total(false);
        result["total5"] = analyser.total(true);

        result["peak24"] = analyser.busiest(false);
        result["peak5"] = analyser.busiest(true);

        result["preferred24"] =
            analyser.preferredChannel24();

        JsonArray channels =
            result["channels"].to<JsonArray>();

        for (
            int ch = 1;
            ch <= ChannelAnalyser::MAX_CHANNEL;
            ch++)
        {
            const auto &stats = analyser.channels[ch];

            if (!stats.count)
                continue;

            JsonObject item =
                channels.add<JsonObject>();

            item["channel"] = ch;
            item["count"] = stats.count;
            item["strongest_rssi"] =
                stats.strongestRssi;
        }

        return;
    }

    // RSSI Tracker

    if (strcmp(method, "rssi.start") == 0)
    {
        if (rpcRadioBusy())
        {
            rpcError(response, -32001, "Radio busy");
            return;
        }

        const char *bssid = params["bssid"] | "";

        if (!strlen(bssid))
        {
            rpcError(
                response, -32602,
                "BSSID required"
            );
            return;
        }

        if (!hasScanResults || scanFailed)
        {
            rpcError(
                response, -32002,
                "Run wifi.scan first"
            );
            return;
        }

        int found = -1;

        for (size_t i = 0; i < accessPoints.size(); i++)
        {
            if (accessPoints[i].bssid.equalsIgnoreCase(
                    bssid))
            {
                found = i;
                break;
            }
        }

        if (found < 0)
        {
            rpcError(
                response, -32003,
                "BSSID not in scan results"
            );
            return;
        }

        selectedIndex = found;

        showTracker();

        result["accepted"] = trackerActive;
        result["bssid"] = bssid;
        return;
    }

    if (strcmp(method, "rssi.status") == 0)
    {
        result["active"] = trackerActive;
        result["paused"] = trackerPaused;
        result["bssid"] = trackerTarget.bssid;
        result["channel"] = trackerTarget.channel;
        result["samples"] = tracker.size();
        result["valid_samples"] = tracker.validCount();

        if (tracker.latest() != RssiTracker::MISSING)
            result["latest"] = tracker.latest();
        else
            result["latest"] = nullptr;

        if (tracker.validCount())
        {
            result["min"] = tracker.minimum();
            result["max"] = tracker.maximum();
            result["average"] = tracker.average();
        }

        JsonArray history =
            result["history"].to<JsonArray>();

        for (int i = 0; i < tracker.size(); i++)
        {
            int rssi = tracker.at(i);

            if (rssi == RssiTracker::MISSING)
                history.add(nullptr);
            else
                history.add(rssi);
        }

        return;
    }

    if (strcmp(method, "rssi.stop") == 0)
    {
        stopTracker();

        if (currentPage == Page::Tracker)
            showMenu();

        result["stopped"] = true;
        result["scan_draining"] = trackerScanning;
        return;
    }

    // Network Diagnostics

    if (strcmp(method, "diagnostics.run") == 0)
    {
        if (rpcRadioBusy())
        {
            rpcError(response, -32001, "Radio busy");
            return;
        }

        showDiagnostics();
        startDiagnostics();

        result["accepted"] = diagRunning.load();
        return;
    }

    if (strcmp(method, "diagnostics.result") == 0)
    {
        if (diagRunning.load() || !diagHasResult)
        {
            rpcError(
                response, -32002,
                "Diagnostics result not ready"
            );
            return;
        }

        result["connected"] = diagResult.connected;
        result["ssid"] = diagResult.ssid;
        result["ip"] = diagResult.ip;
        result["gateway"] = diagResult.gateway;
        result["subnet"] = diagResult.subnet;
        result["dns"] = diagResult.dns;
        result["rssi"] = diagResult.rssi;

        result["connect_ms"] = diagResult.connectMs;

        result["dns_ok"] = diagResult.dnsOk;
        result["dns_ms"] = diagResult.dnsMs;
        result["resolved_ip"] = diagResult.resolvedIp;

        result["tcp_ok"] = diagResult.tcpOk;
        result["tcp_ms"] = diagResult.tcpMs;

        rpcPingResult(
            result["gateway_ping"].to<JsonObject>(),
            diagResult.gatewayPing
        );

        rpcPingResult(
            result["internet_ping"].to<JsonObject>(),
            diagResult.internetPing
        );

        return;
    }

    rpcError(response, -32601, "Method not found");
}

void processRpcLine(const char *line)
{
    JsonDocument request;
    JsonDocument response;

    response["jsonrpc"] = "2.0";
    response["id"] = nullptr;

    DeserializationError error =
        deserializeJson(request, line);

    if (error)
    {
        rpcError(response, -32700, "Parse error");
        rpcWrite(response);
        return;
    }

    if (!request.is<JsonObject>() ||
        !request["jsonrpc"].is<const char *>() ||
        strcmp(request["jsonrpc"], "2.0") != 0 ||
        !request["method"].is<const char *>())
    {
        rpcError(response, -32600, "Invalid request");
        rpcWrite(response);
        return;
    }

    // This POC supports requests with IDs only.
    // Notifications are not executed.

    if (!request.containsKey("id"))
        return;

    if (!request["id"].is<long>() &&
        !request["id"].is<const char *>())
    {
        rpcError(response, -32600, "Invalid ID");
        rpcWrite(response);
        return;
    }

    response["id"].set(request["id"]);

    JsonVariantConst params = request["params"];

    if (!params.isNull() &&
        !params.is<JsonObjectConst>())
    {
        rpcError(response, -32602, "Invalid params");
        rpcWrite(response);
        return;
    }

    const char *method = request["method"];

    rpcRequestCount++;

    dispatchRpc(method, params, response);

    rpcWrite(response);
}

void updateUsbRpc()
{
    // Limit work per loop to keep LVGL responsive.

    int budget = 256;

    while (Serial.available() && budget-- > 0)
    {
        char c = Serial.read();

        if (c == '\r')
            continue;

        if (c == '\n')
        {
            if (rpcOverflow)
            {
                JsonDocument response;

                response["jsonrpc"] = "2.0";
                response["id"] = nullptr;

                rpcError(
                    response, -32600,
                    "Request too large"
                );

                rpcWrite(response);
            }
            else if (rpcLength)
            {
                rpcBuffer[rpcLength] = '\0';

                processRpcLine(rpcBuffer);
            }

            rpcLength = 0;
            rpcOverflow = false;
            continue;
        }

        if (rpcOverflow)
            continue;

        if (rpcLength >= RPC_MAX_LINE)
        {
            rpcOverflow = true;
            continue;
        }

        rpcBuffer[rpcLength++] = c;
    }
}

void createRpcUI()
{
    rpcScreen = createPage();

    makeLabel(
        rpcScreen, "SYSTEM / USB RPC",
        6, 3, 308,
        &lv_font_montserrat_14,
        COLOR_GREEN
    );

    makeLabel(
        rpcScreen,
        "USB Serial / JSON-RPC 2.0\n"
        "115200 baud\n"
        "Waiting for host requests",
        6, 26, 308,
        &lv_font_montserrat_14,
        COLOR_WHITE
    );

    rpcStatusLabel = makeLabel(
        rpcScreen, "",
        6, 95, 308,
        &lv_font_montserrat_12,
        COLOR_CYAN
    );

    makeLabel(
        rpcScreen,
        "Hold BTN0: Back",
        6, 153, 308,
        &lv_font_montserrat_12,
        COLOR_GRAY
    );
}

void showRpcUI()
{
    currentPage = Page::Rpc;

    lv_screen_load(rpcScreen);
}

void updateRpcUI()
{
    if (currentPage != Page::Rpc)
        return;

    static uint32_t lastUpdate = 0;

    if (millis() - lastUpdate < 500)
        return;

    lastUpdate = millis();

    lv_label_set_text_fmt(
        rpcStatusLabel,
        "Requests: %lu\nHeap: %u bytes\nRadio: %s",
        (unsigned long)rpcRequestCount,
        (unsigned int)ESP.getFreeHeap(),
        rpcRadioBusy() ? "BUSY" : "IDLE"
    );
}
