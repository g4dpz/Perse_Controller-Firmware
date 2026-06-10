file(GLOB_RECURSE SRCS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
)

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "src" "src/Devices" "src/GIF" "src/Periph" "src/Screens" "src/Screens/DriveScreen" "src/Screens/DriveScreen/Modules" "src/Screens/Pair" "src/Services" "src/UISystem"
    REQUIRES main LovyanGFX JPEGDEC Perse-Common
)
