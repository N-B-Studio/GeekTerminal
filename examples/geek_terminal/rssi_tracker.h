#pragma once

#include <Arduino.h>

class RssiTracker
{
public:
    static constexpr int CAPACITY = 60;
    static constexpr int MISSING = -127;

private:
    int samples[CAPACITY] = {};
    int head = 0;
    int used = 0;

public:
    void reset()
    {
        head = 0;
        used = 0;
    }

    void add(int rssi)
    {
        samples[head] = rssi;
        head = (head + 1) % CAPACITY;

        if (used < CAPACITY)
            used++;
    }

    int size() const
    {
        return used;
    }

    int at(int index) const
    {
        if (index < 0 || index >= used)
            return MISSING;

        int start =
            (head - used + CAPACITY) % CAPACITY;

        return samples[
            (start + index) % CAPACITY
        ];
    }

    int latest() const
    {
        return at(used - 1);
    }

    int validCount() const
    {
        int count = 0;

        for (int i = 0; i < used; i++)
        {
            if (at(i) != MISSING)
                count++;
        }

        return count;
    }

    int minimum() const
    {
        int value = 0;

        for (int i = 0; i < used; i++)
        {
            int rssi = at(i);

            if (rssi != MISSING && rssi < value)
                value = rssi;
        }

        return validCount() ? value : MISSING;
    }

    int maximum() const
    {
        int value = MISSING;

        for (int i = 0; i < used; i++)
        {
            int rssi = at(i);

            if (rssi != MISSING && rssi > value)
                value = rssi;
        }

        return value;
    }

    float average() const
    {
        int sum = 0;
        int count = 0;

        for (int i = 0; i < used; i++)
        {
            int rssi = at(i);

            if (rssi == MISSING)
                continue;

            sum += rssi;
            count++;
        }

        return count
            ? static_cast<float>(sum) / count
            : MISSING;
    }
};
