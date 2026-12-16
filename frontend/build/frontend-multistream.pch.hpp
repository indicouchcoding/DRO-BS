/* Precompiled header (BUILD.md) for the frontend unity groups
 * frontend.multistream. C++. Every implementation file in them includes this header and
 * nothing else: the includes and macro setup below are theirs, in group and
 * file order. */

#pragma once

/* docks/MultistreamDock.cpp */
#include "frontend/docks/MultistreamDock.hpp"
#include "frontend/utility/obs-multistream.h"

#include <OBSApp.hpp>
#include <widgets/OBSBasic.hpp>

#include <obs-frontend-api.h>
#include <obs.hpp>
#include <qt-wrappers.hpp>
#include <util/config-file.h>
#include <util/dstr.h>

#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cstring>
#include <string>
