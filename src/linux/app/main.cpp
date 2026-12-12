#include <memory>
#include <string>

#include <QApplication>
#include <QQmlApplicationEngine>
#include <QQmlExtensionPlugin>

#include "kannu/configuration.h"
#include "kannu/kannu_client.h"
#include "kannu/models/session_model.h"
#include "kannu/webrtc_call_engine.h"

Q_IMPORT_QML_PLUGIN(Kannu_ModelsPlugin)
Q_IMPORT_QML_PLUGIN(Kannu_ViewsPlugin)

namespace {

// A debug build started with --test-relay ws://127.0.0.1:7777 uses that relay alone.
std::string testRelay(const QStringList& arguments) {
#ifdef NDEBUG
    return {};
#else
    const auto at = arguments.indexOf("--test-relay");
    return at > 0 && at + 1 < arguments.size() ? arguments[at + 1].toStdString() : std::string();
#endif
}

}  // namespace

int main(int argc, char* argv[]) {
    // Plasma's platform theme gives a QApplication the org.kde.desktop style, which draws its
    // controls with QStyle; a QGuiApplication would get org.kde.breeze instead.
    QApplication app(argc, argv);
    QApplication::setApplicationName("Kannu");
    QApplication::setDesktopFileName("app.kannu");

    kannu::models::SessionModel session(
        [relay = testRelay(QApplication::arguments())] {
            return std::make_shared<kannu::KannuClient>(kannu::Configuration::standard(relay));
        },
        std::chrono::seconds(1), [] { return std::make_shared<kannu::WebRTCCallEngine>(); });

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"session", QVariant::fromValue(&session)}});
    engine.loadFromModule("Kannu.Views", "Main");
    return QApplication::exec();
}
