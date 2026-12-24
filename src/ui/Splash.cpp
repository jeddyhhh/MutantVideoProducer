#include "ui/Splash.h"

#include "ui/Theme.h"

extern "C" {
#include <libavutil/avutil.h>
}

#include <QApplication>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>
#include <QSplashScreen>
#include <algorithm>
#include <vector>

namespace splash {
namespace {

constexpr int kWidth = 600, kHeight = 388, kBanner = 176;

class Screen : public QSplashScreen {
public:
    explicit Screen(const QPixmap& p) : QSplashScreen(p, Qt::WindowStaysOnTopHint) {}

    struct Line {
        QString text;
        qint64 ms = -1; // (-1: no time shown)
        bool done = false;
    };
    std::vector<Line> lines;
    int expected = 15; // how many steps the last start had: the bar's whole length
    QElapsedTimer clock;

    void next(const QString& what)
    {
        tick(); // the line before
        lines.push_back({what});
        clock.start();
        repaint();
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    }
    void tick()
    {
        if (!lines.empty() && !lines.back().done) {
            lines.back().done = true;
            lines.back().ms = clock.elapsed();
        }
    }

protected:
    void mousePressEvent(QMouseEvent*) override {} // (a click would hide it while the program is still loading)

    void drawContents(QPainter* p) override
    {
        const theme::Colors& c = theme::c();
        p->setRenderHint(QPainter::Antialiasing);
        const QRectF all(0, 0, kWidth, kHeight), banner(0, 0, kWidth, kBanner);

        // The banner: a sky over a grid running to the horizon, hills along it.
        QLinearGradient sky(0, 0, 0, kBanner);
        sky.setColorAt(0, c.deep);
        sky.setColorAt(1, c.accent.darker(260));
        p->fillRect(banner, sky);
        const double horizon = kBanner * 0.62;
        QColor glow = c.accent;
        glow.setAlpha(190);
        p->setPen(Qt::NoPen);
        p->setBrush(glow);
        p->drawEllipse(QPointF(kWidth * 0.78, horizon - 28), 30, 30); // (setting behind the hills)
        QColor grid = c.accent;
        grid.setAlpha(90);
        p->setPen(QPen(grid, 1));
        for (int i = -12; i <= 12; ++i)
            p->drawLine(QPointF(kWidth / 2.0 + i * 14, horizon), QPointF(kWidth / 2.0 + i * 90, kBanner));
        for (double t = 0.08; t < 1; t += t * 0.9)
            p->drawLine(QPointF(0, horizon + (kBanner - horizon) * t), QPointF(kWidth, horizon + (kBanner - horizon) * t));
        QPainterPath hills(QPointF(0, horizon));
        const double ridge[] = {0.0, -18, -6, -30, -12, -24, -4, -16, 0};
        for (int i = 0; i < 9; ++i)
            hills.lineTo(kWidth * i / 8.0, horizon + ridge[i]);
        hills.lineTo(kWidth, horizon);
        hills.closeSubpath();
        p->setPen(QPen(c.accent, 1.2));
        p->setBrush(c.deep);
        p->drawPath(hills);

        // The logo, name and version.
        static const QPixmap logo = QPixmap(QStringLiteral(":/data/mvp-icon.png"));
        p->drawPixmap(QRectF(14, 14, 148, 148), logo, logo.rect());
        QFont name = QApplication::font();
        name.setPointSizeF(20);
        name.setBold(true);
        p->setFont(name);
        p->setPen(Qt::black); // (a shadow, so it reads over the grid)
        p->drawText(QPointF(177, 81), QStringLiteral("Mutant Video Producer"));
        p->setPen(QColor(0xf2f2f2));
        p->drawText(QPointF(176, 80), QStringLiteral("Mutant Video Producer"));
        QFont small = QApplication::font();
        small.setPointSizeF(10);
        p->setFont(small);
        p->setPen(QColor(0xc8c8c8));
        p->drawText(QPointF(177, 108), QStringLiteral("Version %1").arg(QApplication::applicationVersion()));

        // The log: what has loaded, how long it took, and what is loading now.
        const QRectF log(0, kBanner, kWidth, kHeight - kBanner);
        p->fillRect(log, c.dark ? c.deep : c.base);
        QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        mono.setFamilies({QStringLiteral("Consolas"), QStringLiteral("Cascadia Mono"), QStringLiteral("DejaVu Sans Mono"), mono.family()});
        mono.setPointSizeF(9.5);
        p->setFont(mono);
        const QFontMetricsF fm(mono);
        const double lineH = fm.height() + 2, top = kBanner + 12, bottom = kHeight - 24;
        const int fits = std::max(1, int((bottom - top) / lineH));
        const size_t first = lines.size() > size_t(fits) ? lines.size() - size_t(fits) : 0;
        double y = top + fm.ascent();
        for (size_t i = first; i < lines.size(); ++i, y += lineH) {
            const Line& l = lines[i];
            p->setPen(l.done ? c.good : c.accent);
            p->drawText(QPointF(16, y), l.done ? QStringLiteral("[ok]") : QStringLiteral("[..]"));
            p->setPen(l.done ? c.text : c.bright);
            p->drawText(QPointF(16 + fm.horizontalAdvance(QStringLiteral("[ok] ")), y), l.done ? l.text : l.text + QStringLiteral("..."));
            if (l.ms >= 0) {
                const QString ms = QStringLiteral("%1 ms").arg(l.ms);
                p->setPen(c.dim);
                p->drawText(QPointF(kWidth - 16 - fm.horizontalAdvance(ms), y), ms);
            }
        }

        // How far it has got, and a line round it all.
        const double done = std::clamp(double(lines.size()) / std::max(expected, 1), 0.02, 1.0);
        const QString percent = QStringLiteral("%1%").arg(int(done * 100));
        const double percentW = fm.horizontalAdvance(QStringLiteral("100%"));
        const QRectF bar(16, kHeight - 14, kWidth - 32 - percentW - 10, 4);
        p->setPen(Qt::NoPen);
        p->setBrush(c.line);
        p->drawRoundedRect(bar, 2, 2);
        p->setBrush(c.accent);
        p->drawRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * done, bar.height()), 2, 2);
        p->setPen(c.bright);
        p->drawText(QPointF(kWidth - 16 - fm.horizontalAdvance(percent), bar.center().y() + (fm.ascent() - fm.descent()) / 2), percent);
        p->setPen(QPen(c.line, 1));
        p->setBrush(Qt::NoBrush);
        p->drawRect(all.adjusted(0.5, 0.5, -0.5, -0.5));
    }
};

Screen* g_screen = nullptr;

} // namespace

void show()
{
    if (g_screen)
        return;
    const qreal dpr = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    QPixmap canvas(QSize(kWidth, kHeight) * dpr);
    canvas.setDevicePixelRatio(dpr);
    canvas.fill(theme::c().deep);
    g_screen = new Screen(canvas);
    g_screen->expected = QSettings().value(QStringLiteral("splash/steps"), 15).toInt();
    g_screen->lines.push_back({QStringLiteral("Settings and theme"), -1, true});
    QString ffmpeg = QString::fromLatin1(av_version_info()).section(QLatin1Char('-'), 0, 0); // ("n8.1.3-18-g46d8...": 8.1.3)
    if (ffmpeg.startsWith(QLatin1Char('n')))
        ffmpeg.remove(0, 1);
    g_screen->lines.push_back({QStringLiteral("FFmpeg %1").arg(ffmpeg), -1, true});
    g_screen->show();
    g_screen->next(QStringLiteral("Starting the editor"));
}

void step(const QString& what)
{
    if (g_screen)
        g_screen->next(what);
}

void finish(QWidget* window)
{
    if (!g_screen)
        return;
    g_screen->tick();
    QSettings().setValue(QStringLiteral("splash/steps"), int(g_screen->lines.size()));
    g_screen->repaint();
    g_screen->finish(window);
    g_screen->deleteLater();
    g_screen = nullptr;
}

} // namespace splash
