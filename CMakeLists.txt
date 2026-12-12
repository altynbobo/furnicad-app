cmake_minimum_required(VERSION 3.19)
project(FurniCAD VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(MSVC)
    add_compile_options(/utf-8 /W3)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets)

# --- Ядро: без GUI, только QtCore/QtGui (цвета, геометрия). Тестируется отдельно.
add_library(furnicore STATIC
    src/core/Expr.h         src/core/Expr.cpp
    src/core/Library.h      src/core/Library.cpp
    src/core/Project.h      src/core/Project.cpp
    src/core/Nesting.h      src/core/Nesting.cpp
    src/core/Estimate.h     src/core/Estimate.cpp
    src/core/CabinetBuilder.h src/core/CabinetBuilder.cpp
    src/core/Skeleton.h     src/core/Skeleton.cpp
    src/core/Mesh.h         src/core/Mesh.cpp
    src/core/PriceImport.h  src/core/PriceImport.cpp
)
target_include_directories(furnicore PUBLIC src)
target_link_libraries(furnicore PUBLIC Qt6::Core Qt6::Gui)

# --- Приложение
qt_add_executable(FurniCAD WIN32
    src/main.cpp
    src/ui/MainWindow.h       src/ui/MainWindow.cpp
    src/ui/View3D.h           src/ui/View3D.cpp
    src/ui/PanelEditor.h      src/ui/PanelEditor.cpp
    src/ui/ParamsWidget.h     src/ui/ParamsWidget.cpp
    src/ui/ZonesWidget.h      src/ui/ZonesWidget.cpp
    src/ui/PriceImportDialog.h src/ui/PriceImportDialog.cpp
    src/ui/LibraryDialog.h    src/ui/LibraryDialog.cpp
    src/ui/CabinetDialog.h    src/ui/CabinetDialog.cpp
    src/ui/EstimateWidget.h   src/ui/EstimateWidget.cpp
    src/ui/CuttingWidget.h    src/ui/CuttingWidget.cpp
)
target_link_libraries(FurniCAD PRIVATE furnicore Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets)

# --- Тест ядра (консольный)
enable_testing()
qt_add_executable(core_test tests/core_test.cpp)
set_target_properties(core_test PROPERTIES WIN32_EXECUTABLE OFF)
target_link_libraries(core_test PRIVATE furnicore)
target_compile_definitions(core_test PRIVATE TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
add_test(NAME core_test COMMAND core_test)
