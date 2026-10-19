#include "client/Keyboard.h"

namespace client {

std::string Keyboard::keyToString(Key key) {
    switch (key) {
        case Key::KEY_A: return "a";
        case Key::KEY_B: return "b";
        case Key::KEY_C: return "c";
        case Key::KEY_D: return "d";
        case Key::KEY_E: return "e";
        case Key::KEY_F: return "f";
        case Key::KEY_G: return "g";
        case Key::KEY_H: return "h";
        case Key::KEY_I: return "i";
        case Key::KEY_J: return "j";
        case Key::KEY_K: return "k";
        case Key::KEY_L: return "l";
        case Key::KEY_M: return "m";
        case Key::KEY_N: return "n";
        case Key::KEY_O: return "o";
        case Key::KEY_P: return "p";
        case Key::KEY_Q: return "q";
        case Key::KEY_R: return "r";
        case Key::KEY_S: return "s";
        case Key::KEY_T: return "t";
        case Key::KEY_U: return "u";
        case Key::KEY_V: return "v";
        case Key::KEY_W: return "w";
        case Key::KEY_X: return "x";
        case Key::KEY_Y: return "y";
        case Key::KEY_Z: return "z";
        case Key::KEY_0: return "0";
        case Key::KEY_1: return "1";
        case Key::KEY_2: return "2";
        case Key::KEY_3: return "3";
        case Key::KEY_4: return "4";
        case Key::KEY_5: return "5";
        case Key::KEY_6: return "6";
        case Key::KEY_7: return "7";
        case Key::KEY_8: return "8";
        case Key::KEY_9: return "9";
        case Key::KEY_ESCAPE: return "escape";
        case Key::KEY_ENTER: return "enter";
        case Key::KEY_TAB: return "tab";
        case Key::KEY_BACKSPACE: return "backspace";
        case Key::KEY_SPACE: return "space";
        case Key::KEY_LEFT: return "left";
        case Key::KEY_RIGHT: return "right";
        case Key::KEY_UP: return "up";
        case Key::KEY_DOWN: return "down";
        case Key::KEY_SHIFT: return "shift";
        case Key::KEY_CONTROL: return "control";
        case Key::KEY_ALT: return "alt";
        default: return "unknown";
    }
}

Keyboard::Key Keyboard::stringToKey(const std::string& str) {
    if (str == "a") return Key::KEY_A;
    if (str == "b") return Key::KEY_B;
    if (str == "c") return Key::KEY_C;
    if (str == "d") return Key::KEY_D;
    if (str == "e") return Key::KEY_E;
    if (str == "f") return Key::KEY_F;
    if (str == "g") return Key::KEY_G;
    if (str == "h") return Key::KEY_H;
    if (str == "i") return Key::KEY_I;
    if (str == "j") return Key::KEY_J;
    if (str == "k") return Key::KEY_K;
    if (str == "l") return Key::KEY_L;
    if (str == "m") return Key::KEY_M;
    if (str == "n") return Key::KEY_N;
    if (str == "o") return Key::KEY_O;
    if (str == "p") return Key::KEY_P;
    if (str == "q") return Key::KEY_Q;
    if (str == "r") return Key::KEY_R;
    if (str == "s") return Key::KEY_S;
    if (str == "t") return Key::KEY_T;
    if (str == "u") return Key::KEY_U;
    if (str == "v") return Key::KEY_V;
    if (str == "w") return Key::KEY_W;
    if (str == "x") return Key::KEY_X;
    if (str == "y") return Key::KEY_Y;
    if (str == "z") return Key::KEY_Z;
    if (str == "escape") return Key::KEY_ESCAPE;
    if (str == "enter") return Key::KEY_ENTER;
    if (str == "tab") return Key::KEY_TAB;
    if (str == "backspace") return Key::KEY_BACKSPACE;
    if (str == "space") return Key::KEY_SPACE;
    if (str == "left") return Key::KEY_LEFT;
    if (str == "right") return Key::KEY_RIGHT;
    if (str == "up") return Key::KEY_UP;
    if (str == "down") return Key::KEY_DOWN;
    if (str == "shift") return Key::KEY_SHIFT;
    if (str == "control") return Key::KEY_CONTROL;
    if (str == "alt") return Key::KEY_ALT;
    return Key::UNKNOWN;
}

bool Keyboard::isModifier(Key key) {
    return key == Key::KEY_SHIFT || key == Key::KEY_CONTROL || key == Key::KEY_ALT;
}

} // namespace client
