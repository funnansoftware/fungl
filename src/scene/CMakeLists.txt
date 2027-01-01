add_library(fungl_scene)
add_library(fungl::scene ALIAS fungl_scene)
set_target_properties(fungl_scene PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_sources(fungl_scene
    PRIVATE
        Scene.cpp
        Update.cpp
    PUBLIC FILE_SET cxx_modules TYPE CXX_MODULES FILES
        Module.ixx
        NodeId.ixx
        NodeInfo.ixx
        Pick.ixx
        Scene.ixx
        TransformEdit.ixx
        Update.ixx
)
target_link_libraries(fungl_scene PUBLIC fungl)
