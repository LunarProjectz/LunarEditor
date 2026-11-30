#pragma once

#include <QDoubleSpinBox>
#include <QPoint>

class ScrubbableNumberEdit final : public QDoubleSpinBox {
    Q_OBJECT

public:
    explicit ScrubbableNumberEdit(QWidget* parent = nullptr);
    void setUnitsPerPixel(double step);

signals:
    void scrubFinished(double value);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    double unitsPerPixel_{1.0};
    double initialValue_{0.0};
    QPoint pressPosition_;
    bool pressed_{false};
    bool scrubbing_{false};
};
