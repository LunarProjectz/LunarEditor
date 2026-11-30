#include "scrubbable_number_edit.hpp"

#include <QApplication>
#include <QLineEdit>
#include <QMouseEvent>

#include <cmath>

ScrubbableNumberEdit::ScrubbableNumberEdit(QWidget* parent) : QDoubleSpinBox(parent)
{
    setButtonSymbols(QAbstractSpinBox::NoButtons);
    setKeyboardTracking(false);
    lineEdit()->setCursor(Qt::SizeHorCursor);
    lineEdit()->installEventFilter(this);
    setToolTip(tr("Drag horizontally to adjust, or click and type a value"));
}

void ScrubbableNumberEdit::setUnitsPerPixel(double step)
{
    if (std::isfinite(step) && step > 0.0)
        unitsPerPixel_ = step;
}

bool ScrubbableNumberEdit::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != lineEdit())
        return QDoubleSpinBox::eventFilter(watched, event);

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        pressed_ = mouse->button() == Qt::LeftButton && !isReadOnly()
            && mouse->modifiers() == Qt::NoModifier && !lineEdit()->isModified();
        if (pressed_) {
            pressPosition_ = mouse->globalPosition().toPoint();
            initialValue_ = value();
        }
        break;
    }
    case QEvent::MouseMove: {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (!pressed_ || !mouse->buttons().testFlag(Qt::LeftButton))
            break;
        const auto delta = mouse->globalPosition().toPoint() - pressPosition_;
        if (!scrubbing_ && std::abs(delta.x()) < QApplication::startDragDistance())
            break;
        scrubbing_ = true;
        const auto sensitivity = mouse->modifiers().testFlag(Qt::ShiftModifier) ? 0.1 : 1.0;
        setValue(initialValue_ + delta.x() * unitsPerPixel_ * sensitivity);
        return true;
    }
    case QEvent::MouseButtonRelease: {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() != Qt::LeftButton)
            break;
        pressed_ = false;
        if (scrubbing_) {
            scrubbing_ = false;
            if (value() != initialValue_)
                emit scrubFinished(value());
        }
        break;
    }
    case QEvent::UngrabMouse:
    case QEvent::FocusOut:
        pressed_ = false;
        if (scrubbing_) {
            scrubbing_ = false;
            if (value() != initialValue_)
                emit scrubFinished(value());
        }
        break;
    default:
        break;
    }
    return QDoubleSpinBox::eventFilter(watched, event);
}
