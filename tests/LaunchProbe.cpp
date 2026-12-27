#include "Checks.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextStream>
#include <cmath>

// Start timing in a different process so dynamic library loading is included.
static double launch(const QString& path, bool fresh) {
    QProcess process;
    std::unique_ptr<QTemporaryDir> folder;
    if (fresh) {
        folder = std::make_unique<QTemporaryDir>();
        check(folder->isValid(), "Create a fresh user cache");
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("QML_DISK_CACHE_PATH", folder->path());
        process.setProcessEnvironment(env);
    }
    QElapsedTimer timer;
    timer.start();
    process.start(path, {fresh ? "--measure-fresh" : "--measure-startup"});
    if (!process.waitForReadyRead(5000)) {
        process.terminate();
        process.waitForFinished(2500);
        throw std::runtime_error("No interactive project picker reported by the app.");
    }
    const auto ms = timer.nsecsElapsed() / 1e6;
    const auto reply = process.readLine().trimmed();
    const bool finished = process.state() == QProcess::NotRunning || process.waitForFinished(3000);
    check(reply == "PICKER_READY" && finished && process.exitCode() == 0, "Startup probe failed");
    return ms;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] {
        const auto args = app.arguments();
        const bool fresh = args.size() == 4 && args[3] == "--fresh";
        check(args.size() == 3 || fresh, "Usage: launch_probe APP RUNS [--fresh]");
        const auto runs = args[2].toInt();
        check(runs >= 1 && runs <= 100, "Expected 1 to 100 launches");
        QTextStream out(stdout);
        out << "Primer (unclassified) " << launch(args[1], fresh) << " ms" << Qt::endl;
        QList<double> values;
        for (int i = 0; i < runs; ++i) {
            values << launch(args[1], fresh);
            out << "Launch " << i + 1 << "  " << values.last() << " ms" << Qt::endl;
        }
        std::sort(values.begin(), values.end());
        const auto median = (values[(runs - 1) / 2] + values[runs / 2]) * .5;
        out << (fresh ? "New profile and QML cache  n=" : "Warm launch  n=") << runs
            << "  median=" << median << "  p95=" << values[std::ceil(.95 * runs) - 1]
            << "  worst=" << values.last() << " ms" << Qt::endl;
    });
}
