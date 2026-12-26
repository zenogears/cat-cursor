// Everything that makes one character look different from another.
#pragma once
#include "maths.h"
#include <map>
#include <string>

namespace cat {

enum class Animal { cat, fox, bunny, bear, dog, picture };
enum class Pattern { solid, tabby, tuxedo, patches, points, spots };
enum class Accessory { none, collar, bow, santa };

/// The defaults are "Midnight". Colours are "RRGGBB".
struct Style {
    Animal animal = Animal::cat;
    Pattern pattern = Pattern::solid;
    Accessory accessory = Accessory::none;
    std::string fur = "050505", fur2 = "2A2A2A", eye = "E5B437", pupil = "050505", outline = "FAFAF7", inner = "161616", accent = "E5B437", accessoryColor = "D8392F";
    float pupilSize = 0.68f, eyeSize = 1, outlineWidth = 1, chub = 1, head = 1, ears = 1, tail = 1, fluff = 1;
    bool nose = false;
    std::string word = "MEOW!";
    std::string picture;            // PNG with the art of a "picture" character
};

/// Sets one field from its text, as sent by the settings app. Unknown names and broken values are ignored.
void set(Style &s, const std::string &key, const std::string &value);
V4 rgba(const std::string &hex, float alpha = 1);

}
