/* Precompiled header (BUILD.md) for the frontend unity groups
 * frontend.chat. C++. Every implementation file in them includes this header and
 * nothing else: the includes and macro setup below are theirs, in group and
 * file order. */

#pragma once

/* docks/ActivityDock.cpp */
#include "frontend/docks/ActivityDock.hpp"

#include <OBSApp.hpp>
#include <widgets/OBSBasic.hpp>

#include <qt-wrappers.hpp>
#include <util/util.hpp>

#include <QClipboard>
#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QGuiApplication>
#include <QHeaderView>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QSaveFile>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cstdlib>

/* docks/ChatDock.cpp */
#include "frontend/docks/ChatDock.hpp"
#include "frontend/docks/EmotePicker.hpp"
#include "frontend/docks/StreamInfoBar.hpp"
#include "frontend/docks/WebSocketClient.hpp"
#include "frontend/utility/obs-chat.h"

#include <OBSApp.hpp>
#include <widgets/OBSBasic.hpp>

#include <obs.h>
#include <util/config-file.h>

#include <QBuffer>
#include <QColor>
#include <QContextMenuEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QIcon>
#include <QInputDialog>
#include <QFontMetrics>
#include <QLabel>
#include <QLinearGradient>
#include <QLocale>
#include <QLineEdit>
#include <QMenu>
#include <QMovie>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <QScrollBar>
#include <QSslSocket>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

/* docks/EmotePicker.cpp */
#include "frontend/docks/EmotePicker.hpp"

#include <OBSApp.hpp>

#include <QBuffer>
#include <QIcon>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPixmap>
#include <QScrollBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

/* docks/StreamInfoBar.cpp */
#include "frontend/docks/StreamInfoBar.hpp"
#include "frontend/utility/obs-chat.h"

#include <OBSApp.hpp>

#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

/* docks/WebSocketClient.cpp */
#include "frontend/docks/WebSocketClient.hpp"
#include "frontend/utility/obs-chat.h"

#include <obs.h>

#include <QByteArray>
#include <QCryptographicHash>
#include <QList>
#include <QRandomGenerator>
#include <QSslSocket>
#include <QUrl>
