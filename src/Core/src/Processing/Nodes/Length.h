#pragma once

#include "Codec.h"

/** Owns the common and directional Length parameters and its three fixed-topology creation choices. */
class Length final
{
public:
    static Codec::Definition descriptor();
    static void              addNodes(termaster::lineflow::Registry& registry);
};
