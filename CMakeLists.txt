cmake_minimum_required(VERSION 3.21)
project(JayApp VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.4 REQUIRED COMPONENTS Quick QuickControls2 Network)
qt_standard_project_setup()

qt_add_executable(jay-app src/app/main.cpp)
target_compile_features(jay-app PRIVATE cxx_std_20)
target_include_directories(jay-app PRIVATE src/features/chat src/features/connection)
target_link_libraries(jay-app PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Network)

set_source_files_properties(src/app/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(src/features/avatar/AvatarPage.qml PROPERTIES QT_RESOURCE_ALIAS AvatarPage.qml)
set_source_files_properties(src/features/avatar/AvatarStage.qml PROPERTIES QT_RESOURCE_ALIAS AvatarStage.qml)
set_source_files_properties(src/features/chat/ChatPage.qml PROPERTIES QT_RESOURCE_ALIAS ChatPage.qml)
set_source_files_properties(src/features/connection/ConnectionPanel.qml
  PROPERTIES QT_RESOURCE_ALIAS ConnectionPanel.qml)
set_source_files_properties(src/ui/Theme.qml
  PROPERTIES QT_RESOURCE_ALIAS Theme.qml QT_QML_SINGLETON_TYPE TRUE)

set_source_files_properties(src/features/avatar/portrait.jpg PROPERTIES QT_RESOURCE_ALIAS portrait.jpg)
set_source_files_properties(src/features/avatar/ContextCard.qml PROPERTIES QT_RESOURCE_ALIAS ContextCard.qml)
set_source_files_properties(src/ui/ModeButton.qml PROPERTIES QT_RESOURCE_ALIAS ModeButton.qml)

qt_add_qml_module(jay-app
  URI Jay.App
  VERSION 1.0
  RESOURCE_PREFIX /qt/qml
  SOURCES
    src/features/chat/chat_latency.cpp
    src/features/chat/chat_latency.h
    src/features/connection/connection_model.cpp
    src/features/connection/connection_model.h
    src/infrastructure/ipc/daemon_session.cpp
    src/infrastructure/ipc/daemon_session.h
    src/infrastructure/ipc/local_socket.cpp
    src/infrastructure/ipc/local_socket.h
  RESOURCES src/features/avatar/portrait.jpg
  QML_FILES
    src/ui/ModeButton.qml
    src/features/avatar/ContextCard.qml
    src/app/Main.qml
    src/features/avatar/AvatarPage.qml
    src/features/avatar/AvatarStage.qml
    src/features/chat/ChatPage.qml
    src/features/connection/ConnectionPanel.qml
    src/ui/Theme.qml
)
