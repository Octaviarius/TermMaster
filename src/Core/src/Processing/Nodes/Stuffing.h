#pragma once

#include "Codec.h"

/** Owns the common and directional Stuffing parameters and its three fixed-topology creation choices. */
class Stuffing final
{
public:
    static Codec::Definition descriptor();
    static void              addNodes(termaster::lineflow::Registry& registry);
};
