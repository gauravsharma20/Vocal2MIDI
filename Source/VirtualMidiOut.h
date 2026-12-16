#pragma once
// A virtual MIDI port named "Vocal2MIDI" that other apps and tracks can listen to.
// Logic cannot route MIDI out of an audio-effect plug-in, so in Logic an
// instrument track takes its notes from this port instead.
// The audio thread only writes to a lock-free FIFO; a background thread sends.

#include <juce_audio_devices/juce_audio_devices.h>
#include <array>
#include <atomic>
#include <cstring>

class VirtualMidiOut : private juce::Thread
{
public:
    VirtualMidiOut() : juce::Thread ("Vocal2MIDI virtual MIDI") {}
    ~VirtualMidiOut() override { close(); }

    /** Message thread only. Returns false where virtual ports are unsupported (Windows). */
    bool open (const juce::String& name)
    {
        if (device != nullptr) return true;
        device = juce::MidiOutput::createNewDevice (name);
        if (device == nullptr) return false;
        startThread (juce::Thread::Priority::high);
        active = true;
        return true;
    }

    /** Message thread only. */
    void close()
    {
        active = false;
        stopThread (1000);
        device.reset();
    }

    bool isActive() const noexcept { return active.load(); }

    /** Audio thread: queue a short MIDI message (note on/off, CC). */
    void push (const juce::MidiMessage& m) noexcept
    {
        if (! active.load()) return;
        const auto scope = fifo.write (1);
        if (scope.blockSize1 > 0)
        {
            auto& e = events[(size_t) scope.startIndex1];
            e.size = juce::jmin (3, m.getRawDataSize());
            std::memcpy (e.bytes, m.getRawData(), (size_t) e.size);
        }
        notify();
    }

private:
    struct Event { juce::uint8 bytes[3] {}; int size = 0; };

    void run() override
    {
        while (! threadShouldExit())
        {
            wait (2);
            drain();
        }
        drain();
    }

    void drain()
    {
        const auto scope = fifo.read (fifo.getNumReady());
        send (scope.startIndex1, scope.blockSize1);
        send (scope.startIndex2, scope.blockSize2);
    }

    void send (int start, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const auto& e = events[(size_t) (start + i)];
            if (device != nullptr && e.size > 0) device->sendMessageNow (juce::MidiMessage (e.bytes, e.size));
        }
    }

    std::unique_ptr<juce::MidiOutput> device;
    std::atomic<bool> active { false };
    juce::AbstractFifo fifo { 512 };
    std::array<Event, 512> events {};
};
