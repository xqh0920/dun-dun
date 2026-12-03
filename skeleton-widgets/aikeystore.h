#pragma once

#include <QString>

namespace AiKeyStore {

bool save(const QString &key);
bool load(QString *key);
bool clear();

} // namespace AiKeyStore
