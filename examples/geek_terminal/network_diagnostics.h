#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <ping/ping_sock.h>
#include <lwip/ip_addr.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

struct PingResult
{
    bool completed = false;
    uint32_t sent = 0;
    uint32_t received = 0;
    uint32_t averageMs = 0;

    int lossPercent() const
    {
        if (!sent)
            return -1;

        return 100 * (sent - received) / sent;
    }
};

struct PingContext
{
    SemaphoreHandle_t done;
    PingResult result;
    uint32_t totalRtt = 0;
};

inline void diagPingSuccess(
    esp_ping_handle_t handle,
    void *args)
{
    auto *ctx = static_cast<PingContext *>(args);

    uint32_t elapsed = 0;

    esp_ping_get_profile(
        handle,
        ESP_PING_PROF_TIMEGAP,
        &elapsed,
        sizeof(elapsed)
    );

    ctx->totalRtt += elapsed;
}

inline void diagPingEnd(
    esp_ping_handle_t handle,
    void *args)
{
    auto *ctx = static_cast<PingContext *>(args);

    esp_ping_get_profile(
        handle,
        ESP_PING_PROF_REQUEST,
        &ctx->result.sent,
        sizeof(ctx->result.sent)
    );

    esp_ping_get_profile(
        handle,
        ESP_PING_PROF_REPLY,
        &ctx->result.received,
        sizeof(ctx->result.received)
    );

    if (ctx->result.received)
    {
        ctx->result.averageMs =
            ctx->totalRtt / ctx->result.received;
    }

    ctx->result.completed = true;

    xSemaphoreGive(ctx->done);
}

inline PingResult runDiagnosticPing(IPAddress ip)
{
    PingContext ctx = {};

    ctx.done = xSemaphoreCreateBinary();

    if (!ctx.done)
        return {};

    esp_ping_config_t config =
        ESP_PING_DEFAULT_CONFIG();

    String address = ip.toString();

    if (!ipaddr_aton(
            address.c_str(),
            &config.target_addr))
    {
        vSemaphoreDelete(ctx.done);
        return {};
    }

    config.count = 4;
    config.interval_ms = 500;
    config.timeout_ms = 1000;
    config.data_size = 32;

    esp_ping_callbacks_t callbacks = {};

    callbacks.on_ping_success = diagPingSuccess;
    callbacks.on_ping_end = diagPingEnd;
    callbacks.cb_args = &ctx;

    esp_ping_handle_t handle = nullptr;

    esp_err_t err = esp_ping_new_session(
        &config, &callbacks, &handle
    );

    if (err != ESP_OK)
    {
        vSemaphoreDelete(ctx.done);
        return {};
    }

    err = esp_ping_start(handle);

    if (err == ESP_OK)
    {
        xSemaphoreTake(
            ctx.done, portMAX_DELAY
        );
    }

    esp_ping_delete_session(handle);

    vSemaphoreDelete(ctx.done);

    return ctx.result;
}

struct DiagnosticResult
{
    bool connected = false;
    bool dnsOk = false;
    bool tcpOk = false;

    char ssid[33] = {};
    char ip[16] = {};
    char gateway[16] = {};
    char subnet[16] = {};
    char dns[16] = {};
    char resolvedIp[16] = {};

    int32_t rssi = 0;

    uint32_t connectMs = 0;
    uint32_t dnsMs = 0;
    uint32_t tcpMs = 0;

    PingResult gatewayPing;
    PingResult internetPing;
};

inline DiagnosticResult runNetworkDiagnostics()
{
    DiagnosticResult result;

    Serial.println("[Diag] Connecting WiFi");

    WiFi.setAutoReconnect(false);

    uint32_t started = millis();

    WiFi.begin(
        DIAG_WIFI_SSID,
        DIAG_WIFI_PASSWORD
    );

    while (
        WiFi.status() != WL_CONNECTED &&
        millis() - started < 15000
    )
    {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    result.connectMs = millis() - started;

    if (WiFi.status() != WL_CONNECTED ||
        WiFi.localIP() == IPAddress(0,0,0,0))
    {
        Serial.println(
            "[Diag] WiFi/DHCP failed"
        );

        WiFi.disconnect(false, false);

        return result;
    }

    result.connected = true;
    result.rssi = WiFi.RSSI();

    snprintf(
        result.ssid, sizeof(result.ssid),
        "%s", WiFi.SSID().c_str()
    );

    snprintf(
        result.ip, sizeof(result.ip),
        "%s", WiFi.localIP().toString().c_str()
    );

    snprintf(
        result.gateway, sizeof(result.gateway),
        "%s", WiFi.gatewayIP().toString().c_str()
    );

    snprintf(
        result.subnet, sizeof(result.subnet),
        "%s", WiFi.subnetMask().toString().c_str()
    );

    snprintf(
        result.dns, sizeof(result.dns),
        "%s", WiFi.dnsIP().toString().c_str()
    );

    Serial.printf(
        "[Diag] Connected IP=%s RSSI=%d\n",
        result.ip, (int)result.rssi
    );

    // Test 1: local gateway.

    Serial.println("[Diag] Gateway ping");

    result.gatewayPing =
        runDiagnosticPing(WiFi.gatewayIP());

    // Test 2: external IP, independent of DNS.

    Serial.println("[Diag] Internet ping");

    result.internetPing =
        runDiagnosticPing(IPAddress(1,1,1,1));

    // Test 3: DNS.

    Serial.println("[Diag] DNS lookup");

    IPAddress resolved;

    started = millis();

    result.dnsOk =
        WiFi.hostByName(
            DIAG_DNS_HOST, resolved
        ) == 1;

    result.dnsMs = millis() - started;

    if (result.dnsOk)
    {
        snprintf(
            result.resolvedIp,
            sizeof(result.resolvedIp),
            "%s", resolved.toString().c_str()
        );
    }

    // Test 4: TCP connectivity.

    Serial.println("[Diag] TCP connect");

    WiFiClient client;

    started = millis();

    result.tcpOk = client.connect(
        DIAG_TCP_HOST,
        DIAG_TCP_PORT,
        3000
    );

    result.tcpMs = millis() - started;

    client.stop();

    // Release the radio for M1-M5.
    WiFi.disconnect(false, false);

    Serial.println("[Diag] Tests finished");

    return result;
}
