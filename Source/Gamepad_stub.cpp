// Other platforms: no game controller support yet, so the mappings never fire.

#include "Gamepad.h"

namespace
{
    class NoGamepad final : public Gamepad::Backend
    {
    public:
        void poll (Gamepad::State& state) override { state.connected = false; }
    };
}

std::unique_ptr<Gamepad::Backend> Gamepad::Backend::create()
{
    return std::make_unique<NoGamepad>();
}
