add_library(fungl_vector)
add_library(fungl::vector ALIAS fungl_vector)
set_target_properties(fungl_vector PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
target_sources(fungl_vector
    PRIVATE Fill.cpp Gradient.cpp Stroke.cpp
    PUBLIC FILE_SET cxx_modules TYPE CXX_MODULES FILES
        Module.ixx
        DashPattern.ixx
        Fill.ixx
        FillRule.ixx
        FillStyle.ixx
        Gradient.ixx
        GradientStop.ixx
        LineJoin.ixx
        Path.ixx
        Stroke.ixx
        StrokeStyle.ixx
)
target_link_libraries(fungl_vector PUBLIC fungl)
