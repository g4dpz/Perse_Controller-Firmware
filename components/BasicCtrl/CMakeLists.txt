set(SRCS
    "src/Services/StateMachine.cpp"
    "src/States/PairState.cpp"
    "src/States/DriveState.cpp"
)

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS "src"
    REQUIRES main Perse-Common
)
