project(hello-triangle)

add_executable(${PROJECT_NAME})

target_sources(${PROJECT_NAME} PRIVATE
    main.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    fungl
)

if(EMSCRIPTEN)
    # Stage a self-contained development extension next to the build outputs.
    set(extension "${CMAKE_CURRENT_BINARY_DIR}/vscode")
    set_target_properties(hello-triangle PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${extension}/media")
    target_link_options(hello-triangle PRIVATE
        -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1048576 -sDYNAMIC_EXECUTION=0
        -sENVIRONMENT=web
    )
    foreach(file IN ITEMS package.json extension.js media/boot.js)
        configure_file("vscode/${file}" "${extension}/${file}" COPYONLY)
    endforeach()
endif()
