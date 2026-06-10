# Main component: shared sources compiled for both MissionCtrl and Basic environments.
# Target-specific sources live in components/MissionCtrl/ and components/BasicCtrl/.

# Shared sources
file(GLOB PERIPH_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Periph/*.cpp")
file(GLOB SERVICES_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Services/*.cpp")
file(GLOB UTIL_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Util/*.cpp")
file(GLOB DEVICE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/Devices/*.cpp")
file(GLOB JIG_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/JigHWTest/*.cpp")

set(SOURCES
    ${PERIPH_SOURCES}
    ${SERVICES_SOURCES}
    ${UTIL_SOURCES}
    ${DEVICE_SOURCES}
    ${JIG_SOURCES}
)

# GLM library sources
file(GLOB_RECURSE GLM_LIBS
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/glm/src/**.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/glm/src/**.c"
)

# Entry point selection: production firmware vs hardware test
if(CONFIG_CM_HARDWARE_TEST OR DEFINED ENV{HWTEST})
    set(ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/../examples/HWTest.cpp")
else()
    set(ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
endif()

# Check for HWTEST build flag passed via -DHWTEST
if(DEFINED HWTEST)
    set(ENTRY "${CMAKE_CURRENT_SOURCE_DIR}/../examples/HWTest.cpp")
endif()

# Component dependencies
set(REQUIRES_LIST Perse-Common esp_adc driver esp_timer esp_event esp_netif esp_wifi efuse nvs_flash freertos spiffs)

# Include directories: always include shared dirs
set(INCLUDE_DIRS_LIST "src" "src/Devices" "src/Periph" "src/Services" "src/Util" "src/JigHWTest" "lib/glm/glm")

if(DEFINED HWTEST)
    # HWTest.cpp needs access to MissionCtrl component headers and LovyanGFX on S3 builds
    if(IDF_TARGET STREQUAL "esp32s3")
        list(APPEND INCLUDE_DIRS_LIST
            "${CMAKE_CURRENT_SOURCE_DIR}/../components/MissionCtrl/src"
            "${CMAKE_CURRENT_SOURCE_DIR}/../components/MissionCtrl/src/Devices"
            "${CMAKE_CURRENT_SOURCE_DIR}/../components/MissionCtrl/src/Periph"
            "${CMAKE_CURRENT_SOURCE_DIR}/../components/MissionCtrl/src/Services"
        )
        list(APPEND REQUIRES_LIST LovyanGFX)
    endif()
endif()

idf_component_register(
    SRCS ${ENTRY} ${SOURCES} ${GLM_LIBS}
    INCLUDE_DIRS ${INCLUDE_DIRS_LIST}
    REQUIRES ${REQUIRES_LIST}
)
