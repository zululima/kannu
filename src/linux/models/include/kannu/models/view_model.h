#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "kannu/models.h"
#include "kannu/models/enums.h"

namespace kannu::models {

// What every screen's model shares: the last error, for the view to show and clear.
class ViewModel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(KannuEnums::ErrorCode error READ error NOTIFY errorChanged)
    // Marmot's own words for an error the app has no wording for, empty otherwise.
    Q_PROPERTY(QString errorDetail READ errorDetail NOTIFY errorChanged)

public:
    using QObject::QObject;

    KannuEnums::ErrorCode error() const { return error_; }
    QString errorDetail() const { return errorDetail_; }

    Q_INVOKABLE void clearError();

signals:
    void errorChanged();

protected:
    void fail(const Error& error);

private:
    KannuEnums::ErrorCode error_ = KannuEnums::ErrorCode::None;
    QString errorDetail_;
};

KannuEnums::ErrorCode errorCode(Error::Code code);

}  // namespace kannu::models
