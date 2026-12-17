#pragma once

#include <QVariantMap>
#include <Termaster/Core/SettingsLayout.h>

namespace SettingsMetadata
{
SettingsLayout::Scopes scopes(const QVariant& value);
SettingsLayout::Anchor anchor(const QVariantMap& map, bool field = false);
void                   checkKeys(const QVariantMap& map, const QStringList& allowed);
QString                label(const QVariantMap& map, const QString& key);
} // namespace SettingsMetadata
