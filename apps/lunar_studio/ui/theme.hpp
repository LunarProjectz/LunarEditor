#pragma once

#include <QString>

class QApplication;
class QWidget;

namespace lunar::ui {

QString afterEffectsStylesheet();
void applyAfterEffectsTheme(QWidget& window);

} // namespace lunar::ui
