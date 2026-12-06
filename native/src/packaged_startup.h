#pragma once

#include <QString>
#include <functional>

class QCheckBox;

namespace hexagon {
bool hasPackageIdentity();
bool wasActivatedAtLogin();
void bindPackagedStartup(QCheckBox *box, std::function<void(const QString &)> notify);
}
