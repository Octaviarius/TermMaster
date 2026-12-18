#include "Nodes/Base64.h"
#include "Nodes/Bypass.h"
#include "Nodes/Checksum.h"
#include "Nodes/Compression.h"
#include "Nodes/Framer.h"
#include "Nodes/Gate.h"
#include "Nodes/Hex.h"
#include "Nodes/Length.h"
#include "Nodes/Pacer.h"
#include "Nodes/PatternFramer.h"
#include "Nodes/Stub.h"
#include "Nodes/Stuffing.h"
#include "Nodes/Tap.h"
#include "Nodes/TimedFramer.h"
#include "Nodes/Timestamp.h"

#include <Termaster/Core/Processing/NativeProcessors.h>
#include <Termaster/Core/Processing/ProcessorCatalog.h>
#include <Termaster/Lineflow.h>

void registerNativeProcessors(ProcessorCatalog& catalog, const QString& owner)
{
    termaster::lineflow::Registry nodes;
    nodes.add<Tap>();
    nodes.add<Bypass>();
    nodes.add<Bypass>(true);
    nodes.add<Stub>();
    nodes.add<Gate>();
    nodes.add<Timestamp>();
    nodes.add<Pacer>();
    nodes.add<Framer>();
    nodes.add<TimedFramer>();
    nodes.add<PatternFramer>();

    Hex::addNodes(nodes);
    Base64::addNodes(nodes);
    Length::addNodes(nodes);
    Checksum::addNodes(nodes);
    Stuffing::addNodes(nodes);
    Compression::addNodes(nodes);
    nodes.publish(catalog, owner);
}
