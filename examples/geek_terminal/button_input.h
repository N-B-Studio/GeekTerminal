#pragma once

#include <Arduino.h>

enum class ButtonEvent
{
    None,
    ShortPress,
    LongPress
};

class ButtonInput
{
private:
    uint8_t pin;

    bool rawState = HIGH;
    bool stableState = HIGH;
    bool longSent = false;

    uint32_t changedAt = 0;
    uint32_t pressedAt = 0;

    static constexpr uint32_t DEBOUNCE_MS = 30;
    static constexpr uint32_t LONG_PRESS_MS = 700;

public:
    explicit ButtonInput(uint8_t gpio)
        : pin(gpio)
    {
    }

    void begin()
    {
        pinMode(pin, INPUT_PULLUP);

        rawState = digitalRead(pin);
        stableState = rawState;

        changedAt = millis();
        pressedAt = millis();

        // Ignore a button held during startup.
        longSent = stableState == LOW;
    }

    ButtonEvent update()
    {
        uint32_t now = millis();
        bool reading = digitalRead(pin);

        if (reading != rawState)
        {
            rawState = reading;
            changedAt = now;
        }

        if (rawState != stableState &&
            now - changedAt >= DEBOUNCE_MS)
        {
            stableState = rawState;

            if (stableState == LOW)
            {
                pressedAt = now;
                longSent = false;
            }
            else if (!longSent)
            {
                return ButtonEvent::ShortPress;
            }
        }

        if (stableState == LOW &&
            !longSent &&
            now - pressedAt >= LONG_PRESS_MS)
        {
            longSent = true;
            return ButtonEvent::LongPress;
        }

        return ButtonEvent::None;
    }
};
