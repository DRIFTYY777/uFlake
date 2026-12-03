idf_component_register(
    SRCS "uartApp.c"
    INCLUDE_DIRS "."
    REQUIRES appLoader uFlakeKernel uGui uFlakeHAL
)
