#pragma once
#include "Screen.hpp"
#include "apps/desktop/Studio.hpp"
#include <QTextStream>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace performance {
using namespace aureon::desktop;
using ui_test::waitFor;
struct Samples {
    QString label;
    QList<double> readings;
    void print() const {
        auto sorted = readings;
        std::sort(sorted.begin(), sorted.end());
        const int n = int(sorted.size());
        check(n > 0, "No timing samples");
        QTextStream log(stdout);
        log.setRealNumberNotation(QTextStream::FixedNotation);
        log.setRealNumberPrecision(3);
        log << label << "  n=" << n << "  median=" << (sorted[(n - 1) / 2] + sorted[n / 2]) * .5
            << "  p95=" << sorted[int(std::ceil(.95 * n)) - 1] << "  worst=" << sorted.last() << " ms"
            << Qt::endl;
        log << "  samples (ms)";
        for (double ms : readings)
            log << ' ' << ms;
        log << Qt::endl;
    }
};
inline qint64 now() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// Mark each change when it reaches the GUI. Only count a swap that followed scene synchronization
// with that marker already set. This excludes unrelated frames in flight at the time of the input.
struct FrameTrace {
    std::atomic<int> gui{0}, synced{0};
    std::atomic<qint64> feedback{0}, picture{0};
    qint64 start = 0;
};
class Trace {
  public:
    Trace(QQuickWindow* window, Studio& studio, int frame) : data(std::make_shared<FrameTrace>()) {
        auto sample = data;
        QObject::connect(studio.player(), &Transport::pictureChanged, &lifetime,
                         [sample, player = studio.player(), frame] {
                             if (player->presented() == frame)
                                 sample->gui.fetch_or(2);
                         });
        QObject::connect(
            window, &QQuickWindow::beforeSynchronizing, &lifetime,
            [sample] { sample->synced = sample->gui.load(); }, Qt::DirectConnection);
        QObject::connect(
            window, &QQuickWindow::frameSwapped, &lifetime,
            [sample] {
                const auto stamp = now();
                const int changes = sample->synced.load();
                if ((changes & 1) && !sample->feedback.load())
                    sample->feedback = stamp;
                if ((changes & 2) && !sample->picture.load())
                    sample->picture = stamp;
            },
            Qt::DirectConnection);
    }
    template <class T, class Signal> void listen(T* target, Signal event) {
        QObject::connect(target, event, &lifetime, [sample = data] { sample->gui.fetch_or(1); });
    }
    void begin() { data->start = now(); }
    void collect(Samples* feedback, Samples* picture) {
        waitFor(
            [&] { return (!feedback || data->feedback.load()) && (!picture || data->picture.load()); },
            "Expected change was not presented");
        if (feedback)
            feedback->readings << (data->feedback.load() - data->start) / 1e6;
        if (picture)
            picture->readings << (data->picture.load() - data->start) / 1e6;
    }

  private:
    QObject lifetime;
    std::shared_ptr<FrameTrace> data;
};

} // namespace performance
