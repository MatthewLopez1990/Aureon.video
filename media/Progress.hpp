#pragma once
#include "Engine.hpp"
#include <QByteArrayView>

namespace aureon::media {
// QProcess reads may end anywhere within an FFmpeg progress report. Retain only one bounded
// line and ignore the entire line after an overflow until the next record delimiter.
class Progress {
  public:
    Progress(Sample length, const Work& work) : samples(length), report(work.progress) {}
    void consume(QByteArrayView data) {
        if (!report || samples <= 0 || samples > Sample(maxProgramSeconds) * sampleRate)
            return;
        for (char ch : data) {
            if (ch == '\n') {
                if (!skip)
                    timestamp();
                line.clear();
                skip = false;
            } else if (line.size() < 128)
                line.append(ch);
            else
                skip = true;
        }
    }

  private:
    void timestamp() {
        if (!line.startsWith("out_time_us="))
            return;
        bool valid = false;
        const qint64 micros = line.mid(12).toLongLong(&valid);
        // Missing presentation timestamps can be represented by an extreme integer. Check the
        // domain before arithmetic, and permit up to a second of delayed codec padding.
        if (!valid || micros < 0 || micros > (maxProgramSeconds + 1) * 1000000LL)
            return;
        const auto ticks = micros * sampleRate;
        if (ticks > (samples + sampleRate) * 1000000LL)
            return;
        const int percent = int(std::min<qint64>(99, ticks / (samples * 10000)));
        if (percent <= last)
            return;
        last = percent;
        report(percent);
    }
    Sample samples;
    std::function<void(int)> report;
    QByteArray line;
    int last = -1;
    bool skip = false;
};
} // namespace aureon::media
