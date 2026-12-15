# OBS CMake Windows CPack per-generator settings (#3476)
#
# CPack includes this file (CPACK_PROJECT_CONFIG_FILE) once per generator, with
# CPACK_GENERATOR set to the one running. The portable ZIP keeps its settings;
# the WIX MSI is branded BETA so Add/Remove Programs, the Start menu and the
# installer UI all say so, and ships without the PDBs, which the release
# publishes as a separate -symbols.zip like the ZIP does (#627).

if(CPACK_GENERATOR STREQUAL "WIX")
  set(CPACK_PACKAGE_NAME "DRO-BS")
  # Add/Remove Programs shows the vendor as the publisher: DRO-BS, not the
  # OBS Project's website it inherits (DRO-BS is an independent fork). The
  # MSI file says DRO-BS too; the release renames it with its version.
  set(CPACK_PACKAGE_VENDOR "DRO-BS")
  set(CPACK_PACKAGE_FILE_NAME "DRO-BS-windows-${CPACK_WIX_ARCHITECTURE}-setup")
  # An MSI ProductVersion is numeric (major.minor.build); keep the leading
  # numeric part of the canonical OBS version.
  string(REGEX MATCH "^[0-9]+(\\.[0-9]+(\\.[0-9]+)?)?" _obs_msi_version "${CPACK_PACKAGE_VERSION}")
  set(CPACK_PACKAGE_VERSION "${_obs_msi_version}")
  # A release MSI carries the DRO-BS version, so Add/Remove Programs shows
  # it; test builds (no release version) keep the OBS base version.
  if(CPACK_DROBS_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)")
    set(CPACK_PACKAGE_VERSION "${CMAKE_MATCH_1}")
  endif()
  # The feature tree lets the browser source be left out (cpackconfig.cmake).
  set(CPACK_WIX_UI_REF WixUI_FeatureTree)
  # CPack lists the components when include(CPack) runs, in defaults.cmake,
  # before any plugin is installed: name every feature the MSI must carry.
  set(CPACK_COMPONENTS_ALL Runtime BrowserSource)
  # Windows makes a System Restore point before an MSI copies anything:
  # minutes on a slow disk, with the progress bar still empty. Skip it.
  set(CPACK_WIX_PROPERTY_MSIFASTINSTALL "1")
  set(CPACK_PRE_BUILD_SCRIPTS "${CMAKE_CURRENT_LIST_DIR}/cpack-wix-strip-pdb.cmake")
endif()
