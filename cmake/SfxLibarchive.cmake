# Prefer a FreeBSD library that can actually read and write deflated ZIPs.
if(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
    option(SFX_PREFER_SYSTEM_LIBARCHIVE "Use compatible system libarchive" ON)
    if(SFX_PREFER_SYSTEM_LIBARCHIVE AND NOT CMAKE_CROSSCOMPILING)
        find_package(LibArchive 3.8.12 QUIET)
        if(LibArchive_FOUND)
            include(CheckCXXSourceRuns)
            include(CMakePushCheckState)
            cmake_push_check_state(RESET)
            set(CMAKE_REQUIRED_LIBRARIES LibArchive::LibArchive)
            unset(SFX_ARCHIVE_ZIP_OK CACHE)
            check_cxx_source_runs([=[
                #include <archive.h>
                int main() {
                    auto* r=archive_read_new();
                    auto* w=archive_write_new();
                    if (!r || !w || !archive_zlib_version() ||
                        archive_read_support_format_zip(r)!=ARCHIVE_OK ||
                        archive_write_set_format_zip(w)!=ARCHIVE_OK ||
                        archive_write_set_format_option(w,"zip","compression","deflate")!=ARCHIVE_OK ||
                        archive_write_set_format_option(w,"zip","compression-level","6")!=ARCHIVE_OK) return 1;
                    archive_read_free(r); archive_write_free(w); return 0;
                }
            ]=] SFX_ARCHIVE_ZIP_OK)
            cmake_pop_check_state()
            if(SFX_ARCHIVE_ZIP_OK)
                add_library(sfx_libarchive INTERFACE)
                target_link_libraries(sfx_libarchive INTERFACE LibArchive::LibArchive)
                add_library(sfx::libarchive ALIAS sfx_libarchive)
                message(STATUS "SFX: FreeBSD system libarchive ${LibArchive_VERSION} ${LibArchive_LIBRARIES} (ZIP check passed)")
                return()
            endif()
        endif()
        message(STATUS "SFX: system libarchive 3.8.12+ with ZIP unavailable, using bundled copy")
    else()
        message(STATUS "SFX: using bundled libarchive (preference off or cross build)")
    endif()
endif()

include(ExternalProject)

if(CMAKE_VERSION VERSION_LESS 3.18)
    message(FATAL_ERROR "The pinned archive source build requires CMake 3.18 or newer")
endif()

set(SFX_ZLIB_VERSION "1.4")
set(SFX_ZLIB_SHA256 "02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584")
set(SFX_ZLIB_ARCHIVE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/zlib/${SFX_ZLIB_VERSION}/artifacts/zlib-${SFX_ZLIB_VERSION}.tar.gz")
set(SFX_LIBARCHIVE_VERSION "3.8.12")
set(SFX_LIBARCHIVE_SHA256 "5e147a7c090cadb9e4750cf943e2e021f4f5fde8fd4bf8e0917d05306445082c")
set(SFX_LIBARCHIVE_ARCHIVE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libarchive/${SFX_LIBARCHIVE_VERSION}/artifacts/libarchive-${SFX_LIBARCHIVE_VERSION}.zip")

set(SFX_SYSTEM_ZLIB_LIBRARY "")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    option(SFX_PREFER_SYSTEM_ZLIB "Prefer an installed zlib for Linux source builds" OFF)
    if(SFX_PREFER_SYSTEM_ZLIB)
        find_package(ZLIB 1.2.11 QUIET MODULE)
        if(ZLIB_FOUND)
            # Use the same library for libarchive's configure and the final SFX link.
            if(EXISTS "${ZLIB_LIBRARY_RELEASE}")
                set(SFX_SYSTEM_ZLIB_LIBRARY "${ZLIB_LIBRARY_RELEASE}")
            elseif(EXISTS "${ZLIB_LIBRARY}")
                set(SFX_SYSTEM_ZLIB_LIBRARY "${ZLIB_LIBRARY}")
            endif()
        endif()
    endif()
endif()

set(archive_components LIBARCHIVE)
if(SFX_SYSTEM_ZLIB_LIBRARY)
    message(STATUS "SFX zlib: system ${ZLIB_VERSION_STRING} (${SFX_SYSTEM_ZLIB_LIBRARY})")
else()
    if(SFX_PREFER_SYSTEM_ZLIB AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(STATUS "SFX zlib: compatible system zlib unavailable, using bundled ${SFX_ZLIB_VERSION}")
    else()
        message(STATUS "SFX zlib: bundled ${SFX_ZLIB_VERSION}")
    endif()
    list(APPEND archive_components ZLIB)
    set(SFX_BUNDLED_ARCHIVE_ZLIB_VERSION "${SFX_ZLIB_VERSION}")
endif()
foreach(component IN LISTS archive_components)
    if(NOT EXISTS "${SFX_${component}_ARCHIVE}")
        message(FATAL_ERROR "Pinned ${component} source archive is missing")
    endif()
    file(SHA256 "${SFX_${component}_ARCHIVE}" actual_sha256)
    if(NOT actual_sha256 STREQUAL SFX_${component}_SHA256)
        message(FATAL_ERROR
            "Pinned ${component} source hash mismatch: ${actual_sha256}")
    endif()
endforeach()

set(SFX_ARCHIVE_SOURCE_ROOT "${CMAKE_CURRENT_BINARY_DIR}/third-party/archive-sources")
set(SFX_ZLIB_SOURCE
    "${SFX_ARCHIVE_SOURCE_ROOT}/zlib/zlib-${SFX_ZLIB_VERSION}")
set(SFX_LIBARCHIVE_SOURCE
    "${SFX_ARCHIVE_SOURCE_ROOT}/libarchive/libarchive-${SFX_LIBARCHIVE_VERSION}")

function(sfx_extract_archive_once archive expected_marker source_parent)
    if(NOT EXISTS "${expected_marker}")
        file(REMOVE_RECURSE "${source_parent}")
        file(MAKE_DIRECTORY "${source_parent}")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${source_parent}")
    endif()
    if(NOT EXISTS "${expected_marker}")
        message(FATAL_ERROR "Pinned source extraction did not produce ${expected_marker}")
    endif()
endfunction()

sfx_extract_archive_once(
    "${SFX_LIBARCHIVE_ARCHIVE}"
    "${SFX_LIBARCHIVE_SOURCE}/CMakeLists.txt"
    "${SFX_ARCHIVE_SOURCE_ROOT}/libarchive")

set(SFX_ZLIB_BUILD "${CMAKE_CURRENT_BINARY_DIR}/third-party/zlib-build")
set(SFX_ZLIB_INSTALL "${CMAKE_CURRENT_BINARY_DIR}/third-party/zlib-install")
set(SFX_LIBARCHIVE_BUILD "${CMAKE_CURRENT_BINARY_DIR}/third-party/libarchive-build-${SFX_LIBARCHIVE_VERSION}")
set(SFX_LIBARCHIVE_INSTALL "${CMAKE_CURRENT_BINARY_DIR}/third-party/libarchive-install-${SFX_LIBARCHIVE_VERSION}")
file(MAKE_DIRECTORY "${SFX_LIBARCHIVE_INSTALL}/include")
if(MSVC)
    set(SFX_ZLIB_LIBRARY "${SFX_ZLIB_INSTALL}/lib/libzs.lib")
    set(SFX_LIBARCHIVE_LIBRARY "${SFX_LIBARCHIVE_INSTALL}/lib/archive.lib")
else()
    set(SFX_ZLIB_LIBRARY "${SFX_ZLIB_INSTALL}/lib/libz.a")
    set(SFX_LIBARCHIVE_LIBRARY "${SFX_LIBARCHIVE_INSTALL}/lib/libarchive.a")
endif()

set(SFX_ARCHIVE_COMMON_CMAKE_ARGS
    "-DCMAKE_BUILD_TYPE=Release"
    "-DCMAKE_C_COMPILER:FILEPATH=${CMAKE_C_COMPILER}"
    "-DCMAKE_CXX_COMPILER:FILEPATH=${CMAKE_CXX_COMPILER}"
    "-DCMAKE_POSITION_INDEPENDENT_CODE=OFF")
if(MSVC)
    list(APPEND SFX_ARCHIVE_COMMON_CMAKE_ARGS
        "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded"
        "-DCMAKE_C_FLAGS=/D_WIN32_WINNT=0x0601 /DWINVER=0x0601"
        "-DCMAKE_SYSTEM_VERSION=${CMAKE_SYSTEM_VERSION}")
else()
    foreach(language C CXX)
        if(NOT "${CMAKE_${language}_COMPILER_ARG1}" STREQUAL "")
            # A compiler list retains required arguments in the child's first compiler probe.
            separate_arguments(compiler_arguments UNIX_COMMAND "${CMAKE_${language}_COMPILER_ARG1}")
            list(PREPEND compiler_arguments "${CMAKE_${language}_COMPILER}")
            string(REPLACE ";" "$<SEMICOLON>" compiler_command "${compiler_arguments}")
            list(REMOVE_ITEM SFX_ARCHIVE_COMMON_CMAKE_ARGS "-DCMAKE_${language}_COMPILER:FILEPATH=${CMAKE_${language}_COMPILER}")
            list(APPEND SFX_ARCHIVE_COMMON_CMAKE_ARGS "-DCMAKE_${language}_COMPILER:STRING=${compiler_command}")
        endif()
        if(NOT "${CMAKE_${language}_COMPILER_LAUNCHER}" STREQUAL "")
            string(REPLACE ";" "$<SEMICOLON>" compiler_launcher "${CMAKE_${language}_COMPILER_LAUNCHER}")
            list(APPEND SFX_ARCHIVE_COMMON_CMAKE_ARGS "-DCMAKE_${language}_COMPILER_LAUNCHER:STRING=${compiler_launcher}")
        endif()
    endforeach()
endif()

set(SFX_ARCHIVE_ENABLE_ICONV OFF)
set(SFX_ARCHIVE_ICONV_CMAKE_ARGS)
set(SFX_ARCHIVE_CHARSET_LIBRARY "")
if(NOT WIN32)
    # POSIX needs iconv for the archive engine's explicit UTF-8 ZIP headers.
    # Windows keeps libarchive's native conversion and its existing static inputs.
    find_package(Iconv REQUIRED)
    set(SFX_ARCHIVE_ENABLE_ICONV ON)
    # Use the same iconv provider in the child build and in the consumer link.
    # Libarchive otherwise probes host libcharset even when libc provides iconv.
    list(APPEND SFX_ARCHIVE_ICONV_CMAKE_ARGS
        "-UICONV_INCLUDE_DIR" "-UHAVE_ICONV_*"
        "-UHAVE_LOCALCHARSET_H" "-UHAVE_LOCALE_CHARSET")
    if(Iconv_IS_BUILT_IN)
        list(APPEND SFX_ARCHIVE_ICONV_CMAKE_ARGS "-DLIBICONV_PATH:FILEPATH=")
    else()
        get_filename_component(iconv_library_dir "${Iconv_LIBRARY}" DIRECTORY)
        unset(charset_in_iconv_dir CACHE)
        find_library(charset_in_iconv_dir NAMES charset PATHS "${iconv_library_dir}" NO_DEFAULT_PATH)
        if(charset_in_iconv_dir)
            set(SFX_ARCHIVE_CHARSET_LIBRARY "${charset_in_iconv_dir}")
        endif()
        list(APPEND SFX_ARCHIVE_ICONV_CMAKE_ARGS
            "-DICONV_INCLUDE_DIR:PATH=${Iconv_INCLUDE_DIR}"
            "-DLIBICONV_PATH:FILEPATH=${Iconv_LIBRARY}")
    endif()
    list(APPEND SFX_ARCHIVE_ICONV_CMAKE_ARGS "-DLIBCHARSET_PATH:FILEPATH=${SFX_ARCHIVE_CHARSET_LIBRARY}")
endif()

set(SFX_ARCHIVE_ZLIB_DEPENDENCIES)
set(SFX_ZLIB_LIBRARY_TYPE STATIC)
set(SFX_ZLIB_INCLUDE_DIR "${SFX_ZLIB_INSTALL}/include")
set(SFX_ZLIB_USE_STATIC_LIBS ON)
set(SFX_ZLIB_ROOT "${SFX_ZLIB_INSTALL}")
if(SFX_SYSTEM_ZLIB_LIBRARY)
    set(SFX_ZLIB_LIBRARY_TYPE UNKNOWN)
    set(SFX_ZLIB_LIBRARY "${SFX_SYSTEM_ZLIB_LIBRARY}")
    set(SFX_ZLIB_INCLUDE_DIR "${ZLIB_INCLUDE_DIR}")
    set(SFX_ZLIB_USE_STATIC_LIBS OFF)
    set(SFX_ZLIB_ROOT "")
else()
    sfx_extract_archive_once(
        "${SFX_ZLIB_ARCHIVE}"
        "${SFX_ZLIB_SOURCE}/CMakeLists.txt"
        "${SFX_ARCHIVE_SOURCE_ROOT}/zlib")
    file(MAKE_DIRECTORY "${SFX_ZLIB_INCLUDE_DIR}")
    list(APPEND SFX_ARCHIVE_ZLIB_DEPENDENCIES sfx_zlib_external)
    ExternalProject_Add(sfx_zlib_external
        SOURCE_DIR "${SFX_ZLIB_SOURCE}"
        BINARY_DIR "${SFX_ZLIB_BUILD}"
        INSTALL_DIR "${SFX_ZLIB_INSTALL}"
        CMAKE_ARGS
            ${SFX_ARCHIVE_COMMON_CMAKE_ARGS}
            "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>"
            "-DCMAKE_INSTALL_LIBDIR=lib"
            "-DZLIB_BUILD_SHARED=OFF"
            "-DZLIB_BUILD_STATIC=ON"
            "-DZLIB_BUILD_TESTING=OFF"
            "-DZLIB_INSTALL=ON"
        BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release
            --target zlibstatic
        # Keep installation in the producing step so CMake 3.18 can declare the
        # imported archive as a build byproduct for Ninja as well as MSBuild.
        COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release
            --target install
        BUILD_BYPRODUCTS "${SFX_ZLIB_LIBRARY}"
        INSTALL_COMMAND ""
        UPDATE_COMMAND ""
    )
endif()

ExternalProject_Add(sfx_libarchive_external
    PREFIX "${CMAKE_CURRENT_BINARY_DIR}/sfx_libarchive_external-${SFX_LIBARCHIVE_VERSION}"
    SOURCE_DIR "${SFX_LIBARCHIVE_SOURCE}"
    BINARY_DIR "${SFX_LIBARCHIVE_BUILD}"
    INSTALL_DIR "${SFX_LIBARCHIVE_INSTALL}"
    CMAKE_ARGS
        ${SFX_ARCHIVE_COMMON_CMAKE_ARGS}
        "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>"
        "-DCMAKE_INSTALL_LIBDIR=lib"
        "-DCMAKE_PREFIX_PATH=${SFX_ZLIB_ROOT}"
        "-DZLIB_ROOT=${SFX_ZLIB_ROOT}"
        "-DZLIB_USE_STATIC_LIBS=${SFX_ZLIB_USE_STATIC_LIBS}"
        "-DZLIB_LIBRARY:FILEPATH=${SFX_ZLIB_LIBRARY}"
        "-DZLIB_INCLUDE_DIR:PATH=${SFX_ZLIB_INCLUDE_DIR}"
        "-DBUILD_SHARED_LIBS=OFF"
        "-DENABLE_WERROR=OFF"
        "-DENABLE_MBEDTLS=OFF"
        "-DENABLE_NETTLE=OFF"
        "-DENABLE_OPENSSL=OFF"
        "-DENABLE_LIBB2=OFF"
        "-DENABLE_LZ4=OFF"
        "-DENABLE_LZO=OFF"
        "-DENABLE_LZMA=OFF"
        "-DENABLE_ZSTD=OFF"
        "-DENABLE_ZLIB=ON"
        "-DENABLE_BZip2=OFF"
        "-DENABLE_LIBXML2=OFF"
        "-DENABLE_EXPAT=OFF"
        "-DENABLE_WIN32_XMLLITE=OFF"
        "-DENABLE_PCREPOSIX=OFF"
        "-DENABLE_PCRE2POSIX=OFF"
        "-DENABLE_LIBGCC=OFF"
        "-DPOSIX_REGEX_LIB=NONE"
        "-DENABLE_CNG=OFF"
        "-DENABLE_TAR=OFF"
        "-DENABLE_CPIO=OFF"
        "-DENABLE_CAT=OFF"
        "-DENABLE_UNZIP=OFF"
        "-DENABLE_XATTR=OFF"
        "-DENABLE_ACL=OFF"
        "-DENABLE_ICONV=${SFX_ARCHIVE_ENABLE_ICONV}"
        ${SFX_ARCHIVE_ICONV_CMAKE_ARGS}
        "-DENABLE_TEST=OFF"
        "-DENABLE_COVERAGE=OFF"
        "-DENABLE_INSTALL=ON"
        "-DDONT_FAIL_ON_CRC_ERROR=OFF"
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release
        --target archive_static
    COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release
        --target install
    BUILD_BYPRODUCTS "${SFX_LIBARCHIVE_LIBRARY}"
    INSTALL_COMMAND ""
    UPDATE_COMMAND ""
    DEPENDS ${SFX_ARCHIVE_ZLIB_DEPENDENCIES}
)

add_library(sfx_zlib ${SFX_ZLIB_LIBRARY_TYPE} IMPORTED GLOBAL)
set_target_properties(sfx_zlib PROPERTIES
    IMPORTED_LOCATION "${SFX_ZLIB_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${SFX_ZLIB_INCLUDE_DIR}")
if(SFX_ARCHIVE_ZLIB_DEPENDENCIES)
    add_dependencies(sfx_zlib ${SFX_ARCHIVE_ZLIB_DEPENDENCIES})
endif()

add_library(sfx_libarchive STATIC IMPORTED GLOBAL)
set_target_properties(sfx_libarchive PROPERTIES
    IMPORTED_LOCATION "${SFX_LIBARCHIVE_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${SFX_LIBARCHIVE_INSTALL}/include"
    INTERFACE_COMPILE_DEFINITIONS LIBARCHIVE_STATIC
    INTERFACE_LINK_LIBRARIES sfx_zlib)
add_dependencies(sfx_libarchive sfx_libarchive_external)
if(WIN32)
    target_link_libraries(sfx_libarchive INTERFACE bcrypt)
else()
    target_link_libraries(sfx_libarchive INTERFACE Iconv::Iconv)
    if(CMAKE_SYSTEM_NAME STREQUAL "FreeBSD")
        # Static libarchive uses the base system digest and XML libraries.
        target_link_libraries(sfx_libarchive INTERFACE md bsdxml)
    endif()
    if(SFX_ARCHIVE_CHARSET_LIBRARY)
        target_link_libraries(sfx_libarchive INTERFACE "${SFX_ARCHIVE_CHARSET_LIBRARY}")
    endif()
endif()
add_library(sfx::libarchive ALIAS sfx_libarchive)
