# OBS CMake Windows CPack configuration module

include_guard(GLOBAL)

include(cpackconfig_common)

# Add GPLv2 license file to CPack
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/frontend/data/license/gplv2.txt")
set(CPACK_PACKAGE_VERSION "${OBS_VERSION_CANONICAL}")
set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-windows-${CMAKE_VS_PLATFORM_NAME}")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY FALSE)
# ZIP is the portable package every build makes. The release also runs
# `cpack -G WIX` (ci/windows_msi.py) for the BETA MSI installer (#3476); the
# WiX .NET tool is only installed there, so plain builds stay ZIP-only.
set(CPACK_GENERATOR ZIP)
set(CPACK_THREADS 0)
set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_CURRENT_LIST_DIR}/cpack-wix-generator.cmake")

# WiX MSI settings. The upgrade code stays fixed forever so each new MSI
# replaces the installed one; the product code is new for every build.
set(CPACK_WIX_VERSION 4)
set(CPACK_WIX_UPGRADE_GUID "CF75BB05-17C1-4DA9-8948-72E93F2B6767")
set(CPACK_WIX_INSTALL_SCOPE perMachine)
set(CPACK_WIX_UI_REF WixUI_InstallDir)
set(CPACK_WIX_PRODUCT_ICON "${CMAKE_SOURCE_DIR}/frontend/cmake/windows/obs-studio.ico")
# DROBS: the installer pages show the DROBS emblem instead of WiX's stock art.
set(CPACK_WIX_UI_BANNER "${CMAKE_SOURCE_DIR}/frontend/cmake/windows/drobs-wix-banner.bmp")
set(CPACK_WIX_UI_DIALOG "${CMAKE_SOURCE_DIR}/frontend/cmake/windows/drobs-wix-dialog.bmp")
set(CPACK_WIX_PROGRAM_MENU_FOLDER "DRO-BS")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "DROBS")
set(CPACK_PACKAGE_EXECUTABLES obs64 "DRO-BS")
# DROBS: a desktop shortcut too, so a new user finds the app after installing.
set(CPACK_CREATE_DESKTOP_LINKS obs64)
set(CPACK_WIX_PROPERTY_ARPHELPLINK "https://github.com/indicouchcoding/DRO-BS/issues")
set(CPACK_WIX_PROPERTY_ARPURLUPDATEINFO "https://github.com/indicouchcoding/DRO-BS/releases/latest")
set(CPACK_WIX_PROPERTY_ARPURLINFOABOUT "https://github.com/indicouchcoding/DRO-BS")
# Release MSIs carry the DRO-BS version (cpack-wix-generator.cmake) and a
# template that lets them replace any installed DRO-BS, older ones that
# carry the OBS base version 33.0.0 included (cpack-wix-template.cmake).
set(CPACK_DROBS_VERSION "${OBS_RUST_RELEASE_VERSION}")
include("${CMAKE_CURRENT_LIST_DIR}/cpack-wix-template.cmake")
drobs_wix_template("${CMAKE_BINARY_DIR}/drobs-wix/WIX.template.in")
set(CPACK_WIX_TEMPLATE "${CMAKE_BINARY_DIR}/drobs-wix/WIX.template.in")
if(CMAKE_VS_PLATFORM_NAME MATCHES "^[Aa][Rr][Mm]64$")
  set(CPACK_WIX_ARCHITECTURE arm64)
else()
  set(CPACK_WIX_ARCHITECTURE x64)
endif()

# Ship the Visual C++ runtime (vcruntime140*.dll, msvcp140*.dll, ...) next to
# obs64.exe so the zip starts on machines without the redistributable (#626).
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION "${OBS_EXECUTABLE_DESTINATION}")
set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT Runtime)
include(InstallRequiredSystemLibraries)

include(CPack)

# DROBS: the MSI's feature list. The portable ZIP still holds every component.
cpack_add_component(
  Runtime
  DISPLAY_NAME "DRO-BS"
  DESCRIPTION "The app, its encoders, capture sources and filters."
  REQUIRED
)
cpack_add_component(
  BrowserSource
  DISPLAY_NAME "Browser Source and browser docks"
  DESCRIPTION
    "Web overlays and alerts (Browser Source) and browser docks such as stream chat. About 310 MB. DRO-BS works without it, and scenes keep their browser sources for when it is installed."
)
