cmake_minimum_required(VERSION 3.20)
project(Kinext VERSION 1.5.2 LANGUAGES C CXX)
add_compile_definitions(KINEXT_VERSION="${PROJECT_VERSION}")   # build_release.bat sorar

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ONNX Runtime klasoru (NuGet paketinden cikarilan ya da GitHub release zip'i)
set(ONNXRUNTIME_DIR "${CMAKE_SOURCE_DIR}/third_party/onnxruntime" CACHE PATH "ONNX Runtime kok klasoru")
if(WIN32)
    option(USE_DIRECTML "GPU icin DirectML kullan (Microsoft.ML.OnnxRuntime.DirectML paketi)" ON)
else()
    set(USE_DIRECTML OFF)
endif()

find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs highgui videoio)
# raylib: eski ekran kartlari (Intel HD 3000 gibi, OpenGL 3.3 yok) da calissin diye OpenGL 2.1 ile derlenir.
# Kinext ozel shader kullanmadigi icin goruntu ayni kalir.
option(KINEXT_GL21 "raylib'i OpenGL 2.1 ile derle (eski GPU destegi)" ON)
if(KINEXT_GL21 AND EXISTS ${CMAKE_SOURCE_DIR}/third_party/raylib/CMakeLists.txt)
    # raylib kaynak kodu projede (third_party/raylib); internet ya da git gerekmez
    set(OPENGL_VERSION "2.1" CACHE STRING "" FORCE)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
    add_subdirectory(${CMAKE_SOURCE_DIR}/third_party/raylib ${CMAKE_BINARY_DIR}/raylib EXCLUDE_FROM_ALL)
else()
    find_package(raylib CONFIG REQUIRED)
endif()
find_package(Threads REQUIRED)

find_path(ORT_INCLUDE onnxruntime_cxx_api.h
    HINTS ${ONNXRUNTIME_DIR}/include
          ${ONNXRUNTIME_DIR}/build/native/include
          ${ONNXRUNTIME_DIR}/include/onnxruntime/core/session
    REQUIRED)
find_library(ORT_LIB onnxruntime
    HINTS ${ONNXRUNTIME_DIR}/lib
          ${ONNXRUNTIME_DIR}/runtimes/win-x64/native
          ${ONNXRUNTIME_DIR}/runtimes/linux-x64/native
    REQUIRED)

# --- Kinext Core: poz tahmini + iskelet + jestler (oyunlarin ortak parcasi) ---
add_library(kinext_core STATIC src/pose.cpp src/camera_list.cpp src/tracker.cpp src/mjpeg.cpp src/xenia_bridge.cpp src/phone_skeleton.cpp src/recorder.cpp)
target_include_directories(kinext_core PUBLIC src ${ORT_INCLUDE} ${OpenCV_INCLUDE_DIRS})
target_link_libraries(kinext_core PUBLIC ${ORT_LIB} ${OpenCV_LIBS} Threads::Threads)
if(USE_DIRECTML)
    target_compile_definitions(kinext_core PUBLIC USE_DIRECTML)
endif()
if(WIN32)
    # Kamera isimleri icin Media Foundation
    target_link_libraries(kinext_core PUBLIC mfplat mf mfuuid ole32 ws2_32)   # kamera adlari + telefon kamerasi (Wi-Fi)
    target_compile_definitions(kinext_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# --- Programlar ---
add_executable(kinext src/main.cpp)              # iskelet test araci
target_link_libraries(kinext PRIVATE kinext_core)

add_executable(kinext_games src/games_main.cpp)  # eski OpenCV oyunlari (test icin)
target_link_libraries(kinext_games PRIVATE kinext_core)

add_executable(kinext_dashboard src/dash/dashboard_main.cpp)   # ana program: dashboard + magaza + oyunlar
target_link_libraries(kinext_dashboard PRIVATE kinext_core raylib)
if(WIN32)
    target_sources(kinext_dashboard PRIVATE src/dash/kinext.rc)   # exe ikonu
endif()
add_custom_command(TARGET kinext_dashboard POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:kinext_dashboard>/assets)

# Windows: onnxruntime.dll (+ DirectML.dll) ve modelleri exe'lerin yanina kopyala
foreach(app kinext kinext_games kinext_dashboard)
    if(WIN32)
        get_filename_component(ORT_LIB_DIR ${ORT_LIB} DIRECTORY)
        file(GLOB ORT_DLLS "${ORT_LIB_DIR}/*.dll")
        foreach(dll ${ORT_DLLS})
            add_custom_command(TARGET ${app} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${dll} $<TARGET_FILE_DIR:${app}>)
        endforeach()
    endif()
    add_custom_command(TARGET ${app} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/models $<TARGET_FILE_DIR:${app}>/models)
    if(UNIX AND NOT APPLE)
        # Linux: libonnxruntime.so programin yanindaki lib/ klasorunden yuklenir (Debian paketi de boyle kurar)
        set_target_properties(${app} PROPERTIES BUILD_RPATH "$ORIGIN/lib" INSTALL_RPATH "$ORIGIN/lib")
        get_filename_component(ORT_LIB_DIR ${ORT_LIB} DIRECTORY)
        add_custom_command(TARGET ${app} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:${app}>/lib
            COMMAND sh -c "cp -P ${ORT_LIB_DIR}/libonnxruntime.so* $<TARGET_FILE_DIR:${app}>/lib/")
    endif()
endforeach()
