project(pushtotalk)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
    PushToTalk.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl::audio
)

if(APPLE)
    # Give the standalone executable a microphone usage description without an app bundle.
    set(info_plist "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist")
    target_link_options(${PROJECT_NAME} PRIVATE "LINKER:-sectcreate,__TEXT,__info_plist,${info_plist}")
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS "${info_plist}")
endif()
