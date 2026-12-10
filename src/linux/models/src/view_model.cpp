#include "kannu/models/view_model.h"

namespace kannu::models {

KannuEnums::ErrorCode errorCode(Error::Code code) {
    using Code = KannuEnums::ErrorCode;
    switch (code) {
    case Error::Code::storageBusy:
        return Code::StorageBusy;
    case Error::Code::invalidMemberReference:
        return Code::InvalidMemberReference;
    case Error::Code::invalidSecretKey:
        return Code::InvalidSecretKey;
    case Error::Code::accountAlreadyOnDevice:
        return Code::AccountAlreadyOnDevice;
    case Error::Code::notReady:
        return Code::NotReady;
    case Error::Code::microphoneUnavailable:
        return Code::MicrophoneUnavailable;
    case Error::Code::other:
        break;
    }
    return Code::Other;
}

void ViewModel::clearError() {
    if (error_ == KannuEnums::ErrorCode::None) return;
    error_ = KannuEnums::ErrorCode::None;
    errorDetail_.clear();
    emit errorChanged();
}

void ViewModel::fail(const Error& error) {
    error_ = errorCode(error.code());
    errorDetail_ = error_ == KannuEnums::ErrorCode::Other ? QString::fromUtf8(error.what())
                                                         : QString();
    emit errorChanged();
}

}  // namespace kannu::models
