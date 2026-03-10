set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_VERSION 1)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CMAKE_LIBRARY_ARCHITECTURE aarch64-linux-gnu)

if(NOT CMAKE_SYSROOT)
    file(REAL_PATH "${CMAKE_SOURCE_DIR}/vendor/rpi/root_fs" ABS_ROOT_FS_PATH)
    set(CMAKE_SYSROOT "${ABS_ROOT_FS_PATH}")
endif()

set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc-12)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++-12)

set(CMAKE_SYSROOT_COMPILE "${CMAKE_SYSROOT}")
set(CMAKE_SYSROOT_LINK "${CMAKE_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "${CMAKE_SYSROOT}")
set(CMAKE_PREFIX_PATH ${CMAKE_SYSROOT})
set(CMAKE_BUILD_RPATH ${CMAKE_SYSROOT})


# Set compiler flags
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} --sysroot=${CMAKE_SYSROOT} -march=armv8.2-a -mtune=cortex-a76 -mabi=lp64 -isystem ${CMAKE_SYSROOT}/usr/include -isystem ${CMAKE_SYSROOT}/usr/include/aarch64-linux-gnu")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} --sysroot=${CMAKE_SYSROOT} -march=armv8.2-a -mtune=cortex-a76 -mabi=lp64 -nostdinc++ -isystem ${CMAKE_SYSROOT}/usr/include -isystem ${CMAKE_SYSROOT}/usr/include/aarch64-linux-gnu -isystem ${CMAKE_SYSROOT}/usr/include/c++/12 -isystem ${CMAKE_SYSROOT}/usr/include/aarch64-linux-gnu/c++/12")

# Set library paths
set(CMAKE_LIBRARY_PATH "${CMAKE_SYSROOT}/lib/aarch64-linux-gnu;${CMAKE_SYSROOT}/usr/lib/aarch64-linux-gnu")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
# Search headers and libraries in the target environment only.
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
