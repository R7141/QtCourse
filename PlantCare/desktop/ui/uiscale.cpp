#include "uiscale.h"

#include <QRegularExpression>
#include <QtGlobal>

namespace PlantCare {

constexpr double UiScale::kDefaultAppFactor;
constexpr double UiScale::kMinFactor;
constexpr double UiScale::kMaxFactor;

namespace {
double g_factor = 1.0;
}

double UiScale::factor()
{
    return g_factor;
}

void UiScale::setFactor(double factor)
{
    if (factor < kMinFactor || factor > kMaxFactor) {
        return;
    }
    g_factor = factor;
}

void UiScale::reset()
{
    g_factor = 1.0;
}

int UiScale::px(int value)
{
    return qRound(static_cast<double>(value) * g_factor);
}

double UiScale::px(double value)
{
    return value * g_factor;
}

QString UiScale::scaleStyleSheet(const QString &styleSheet)
{
    if (qFuzzyCompare(g_factor, 1.0)) {
        return styleSheet;
    }
    static const QRegularExpression pxPattern(QStringLiteral("(\\d+(?:\\.\\d+)?)px"));
    QString scaled;
    scaled.reserve(styleSheet.size() + styleSheet.size() / 16);
    int last = 0;
    QRegularExpressionMatchIterator it = pxPattern.globalMatch(styleSheet);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        scaled += styleSheet.midRef(last, match.capturedStart() - last);
        const double value = match.captured(1).toDouble() * g_factor;
        scaled += QString::number(qRound(value));
        scaled += QStringLiteral("px");
        last = match.capturedEnd();
    }
    scaled += styleSheet.midRef(last);
    return scaled;
}

} // namespace PlantCare
