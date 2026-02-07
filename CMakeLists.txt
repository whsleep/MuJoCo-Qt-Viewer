cmake_minimum_required(VERSION 3.14)

project(Mujoco_Qt VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS
    Core
    Quick
    Quick3D
    Controls
    OpenGL
)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS
    Core
    Quick
    Quick3D
    OpenGL
)

set(MUJOCO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/mujoco-3.2.5")

# 验证路径
if(NOT EXISTS ${MUJOCO_DIR})
    message(FATAL_ERROR "MuJoCo directory not found: ${MUJOCO_DIR}")
else()
    message(STATUS "MuJoCo directory found in: ${MUJOCO_DIR}")
endif()

# MuJoCo头文件路径
set(MUJOCO_INCLUDE_DIR "${MUJOCO_DIR}/include")
if(NOT EXISTS "${MUJOCO_INCLUDE_DIR}/mujoco/mujoco.h")
    message(FATAL_ERROR "mujoco.h not found in ${MUJOCO_INCLUDE_DIR}/mujoco/")
else()
    message(STATUS "mujoco.h found in ${MUJOCO_INCLUDE_DIR}/mujoco/")
endif()


# 查找MuJoCo库文件（MinGW使用.a或.dll）
find_library(MUJOCO_LIBRARY
    NAMES mujoco mujoco.lib libmujoco
    PATHS "${MUJOCO_DIR}/lib"
    NO_DEFAULT_PATH
)
if(NOT MUJOCO_LIBRARY)
    if(EXISTS "${MUJOCO_DIR}/lib/mujoco.dll")
        set(MUJOCO_LIBRARY "${MUJOCO_DIR}/lib/mujoco.dll")
    elseif(EXISTS "${MUJOCO_DIR}/lib/libmujoco.a")
        set(MUJOCO_LIBRARY "${MUJOCO_DIR}/lib/libmujoco.a")
    else()
        message(FATAL_ERROR "MuJoCo library not found in ${MUJOCO_DIR}/lib")
    endif()
endif()
# 打印状态
message(STATUS "MuJoCo include: ${MUJOCO_INCLUDE_DIR}")
message(STATUS "MuJoCo library: ${MUJOCO_LIBRARY}")



set(PROJECT_SOURCES
        main.cpp
        qml.qrc
)

if(${QT_VERSION_MAJOR} GREATER_EQUAL 6)
    qt_add_executable(Mujoco_Qt
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
# Define target properties for Android with Qt 6 as:
#    set_property(TARGET Mujoco_Qt APPEND PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR
#                 ${CMAKE_CURRENT_SOURCE_DIR}/android)
# For more information, see https://doc.qt.io/qt-6/qt-add-executable.html#target-creation
else()
    if(ANDROID)
        add_library(Mujoco_Qt SHARED
            ${PROJECT_SOURCES}
        )
# Define properties for Android with Qt 5 after find_package() calls as:
#    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
    else()
        add_executable(Mujoco_Qt
          ${PROJECT_SOURCES}
          cpp/MujocoDirectRender.cpp
          cpp/MujocoDirectRender.h
        )
    endif()
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}    # 项目根目录
    ${MUJOCO_INCLUDE_DIR}          # MuJoCo include目录
)

target_link_libraries(Mujoco_Qt
  PRIVATE Qt${QT_VERSION_MAJOR}::Core
  Qt${QT_VERSION_MAJOR}::Quick
  Qt${QT_VERSION_MAJOR}::Quick3D
  Qt${QT_VERSION_MAJOR}::OpenGL
  ${MUJOCO_LIBRARY}
)

# if(WIN32)
#     # Windows 必须链接 opengl32 和 glu32
#     target_link_libraries(Waist_New PRIVATE opengl32 glu32)
# endif()

if(WIN32)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${MUJOCO_DIR}/lib/mujoco.lib"
        $<TARGET_FILE_DIR:${PROJECT_NAME}>
    )
endif()

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
if(${QT_VERSION} VERSION_LESS 6.1.0)
  set(BUNDLE_ID_OPTION MACOSX_BUNDLE_GUI_IDENTIFIER com.example.Mujoco_Qt)
endif()
set_target_properties(Mujoco_Qt PROPERTIES
    ${BUNDLE_ID_OPTION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

include(GNUInstallDirs)
install(TARGETS Mujoco_Qt
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})

if(QT_VERSION_MAJOR EQUAL 6)
    qt_import_qml_plugins(Mujoco_Qt)
    qt_finalize_executable(Mujoco_Qt)
endif()
