#pragma once

#include <Arduino.h>

struct ChannelStats
{
    int count = 0;
    int strongestRssi = -127;
};

class ChannelAnalyser
{
public:
    static constexpr int MAX_CHANNEL = 196;

    ChannelStats channels[MAX_CHANNEL + 1];

    void reset()
    {
        for (auto &channel : channels)
        {
            channel = ChannelStats{};
        }
    }

    void add(int channel, int rssi)
    {
        if (channel < 1 || channel > MAX_CHANNEL)
            return;

        auto &stats = channels[channel];

        stats.count++;

        if (rssi > stats.strongestRssi)
            stats.strongestRssi = rssi;
    }

    int total(bool band5) const
    {
        int result = 0;

        int start = band5 ? 15 : 1;
        int end = band5 ? MAX_CHANNEL : 14;

        for (int i = start; i <= end; i++)
            result += channels[i].count;

        return result;
    }

    int busiest(bool band5) const
    {
        int best = 0;
        int maxCount = 0;

        int start = band5 ? 15 : 1;
        int end = band5 ? MAX_CHANNEL : 14;

        for (int i = start; i <= end; i++)
        {
            if (channels[i].count > maxCount)
            {
                best = i;
                maxCount = channels[i].count;
            }
        }

        return best;
    }

    float overlapScore24(int target) const
    {
        float score = 0;

        for (int ch = 1; ch <= 14; ch++)
        {
            int frequency = ch == 14
                ? 2484 : 2407 + ch * 5;

            int targetFrequency = target == 14
                ? 2484 : 2407 + target * 5;

            int distance = abs(
                frequency - targetFrequency
            );

            if (distance >= 20)
                continue;

            float weight = 1.0f -
                distance / 20.0f;

            score += channels[ch].count * weight;
        }

        return score;
    }

    int preferredChannel24() const
    {
        const int candidates[] = {1, 6, 11};

        int best = candidates[0];
        float lowest = overlapScore24(best);

        for (int ch : candidates)
        {
            float score = overlapScore24(ch);

            if (score < lowest)
            {
                best = ch;
                lowest = score;
            }
        }

        return best;
    }
};
