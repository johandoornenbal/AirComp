#pragma once

// Audio thread produces peak ranges. The editor drains them through an SPSC FIFO.
class ClipWaveform {
public:
    struct Range {
        float low{}, high{};
        void add(double left, double right, bool first) {
            const auto lower = static_cast<float>(std::min(left, right));
            const auto upper = static_cast<float>(std::max(left, right));
            low = first ? lower : std::min(low, lower);
            high = first ? upper : std::max(high, upper);
        }
    };
    struct Column { Range driven, output, removed; };

    void reset(double rate) {
        samplesPerColumn = std::max(1, juce::roundToInt(rate / 1200.));
        pending = {};
        samples = 0;
    }

    void add(double dryL, double dryR, double outL, double outR) {
        const bool first = samples == 0;
        pending.driven.add(dryL, dryR, first);
        pending.output.add(outL, outR, first);
        pending.removed.add(dryL - outL, dryR - outR, first);
        if (++samples < samplesPerColumn) return;
        const auto write = fifo.write(1);
        if (write.blockSize1 != 0) queue[static_cast<size_t>(write.startIndex1)] = pending;
        pending = {};
        samples = 0;
    }

    template<class Consumer> bool drain(Consumer&& consume) {
        const auto read = fifo.read(fifo.getNumReady());
        read.forEach([&](int i) { consume(queue[static_cast<size_t>(i)]); });
        return read.blockSize1 + read.blockSize2 > 0;
    }

    std::atomic<bool> observing{false};

private:
    std::array<Column, 2048> queue{};
    juce::AbstractFifo fifo{static_cast<int>(queue.size())};
    Column pending;
    int samples = 0, samplesPerColumn = 37;
};
