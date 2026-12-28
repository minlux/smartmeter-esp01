set(sources
    unwind.c  #replace heavy implementation from libgcc
    utilities/printf/printf.c #lightweight printf functions
    app_main.c
    app_task.cpp
    app_sysinfo.cpp
    e82_nvs.c
    e82_cli.c
    e82_sys.c
    e82_wifi.c
    app_btn.c
    app_led.c
    app_sml.c
    app_mqtt.cpp
    sml/sml_framer.c
    sml/sml_parser.c
    mgooi/mongoose.c
    mgooi/mongoose_ooi.cpp
    utilities/utils.c
    cjson_ptr.cpp
    ota.cpp
    index_htmlz.c
)

set(includes
    .
    utilities
    mgooi
    sml
)

set(libs
    #
)


idf_component_register(
    SRCS ${sources}
    INCLUDE_DIRS ${includes}
    REQUIRES ${libs}
)


target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-cast-function-type
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    APP_VERSION_MAJOR=${APP_VERSION_MAJOR}
    APP_VERSION_MINOR=${APP_VERSION_MINOR}
    APP_VERSION_RELEASE=${APP_VERSION_RELEASE}
    APP_VERSION_BUILD=${APP_VERSION_BUILD}
    PRINTF_DISABLE_SUPPORT_EXPONENTIAL
    PRINTF_DISABLE_SUPPORT_LONG_LONG
    PRINTF_DISABLE_SUPPORT_PTRDIFF_T
    PRINTF_DEFAULT_FLOAT_PRECISION=2
    MG_ENABLE_CUSTOM_MILLIS=1
    MG_ENABLE_LOG=0
    # APP_SML_INVERT_RX          # IR receiver signal inverted (light on = high); not needed on the SGW2
    # APP_REDIRECT_LOG="udp://192.168.178.45:8889"
    # APP_REDIRECT_LOG="/dev/null"
)
