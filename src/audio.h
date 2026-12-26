// Sounds through PulseAudio or PipeWire's own command line players, so nothing has to be linked in.
#pragma once
#include "render.h"
#include <atomic>
#include <string>

namespace cat {

class Audio {
public:
    explicit Audio(std::string folder) : folder(std::move(folder)) {}
    void play(Act a, Animal animal, double volume);
    /// Starts to listen for volume changes in the background. The level is 0 to 1; muted counts as 0.
    void listen();
    std::optional<float> changed();
private:
    std::string folder; std::map<std::string, double> began;
    std::atomic<float> level{-1}; float told = -1;
};

}
