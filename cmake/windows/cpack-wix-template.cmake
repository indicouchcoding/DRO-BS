# DRO-BS CPack WiX template
#
# Installs before DRO-BS 1.1.0 carry ProductVersion 33.0.0 (the OBS base
# version), so a release MSI that carries the DRO-BS version (1.1.0) looks
# older to Windows Installer, and CMake's stock template refuses it with
# DowngradeErrorMessage. This writes CMake's own template with that
# attribute (and AllowSameVersionUpgrades, which it covers) swapped for
# AllowDowngrades="yes": a DRO-BS MSI then replaces
# whatever DRO-BS is installed. It stops the configure when the stock
# template changes shape, rather than shipping an MSI that cannot upgrade.

include_guard(GLOBAL)

function(drobs_wix_template output)
  set(stock "${CMAKE_ROOT}/Modules/Internal/CPack/WIX.template.in")
  file(READ "${stock}" template)
  string(REGEX REPLACE "DowngradeErrorMessage=\"[^\"]*\"" "AllowDowngrades=\"yes\"" patched "${template}")
  # AllowDowngrades covers same-version upgrades; WiX rejects both together.
  string(REGEX REPLACE "[ \t\r\n]*AllowSameVersionUpgrades=\"[^\"]*\"" "" patched "${patched}")
  if(patched STREQUAL template OR NOT patched MATCHES "<MajorUpgrade")
    message(FATAL_ERROR "DRO-BS: ${stock} has no MajorUpgrade DowngradeErrorMessage to replace.")
  endif()
  file(WRITE "${output}" "${patched}")
endfunction()
