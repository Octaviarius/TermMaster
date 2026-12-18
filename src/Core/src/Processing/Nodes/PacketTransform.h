#pragma once

#include <Termaster/Core/Processing/Processor.h>

/** Whole-packet algorithms return an atomic batch for direct and duplex SDK handlers. */
class PacketTransform : public Processor
{
public:
    virtual QList<QByteArray> transform(QByteArray data, QString& error) = 0;
};
