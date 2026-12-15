/* Precompiled header (BUILD.md) for the frontend unity groups
 * frontend.chat. C++. Every implementation file in them includes this header and
 * nothing else: the includes and macro setup below are theirs, in group and
 * file order. */

#pragma once

/* docks/ChatDock.cpp */
#include "frontend/docks/ChatDock.hpp"
#include "frontend/utility/obs-chat.h"

#include <OBSApp.hpp>
#include <widgets/OBSBasic.hpp>

#include <obs.h>
#include <util/config-file.h>

#include <QBuffer>
#include <QColor>
#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMovie>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollBar>
#include <QSslSocket>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
