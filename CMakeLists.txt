cmake_minimum_required(VERSION 3.10)
project(wpe_osr_examples)

set(CMAKE_CXX_STANDARD 17)

find_package(PkgConfig REQUIRED)

pkg_check_modules(WPE REQUIRED wpe-1.0)
pkg_check_modules(WPE_FDO REQUIRED wpebackend-fdo-1.0)
pkg_check_modules(WEBKIT REQUIRED wpe-webkit-2.0)
pkg_check_modules(GLIB REQUIRED glib-2.0)
pkg_check_modules(EPOXY REQUIRED epoxy)
pkg_check_modules(WAYLAND_CLIENT REQUIRED wayland-client)
pkg_check_modules(WAYLAND_SERVER REQUIRED wayland-server)
pkg_check_modules(WAYLAND_EGL REQUIRED wayland-egl)

include_directories(SYSTEM
    ${WPE_INCLUDE_DIRS}
    ${WPE_FDO_INCLUDE_DIRS}
    ${WEBKIT_INCLUDE_DIRS}
    ${GLIB_INCLUDE_DIRS}
    ${EPOXY_INCLUDE_DIRS}
    ${WAYLAND_CLIENT_INCLUDE_DIRS}
    ${WAYLAND_SERVER_INCLUDE_DIRS}
    ${WAYLAND_EGL_INCLUDE_DIRS}
    "${CMAKE_SYSROOT}/usr/include/aarch64-linux-gnu"
    "${CMAKE_SYSROOT}/usr/include"
)

# Fix for missing stddef.h/cstdio etc. when using -nostdinc in toolchain
set(GCC_INTERNAL_INCLUDE "/usr/aarch64-linux-gnu/include/c++/12")
set(GCC_INTERNAL_INCLUDE2 "/usr/lib/gcc-cross/aarch64-linux-gnu/12/include")
set(GCC_INTERNAL_INCLUDE3 "/usr/aarch64-linux-gnu/include/c++/12/aarch64-linux-gnu")
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -isystem ${GCC_INTERNAL_INCLUDE} -isystem ${GCC_INTERNAL_INCLUDE2} -isystem ${GCC_INTERNAL_INCLUDE3}")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -isystem ${GCC_INTERNAL_INCLUDE} -isystem ${GCC_INTERNAL_INCLUDE2} -isystem ${GCC_INTERNAL_INCLUDE3}")

link_directories(
    ${WPE_LIBRARY_DIRS}
    ${WPE_FDO_LIBRARY_DIRS}
    ${WEBKIT_LIBRARY_DIRS}
    ${GLIB_LIBRARY_DIRS}
    ${EPOXY_LIBRARY_DIRS}
)

# WPE Zero-Copy (EGLImage) + SHM fallback example
add_executable(wpe-simple-gl src/simple_window_gl.cpp src/xdg-shell-protocol.c)
target_link_libraries(wpe-simple-gl
    ${WPE_LIBRARIES}
    ${WPE_FDO_LIBRARIES}
    ${WEBKIT_LIBRARIES}
    ${GLIB_LIBRARIES}
    ${EPOXY_LIBRARIES}
    ${WAYLAND_CLIENT_LIBRARIES}
    ${WAYLAND_SERVER_LIBRARIES}
    ${WAYLAND_EGL_LIBRARIES}
    woff2dec
    avif
    gav1
    yuv
    woff2common
)
