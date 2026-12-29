#pragma once

import std;
import fungl;

// The layout belongs to the player. Device IDs are only valid for a connection.
struct Bindings
{
    using Key = fungl::EventKeyboard::Key;
    using Button = fungl::EventGamepad::Button;
    using Axis = fungl::EventGamepad::Axis;

    struct Digital
    {
        std::vector<Key> keys;
        std::vector<Button> buttons;
    };

    Digital left{.keys = {Key::A, Key::Left}, .buttons = {Button::DPadLeft}};
    Digital right{.keys = {Key::D, Key::Right}, .buttons = {Button::DPadRight}};
    Digital up{.keys = {Key::W, Key::Up}, .buttons = {Button::DPadUp}};
    Digital down{.keys = {Key::S, Key::Down}, .buttons = {Button::DPadDown}};
    Axis horizontal{Axis::LeftX};
    Axis vertical{Axis::LeftY};

    Digital start{.keys = {Key::Space, Key::Enter}, .buttons = {Button::South}};
    Digital pause{.keys = {Key::P, Key::Escape}, .buttons = {Button::Start}};
    Digital musicVolume{.keys = {Key::M}, .buttons = {Button::LeftShoulder}};
    Digital effectsVolume{.keys = {Key::F}, .buttons = {Button::RightShoulder}};
    Digital loadShip{.keys = {Key::L}, .buttons = {}};
    Digital chooseMusic{.keys = {Key::B}, .buttons = {}};
};
