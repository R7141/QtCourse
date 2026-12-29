#ifndef PLACARE_UISCALE_H
#define PLACARE_UISCALE_H

#include <QString>

namespace PlantCare {

// Process-wide UI density factor. The executable defaults to 1.25 before
// constructing MainWindow; tests construct widgets without configuring it and
// therefore keep the 1.0 baseline layout (e.g. the 200 px sidebar).
class UiScale
{
public:
    static constexpr double kDefaultAppFactor = 1.25;
    static constexpr double kMinFactor = 0.75;
    static constexpr double kMaxFactor = 2.5;

    static double factor();
    static void setFactor(double factor);
    static void reset();

    static int px(int value);
    static double px(double value);
    static QString scaleStyleSheet(const QString &styleSheet);
};

} // namespace PlantCare

#endif // PLACARE_UISCALE_H
