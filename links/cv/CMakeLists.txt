# cv link library — OpenCV image operators
set(LINK_NAME cv)
set(LINK_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cv.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cv_shape.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cv_stat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cv_feat.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cv_calib.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cv_code.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cv_xform.cpp
)

set(ASCRIPT_OPENCV_ROOT "${CMAKE_SOURCE_DIR}/lib/opencv" CACHE PATH "Vendored OpenCV install tree")

if(NOT EXISTS "${ASCRIPT_OPENCV_ROOT}/lib/cmake/opencv4/OpenCVConfig.cmake")
    message(WARNING
        "OpenCV not found at ${ASCRIPT_OPENCV_ROOT}; the cv link is skipped.\n"
        "Install the static package as described in lib/opencv/README.md, "
        "or pass -DASCRIPT_OPENCV_ROOT=<install tree>.")
    return()
endif()

find_package(OpenCV 4.14 CONFIG REQUIRED COMPONENTS core imgproc imgcodecs photo flann features2d calib3d objdetect
    PATHS "${ASCRIPT_OPENCV_ROOT}/lib/cmake/opencv4"
    NO_DEFAULT_PATH)

add_library(${LINK_NAME} SHARED ${LINK_SRC})
target_include_directories(${LINK_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/lib/alxlib/include/alxbase
    ${PROJECT_SOURCE_DIR}/lib/alxlib/include/alxcore
    ${PROJECT_SOURCE_DIR}/lib/alxlib/include/alxcomm
    ${PROJECT_SOURCE_DIR}/lib/alxlib/include/alxscpt
    ${OpenCV_INCLUDE_DIRS}
)
# libalxcore exports its own libjpeg/zlib symbols; the bundled OpenCV archives
# must resolve first, or the loader binds them to the ABI-incompatible copy.
file(GLOB OPENCV_3RDPARTY_LIBS "${ASCRIPT_OPENCV_ROOT}/lib/opencv4/3rdparty/*.a")
target_link_libraries(${LINK_NAME} PRIVATE
    ${OpenCV_LIBS}
    ${OPENCV_3RDPARTY_LIBS}
    ${CMAKE_SOURCE_DIR}/bin/alxlib/libalxbase.so
)
if(NOT MSVC)
    target_compile_options(${LINK_NAME} PRIVATE
        -fvisibility=hidden
        -ffunction-sections
        -fdata-sections
    )
    # keep the statically linked OpenCV symbols local to cv.so, drop unused sections,
    # and prevent dlclose from unloading OpenCV's global worker thread pool
    target_link_options(${LINK_NAME} PRIVATE
        "-Wl,--exclude-libs,ALL"
        "-Wl,--gc-sections"
        "-Wl,--as-needed"
        "-Wl,-z,nodelete"
    )
endif()
set_target_properties(${LINK_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME ${LINK_NAME}
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin/links
    BUILD_WITH_INSTALL_RPATH TRUE
    INSTALL_RPATH "$ORIGIN/../alxlib"
)
axc_embed_meta(${LINK_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/cv.json)
