# A single full-build package with standard format-specific filenames.
set(MACROMATE_PACKAGE_MAINTAINER "Dmitry Salmin <salmin.dmitriy@gmail.com>" CACHE STRING "Package maintainer contact")

set(CPACK_PACKAGE_NAME "macromate")
set(CPACK_PACKAGE_VENDOR "MacroMate")
set(CPACK_PACKAGE_CONTACT "${MACROMATE_PACKAGE_MAINTAINER}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_HOMEPAGE_URL "${PROJECT_HOMEPAGE_URL}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "macromate-${PROJECT_VERSION}-linux-x86_64")
set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "macromate-${PROJECT_VERSION}")

# A default cpack invocation only needs the archive generator. Build each
# native format on its target distribution with the matching package tools.
set(CPACK_GENERATOR "TGZ")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_CURRENT_LIST_DIR}/PackageGenerator.cmake")

set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${CPACK_PACKAGE_CONTACT}")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
set(CPACK_DEBIAN_PACKAGE_RELEASE "1")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME "macromate_${PROJECT_VERSION}-1_amd64.deb")

set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_PACKAGE_URL "${PROJECT_HOMEPAGE_URL}")
set(CPACK_RPM_PACKAGE_GROUP "Applications/System")
set(CPACK_RPM_PACKAGE_RELEASE "1")
set(CPACK_RPM_PACKAGE_RELEASE_DIST OFF)
set(CPACK_RPM_PACKAGE_ARCHITECTURE "x86_64")
set(CPACK_RPM_PACKAGE_AUTOREQPROV ON)
set(CPACK_RPM_FILE_NAME "macromate-${PROJECT_VERSION}-1.x86_64.rpm")
# Do not claim ownership of standard directories shared with system packages.
list(APPEND CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    /usr/lib/udev /usr/lib/udev/rules.d /usr/share/licenses)
if(MACROMATE_INSTALL_NATIVE_RULES)
    set(CPACK_RPM_USER_FILELIST "%license /usr/share/licenses/macromate/LICENSE")
endif()

# Record the chosen installation layout in CPackConfig.cmake so its
# per-generator config can reject mismatches before producing an artifact.
set(CPACK_MACROMATE_NATIVE_RULES "${MACROMATE_INSTALL_NATIVE_RULES}")
set(CPACK_MACROMATE_DOCS "${MACROMATE_BUILD_DOCS}")
include(CPack)
