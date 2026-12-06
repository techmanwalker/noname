#pragma once

#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

namespace Repeat {
    Q_NAMESPACE
    QML_ELEMENT
    enum class Mode { off, one, all };
    Q_ENUM_NS(Mode)
}

namespace Playback {
    Q_NAMESPACE
    QML_ELEMENT
    enum class State { paused, playing, stopped };
    Q_ENUM_NS(State)
}
