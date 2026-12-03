/* Precompiled header (BUILD.md) for the frontend unity groups
 * frontend.hardware-profile. C++. Every implementation file in them includes this header and
 * nothing else: the includes and macro setup below are theirs, in group and
 * file order. */

#pragma once

/* utility/HardwareProfile.cpp */
#include "frontend/utility/HardwareProfile.hpp"
#include "frontend/utility/system-info.hpp"

#ifdef OBS_HARDWARE_PROFILE
#include "frontend/utility/obs-hardware-profile.h"
#endif

#include <OBSApp.hpp>
#include <widgets/OBSBasic.hpp>

#include <obs.h>
#include <qt-wrappers.hpp>
#include <util/config-file.h>

#include <QGuiApplication>
#include <QScreen>
#include <QStringList>

#include <algorithm>
#include <cstring>
#include <string>
