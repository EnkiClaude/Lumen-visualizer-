// Game controllers on macOS: Apple's GameController framework, which knows Xbox, PlayStation
// (DualShock 4, DualSense) and other standard (MFi, extended) gamepads.

#import <GameController/GameController.h>

#include "Gamepad.h"

namespace
{
    Gamepad::Family familyOf (GCExtendedGamepad* pad)
    {
        if ([pad isKindOfClass: [GCXboxGamepad class]])
            return Gamepad::xbox;

        if ([pad isKindOfClass: [GCDualShockGamepad class]])
            return Gamepad::playStation;

        if (@available (macOS 11.3, *))
        {
            if ([pad isKindOfClass: [GCDualSenseGamepad class]])
                return Gamepad::playStation;
        }

        return Gamepad::other;
    }

    bool isDown (GCControllerButtonInput* button)
    {
        return button != nil && button.isPressed;
    }

    class GameControllerBackend final : public Gamepad::Backend
    {
    public:
        GameControllerBackend()
        {
            // Keep reading the controller while Live, or the stage window on another screen,
            // is in front.
            if (@available (macOS 11.3, *))
                GCController.shouldMonitorBackgroundEvents = YES;
        }

        void poll (Gamepad::State& state) override
        {
            @autoreleasepool
            {
                // The one used last, or failing that the first full gamepad connected.
                GCController* controller = GCController.current;
                if (controller == nil || controller.extendedGamepad == nil)
                {
                    controller = nil;
                    for (GCController* candidate in GCController.controllers)
                    {
                        if (candidate.extendedGamepad != nil)
                        {
                            controller = candidate;
                            break;
                        }
                    }
                }

                if (controller == nil)
                {
                    state.connected = false;
                    return;
                }

                GCExtendedGamepad* pad = controller.extendedGamepad;
                state.connected = true;
                state.family = familyOf (pad);
                state.name = controller.vendorName != nil ? juce::String::fromUTF8 (controller.vendorName.UTF8String)
                                                          : juce::String ("Game controller");

                auto& b = state.buttons;
                b[Gamepad::buttonA]            = isDown (pad.buttonA);
                b[Gamepad::buttonB]            = isDown (pad.buttonB);
                b[Gamepad::buttonX]            = isDown (pad.buttonX);
                b[Gamepad::buttonY]            = isDown (pad.buttonY);
                b[Gamepad::leftShoulder]       = isDown (pad.leftShoulder);
                b[Gamepad::rightShoulder]      = isDown (pad.rightShoulder);
                b[Gamepad::leftTriggerButton]  = isDown (pad.leftTrigger);
                b[Gamepad::rightTriggerButton] = isDown (pad.rightTrigger);
                b[Gamepad::leftStickButton]    = isDown (pad.leftThumbstickButton);
                b[Gamepad::rightStickButton]   = isDown (pad.rightThumbstickButton);
                b[Gamepad::buttonMenu]         = isDown (pad.buttonMenu);
                b[Gamepad::buttonView]         = isDown (pad.buttonOptions);
                b[Gamepad::buttonHome]         = isDown (pad.buttonHome);
                b[Gamepad::dpadUp]             = isDown (pad.dpad.up);
                b[Gamepad::dpadDown]           = isDown (pad.dpad.down);
                b[Gamepad::dpadLeft]           = isDown (pad.dpad.left);
                b[Gamepad::dpadRight]          = isDown (pad.dpad.right);

                GCControllerButtonInput* touchpad = nil;
                if ([pad isKindOfClass: [GCDualShockGamepad class]])
                    touchpad = ((GCDualShockGamepad*) pad).touchpadButton;
                if (@available (macOS 11.3, *))
                {
                    if ([pad isKindOfClass: [GCDualSenseGamepad class]])
                        touchpad = ((GCDualSenseGamepad*) pad).touchpadButton;
                }
                b[Gamepad::touchpad] = isDown (touchpad);

                auto& a = state.axes;
                a[Gamepad::leftX - Gamepad::numButtons]        = pad.leftThumbstick.xAxis.value;
                a[Gamepad::leftY - Gamepad::numButtons]        = pad.leftThumbstick.yAxis.value;
                a[Gamepad::rightX - Gamepad::numButtons]       = pad.rightThumbstick.xAxis.value;
                a[Gamepad::rightY - Gamepad::numButtons]       = pad.rightThumbstick.yAxis.value;
                a[Gamepad::leftTrigger - Gamepad::numButtons]  = pad.leftTrigger.value;
                a[Gamepad::rightTrigger - Gamepad::numButtons] = pad.rightTrigger.value;
            }
        }
    };
}

std::unique_ptr<Gamepad::Backend> Gamepad::Backend::create()
{
    return std::make_unique<GameControllerBackend>();
}
